# 板端 Web 总控

总控默认端口为 `8780`。CDL5、业贤温控和铭辰转台分别使用 `8769`、`8770` 和 `8771`，从总控在浏览器新标签页打开。总控连接或断开设备，创建、销毁单轴、环形四轴与蛇形四轴任务。创建成功后回报独立的任务端口和页面地址。关闭标签页只结束订阅，销毁任务才停止并释放端口。

业务进程复用铭辰 `McztDevice` 和原始 `FixedTask`、`CycleTask`、`SnakeTask`。采集卡用既有 `Cdl5DmaHandle` 接入 `DAQFamily`，独占一份 DMA 资源。单卡采集和任务经同一套设备锁与取消链。完整 V5 帧及实测姿态、会话、同步位进入现有 CDSP 和 Worker/WASM 处理流程。本版任务从浏览器启动时关闭保存。

## 构建板端业务进程

从主程序根目录使用 ARM64 板端工具链，Qt Core 和 libpcap 的运行库由板端运行环境提供。HandleCore、DeviceCore、Algorithm 沿用主程序固定提交。FamilyCore 使用 `29c1323`，铭辰使用 `c2ed456`，单轴、环形和蛇形任务分别用 `febd93a`、`287b970`、`0aeffa5`。CDL5 使用带 `Cdl5DmaHandle` 的 `c7e38f9`，ChartCore 仅借用 `DataArrays.h`。两个 UAPI 目录分别使用配套内核源码中的 DMA Proxy 和 `cdl5-ctrl.h`。

```sh
cmake -S board/workbench -B build/board-workbench \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/board-toolchain.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DLIDAR_FAMILYCORE_SOURCE=/path/to/FamilyCore \
  -DLIDAR_MCZT_SOURCE=/path/to/McztDevice \
  -DLIDAR_CDL5_SOURCE=/path/to/cdl5Device \
  -DLIDAR_FIXEDTASK_SOURCE=/path/to/FixedTask \
  -DLIDAR_CYCLETASK_SOURCE=/path/to/CycleTask \
  -DLIDAR_SNAKETASK_SOURCE=/path/to/SnakeTask \
  -DLIDAR_CHARTCORE_SOURCE=/path/to/ChartCore \
  -DLIDAR_RAPIDJSON_SOURCE=/path/to/rapidjson \
  -DLIDAR_DMA_PROXY_SOURCE=/path/to/DmaProxy \
  -DLIDAR_CDL5_CTRL_SOURCE=/path/to/cdl5-ctrl
cmake --build build/board-workbench
```

## 启动

`--assets-root` 指向现有谱流部署的 `app` 目录，内含 `WebChartPrototype` 与带 WASM 构建产物的 `Cdl5WasmValidation`。温控复用已验证的 `lidar-temperature`，串口参数沿用现场路径。先在构建主机运行 `npm ci`，再携同 `node_modules` 部署 Web 目录。切换到总控版前先让旧 Web 实例交出监听端口和设备。启动后设备处于未连接状态，从总控按需连接。

```sh
cd board/workbench
node serve.mjs --assets-root /root/apps/cdl5-spectrum/app \
  --native /path/to/lidar-workbench \
  --temperature-source /root/apps/lidar-temperature/lidar-temperature \
  --serial /dev/serial/by-path/现场温控路径 --interface eth0 \
  --host 192.168.1.11
```

默认 `--dma` 为 `/dev/cdl5_dma_proxy`，配套控制设备为 `/dev/cdl5_ctrl`。`--port` 指定总控端口，`--telemetry-port`、`--gimbal-port` 和 `--spectrum-port` 分别指定温控、转台和 CDL5 端口。任务端口在创建时由系统分配。实际运行时保留 Node 所用私有运行库路径。

## 离线验证

`node tests/lifecycle.mjs ASSETS_ROOT` 使用替身设备、任务状态和一帧 V5 实采谱。`ASSETS_ROOT` 是本机已有谱流原型目录，另需保留 `Cdl5WasmValidation/fixtures/cdl5-real-frame.bin`。该验证覆盖总控连接、任务创建与预览、独立端口、刷新后续跑、销毁及谱流内容。
