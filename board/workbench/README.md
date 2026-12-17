# 原生 Web Workbench

共享 Web 应用层位于 native/。完整装配提供总控、CDL5、转台、温控、激光和任务页；单转台装配使用同一个 Assembly、命令验证与回复路径。平台入口只负责启动和选择相应设备后端。

## 板端

使用 ARM64 工具链、Qt Core、Drogon/JsonCpp、libpcap 及配套模块构建：

    cmake -S board/workbench -B build/board-workbench \
      -DCMAKE_TOOLCHAIN_FILE=/path/to/board-toolchain.cmake \
      -DLIDAR_UICORE_NATIVE_SOURCE=/path/to/UICore \
      -DLIDAR_FAMILYCORE_SOURCE=/path/to/FamilyCore \
      -DLIDAR_MCZT_SOURCE=/path/to/McztDevice \
      -DLIDAR_CDL5_SOURCE=/path/to/cdl5Device \
      -DLIDAR_FIXEDTASK_SOURCE=/path/to/FixedTask \
      -DLIDAR_CYCLETASK_SOURCE=/path/to/CycleTask \
      -DLIDAR_SNAKETASK_SOURCE=/path/to/SnakeTask \
      -DLIDAR_RAPIDJSON_SOURCE=/path/to/rapidjson \
      -DLIDAR_DMA_PROXY_SOURCE=/path/to/DmaProxy \
      -DLIDAR_CDL5_CTRL_SOURCE=/path/to/cdl5-ctrl
    cmake --build build/board-workbench --target lidar-workbench-native
    cmake -S board -B build/board-web
    cmake --install build/board-web --prefix /path/to/package/app

温控和激光的原生串口子进程由 Workbench 管理，不使用 Node。现场启动与回退见 [启动说明](boot/README.md) 和 [切换记录](../../docs/tasks/native-http-cutover.md)。不要直接覆盖运行中的板端包。

## Windows

McztTurntable 入口链接本目录的原生应用模型。单转台为默认配置；明确传入原生资产目录可启动完整 Web 页面。未提供 Windows 后端的 CDL5、温控、激光会明确拒绝设备命令，不复活旧 Bridge 或假报连接。
