# 模块与官邸

> **现行构建：** Qt Core 保留。下方桌面 QML 装配和插件导入信息仅供追溯。现行应用见 [板端总控](../board/workbench/README.md)。

## 官邸的 QML 与 HTTP 入口

设备和任务官邸各自维护 QML 模块和 `http/index.html`。HTTP 页面使用的型号控件、浏览器脚本和样式随官邸存放。设备的 `http/page.mjs` 登记本页资源和 WebSocket，把操作交给主程序注入的现有设备入口。

- **UICore** 提供 HTTP 主题、设备侧栏、折叠区、按钮和工作台布局。页面使用 HTML 原生表单与 `details`。
- **ChartCore** 提供基于 Three.js 和 ECharts 的谱面、热图、剖面、风羽和趋势图。官邸提供数据与坐标量程，ChartCore 管绘制和交互。
- **FamilyCore** 的 `http/` 提供共用任务表单、设备选择和浏览器本地草稿。单轴、环形和蛇形官邸分别提供页面入口及波束字段数量，主程序提供可绑定的设备。

QML 主程序通过原 Qt 模块装配。板端 HTTP 使用 `cmake -S board` 将选中的官邸和公共库装入同一个安装目录，Node 入口负责挂接路由、设备和任务。 [板端构建与验证](../board/workbench/README.md)

2026-11-14 本地更名：TaskCore → FamilyCore，DeviceCoro.h 下移 DeviceCore。当前使用相邻源码覆盖，新的主目标为 `Lidar::FamilyCore`，覆盖变量为 `FETCHCONTENT_SOURCE_DIR_LIDAR_FAMILYCORE`。远端仓库尚未改名或推送，Git URL 与旧固定提交暂保留；以下历史发布记录不代表本轮远端已更新。

2026-11-12 依赖发布：DeviceCore 固定为 `2686df4ad1da92fcc4b4bde582cbeffc46a30040`，TaskCore 固定为 `6433d81c793cee227adce7ca2e355197e4965202`，这几轮整理已推送 GitHub。主程序所需的 Algorithm 和十个设备、任务仓库配套提交也已推送；下表全部使用远端地址及完整提交号。原 `build/` 已清除自有依赖的相邻源码覆盖，18 项远端检出均与声明一致；构建与验证证据见维护操作。此前手动运动切换与收包线程耗时两项待办保持，不发新 Release。

2026-11-09 DAQ 族第二步（已推送 master，2026-11-09）：DeviceCore `6196f25`、TaskCore `5748915`、cdl5Device `c3f4882`、HfnlDevice `a7eb3ca`、LidarQDevice `b525a49`、SimCardDevice `27a33e3`——DAQ 请求改为 DAQParameters，型号 create 造完整收集器，删除 collectorFor、只读原型与 Device 旧 start 重载。

2026-11-09 DAQ 族第一步（已推送 master，2026-11-09）：TaskCore `ed49620`、cdl5Device `b9568a8`、HfnlDevice `84a840c`、LidarQDevice `4dc2346`、SimCardDevice `4fcf0f5`——删除 DAQ 处理线程，官邸直接继承族模板并只给通道规格，族层统一处理、显示、落盘（每帧一个 JSON）与风廓线；TaskCore 并入 AcqSaver，删除 TASKCORE_WITH_DAQ_SAVING。

2026-11-09 云台瘦身（已推送 master，2026-11-09）：DeviceCore `3b2716e`、TaskCore `5e2decd`、McztDevice `9a2ea8b`、SqafDevice `f9eaf34`、SimGimbalDevice `0009ba9`、SimCardDevice `bb006db`、FixedTask `bd76239`、CycleTask `02552dd`、SnakeTask `f3e2e1f`——删除 collectorFor，官邸 paramsFor 由目标、停稳、速度原始量构造 GMBMoveParameters，协程保存它，begin 直接造完整 Collector。已用无源码覆盖的 build/r-1109b 验证远端拉取。

Windows 2.3.0 发布使用下表的 GitHub 固定提交。TCM232Device 公开仓库采用 MIT，署名 2026 周涛（ZHOU TAO）。CDL5 的板端 PS 交付源码保存在本地 `codex/board-ps-local` 分支。

2026-11-09 云台族改造（已推送 master，2026-11-09）：下表 TaskCore `1ded68f`、McztDevice `cf4ff32`、SqafDevice `29efd33`、SimGimbalDevice `76adba5`、SimCardDevice `6231dfc` 为本地提交——云台官邸直接继承 `GMBDevice<HandleT, CollectorT>`，GMBDeviceBase 不再继承 QObject；已用无源码覆盖的 build/r-1109b 验证远端拉取。

2026-11-09 已推送 master（未发 Release）：下表 HandleCore `7c42906`（MAC 未知时按序暂存 32 条，Pcap 模块新增 Boost.CircularBuffer 依赖）、RayshiningDevice `c582b7f`（断开前关光移到后端）、cdl5Device `b485887`（零风速参考硬编码 80 MHz、删除 cdl5-wind.ini、qmlcache 豁免 C4702）、TCM232Device `ecd5c96`（开 /W4 与 qmlcache 豁免）已推送到各自 GitHub，`build/r-1109` 无源码覆盖从远端检出 18/18 与声明一致；日常原 build 仍以相邻源码覆盖联调（TCM232Device 的覆盖同日补上）。其余行仍为 2.3.0 发布版本。

## 公共职责

| 仓库/目标 | 内容 |
|---|---|
| HandleCore / `Lidar::HandleCore` | 线程、连接、通用收发；Serial、Pcap 默认关闭，按需启用 |
| DeviceCore / `Lidar::DeviceCore` | Device、Collector、DeviceLock、原子运行槽、协程与等待器 |
| FamilyCore / `Lidar::FamilyCore` | GMB/DAQ 族能力、收集与保存；DAQFamily 持有通道数据契约、径向风与风廓线算法，GMBFamily 持有转台模型与标定算法；完整入口引入 FamilyModels、DeviceCore、Qt Core、OpenMP 和 Boost |
| FamilyCore / `Lidar::FamilyModels` | `models/` 独立轻量头文件入口，提供族数据契约与模型，只传递 Algorithm，不加载族运行层、Qt 或 OpenMP |
| FamilyCore 可选目标 | `TaskSupport` 任务业务，`TaskUI` 参考分区/预览，`PcapForms` 网口输入适配；均默认关闭 |
| UICore / `Lidar::UICore` | 基础控件、Section、ModulePage、WorkbenchWindow；登记 HandleCore 的 ResourcePhase 原枚举，不认识具体设备/任务 |
| ChartCore / `Lidar::ChartCore` | 2D/Surface 绘制器、QML 图窗、绘图参数与值类型 QML 适配；族数据契约通过 FamilyModels 获取 |
| Algorithm / `Lidar::Algorithm` | 通用矩阵、旋转、拟合、数组、墙钟历史与对象约束；仅依赖标准库和 Boost，不引入 Qt、设备族或 OpenMP |

`FamilyModels` 与完整入口来自同一仓库，分别使用 FetchContent 名 `lidar_familymodels`（`SOURCE_SUBDIR models`）和 `lidar_familycore`，须固定同一版本；配置和增量重配置会检查源码一致性。轻量入口供绘图库读取 `DAQFamily/DAQChannelSpec.h`、`GMBFamily/GimbalModel.h` 等头；RadialWind/WindProfile 的并行计算入口使用完整 FamilyCore 提供的 OpenMP。UICore 的 HandleCore 依赖暂不拆分，因此轻量族依赖不代表绘图库全部依赖中没有 HandleCore。

模块归属不改变运行时所有权：族基定义标准能力，官邸实例持有自身状态。FamilyCore 不实现三个固定编排。

## 官邸清单

| 仓库 | QML 模块 | 提供页面 | 固定提交 |
|---|---|---|---|
| [SqafDevice](https://github.com/Lateef-ZHOU/SqafDevice) | `Lidar.Sqaf` | `SqafModule` | `906981b6e47eb33ae2391b3dfced543dd6824503` |
| [McztDevice](https://github.com/Lateef-ZHOU/McztDevice) | `Lidar.Mczt` | `McztModule` | `0b2e6c7f078fe30b2055407fbe3252cec18391e4` |
| [SimGimbalDevice](https://github.com/Lateef-ZHOU/SimGimbalDevice) | `Lidar.SimGimbal` | `SimGimbalModule` | `9c95100d57b8171a82a253493f77af6c2285aac2` |
| [HfnlDevice](https://github.com/Lateef-ZHOU/HfnlDevice) | `Lidar.Hfnl` | `HfnlModule` | `488d9efee8023ba2adea51af2b07c41551e62017` |
| [LidarQDevice](https://github.com/Lateef-ZHOU/LidarQDevice) | `Lidar.LidarQ` | `LidarQ450Module`, `LidarQ640Module` | `1b4dd23bd1ea7e54225ca2a0bd2436cf185375ff` |
| [SimCardDevice](https://github.com/Lateef-ZHOU/SimCardDevice) | `Lidar.SimCard` | `SimCardModule` | `0cbab420a71ba3759478130465d6428a77407ca2` |
| [FixedTask](https://github.com/Lateef-ZHOU/FixedTask) | `Lidar.FixedTask` | `FixedTaskModule` | `e1c1f6e08a67ec673e7ed6acba9d8a02bd324632` |
| [CycleTask](https://github.com/Lateef-ZHOU/CycleTask) | `Lidar.CycleTask` | `CycleTaskModule` | `4aae8cc92b82f6de1952e4986228b1445c6eb82e` |
| [SnakeTask](https://github.com/Lateef-ZHOU/SnakeTask) | `Lidar.SnakeTask` | `SnakeTaskModule` | `226a0a743e54d69cc55698782d0c91f2a6357e48` |
| [RayshiningDevice](https://github.com/Lateef-ZHOU/RayshiningDevice) | `Lidar.Rayshining` | `LaserUdpModule`（串口 LaserModule 保留） | `c582b7fc96c9bec04cafad8dff22aca358f747f9` |
| [cdl5Device](https://github.com/Lateef-ZHOU/cdl5Device) | `Lidar.Cdl5` | `Cdl5Module`（UDP） | `4378870c8b4b359e21b763347cb2d0eb555d4cea` |
| [TCM232Device](https://github.com/Lateef-ZHOU/TCM232Device) | `Lidar.Tcm232` | `Tcm232UdpModule`（另有串口 `Tcm232Module`） | `ecd5c9620155cafdc4c94a97b5b832f83dfc40e8` |

每仓同时维护具体后端、型号 Collector/协议/处理逻辑、页面及控制区。SqafDevice 包含 Pelco-D 适配；LidarQDevice 共用模板但输出两个不同设备类型；SimCardDevice 持有 LidarForward、风场生成、历史窗口、随机序列和 SimCardWire 成帧；风廓线帧与插值来自 FamilyCore，通用数学来自 Algorithm。

后端 final 类型由页面通过 Qt attached 对象唯一创建，QObject parent 为该页；不恢复中央工厂、Hub 或运行时加载框架。设备借出 `family` 族引用；任务接收 GMB/DAQ 族列表，自持参数并在启动时生成快照，三个计划和协程相互独立。ModulePage 仅调整可视父项。

## 主程序与依赖接入

- `include/Workbench.h` 只持引擎；`Workbench.qml` 当前声明铭辰转台、CDL5、温控网口、激光网口及三个任务。任务仅登记铭辰转台和 CDL5。三个任务接收同一份族引用，页面继续常驻；恢复其他设备时只在此重新声明并接回相应名单。
- `cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake` 为版本入口。Windows 2.3.0 的 18 项自有依赖均从 GitHub 按表中完整提交构建，发布构建不使用源码覆盖。CDL5 桌面模块不需要 DmaProxy 内核接口目录。
- `Residences.cmake` 保留各官邸目标及导入路径，包含温控；`ImportResidences.cpp` 导入对应静态插件。CDL5 只开启桌面 UDP 模块，明确关闭 DMA；Windows 构建不引入 DMA 驱动或寄存器映射。链接库不意味着创建设备实例。`lidar_link_ui` 与 `lidar_link_residences` 仅负责链接，不持有业务对象。
- 多官邸并用时，先开启所需 HandleCore/FamilyCore 可选项，再配置共享库。每仓独立构建也会启用自身必需模块；发现已创建目标但缺必要模块会明确报错。
- Collector/协议专项通过 `ResidenceHeaders.cmake` 读取同一固定版本的头文件，不配置官邸 GUI；无额外版本表。
- 部署扫描包含各官邸及三个共享 QML 模块的导入路径，继续收齐 QtQuick.Dialogs 等间接依赖。Qt 样式仍由应用入口提供。

CDL5 是完整 DAQ 族成员，沿用 Collector、锁、重试、消费和取消链。当前桌面装配 10 kHz / Profile 7 的 ADC0 三门宽规格，三路各 240×240，分别为 6/15/30 m。九张图按通道平铺，功率谱用距离门下标，径向风速和 CNR 用实际斜距，风廓线按各路门位计算高度。三路共用零风速参考 80 MHz，固定在 cdl5Device 的 Configuration.h（2026-11-09 起不再读取 cdl5-wind.ini）。落盘为族统一的每帧 JSON，通道名 ADC0_6m/15m/30m。库内只有这一种规格（2026-11-10 删除 4/5 kHz 与三路 ADC 旧 10 kHz）。网口只选网卡，端点为 Windows 192.168.100.200:55200 ↔ 板端 192.168.100.100:55200。

无用户的 `PcapCard` 已删除；普通连接区使用 UICore `ConnectionSection` 统一选择项和双按钮布局。各官邸仍自行提供枚举、选择值和动作，固定连接参数留在型号中，界面只选网卡或串口。`PcapForm` 放在可选 PcapForms，共用网卡枚举、校验和构参。HandleCore 在 HandleBase.h 定义 ResourcePhase，并以静态目标唯一生成其元对象；Pcap/SimGimbal 的 Qt 信号实现仍各自唯一编译。可选传输模块继续按需开启；连接阶段及同步关闭通知见维护约束。

## 公共库固定版本

| 仓库 | 提交 |
|---|---|
| [HandleCore](https://github.com/Lateef-ZHOU/HandleCore) | `7ad9b380fe8d58cdb00a97107e06a96f6f4ba9b0` |
| [Algorithm](https://github.com/Lateef-ZHOU/Algorithm) | `001c3250b393ea32cb919591b2fbfb5ec421eedf` |
| [DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore) | `e5ede7d1ed820b8a4a3abe7b52b08ae2931e1de6` |
| [UICore](https://github.com/Lateef-ZHOU/UICore) | `ac88c0c9fd037f2e2a62c62d033b05cf1814adfa` |
| [ChartCore](https://github.com/Lateef-ZHOU/ChartCore) | `903d72c4448eb0999d9da9c9c6d49a8206ca8b48` |
| [FamilyCore](https://github.com/Lateef-ZHOU/FamilyCore) | `8e0b9e1781960df0d25748ef4838f5b47e763d90` |

现行值以对应 CMake 声明为准。各库的许可与验证入口以对应仓库为准。Qt 由消费环境提供，官邸界面基线为 Qt 6.11.2；硬件官邸的 Windows CI 使用显式启用的预装依赖 runner，不自动安装/分发 Npcap。

2026-10-29 本轮升级包含公共下拉框、单曲线图例、种子模块控制与分组排版，以及连接信号驱动的初查/轮询/断开清理。当时 HandleCore 的 false 通知改为所属线程促断前同步发出（现已由 ResourcePhase 取代），DeviceCore 配套区分业务撤单与线程结束后的状态刷新。五库已发布，主程序从远端固定版本构建验证；原启动入口更新，不发布新 Release 或改动既有运行包。

## 维护与验证

在对应仓库修改和验证后提交，经授权推送，再升级应用固定版本；本地 FetchContent 源码覆盖只用于联调，交付前清除并验证远端拉取。主程序发布到 master 和同名版本标签，simonly、旧 sim-ui 和 Docker 交付未动。

每仓测试逐个编译公开头，创建真实页面，验证唯一具体后端的父对象与同步销毁；不打开实物设备。主程序继续维护跨官邸的 `tests/device-lifecycle`、`tests/collector-data`、`tests/serial-protocol` 和 `prototypes/sim-surface`，后者覆盖真实仿真、图表、三任务和保存。实际结果见 [维护操作](../docs/maintenance/validation.md)。

线程关闭、首启 makeSelf、重试、消费、普通取消保留已完成帧和退出不排空等裁定均保持。

## 独立仿真应用与双入口页面

[LiDAR_DataACQ-simonly](https://github.com/Lateef-ZHOU/LiDAR_DataACQ-simonly) 是独立装配仓库：只持有配置、命令行/进程信号、Workbench 和集成验证，不复制设备、算法或协程。固定版本由其自身仓库维护，不随本应用本地依赖更新自动变化。

| 官邸仓库 | 全功能入口 | 精简入口 |
|---|---|---|
| SimGimbalDevice | SimGimbalModule | SimGimbalSimOnlyModule |
| SimCardDevice | SimCardModule | SimCardSimOnlyModule |
| FixedTask | FixedTaskModule | FixedTaskSimOnlyModule |
| CycleTask | CycleTaskModule | CycleTaskSimOnlyModule |
| SnakeTask | SnakeTaskModule | SnakeTaskSimOnlyModule |

每个页面独持同类型 attached 后端，没有第二套 C++ 模式、分支或复制实现。simonly 固定一台云台和一张卡，任务始终保存当前工作目录，不提供单卡试采、设备选择、保存开关或目录选择；保留累积、停稳及全部风场。配置应用和完整场景快照之后才连接，设备就绪后才开始命令行任务。无窗口保留 QML 历史源、不绘制，系统信号沿原取消链退出，不等待保存排空。

FamilyCore 可选 TaskUI 提供 SimOnlyTaskModule/SimOnlyTaskRunSection 参考分区；三个计划与独立协程仍各归其官邸。SimCard 的两套入口共用字段和图窗；WindFieldSource 按实际类型暴露只读属性，仍由具体设备按值持有。旧 sim-ui 和 Docker 交付包保留原版，不再作为后续仿真功能的同步分支。

2026-10-31 地址对照后发布：激光器与 CDL5 已恢复 GitHub HTTPS 固定提交；激光器端点同为 Windows 192.168.100.200 ↔ 板端 192.168.100.100（55100），不要求给系统网卡配置这些地址。主程序不新增临时长度日志或改变接收逻辑。

2026-11-03 本地整理：ResourcePhase 合入 HandleBase.h，UICore 的 QML 登记同步适配；上述 HandleCore/UICore 固定提交尚未推送，当前构建分别以 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE 和 FETCHCONTENT_SOURCE_DIR_LIDAR_UICORE 指向相邻源码。发布时须先推送两库再清除覆盖验证远端。

## 早期维护记录

2026-11-05：本地应用恢复全部14个桌面设备官邸和3个任务，按转台与任务、采集卡、串口设备、网口设备分成四窗。所有页面唯一实例，任务登记全部3个GMB及7个DAQ；不自动连接。依赖版本不变，simonly专用页仍由独立应用装配。

2026-11-05 多行正文与任务预览整理：本轮固定以下本地提交，继续源码覆盖，尚未推送；温控仍通过相邻仓库直接接入。其余官邸未修改业务或单独升级。

- UICore: `c8e481a3cefa34751142c098b5e8653294880791`
- FamilyCore: `45722da20a7667b895a84bf59e9176e39f3802ee`
- SimCardDevice: `09ee582dd9dcac24b87b03b45db6551c219061c9`
- cdl5Device: `fd2a475fa26c207c07439c2b33ebdb2105ff7b88`
- TCM232Device: `68426aeaa8aea1339114c5b0b92843f86b413f32`


2026-11-04：本地工作台默认装配温控网口官邸 `Tcm232UdpModule`（保留串口版 `Tcm232Module`），与激光器一样独立于任务设备名单。构建默认使用相邻的 `TCM232Device` 仓库，可用 `TCM232_SOURCE_DIR` 指定其位置。温控和激光共用 ChartCore 三联图，本地固定版本为 `d1a2565`，温控显示两路温度、一路电流、一路电压。

2026-11-04：设备日志源自引用接口删除，全部官邸及 QML 状态接线改为直接设备信号。以下变更版本为本地提交，构建继续使用相邻源码覆盖，尚未推送。

2026-11-03 用户定：统一平铺各仓库的 include 目录，本轮迁移 17 个仓库的 123 个文件，同步 BridgeCore 等消费端。独立可选模块保留各自入口，但其 include 内不再叠加 Device/Base、Algorithm、UI/Chart 或型号目录。头文件、QML、构建、验证和说明同步新路径，不保留兼容转发头；CDL5 与激光协议头分别命名 Cdl5Protocol.h、LaserProtocol.h，避免平铺重名。运行、收发、重连和关闭不变。固定依赖更新到已验证的本地提交，继续使用源码覆盖；未推送、不发 Release，不动板卡与交付包。验证见维护操作。

2026-11-03 用户定：SerialConn 删除重复复制禁令，四项编译期断言维持不可复制、不可移动；库测试、PelcoDHandle、LaserHandle 删除无效继承构造声明，串口描述注释按实际枚举用途修正。收发、重连及关闭不变。主程序固定本地 HandleCore 5afbfc6、SqafDevice 2b82125、RayshiningDevice e598020，并继续相邻源码覆盖；未推送，验证见维护操作。

2026-11-03 用户定：仿真 Handle、内部协议和对应测试分别归 SimGimbalDevice / SimCardDevice；运动模型随虚拟云台迁移。HandleCore 只保留 Core、Serial、Pcap；各官邸 handle/ 可仅依赖 Qt Core 独立构建，完整官邸自动包含，不加运行时转发或配置状态。主程序及无界面验证改从官邸取得目标，运行、重连、取消和关闭保持。本轮只本地提交，不推送。

2026-11-03 本地迁移：Handle 上传纯虚化与 Device 继承接入已验证。下列本轮升级项尚未推送；原 build 通过相邻仓库源码覆盖构建，不表示已验证远端下载。发布时先推送库，再取消源码覆盖验证固定提交；旧 Release、simonly 和板卡未动。

## Windows 2.2.0 发布（2026-11-03）

当次发布的 17 项依赖均从 GitHub 固定提交构建，无源码覆盖；下表现在记录后续本地维护版本，发布包原版本不变。发布包装配 10 kHz CDL5 页面与九个同级图窗；实际依赖及许可材料已核对，验证记录见维护操作。旧 Release 和仿真交付保持原样。

## 图窗整理发布（2026-11-03）

cdl5Device、HfnlDevice、LidarQDevice、SimCardDevice 已推送 GitHub master，当次主程序通过 HTTPS 引用已推送的完整 SHA；现行下表已随本地维护更新。原 build 清除四库的 FETCHCONTENT_SOURCE_DIR 覆盖，从远端检出固定版本；验证结果见维护操作。CDL5 三规格平铺九图、精简副标题，各采集卡统一图名；本轮不发新 Release。

2026-10-26 用户定：公共库与九个官邸均为独立公开仓库，采用 MIT（2026 周涛 / ZHOU TAO）。应用只保存装配和集成验证，FetchContent 固定完整提交，不保留外部源码副本或转发头。

2026-10-28 用户定：新增镭晟激光器官邸；2026-10-29 用户确认公开发布并沿用 MIT 与 2026 周涛（ZHOU TAO）署名。2026-10-31 增加 CDL5 采集卡，当前显示铭辰、国实、CDL5 和激光器，三个任务保持。其他库仍在，只取消页面实例化。同日用户授权 BridgeCore/cdl5Device 公开发布，保留现有许可标记、整体许可后续整理，不自动沿用上述 MIT 范围。

## 源码目录（2026-11-03）

公开文件直接放在 `include/`，引用时使用文件名，不再携带原单仓库的业务目录前缀。CMake 目标名称、C++ 类型和 QML 模块名保持不变；使用方须同步更新头文件路径及固定依赖版本。
本地联调通过 FetchContent 源目录覆盖使用相邻模块；本次新提交尚未推送时，远端无法取得新固定版本。现有运行入口与交付包位置不变。

目录整理验证（2026-11-03）：Windows：Release 构建、八秒离屏冒烟通过；五个实物官邸与装配回归 8/8 通过。本轮通过本地源码覆盖验证，固定依赖同步更新到本地提交；尚未推送，不代表已验证远端拉取。

本轮公共库固定版本：
- DeviceCore: `8786616ecd9170b8f2e293d77f542c6ac6faf8da`（已推送 master，2026-11-09）
- FamilyCore: `21214a4e639e213e99d678265628e1c89b98aab3`（已推送 master，2026-11-09）
- UICore: `e776364c10a6780fc94beea3cd0e27dc106c3ffe`（已推送 master，2026-11-09）

2026-11-04 身份与占用查询整理：本地固定 DeviceCore 2b59a96、FamilyCore eb5c41c、UICore 9769fdc，各设备见上表。使用相邻源码覆盖，尚未推送，不代表远端可拉取本轮提交。

2026-11-04 tryLock 简化：DeviceCore 固定为本地 81ad5d8be58d920f506e16084c66b94604b91939，验锁及通知语义不变，未推送。

2026-11-04 releaseLock 整理：固定本地 DeviceCore db204cd073f6f783ce00ff8ca329d81f310bfea2，删除重复空槽判断，未推送。

2026-11-04：固定本地 DeviceCore f7406c093fe7b2349af008ebdf48bc8eac20428b，删除 HandleType / FeedType；CollectorType 因 MSVC 编译兼容问题按用户裁定暂留，不增加类型提取或调整协变接口。相邻源码覆盖验证，未推送。

2026-11-04：Handle 连接入口统一为 open/close；上表更新到本轮本地提交，主程序继续相邻源码覆盖验证。Device.isOpen 和 setOnConsume 保留，采集 start/stop 不变；未推送，不更新 Release 或板卡。

2026-11-05 本地温控联调：TCM232Device 固定本地检出 04adc5152df2ad192cf9e46b105d5334047a6588，HandleCore 为表中 4b2479b。两库尚未推送；本机以 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE 覆盖相邻源码，TCM232_SOURCE_DIR 继续装配相邻官邸。此次并非远端拉取验证。串口 75 ms 冷却归 Handle，QML 每秒整组提交十项查询，手动命令独立直发；工作台装配保持。


### 2026-11-05 设备标签命名（本地验证，未推送）

设备主副标题、转台称呼与标签宽度统一，完整命名见维护技术说明。保留相邻源码覆盖，本次不切远端取新提交；TCM232仍为本地add_subdirectory接入。

| 仓库 | 本地提交 |
|---|---|
| UICore | `45d58ea7772dd66db20ded48a07ea999be39da49` |
| McztDevice | `5eac9aa4840087374fadd2179cff8ecd7b3f44f4` |
| SqafDevice | `eeafe24b8f5d03144c549c941931192e4833a5f5` |
| HfnlDevice | `27c82fab2b1e74556b5ed2028bfaf3ade7005393` |
| LidarQDevice | `93cca462aa1e7865bee3674ea416150c06f50ed4` |
| cdl5Device | `77d32f715a51e8c41a14d660e345c6c46ead79be` |
| RayshiningDevice | `5fd7388c156ea95ee8120830d7fa90f8c3a40f30` |
| TCM232Device | `2e6e1cf661120f2be154341bd69b87dadae430d8` |
| SimGimbalDevice | `c2dbc30aa9f539e197a3828e576a8a877c91766a` |
| SimCardDevice | `596728bd8accf02c6502ca1aaab4aaf653706d09` |
| FamilyCore | `a2c4bf2d0f8c03d33063dca6fa2c8a3c921b08df` |
| FixedTask | `3fe1f03c254922c3a4e779cb37e977e15155e310` |
| CycleTask | `9508d46b817ac2f59836cc54c96657ba5eaff18e` |
| SnakeTask | `fdec5faf93702b6a4b75265290f7384864161827` |

2026-11-05：CDL5风廓线等待提示清理，固定本地提交 950a0a92cc588a8494ce4617816f71fae9a7a3e1；源码覆盖验证、未推送。

## 公共双按钮行（2026-11-05）

UICore 提供 DoubleButtonRow，官邸与族级参考页面用两个 Qt Action 提交动作，统一等宽、8 像素间距和整行铺满。所有设备的串口/网口/仿真连接对，以及激光控制、单卡与任务启停已接入；无通信、队列、锁或设备状态改动。主程序沿用本地源码覆盖，固定版本如下，尚未推送：

- UICore: `a132e190914807abe8175413bca4240440e2f9ba`
- FamilyCore: `c86f5a3550303736426b0f75c31293e82eaa6698`
- cdl5Device: `4b8cddb8b81d52fbbb433ca3c22189f658b58718`
- HfnlDevice: `92ce18c6cdae2ac6d0a53ff338773225e98ccfe2`
- McztDevice: `f541c6005b0f79728af82faf8abfb8c4dea2ff3f`
- LidarQDevice: `43458369369749e956b9bc31db68526324be490f`
- SqafDevice: `f77d6f40f15ef0bee3f3c826d82cb1c12f09eb23`
- SimGimbalDevice: `e62bf3a545e2a5287d3a933cbe198577b5c3558e`
- SimCardDevice: `13df1a17b507c44981ecb926852c4369ed4a1aa6`
- RayshiningDevice: `06314cc9b0196d81d67afe10963773be04cafda1`
- TCM232Device: `d9075761838bf56d5f542392744b8b9d9f055689`

2026-11-05 滑块、路径与输入宽度整理：以下为最新本地固定版本，继续源码覆盖，未推送。

- UICore: `daec2c3bae59fe8e839698b477f40dc3935af059`
- FamilyCore: `210f54f8b6d97e4485a17d207b6c067ad527afa3`
- SqafDevice: `37bb19b73ddb2cf2c9ae0d229f0335ba49cce9bb`
2026-11-05 空分组标题、功率谱控制区与转台图例整理：最新本地固定版本如下，沿用源码覆盖，未推送、未验证远端拉取。

- UICore: `bcee50f0a22d8bdcdf591db4b944a63ae03f9c3e`
- ChartCore: `5aad46e5cd6fc4b4ea779d970be8ed669b517d53`

2026-11-05 路径禁用输入框：UICore 最新本地固定版本为 `4ac19393cf9dfa166c9618b7d3670d347a7d4da3`，继续源码覆盖，未推送。
同轮 ChartCore 固定为 `d5ff3d7ba5f5e8fe0c05f8bf67ea193f7325780a`，统一非均匀径向风初始零值线；无需修改 CDL5 官邸。未推送。

2026-11-05 本机路径和逐门悬停修正：以下为最新本地固定版本，继续相邻源码覆盖，未推送。
- UICore: 7ea12f19dacbe9f3e56bf2a2f35e47d1e32eaff4
- ChartCore: bd40d570560ff25941acc213e4f72f9241b454e4
- FamilyCore: ea84add791e95b7b4008393946efe3c07ce1df2d
- cdl5Device: b76362c13360fa2bbbf0e9edfd1148b13b83b95d

2026-11-05 编辑完成提交：FamilyCore 固定本地版本 cbda3b88fb34848a898c654b54ec8adefdb3a9f7，继续相邻源码覆盖，未推送。

2026-11-05 连接间距、1秒默认累积与CDL5提示清理：以下固定为最新本地提交，继续相邻源码覆盖，未推送、未验证远端拉取。
- UICore: 010dcf57fc28b3e585dd980d164a257a316f965b
- FamilyCore: 41c4e717f9fe34d5198accd170fe222101ed3a68
- SqafDevice: 3712b5aa6695aea9ff17c4404d653dcb751eb180
- LidarQDevice: 3812076bd8d262e16eac9d70619a710fe9c1bad6
- SimCardDevice: 1eb3eca58bbfe7a258add04865a8e7159ddb7cea
- cdl5Device: 4f6810bb9fd8b2799b57cfba4640f7fab733cdd4

2026-11-05 按钮气泡、温控双列与按钮组展开：最新本地版本如下；继续相邻源码覆盖，TCM232仍由add_subdirectory接入，未推送。
- UICore: fce832c603da06c00c004f3d599de67465fa97e6
- TCM232Device: 6dd52e863e77ae2dbecf44929752699890da5966
- McztDevice: 6bc6ab5315853bed40f39d4a281d72196d40a5a5
- SqafDevice: f8f0a65946366322f914a09df90a30d3a7dbd58c

2026-11-05 字段分类与设备持久化按钮：最新本地固定版本如下，继续相邻源码覆盖，未推送/未验证远端拉取；TCM232仍通过add_subdirectory接入。
- UICore: 60b8a34f4e91119204b035e2977f62bc2073b5e6
- FamilyCore: bf35090452fe27bd6226bdcacad282f54c5b5544
- RayshiningDevice: ed7a99c75d9c4a95e3285fd8191ec2ecf37e5c4e
- TCM232Device: 7cb72f3d8df13d66e4105fec71def4cc09cc72bb

2026-11-05 激光操作合并与错误读数：RayshiningDevice 534be1cf90f49b2a27d4ea1e286d36bae486cae0；TCM232Device 299edf438baac696f66186813fa00b8168c9493a。沿用本地源码覆盖，TCM232仍通过add_subdirectory接入，本轮未推送或验证远端拉取。

2026-11-05 温控三列布局：TCM232Device本地提交1c6e24d3db224667f195abaa65268e02338de938，仍通过相邻源码add_subdirectory接入，未推送。

2026-11-05 输出开关按钮纵排：TCM232Device本地提交4241178dc6eb8ae395ca98072131bc4b3170052c，沿用相邻源码接入，未推送。

2026-11-05 表单公共控件接入：UICore ac88c0c9fd037f2e2a62c62d033b05cf1814adfa；FamilyCore f6519d8585e5aca8bfd969a034aadac6e8e432f2；RayshiningDevice d0b3433ef0e29789e7a06d8edc94ceff19fb66a8；TCM232Device 2df79f34515a3dfb6dc63c2ed3715c788507a3db。前三项更新固定依赖，TCM继续相邻源码接入；本地源码覆盖构建，尚未推送，不代表远端拉取验证。
