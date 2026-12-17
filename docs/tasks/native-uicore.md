# 原生 UICore 迁移与验收

可选的 `Lidar::UICoreNative` 不拉入 QML，使用 Drogon 处理 HTTP/WS。总控、三个任务页、CDL5、转台、温控和激光器共享一个原生 Web 服务，页面通过配置端口隔离，设备与任务仍由原业务线程或本机原生串口进程拥有。温控同轮合并；网络层不保存业务快照、客户端不显式订阅，断线不重发命令。

## 候选构建与配置

- 用现役 ARM64 SDK 配置 `board/workbench`，传入 UICore checkout 和原有装备依赖，构建 `lidar-workbench-native`；独立目录 `board/workbench/native` 可构建 `lidar-workbench-replay`（Qt Core、Drogon、JsonCpp）。
- 默认只监听本机回环。本阶段按用户决定只验 HTTP/WS，不启用证书或明文账号。临时验收设置 LIDAR_UI_BIND、LIDAR_UI_AUTHORITY 和 LIDAR_UI_HTTP_PREFLIGHT_PEER，只放行指定真实 TCP 来源，只读；写命令在传输层拒绝。HTTPS 作为远期选项，须用 `LIDAR_UICORE_OPERATOR_AUTH=ON` 和有 TLS 的 Drogon/Trantor，显式设置绑定 IPv4、浏览器使用的证书主机名、证书/私钥和操作员验证文件；缺任意一项就拒绝启动。开发者可以用 `provision-operator.py` 以隐藏输入创建全新验证文件，旧文件不会被覆盖。板端私钥、验证文件及启动配置保持 root 独占，不能随通用包打包。
- 若以后启用 HTTPS，GET 的 Basic 成功后，签发 30 分钟、仅同主机的 Secure/HttpOnly/SameSite Cookie；跨本应用设备端口仍有效。WSS 握手还检查同源。旧账号旋转应随进程重启，使既有会话失效。暂只有一个配置的操作员，不开放匿名局域网访问。
- 资产打包用 `cmake -S board -B BUILD -DLIDAR_BOARD_NATIVE_PACKAGE=ON`，再安装到一个空白的候选树。它不安装 Node 入口、旧 WS 服务、过渡 Nginx 配置或旧 Web 启动文件，保留浏览器图表/WASM。将三个 ARM 二进制（总控、温控、激光）、原有运行库、板级配置及有效证书另行装配。候选启动命令 `lidar-board-native.launch /绝对路径/配置` 不操作 rc 链接，也不会抢占已被打开的 CDL5。
- 回滚使用旧 Release，不在新版包内保留两套。未经切换验收，不删现役包或其 Node/Nginx 依赖。

## 验收证据（2026-12-17）

- Windows x64：实际 HTML、录制谱、模拟五设备命令及串口子进程通过。ARM64 现役 PetaLinux SDK：本机回放/五入口和 TLS 版均能构建；ARM64 QEMU 验证 HTTPS 挑战、跨端口 Cookie、WSS 鉴权、拒绝异源和错误密码限流。
- 实体 .11 ARM64：在隔离端口检查五个入口、三个任务页、WASM、初始只读 WS 状态与退出，无外围设备 FD、未发出光或运动命令；现役 HTTP 8780 未中断。实采 V5 成对回放全 921,664 B 相同，SHA256 `151d1b40436d9589f8880a7764671c6c8e66926eb3a750e7ff0abb16ca36d182`。
- 实体板 `/data/emmc` 为 MMC 上的独立 rw ext4 分区。唯一可清理测试目录保存一帧，进程退出、文件和父目录同步后重新读取与旧版 `originalDoubles` 匹配：1,843,200 B，SHA256 `22cc68323722de1778e3e62daff1131d69d2912ce130a94db3773bf94a1b7132`。无残留测试文件；没有重启，因此不是断电或重启回读验收。

## 明文局域网预验

真实 ARM64 板在 29312–29316 隔离运行，Windows 192.168.1.100 直连 192.168.1.11。五页面与三个任务入口、五路 WS 初始状态通过；Edge 首次打开和普通刷新通过。其它来源及异源 Origin 被拒绝，connect 命令在传输层返回 read_only_preflight。未传账号密码，未打开外设；退出后全部端口与临时目录清理，现役 8780、启动 ID 和版本链接不变。

## 正式切换门槛

还需确认正式 HTTP/WS 的准入范围和实际 LAN 切换窗口、设备联动安全窗口（尤其转台/激光的实际动作及任务联动），以及独立验证正式引导和回滚。Windows Replay/浏览器通过不等同于 Windows 实际采集部署。当前现役默认仍用旧链，验证完成后再一次切换并移除旧 Node、旧 WS 与过渡 Nginx。
