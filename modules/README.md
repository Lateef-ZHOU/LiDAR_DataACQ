# 模块与官邸

## 本机图窗整理（2026-11-03）

原 build 暂用以下相邻源码覆盖，正式远端版本表及 CMake 固定 SHA 保持不变；本轮未推送。通过 Windows Release、四模块 qmllint 和生产 Workbench 的八秒 D3D11 装配，详情见维护操作。

| 仓库 | 本地提交 | build 的源码覆盖变量 |
|---|---|---|
| cdl5Device | `71b0ec552c7f62f5adaaa60c43e9ba697924a90e` | `FETCHCONTENT_SOURCE_DIR_LIDAR_CDL5DEVICE` |
| HfnlDevice | `c6f64dd17cbef9222aead17551fa07cbf6337526` | `FETCHCONTENT_SOURCE_DIR_LIDAR_HFNLDEVICE` |
| LidarQDevice | `89fdb14007c9c9a01f48350045275114dd676169` | `FETCHCONTENT_SOURCE_DIR_LIDAR_LIDARQDEVICE` |
| SimCardDevice | `c7ab92b73ac7ef67758a89adb26fa5dc30bb7576` | `FETCHCONTENT_SOURCE_DIR_LIDAR_SIMCARDDEVICE` |

覆盖路径为 `C:/Users/lateef_zhou/GithubRepo/<仓库名>`。CDL5 三规格平铺九图、精简副标题；各采集卡统一图名。后续发布时先推送这四库，再更新固定版本、清除覆盖并验证远端拉取；当前不声称全新克隆已包含本轮界面。

2026-10-26 用户定：公共库与九个官邸均为独立公开仓库，采用 MIT（2026 周涛 / ZHOU TAO）。应用只保存装配和集成验证，FetchContent 固定完整提交，不保留外部源码副本或转发头。

2026-10-28 用户定：新增镭晟激光器官邸；2026-10-29 用户确认公开发布并沿用 MIT 与 2026 周涛（ZHOU TAO）署名。2026-10-31 增加 CDL5 采集卡，当前显示铭辰、国实、CDL5 和激光器，三个任务保持。其他库仍在，只取消页面实例化。同日用户授权 BridgeCore/cdl5Device 公开发布，保留现有许可标记、整体许可后续整理，不自动沿用上述 MIT 范围。

## 公共职责

| 仓库/目标 | 内容 |
|---|---|
| HandleCore / `Lidar::HandleCore` | 线程、连接、通用收发；Serial、Pcap、SimGimbal、SimCard 默认关闭，按需启用 |
| DeviceCore / `Lidar::DeviceCore` | Device、Collector、DeviceLock、原子运行槽 |
| TaskCore / `Lidar::TaskCore` | 协程/等待器、GMB/DAQ 族能力和收集契约；核心仅 Qt Core |
| TaskCore 可选目标 | `DAQSaving` 文件工具，`TaskSupport` 任务业务，`TaskUI` 参考分区/预览，`PcapForms` 网口输入适配；均默认关闭 |
| UICore / `Lidar::UICore` | 基础控件、Section、ModulePage、WorkbenchWindow；登记 HandleCore 的 ResourcePhase 原枚举，不认识具体设备/任务 |
| ChartCore / `Lidar::ChartCore` | 2D/Surface 绘制器、QML 图窗、绘图参数与值类型 QML 适配 |
| Algorithm / `Lidar::Algorithm` | 几何、风廓线、风场、谱数学；不依赖设备或 QML |

模块归属不改变运行时所有权：族基定义标准能力，官邸实例持有自身状态。TaskCore 不实现三个固定编排。

## 官邸清单

| 仓库 | QML 模块 | 提供页面 | 固定提交 |
|---|---|---|---|
| [SqafDevice](https://github.com/Lateef-ZHOU/SqafDevice) | `Lidar.Sqaf` | `SqafModule` | `60a4ebfad0a4c84cff5aca01594e0879fe77b186` |
| [McztDevice](https://github.com/Lateef-ZHOU/McztDevice) | `Lidar.Mczt` | `McztModule` | `c293a27140b8253ae26c50855e82327fd1eb5f99` |
| [SimGimbalDevice](https://github.com/Lateef-ZHOU/SimGimbalDevice) | `Lidar.SimGimbal` | `SimGimbalModule` | `8643126f72db1586ef52394b5d88e17d0a561425` |
| [HfnlDevice](https://github.com/Lateef-ZHOU/HfnlDevice) | `Lidar.Hfnl` | `HfnlModule` | `f23e2c60578c16d521fc18762fd1119881285832` |
| [LidarQDevice](https://github.com/Lateef-ZHOU/LidarQDevice) | `Lidar.LidarQ` | `LidarQ450Module`, `LidarQ640Module` | `2230a802b060293c6b6719fb7a076548e91733e9` |
| [SimCardDevice](https://github.com/Lateef-ZHOU/SimCardDevice) | `Lidar.SimCard` | `SimCardModule` | `a52fc630951a82eb3c5b1f128a6b4cca86fe5c85` |
| [FixedTask](https://github.com/Lateef-ZHOU/FixedTask) | `Lidar.FixedTask` | `FixedTaskModule` | `0e8f605e8fda336a11c5cd9102604c257b3f137a` |
| [CycleTask](https://github.com/Lateef-ZHOU/CycleTask) | `Lidar.CycleTask` | `CycleTaskModule` | `fa206be4c7b24f68d9091c864ec846a70bebcb68` |
| [SnakeTask](https://github.com/Lateef-ZHOU/SnakeTask) | `Lidar.SnakeTask` | `SnakeTaskModule` | `e5c6b45c919e7cfb13718f6c696aaf43b4830213` |
| [RayshiningDevice](https://github.com/Lateef-ZHOU/RayshiningDevice) | `Lidar.Rayshining` | `LaserUdpModule`（串口 LaserModule 保留） | `4da0ff311a7915fc3ac54f0905588e019a69d0fc` |
| [cdl5Device](https://github.com/Lateef-ZHOU/cdl5Device) | `Lidar.Cdl5` | `Cdl5TenKModule`（UDP；库另提供FourK/FiveK） | `00bee6b26bdd9aa5531dc8271e67e194d0e6c3cc` |

每仓同时维护具体后端、型号 Collector/协议/处理逻辑、页面及控制区。SqafDevice 包含 Pelco-D 适配；LidarQDevice 共用模板但输出两个不同设备类型；SimCardDevice 保留历史窗口、随机序列和 SimCardWire 成帧，纯数学仍来自 Algorithm。

后端 final 类型由页面通过 Qt attached 对象唯一创建，QObject parent 为该页；不恢复中央工厂、Hub 或运行时加载框架。设备借出 `family` 族引用；任务接收 GMB/DAQ 族列表，自持参数并在启动时生成快照，三个计划和协程相互独立。ModulePage 仅调整可视父项。

## 主程序与依赖接入

- `include/UI/Workbench/Workbench.h` 只持引擎；`Workbench.qml` 当前声明四设备、三任务，云台名单为铭辰，采集卡名单为国实/CDL5。三个任务接收同一份族引用，页面继续常驻；恢复其他设备时只在此重新声明并接回相应名单。
- `cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake` 为版本入口。Windows 2.1.0 的 17 项自有依赖均从 GitHub 按表中完整提交构建，发布构建不使用源码覆盖。CDL5 桌面模块不需要 DmaProxy 内核接口目录。
- `Residences.cmake` 保留原九官邸并增加激光器、CDL5 目标及导入路径；`ImportResidences.cpp` 导入对应静态插件。CDL5 只开启桌面 UDP 模块，明确关闭 DMA；Windows 构建不引入 DMA 驱动或寄存器映射。链接库不意味着创建设备实例。`lidar_link_ui` 与 `lidar_link_residences` 仅负责链接，不持有业务对象。
- 多官邸并用时，先开启所需 HandleCore/TaskCore 可选项，再配置共享库。每仓独立构建也会启用自身必需模块；发现已创建目标但缺必要模块会明确报错。
- Collector/协议专项通过 `ResidenceHeaders.cmake` 读取同一固定版本的头文件，不配置官邸 GUI；无额外版本表。
- 部署扫描保留原九官邸并增加 RayshiningDevice、cdl5Device 及三个共享 QML 模块的导入路径，继续收齐 QtQuick.Dialogs 等间接依赖。Qt 样式仍由应用入口提供，本轮不更新旧交付包。

CDL5 是完整 DAQ 族成员，沿用 collectorFor、begin 验型、锁、重试、完成帧消费、单卡测试与取消链。2026-11-03 应用为即将刷入的10 kHz逻辑装配240×240三通道官邸；库另提供4 kHz/Profile 9的500×128和5 kHz/Profile 8的450×128独立类型。板卡当前活动逻辑仍为5 kHz；刷入10 kHz前，不把新页面作为现有5 kHz数据的匹配接收器。接收允许网卡合并后的 32 字节整记录批次，不把 DMA 的 1024 字节发送块长当作接收上限。ADC0/1/2 各有一张功率谱和独立小端 double 文件；任务保存与设备页试采保存均复用既有机制。连接仅选网卡，端点固定为 Windows 192.168.100.200:55200 ↔ 板端 192.168.100.100:55200。各 ADC 独立显示非均匀风速/CNR 和风廓线，以每帧实际斜距绘图。零风速频率由 cdl5-wind.ini 逐通道提供，缺失时仍能显示 CNR。

共享网口的 `PcapCard` 仍为可选 TaskUI 参考表单，当前四台实物网口页面使用型号固定参数，只选择网卡并显示只读端点。`PcapForm` 放在可选 PcapForms，共用网卡枚举、校验和构参。HandleCore 核心以静态目标唯一提供 ResourcePhase 元对象；Pcap/SimGimbal 的 Qt 信号实现仍各自唯一编译。可选传输模块继续按需开启；连接阶段及同步关闭通知见维护约束。

## 公共库固定版本

| 仓库 | 提交 |
|---|---|
| [HandleCore](https://github.com/Lateef-ZHOU/HandleCore) | `113523f3a40ad2dc7c417d01326688b5bd79a51b` |
| [Algorithm](https://github.com/Lateef-ZHOU/Algorithm) | `7351b500b7954eaf6f800c5a3096c171c3af7509` |
| [DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore) | `131db9b1a1709dd99c4b5479819bd7a37cc83db2` |
| [UICore](https://github.com/Lateef-ZHOU/UICore) | `728aaa00e9358437db9d439d6f9cbfe405aee450` |
| [ChartCore](https://github.com/Lateef-ZHOU/ChartCore) | `91b9b6dd37bf943217725318d98c245e3bb08aa5` |
| [TaskCore](https://github.com/Lateef-ZHOU/TaskCore) | `b836db07c17a5b16d32e7af33758f747a69a8587` |

现行值以对应 CMake 声明为准。每仓提供 README、LICENSE、第三方声明和 Windows/Linux Actions。Qt 由消费环境提供，官邸界面基线为 Qt 6.11.2；硬件官邸的 Windows CI 使用显式启用的预装依赖 runner，不自动安装/分发 Npcap。

2026-10-29 本轮升级包含公共下拉框、单曲线图例、种子模块控制与分组排版，以及连接信号驱动的初查/轮询/断开清理。当时 HandleCore 的 false 通知改为所属线程促断前同步发出（现已由 ResourcePhase 取代），DeviceCore 配套区分业务撤单与线程结束后的状态刷新。五库已发布，主程序从远端固定版本构建验证；原启动入口更新，不发布新 Release 或改动既有运行包。

## 维护与验证

在对应仓库修改和验证后提交，经授权推送，再升级应用固定版本；本地 FetchContent 源码覆盖只用于联调，交付前清除并验证远端拉取。主程序 2.0.0 发布到 master 和同名版本标签，simonly、旧 sim-ui 和 Docker 交付未动。

每仓测试逐个编译公开头，创建真实页面，验证唯一具体后端的父对象与同步销毁；不打开实物设备。主程序继续维护跨官邸的 `tests/device-lifecycle`、`tests/collector-data`、`tests/serial-protocol` 和 `prototypes/sim-surface`，后者覆盖真实仿真、图表、三任务和保存。实际结果见 [维护操作](../docs/maintenance/validation.md)。

线程关闭、首启 makeSelf、重试、消费、普通取消保留已完成帧和退出不排空等裁定均保持。

## 独立仿真应用与双入口页面

[LiDAR_DataACQ-simonly](https://github.com/Lateef-ZHOU/LiDAR_DataACQ-simonly) 是独立装配仓库：只持有配置、命令行/进程信号、Workbench 和集成验证，不复制设备、算法或协程。使用与本页相同的五个官邸提交。

| 官邸仓库 | 全功能入口 | 精简入口 |
|---|---|---|
| SimGimbalDevice | SimGimbalModule | SimGimbalSimOnlyModule |
| SimCardDevice | SimCardModule | SimCardSimOnlyModule |
| FixedTask | FixedTaskModule | FixedTaskSimOnlyModule |
| CycleTask | CycleTaskModule | CycleTaskSimOnlyModule |
| SnakeTask | SnakeTaskModule | SnakeTaskSimOnlyModule |

每个页面独持同类型 attached 后端，没有第二套 C++ 模式、分支或复制实现。simonly 固定一台云台和一张卡，任务始终保存当前工作目录，不提供单卡试采、设备选择、保存开关或目录选择；保留累积、停稳及全部风场。配置应用和完整场景快照之后才连接，设备就绪后才开始命令行任务。无窗口保留 QML 历史源、不绘制，系统信号沿原取消链退出，不等待保存排空。

TaskCore 可选 TaskUI 提供 SimOnlyTaskModule/SimOnlyTaskRunSection 参考分区；三个计划与独立协程仍各归其官邸。SimCard 的两套入口共用字段和图窗；WindFieldSource 按实际类型暴露只读属性，仍由具体设备按值持有。旧 sim-ui 和 Docker 交付包保留原版，不再作为后续仿真功能的同步分支。

2026-10-31 地址对照后发布：激光器与 CDL5 已恢复 GitHub HTTPS 固定提交；激光器端点同为 Windows 192.168.100.200 ↔ 板端 192.168.100.100（55100），不要求给系统网卡配置这些地址。主程序不新增临时长度日志或改变接收逻辑。
