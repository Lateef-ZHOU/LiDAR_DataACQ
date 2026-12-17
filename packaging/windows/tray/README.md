# Windows Win32 通知区域

原生托盘只负责启动原生应用和打开默认浏览器，不包含设备业务。交付入口以本地 McztTurntable 工程为准，它复用主仓 native Workbench。

本目录 lidar-tray 可作通用 Win32 子进程托盘包装器，只接受显式的本机原生服务命令，不再提供 Node 工作台运行器。托盘冒烟用本地 Python HTTP 替身，不接设备。
