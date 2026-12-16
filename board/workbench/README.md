# 板端 Web 总控

总控默认端口为 `8780`。CDL5、业贤温控和铭辰转台分别使用 `8769`、`8770` 和 `8771`，从总控在浏览器新标签页打开。总控连接或断开设备，创建、销毁单轴、环形四轴与蛇形四轴任务。创建成功后回报独立的任务端口和页面地址。关闭标签页只结束订阅，销毁任务才停止并释放端口。

业务进程复用铭辰 `McztDevice` 和原始 `FixedTask`、`CycleTask`、`SnakeTask`。采集卡用既有 `Cdl5DmaHandle` 接入 `DAQFamily`，独占一份 DMA 资源。单卡采集和任务经同一套设备锁与取消链。完整 V5 帧及实测姿态、会话、同步位进入现有 CDSP 和 Worker/WASM 处理流程。本版任务从浏览器启动时关闭保存。

## 构建板端业务进程

从主程序根目录使用 ARM64 板端工具链，Qt Core 和 libpcap 的运行库由板端运行环境提供。HandleCore、DeviceCore、Algorithm 沿用主程序固定提交。FamilyCore 使用 `29c1323`，铭辰使用 `c2ed456`，单轴、环形和蛇形任务分别用 `febd93a`、`287b970`、`0aeffa5`。CDL5 使用带 `Cdl5DmaHandle` 的 `c7e38f9`。旧版 FamilyCore 借用 ChartCore 的 `DataArrays.h`；使用具备 `include/DAQFamily/WindProfileFrame.h` 的新版 FamilyCore 时，省略下面的 `LIDAR_CHARTCORE_SOURCE`。两个 UAPI 目录分别使用配套内核源码中的 DMA Proxy 和 `cdl5-ctrl.h`。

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

分组工作区可改用 `-DLIDAR_DEVICE_RESIDENCES_ROOT=/path/to/DeviceResidences` 和 `-DLIDAR_TASK_RESIDENCES_ROOT=/path/to/TaskResidences`，替代上例的两个设备路径和三个任务路径；其他参数不变。显式提供的逐项路径优先。详见[本机装配布局](../../docs/maintenance/assembly-layout.md)。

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

## Linux 前台服务

Linux 的入口是 `node serve.mjs`：它在前台运行 HTTP 服务和原生业务子进程，不启动桌面界面、Qt Quick 或 QML。原生程序仍依赖 Qt Core。启动服务不会自动连接设备；设备连接仍由现有 Web 总控发起。

systemd 示例在 [packaging/linux](../../packaging/linux/)：

1. 将本目录的运行文件（含 `public/` 和通过 `npm ci` 安装的 `node_modules/`）部署到 `/opt/lidar/board/workbench`，并保留相邻的 `/opt/lidar/board/temperature/public`（温控和转台页面资源）。另行部署原生业务程序与 Web/WASM 资源。在目标机准备 Node 与非特权服务账户 `lidar`，确保该账户能读取所需资源、执行程序，并仅授予实际需要的设备访问权限。如果工作目录、Node 路径或账户不同，修改服务文件的对应字段；移动工作目录时也要修改 `ExecStart` 中的脚本路径。
2. 将 `lidar-workbench.env.example` 复制为 `/etc/lidar/lidar-workbench.env`，填写实际的原生程序和资源绝对路径。需要覆盖串口、辅助程序、网卡或端口时，用 `LIDAR_EXTRA_ARGS` 传入上述 CLI 参数。默认只监听回环地址；远程使用时请选择专用管理网地址并限制访问，不能把可控制设备的端口暴露到公网。如果采用开机时尚未配置的监听地址，请按目标机网络管理器配置网络就绪依赖。
3. 将 `lidar-workbench.service` 安装到 `/etc/systemd/system/` 并重载 unit（`systemctl daemon-reload`）。用 `systemctl start lidar-workbench.service` 启动、`journalctl -u lidar-workbench.service` 查看日志、`systemctl stop lidar-workbench.service` 停止。确认后，可用 `systemctl enable lidar-workbench.service` 配置开机启动。

systemd 监控和重启的是 Node 进程，不代表原生端或设备健康。原生子进程退出后，已有 HTTP 服务会继续运行并将相关设备标为离线，不会自动重连。

停止时 systemd 先向 Node 发送 SIGTERM，由 Node 关闭原生子进程的输入并等待原生端退出；超时才强制清理服务进程组。只有 init.d 的系统可使用发行版的服务监督工具，以同一工作目录及参数直接执行前台 Node 入口，跟踪 Node PID 并对其发送 SIGTERM 后等待退出；不另写后台入口，也不直接停止原生子进程。


## 离线验证

`node tests/lifecycle.mjs ASSETS_ROOT` 使用替身设备、任务状态和一帧 V5 实采谱。`ASSETS_ROOT` 是本机已有谱流原型目录，另需保留 `Cdl5WasmValidation/fixtures/cdl5-real-frame.bin`。该验证覆盖总控连接、任务创建与预览、独立端口、刷新后续跑、销毁及谱流内容。
