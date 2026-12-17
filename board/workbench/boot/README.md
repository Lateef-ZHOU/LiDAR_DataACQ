# 板端原生启动

安装包只部署 lidar-board-native.init、lidar-board-native.launch 和 lidar-board-storage.init。SysV 配置使用生产 profile、S12board-native 和关机清理链接。若用 systemd，使用 packaging/linux/lidar-workbench.service 调用同一个原生 launcher，不并行启用两个 supervisor。两个入口均要求明确的包目录、存储就绪标记、DMA 设备和访问策略。

旧 Node、Nginx 入口不再从当前源码安装。已部署板保持自己的已验证版本，变更或回退见 docs/tasks/native-http-cutover.md。
