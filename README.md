# LiDAR_DataACQ

现行应用入口为 [板端 HTTP 总控](board/workbench/README.md)。板端原生业务使用 Linux ARM64 工具链与 Qt Core；网页由 `board/workbench/serve.mjs` 提供。构建、启动和 HTTP/WebSocket 替身测试见总控说明。温控和转台的独立板端入口仍保留。

## 平台启动入口

- **Windows**：[原生托盘程序](packaging/windows/tray/README.md)管理配置好的本机 HTTP 进程。托盘菜单只用于打开总控或设备页和退出服务；网页用系统默认浏览器打开，关闭浏览器不停止服务。不在托盘中实现采集、设备命令或任务编排。
- **Linux / 采集板**：[前台服务入口](board/workbench/README.md#linux-前台服务)和 [systemd 示例](packaging/linux/lidar-workbench.service)。HTTP 入口在前台常驻，由服务管理器启动、停止和监控。业务子进程由 HTTP 入口管理，不自行 fork 到后台。

平台启动入口分别封装系统集成；HTTP 页面、业务职责和设备协议不因平台启动方式而复制。Windows 托盘不是板端业务二进制的移植，也不启用双雷达现场测试。

## 无界面源码检查

安装 CMake 3.28+、C++20 编译器和 Qt Core 开发包后，可在主仓检查共享原生头文件和 Qt Core 边界。此目标不是板端业务进程或 Windows 安装包：

```powershell
cmake -S . -B build/core -DCMAKE_PREFIX_PATH=C:/CPPLibrary/Qt/6.11.2/msvc2022_64
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

主仓不再构建旧 Windows/QML 桌面应用或生成其安装包；Windows 托盘是独立启动目标。已有正式发布和历史 Git 标签不变。
