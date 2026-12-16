# 板端 Web 总控

> **Dependency cutover:** New native builds use the FamilyCore-owned `WindProfileFrame.h`. The pinned HTTP package still uses its verified FamilyCore web revision independently. For an older native FamilyCore checkout, pass `-DLIDAR_CHARTCORE_SOURCE` with an archived `include/DataArrays.h`. Web charts are installed from UICore at the same `http/charts/` path.


总控为每台设备提供独立的连接和断开按钮。总控、任务页和设备页向板端提交命令，连接、占用和执行阶段用板端回报显示。板端校验命令并返回拒绝原因。浏览器与板端失联时会提示命令未发送。任务表单初始化后可继续编辑本地草稿，运行中的任务使用启动时提交的设置。激光出光表单需要设备回报的可选脉宽。

总控默认端口为 `8780`。CDL5、业贤温控、铭辰转台和镭晟激光分别使用 `8769`、`8770`、`8771` 和 `8772`，从总控在浏览器新标签页打开。总控右侧常驻单轴采集、环形四轴和蛇形四轴三个任务。转台、采集卡及波束参数保存在当前浏览器，任务页「预览波束」及总控或任务页的「开始」会随请求提交当前选择与参数。板端保留任务运行状态。「结束」停止运行，任务页可继续使用。

业务进程复用铭辰 `McztDevice` 和原始 `FixedTask`、`CycleTask`、`SnakeTask`。采集卡用既有 `Cdl5DmaHandle` 接入 `DAQFamily`，独占一份 DMA 资源。单卡采集和任务经同一套设备锁与取消链。完整 V5 帧及实测姿态、会话、同步位进入现有 CDSP 和 Worker/WASM 处理流程。本版任务从浏览器启动时关闭保存。

一次任务启动对应一个连续会话。环形四轴每束都带同步位，蛇形四轴在往返端点带同步位，换向时共用端点束。每个浏览器独立缓存最近四束。即使中途打开页面，也从实际收到的第一束开始累计，具备连续四束和有效的实测姿态后，按同步位决定是否反演。风廓线时刻取最新一束的帧时刻。

逐束同步由板端 `lidar-workbench` 负责。升级时要重新构建并替换这个业务程序。环形与蛇形的源码目录分别使用主程序固定的 CycleTask `9c6fff4` 和 SnakeTask `e9c338a`。

转台页显示机械角和世界角。连接转台后，可手动前往转台角或世界角，以设定速度水平循环，分别执行水平和俯仰扇扫，或立即停止。方位扇扫保留起点和终点顺序。安装标定一次提交方位、高度和横滚，应用到当前业务进程共享的坐标换算。任务持有转台时，请从任务页操作。

激光通过独立的 `lidar-laser` 进程直接打开板端串口，复用镭晟的 `LaserDeviceT` 和 `LaserHandle`。连接后读取种子模块标识、支持的脉宽和实时状态。控制由按钮显式下发，页面显示设备回报值。断开沿用原官邸的关光收尾。

## 构建板端业务进程

从主程序根目录使用 ARM64 板端工具链，Qt Core 和 libpcap 的运行库由板端运行环境提供。HandleCore、DeviceCore、Algorithm 沿用主程序固定提交。下面的 FamilyCore、铭辰、CDL5、三个任务和 ChartCore 源码目录可直接使用 `cmake -S board -B build/board-http` 拉取的 `build/board-http/_deps/lidar_模块名-src`。两个 UAPI 目录分别使用配套内核源码中的 DMA Proxy 和 `cdl5-ctrl.h`。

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
  -DLIDAR_RAPIDJSON_SOURCE=/path/to/rapidjson \
  -DLIDAR_DMA_PROXY_SOURCE=/path/to/DmaProxy \
  -DLIDAR_CDL5_CTRL_SOURCE=/path/to/cdl5-ctrl
cmake --build build/board-workbench
```

激光进程使用同一套板端 Qt Core、libserialport 和 ARM64 工具链。

```sh
cmake -S board/laser -B build/board-laser \
  -DCMAKE_TOOLCHAIN_FILE=/path/to/board-toolchain.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/board-laser
```

## 启动

从主程序根目录打包 HTTP 入口。默认按主程序固定的 Git 提交获取 UICore、ChartCore、FamilyCore 和各官邸的 `http/`。联调本地源码时，配置 `-DLIDAR_HTTP_MODULES_DIR=/path/to/checkouts`。

```sh
cmake -S board -B build/board-web
cmake --install build/board-web --prefix /path/to/package/app
npm --prefix /path/to/package/app/board/workbench ci --omit=dev
```

启动入口从同一安装目录的 `http/` 加载官邸页面和共享资源。`--assets-root` 可指定另一处已装配的 `http/`。安装包带 ChartCore 的 ECharts、Three.js 和相应许可，浏览器通过设备页同源获取。设备业务程序及其运行库按原 ARM64 构建和安装，温控串口路径沿用现场配置。

```sh
cd /path/to/package/app/board/workbench
node serve.mjs \
  --native /path/to/lidar-workbench \
  --temperature-source /root/apps/lidar-temperature/lidar-temperature \
  --serial /dev/serial/by-path/现场温控路径 --interface eth0 \
  --laser-source /path/to/lidar-laser --laser-serial /dev/serial/by-path/现场激光路径 \
  --host 192.168.1.11
```

默认 `--dma` 为 `/dev/cdl5_dma_proxy`，配套控制设备为 `/dev/cdl5_ctrl`。`--port` 指定总控端口，`--telemetry-port`、`--gimbal-port`、`--spectrum-port` 和 `--laser-port` 分别指定温控、转台、CDL5 和激光端口。三个任务页和总控使用同一地址和端口，页面路径分别为 `/task/fixed`、`/task/cycle`、`/task/snake`。实际运行时保留 Node 所用私有运行库路径。

## 离线验证

`node board/workbench/tests/lifecycle.mjs INSTALLED_PREFIX V5_FIXTURE` 从 CMake 安装目录启动 Web，用替身业务进程与一帧 V5 实采谱验证总控连接、常驻任务页、设备绑定、预览、启停、刷新后续跑及谱流。验收用的实采帧由第二个参数提供。
