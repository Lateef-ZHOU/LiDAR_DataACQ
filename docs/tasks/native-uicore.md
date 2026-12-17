# 原生 UICore 迁移（进行中）

UICore `http/native` 提供不带 QML 的可选目标。LiDAR_DataACQ 已接入温控只读试点，以及独立的原生总控、三类任务页和 CDL5。过渡期的现役入口不变。WS 数据通道不保存业务状态或补发历史谱帧。

## 运行及验收

- 主仓库 `board/workbench/native` 可以独立构建 `lidar-workbench-replay`：设 `LIDAR_UICORE_NATIVE_SOURCE=<UICore checkout>`，用目标平台的 Qt Core 和 UICore 固定的 Drogon/JsonCpp。配套安装树需要 `http/{ui,charts,task-ui,fixed,cycle,snake,cdl5}`。
- 运行 `python board/workbench/native/replay-test.py EXE HTTP_ROOT WORKBENCH_PUBLIC NATIVE_CDL5_JS RAW_V5 METADATA_JSON OLD_CDSP`。测试用相同的真实抓包输入进行文件编码、WS 完整消息、保存文件、越界拒绝和重复帧不覆盖验收，不打开串口、转台或 DMA。
- `lidar-workbench-native` 是正式硬件业务装配的候选目标。用现役 ARM64 SDK 配置原 `board/workbench` 并传入 UICore 路径；构建候选 target，不替换默认 target。当前定在本机回环，实例测试使用独立端口；不能直接替换现有 Nginx 转发。
- 活跃包布置与旧入口仍由现有脚本维护；回滚依赖旧 Release。原生版在新包中上线后不保留两套架构。

## 实采基准

输入来自历史同次采集的 `dma.pipe` 与 `live.cdsp`，不是合成帧。V5 去掉每段 12 字节采集管道信封后共 1,843,232 字节，SHA256 `95249202f565131d29d2c306ebe318f2159d3580434e184e3150395bf18c16e3`。2026-12-17 在役 JS 只读导出再次验证了原基准包；旧版 `live.cdsp` 及原生 WS 输出均为 921,664 字节，SHA256 `151d1b40436d9589f8880a7764671c6c8e66926eb3a750e7ff0abb16ca36d182`、全字节一致。同一实采帧原谱落盘为 1,843,200 字节、四槽小端 Float64，旧版 `originalDoubles` 和原生回放存盘 SHA256 均为 `22cc68323722de1778e3e62daff1131d69d2912ce130a94db3773bf94a1b7132`。

新版写盘在业务层 worker，不占网络或采集线程；真正板端只允许 `/data/emmc` 对应的已挂载可写 MMC 分区。停用和错误状态不会退回 RAM/SD。回放允许显式的临时测试目录，不能将回放试验记成实际 eMMC 冷启动持久化验收。

Windows x64 离线协议、Edge 首次打开和正常刷新，以及现役 SDK 构建的 ARM64 程序均已验证。实体板 `.11` 用独立 loopback 端口回放相同实采输入，WS 及原谱文件全字节一致，只写 `/run`。ARM64 QEMU 还验证了目录越界拒绝和重复帧不覆盖。已收回临时端口和目录，现役 8780 仍返回 200。

## 未过上线门槛

- 实体板原生总控和 CDL5 只读 smoke 通过；不代表现场转台、雷达、eMMC 实际任务写入和重启回读已经验收。
- 温控双向、转台设备页、激光设备页，及 Local/LAN 访问、TLS/用户与授权仍需等价迁移或明确从该装配移除。不能把目前只监听回环的独立总控当作正式对外入口。
- 新入口完整验收之后，再在同一轮删旧 Node、旧 WS 适配和过渡 Nginx 的启动脚本与部署产物。验收前不删活动包，也不需要触碰本地旧 Release。
