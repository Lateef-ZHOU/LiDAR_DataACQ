#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <shellapi.h>
#include <winhttp.h>
#include <memory>
#include <string>
#include <vector>

namespace {
constexpr UINT trayEvent = WM_APP + 1, probeDone = WM_APP + 2, firstPage = 100;
constexpr UINT stopId = 20;
struct Url {
    std::wstring full, path;
    unsigned short port{};
};
struct Page { std::wstring label; Url url; };
struct State {
    HANDLE job{}, process{}, input{};
    DWORD pid{};
    HWND window{};
    UINT taskbarCreated{};
    bool ready{}, probing{}, hasIcon{}, check{};
    int result{};
    ULONGLONG deadline{}, lastSuccess{};
    Url probe;
    std::vector<Page> pages;
} app;

bool parseUrl(const std::wstring& text, Url& out) {
    const std::wstring prefix = L"http://127.0.0.1:";
    if (text.compare(0, prefix.size(), prefix) != 0) return false;
    size_t i = prefix.size();
    unsigned port = 0;
    while (i < text.size() && text[i] >= L'0' && text[i] <= L'9') {
        port = port * 10 + (text[i++] - L'0');
        if (port > 65535) return false;
    }
    if (!port || i == text.size() || text[i] != L'/') return false;
    // Keep URL arguments unambiguous for the browser and WinHTTP.
    for (size_t j = i; j < text.size(); ++j) {
        const auto c = text[j];
        if (c <= 32 || c >= 127 || c == L'\\' || c == L'"' || c == L'#') return false;
    }
    out = {text, text.substr(i), static_cast<unsigned short>(port)};
    return true;
}

std::wstring quote(const std::wstring& word) {
    std::wstring result = L"\"";
    size_t slashes = 0;
    for (wchar_t c : word) {
        if (c == L'\\') { ++slashes; continue; }
        result.append(slashes * (c == L'"' ? 2 : 1) + (c == L'"' ? 1 : 0), L'\\');
        slashes = 0;
        result += c;
    }
    result.append(slashes * 2, L'\\');
    return result + L'"';
}

void closeHandle(HANDLE& handle) {
    if (handle && handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    handle = nullptr;
}

void stopRunner() {
    closeHandle(app.input); // EOF for a foreground runner that supports graceful shutdown.
    if (app.process) WaitForSingleObject(app.process, 1500);
    closeHandle(app.job); // Force cleanup of the entire child tree after the grace period.
    if (app.process) WaitForSingleObject(app.process, 1500);
    closeHandle(app.process);
}

bool startRunner(const std::wstring& exe, std::wstring& cmd) {
    app.job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!app.job || !SetInformationJobObject(app.job, JobObjectExtendedLimitInformation,
                                            &limits, sizeof(limits))) return false;
    SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
    HANDLE readEnd{};
    if (!CreatePipe(&readEnd, &app.input, &inherit, 0)) return false;
    HANDLE nullOut = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 &inherit, OPEN_EXISTING, 0, nullptr);
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<unsigned char> memory(bytes);
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput = readEnd;
    si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = nullOut;
    si.lpAttributeList = reinterpret_cast<PPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
    HANDLE handles[]{readEnd, nullOut};
    PROCESS_INFORMATION pi{};
    bool made = false;
    if (nullOut != INVALID_HANDLE_VALUE && bytes &&
        InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes)) {
        if (UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles, sizeof(handles), nullptr, nullptr)) {
            made = CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                                  nullptr, nullptr, &si.StartupInfo, &pi);
        }
        DeleteProcThreadAttributeList(si.lpAttributeList);
    }
    closeHandle(readEnd);
    closeHandle(nullOut);
    if (!made) return false;
    app.process = pi.hProcess;
    app.pid = pi.dwProcessId;
    const bool started = AssignProcessToJobObject(app.job, pi.hProcess) &&
                         ResumeThread(pi.hThread) != DWORD(-1);
    CloseHandle(pi.hThread);
    if (!started) TerminateProcess(pi.hProcess, 1);
    return started;
}

bool ownsListener(DWORD pid, unsigned short port) {
    DWORD len = 0;
    GetExtendedTcpTable(nullptr, &len, FALSE, AF_INET, TCP_TABLE_OWNER_PID_LISTENER, 0);
    for (int retry = 0; retry != 3 && len; ++retry) {
        std::vector<unsigned char> data(len);
        const DWORD rc = GetExtendedTcpTable(data.data(), &len, FALSE, AF_INET,
                                             TCP_TABLE_OWNER_PID_LISTENER, 0);
        if (rc == ERROR_INSUFFICIENT_BUFFER) continue;
        if (rc != NO_ERROR) return false;
        const auto* table = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(data.data());
        for (DWORD i = 0; i < table->dwNumEntries; ++i) {
            const auto& row = table->table[i];
            if (row.dwOwningPid == pid && row.dwLocalAddr == htonl(0x7f000001u) &&
                ntohs(static_cast<u_short>(row.dwLocalPort)) == port) return true;
        }
        return false;
    }
    return false;
}

bool httpReady(const Url& url) {
    HINTERNET session = WinHttpOpen(L"LiDAR Tray/1", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) return false;
    WinHttpSetTimeouts(session, 500, 500, 500, 500);
    HINTERNET conn = WinHttpConnect(session, L"127.0.0.1", url.port, 0);
    HINTERNET request = conn ? WinHttpOpenRequest(conn, L"GET", url.path.c_str(), nullptr,
                                                  nullptr, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : nullptr;
    DWORD status = 0, bytes = sizeof(status);
    DWORD disable = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    const bool success = request && WinHttpSetOption(request, WINHTTP_OPTION_DISABLE_FEATURE,
                                                     &disable, sizeof(disable)) &&
                         WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                         WinHttpReceiveResponse(request, nullptr) &&
                         WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                            WINHTTP_HEADER_NAME_BY_INDEX, &status, &bytes, WINHTTP_NO_HEADER_INDEX) &&
                         status >= 200 && status < 300;
    if (request) WinHttpCloseHandle(request);
    if (conn) WinHttpCloseHandle(conn);
    WinHttpCloseHandle(session);
    return success;
}

struct ProbeWork { HWND window; DWORD pid; Url url; };
DWORD WINAPI probeWorker(void* arg) {
    const std::unique_ptr<ProbeWork> work(static_cast<ProbeWork*>(arg));
    const bool ok = ownsListener(work->pid, work->url.port) && httpReady(work->url) &&
                    ownsListener(work->pid, work->url.port);
    PostMessageW(work->window, probeDone, ok, 0);
    return 0;
}

bool runnerAlive() {
    return app.process && WaitForSingleObject(app.process, 0) == WAIT_TIMEOUT;
}

bool updateIcon(bool remove = false) {
    if (app.check) return true;
    NOTIFYICONDATAW info{};
    info.cbSize = sizeof(info);
    info.hWnd = app.window;
    info.uID = 1;
    if (remove) return Shell_NotifyIconW(NIM_DELETE, &info);
    info.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    info.uCallbackMessage = trayEvent;
    info.hIcon = LoadIconW(nullptr, app.ready ? IDI_APPLICATION :
                           runnerAlive() ? IDI_INFORMATION : IDI_WARNING);
    lstrcpynW(info.szTip, app.ready ? L"LiDAR HTTP: ready" :
              runnerAlive() ? L"LiDAR HTTP: not ready" : L"LiDAR HTTP: runner stopped",
              ARRAYSIZE(info.szTip));
    if (app.hasIcon && Shell_NotifyIconW(NIM_MODIFY, &info)) return true;
    app.hasIcon = Shell_NotifyIconW(NIM_ADD, &info) != FALSE;
    return app.hasIcon;
}

void showMenu(HWND window) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    const bool ready = app.ready && runnerAlive();
    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, ready ? L"HTTP service ready" :
                runnerAlive() ? L"HTTP service not ready" : L"HTTP runner stopped");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    for (UINT i = 0; i < app.pages.size(); ++i) {
        const auto& page = app.pages[i];
        const bool enabled = ready && ownsListener(app.pid, page.url.port);
        const auto escaped = [&] {
            std::wstring label;
            for (wchar_t c : page.label) { if (c == L'&') label += L'&'; label += c; }
            return label;
        }();
        AppendMenuW(menu, MF_STRING | (enabled ? MF_ENABLED : MF_GRAYED),
                    firstPage + i, escaped.c_str());
    }
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, stopId, L"Stop service and exit");
    POINT point{};
    GetCursorPos(&point);
    SetForegroundWindow(window);
    const UINT choice = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                       point.x, point.y, 0, window, nullptr);
    DestroyMenu(menu);
    PostMessageW(window, WM_NULL, 0, 0);
    if (choice == stopId) DestroyWindow(window);
    if (choice >= firstPage && choice - firstPage < app.pages.size()) {
        const auto& page = app.pages[choice - firstPage];
        if (app.ready && runnerAlive() && ownsListener(app.pid, page.url.port) &&
            reinterpret_cast<INT_PTR>(ShellExecuteW(window, L"open", page.url.full.c_str(),
                                                    nullptr, nullptr, SW_SHOWNORMAL)) <= 32) {
            MessageBoxW(window, L"Windows could not open the URL in the default browser.",
                        L"LiDAR HTTP", MB_ICONERROR);
        }
    }
}

LRESULT CALLBACK windowProc(HWND window, UINT msg, WPARAM w, LPARAM l) {
    if (app.taskbarCreated && msg == app.taskbarCreated) {
        app.hasIcon = false;
        updateIcon();
        return 0;
    }
    switch (msg) {
    case trayEvent:
        if (l == WM_RBUTTONUP || l == WM_CONTEXTMENU) showMenu(window);
        return 0;
    case WM_TIMER:
        if (!runnerAlive() || (app.check && GetTickCount64() >= app.deadline)) {
            app.ready = false;
            if (app.check) { app.result = 3; DestroyWindow(window); }
            else updateIcon();
        } else {
            if (app.ready && GetTickCount64() - app.lastSuccess > 2500) {
                app.ready = false;
                updateIcon();
            }
            if (app.probing) return 0;
            auto work = std::make_unique<ProbeWork>(ProbeWork{window, app.pid, app.probe});
            auto* raw = work.release();
            HANDLE thread = CreateThread(nullptr, 0, probeWorker, raw, 0, nullptr);
            if (thread) { app.probing = true; CloseHandle(thread); }
            else { delete raw; app.ready = false; updateIcon(); }
        }
        return 0;
    case probeDone:
        app.probing = false;
        app.ready = w && runnerAlive();
        if (app.ready) app.lastSuccess = GetTickCount64();
        if (app.check && app.ready) DestroyWindow(window);
        else updateIcon();
        return 0;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        KillTimer(window, 1);
        updateIcon(true);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, msg, w, l);
}

int fail(const wchar_t* message, int code) {
    if (!app.check) MessageBoxW(nullptr, message, L"LiDAR HTTP", MB_ICONERROR);
    return code;
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc{};
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    const auto freeArgs = std::unique_ptr<void, decltype(&LocalFree)>(argv, LocalFree);
    int i = 1;
    if (argv && i < argc && std::wstring(argv[i]) == L"--check") { app.check = true; ++i; }
    bool valid = argv && i + 2 < argc && std::wstring(argv[i]) == L"--ready" &&
                 parseUrl(argv[i + 1], app.probe);
    i += 2;
    if (valid) app.pages.push_back(Page{L"Open total control", app.probe});
    while (valid && i < argc && std::wstring(argv[i]) == L"--page") {
        Page page;
        valid = i + 2 < argc && app.pages.size() < 65;
        if (valid) {
            page.label = argv[i + 1];
            valid = !page.label.empty() && page.label.size() <= 120 &&
                    page.label.find_first_of(L"\t\r\n") == std::wstring::npos &&
                    parseUrl(argv[i + 2], page.url);
        }
        if (valid) app.pages.push_back(page);
        i += 3;
    }
    if (!valid || i + 1 >= argc || std::wstring(argv[i]) != L"--") {
        return fail(L"Usage: lidar-tray [--check] --ready http://127.0.0.1:PORT/ "
                    L"[--page LABEL URL] ... -- ABSOLUTE-EXE [ARG] ...", 2);
    }
    const std::wstring exe = argv[++i];
    const bool drive = exe.size() >= 4 &&
                       ((exe[0] >= L'A' && exe[0] <= L'Z') || (exe[0] >= L'a' && exe[0] <= L'z')) &&
                       exe[1] == L':' && (exe[2] == L'\\' || exe[2] == L'/');
    if (!drive || exe.size() < 7 || _wcsicmp(exe.c_str() + exe.size() - 4, L".exe") != 0) {
        return fail(L"Use an absolute, local-drive .exe path for the foreground HTTP runner.", 2);
    }
    std::wstring command = quote(exe);
    while (++i < argc) command += L" " + quote(argv[i]);
    if (!startRunner(exe, command)) {
        stopRunner();
        return fail(L"Could not start the HTTP runner in a managed job.", 4);
    }
    app.taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW cls{};
    cls.hInstance = instance;
    cls.lpfnWndProc = windowProc;
    cls.lpszClassName = L"LidarHttpTrayHost";
    if (RegisterClassW(&cls)) {
        app.window = CreateWindowExW(0, cls.lpszClassName, L"LiDAR HTTP", WS_OVERLAPPED,
                                     0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    }
    app.deadline = GetTickCount64() + 10000;
    if (app.window && updateIcon() && SetTimer(app.window, 1, 700, nullptr)) {
        MSG msg{};
        BOOL next{};
        while ((next = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (next < 0) app.result = 4;
    } else {
        if (app.window) DestroyWindow(app.window);
        app.result = fail(L"Could not initialize the notification-area launcher.", 4);
    }
    stopRunner();
    return app.result;
}
