# 原生 Web 主仓

生产 Web 使用同一个原生 UICore HTTP/WS 传输和 Workbench 应用层。Linux 板端接实际 DMA 与串口后端，由原生启动脚本运行；Windows 使用 Win32 托盘入口。装配选择整套或只装配转台，不复制转台业务。

- 板端构建和部署：[原生 Workbench](board/workbench/README.md)。
- Windows 托盘入口：[说明](packaging/windows/tray/README.md)；交付仓为相邻本地 McztTurntable。
- 历史 Node/QML 发布仍可由相应 Git 提交或 Release 取回，当前不再提供 Node 启动器或安装分支。
