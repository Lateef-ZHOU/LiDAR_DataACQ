# Windows 通知区域入口

`lidar-tray.exe` 是独立的原生 Win32 程序。它启动并管理一个现有 HTTP 服务进程，在任务栏通知区域显示状态。右键菜单里的总控和设备页用 Windows 默认浏览器打开；托盘不发送设备命令，不依赖 Qt、QML 或内置浏览器，也不注册系统服务或开机启动项。

## 构建

在已安装 MSVC 和 Windows SDK 的环境，从仓库根目录运行：

```powershell
cmake -S packaging/windows/tray -B build/tray -A x64
cmake --build build/tray --config Release
python packaging/windows/tray/smoke.py build/tray/Release/lidar-tray.exe
```

冒烟测试使用本机临时端口和 Python HTTP 替身，不开浏览器、不启动托盘界面、不连接设备。它检查参数转义、HTTP 状态、拒绝重定向、拒绝将其他进程认作服务，以及退出后监听端口释放。

## 接入已安装的 Windows HTTP 服务

下例沿用既有 Windows Workbench HTTP 安装包的标准四设备布局（可参照独立开发线 `web-command-state` 的 `cd1bae3`）。当前入口不包含该后端或它的依赖，也不引入双机实验配置。将路径替换为已有的 Node、已安装 Web 资源、原生业务 EXE，并沿用该安装包要求的 Qt Core 和 Npcap 运行库 PATH。托盘继承当前目录和环境。

```powershell
$tray = (Resolve-Path .\build\tray\Release\lidar-tray.exe).Path
$node = (Get-Command node.exe).Source
$runner = (Resolve-Path .\packaging\windows\tray\workbench-runner.mjs).Path
$serve = 'C:\LiDAR\http\board\workbench\serve.mjs'
$native = 'C:\LiDAR\bin\lidar-workbench-win.exe'
& $tray --ready 'http://127.0.0.1:8780/' `
  --page 'CDL5'       'http://127.0.0.1:8769/' `
  --page '温控'        'http://127.0.0.1:8770/' `
  --page '铭辰转台'     'http://127.0.0.1:8771/' `
  --page '激光器'      'http://127.0.0.1:8772/' `
  -- $node $runner --serve $serve --native $native
```

附带的 Node 入口加载指定的已安装服务；它固定监听 127.0.0.1，并在收到 stdin EOF 时调用服务自己的关闭方法。可通过 `--config` 提供已有的绝对配置文件路径；`--port-base` 可调整端口（无配置时依次为总控、CDL5、温控、转台、激光器），需同时调整菜单 URL。不要在启动托盘前另开同端口服务。总控 URL 由 `--ready` 指定；用 `--page 标签 URL` 添加与实际服务配置一致的设备页。此示例不传 `--allow-hardware`，托盘本身不触发连接、采集或任务。它不限制 Web 页本身已有的功能。

## 双击启动

若运行库 PATH 已经对 Explorer 生效，可手动新建 Windows 快捷方式。在“目标”中放完整的一行命令：先写用双引号包住的托盘 EXE 绝对路径，再写上述参数（去掉 PowerShell 的 `&`、反引号和变量，换成实际路径和 ASCII 双引号）。例如：

```text
"C:\LiDAR\bin\lidar-tray.exe" --ready http://127.0.0.1:8780/ --page "CDL5" http://127.0.0.1:8769/ -- "C:\Program Files\nodejs\node.exe" "C:\LiDAR\bin\workbench-runner.mjs" --serve "C:\LiDAR\http\board\workbench\serve.mjs" --native "C:\LiDAR\bin\lidar-workbench-win.exe"
```

在“起始位置”中填写已安装服务需要的工作目录。若仅原开发终端配置了运行库 PATH，继续从该终端启动，或者先按后端安装说明配置运行库。双击后在通知区域（或隐藏图标菜单）查找 LiDAR 图标。示例不会创建快捷方式或开机启动项。

## 接口与状态

- `--` 后必须是一条本机绝对路径的 EXE 命令，后跟各个独立参数。该进程本身必须直接监听页面端口；不要传 `.cmd` 或启动后台服务后即退出的包装器。
- 菜单只接受显式 `http://127.0.0.1:端口/路径`。总控就绪要求 HTTP 返回 2xx（不经代理、不跟随重定向）且监听属于本次启动的进程。设备菜单还要求相应端口归该进程所有；不单独探测设备页内容或实物状态。HTTP 就绪不表示设备已连接或原生业务已初始化。
- 关闭浏览器不会停止服务。右键选择 **Stop service and exit** 会先关闭子进程 stdin，给支持 EOF 的运行器 1.5 秒退出。超时后通过 Windows Job Object 清理整个子进程树，再最多等待 1.5 秒。具有信号处理但不处理 stdin EOF 的旧 Node CLI 会走强制清理路径。
- 运行器 stdout/stderr 不弹窗，也不写日志文件。若无法启动或持续未就绪，请在开发终端直接运行 `--` 后的命令查看错误。
- `--check` 放在最前面，不显示托盘且不会打开浏览器，等待最多约 10 秒检测就绪，随后停止运行器。退出码：0 就绪，2 参数无效，3 未就绪或提前退出，4 无法启动或初始化。
