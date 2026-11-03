# 模块与官邸

2026-11-03 用户定：SerialConn 删除重复复制禁令，四项编译期断言维持不可复制、不可移动；库测试、PelcoDHandle、LaserHandle 删除无效继承构造声明，串口描述注释按实际枚举用途修正。收发、重连及关闭不变。主程序固定本地 HandleCore 5afbfc6、SqafDevice 2b82125、RayshiningDevice e598020，并继续相邻源码覆盖；未推送，验证见维护操作。

2026-11-03 用户定：仿真 Handle、内部协议和对应测试分别归 SimGimbalDevice / SimCardDevice；运动模型随虚拟云台迁移。HandleCore 只保留 Core、Serial、Pcap；各官邸 handle/ 可仅依赖 Qt Core 独立构建，完整官邸自动包含，不加运行时转发或配置状态。主程序及无界面验证改从官邸取得目标，运行、重连、取消和关闭保持。本轮只本地提交，不推送。

2026-11-03 本地迁移：Handle 上传纯虚化与 Device 继承接入已验证。下列本轮升级项尚未推送；原 build 通过相邻仓库源码覆盖构建，不表示已验证远端下载。发布时先推送库，再取消源码覆盖验证固定提交；旧 Release、simonly 和板卡未动。

## Windows 2.2.0 发布（2026-11-03）

当前下表的 17 项依赖均从 GitHub 固定提交构建，无源码覆盖。发布包装配 10 kHz CDL5 页面与九个同级图窗；实际依赖及许可材料已核对，验证记录见维护操作。旧 Release 和仿真交付保持原样。

## 图窗整理发布（2026-11-03）

cdl5Device、HfnlDevice、LidarQDevice、SimCardDevice 已推送 GitHub master，主程序通过 HTTPS 按下表完整 SHA 引用。原 build 清除四库的 FETCHCONTENT_SOURCE_DIR 覆盖，从远端检出固定版本；验证结果见维护操作。CDL5 三规格平铺九图、精简副标题，各采集卡统一图名；本轮不发新 Release。

2026-10-26 用户定：公共库与九个官邸均为独立公开仓库，采用 MIT（2026 周涛 / ZHOU TAO）。应用只保存装配和集成验证，FetchContent 固定完整提交，不保留外部源码副本或转发头。

2026-10-28 用户定：新增镭晟激光器官邸；2026-10-29 用户确认公开发布并沿用 MIT 与 2026 周涛（ZHOU TAO）署名。2026-10-31 增加 CDL5 采集卡，当前显示铭辰、国实、CDL5 和激光器，三个任务保持。其他库仍在，只取消页面实例化。同日用户授权 BridgeCore/cdl5Device 公开发布，保留现有许可标记、整体许可后续整理，不自动沿用上述 MIT 范围。

## 公共职责

| 仓库/目标 | 内容 |
|---|---|
| HandleCore / `Lidar::HandleCore` | 线程、连接、通用收发；Serial、Pcap 默认关闭，按需启用 |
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
| [SqafDevice](https://github.com/Lateef-ZHOU/SqafDevice) | `Lidar.Sqaf` | `SqafModule` | `2b8212592940665c7c11e7eb60865bdc3bcd4c63` |
| [McztDevice](https://github.com/Lateef-ZHOU/McztDevice) | `Lidar.Mczt` | `McztModule` | `21f52e84fc0831aa710fbbee45259e5c7daab758` |
| [SimGimbalDevice](https://github.com/Lateef-ZHOU/SimGimbalDevice) | `Lidar.SimGimbal` | `SimGimbalModule` | `160e76b16e98c621274ba30a604970d5017fe114` |
| [HfnlDevice](https://github.com/Lateef-ZHOU/HfnlDevice) | `Lidar.Hfnl` | `HfnlModule` | `a6b43c45ca4a020095b3c75ef1c5aafa73a6870a` |
| [LidarQDevice](https://github.com/Lateef-ZHOU/LidarQDevice) | `Lidar.LidarQ` | `LidarQ450Module`, `LidarQ640Module` | `2c616a33bd96dd83ae6819f534572c1a9f5f8871` |
| [SimCardDevice](https://github.com/Lateef-ZHOU/SimCardDevice) | `Lidar.SimCard` | `SimCardModule` | `fb6e35b73beadde535f4418b4027acafbd0e4f5a` |
| [FixedTask](https://github.com/Lateef-ZHOU/FixedTask) | `Lidar.FixedTask` | `FixedTaskModule` | `0e8f605e8fda336a11c5cd9102604c257b3f137a` |
| [CycleTask](https://github.com/Lateef-ZHOU/CycleTask) | `Lidar.CycleTask` | `CycleTaskModule` | `fa206be4c7b24f68d9091c864ec846a70bebcb68` |
| [SnakeTask](https://github.com/Lateef-ZHOU/SnakeTask) | `Lidar.SnakeTask` | `SnakeTaskModule` | `e5c6b45c919e7cfb13718f6c696aaf43b4830213` |
| [RayshiningDevice](https://github.com/Lateef-ZHOU/RayshiningDevice) | `Lidar.Rayshining` | `LaserUdpModule`（串口 LaserModule 保留） | `e598020a88b07a595ee447ebd3d182ddbe8caf36` |
| [cdl5Device](https://github.com/Lateef-ZHOU/cdl5Device) | `Lidar.Cdl5` | `Cdl5TenKModule`（UDP；库另提供FourK/FiveK） | `aac718be7fc6d9dfddfcda04fb036eeef9f535ff` |

每仓同时维护具体后端、型号 Collector/协议/处理逻辑、页面及控制区。SqafDevice 包含 Pelco-D 适配；LidarQDevice 共用模板但输出两个不同设备类型；SimCardDevice 保留历史窗口、随机序列和 SimCardWire 成帧，纯数学仍来自 Algorithm。

后端 final 类型由页面通过 Qt attached 对象唯一创建，QObject parent 为该页；不恢复中央工厂、Hub 或运行时加载框架。设备借出 `family` 族引用；任务接收 GMB/DAQ 族列表，自持参数并在启动时生成快照，三个计划和协程相互独立。ModulePage 仅调整可视父项。

## 主程序与依赖接入

- `include/UI/Workbench/Workbench.h` 只持引擎；`Workbench.qml` 当前声明四设备、三任务，云台名单为铭辰，采集卡名单为国实/CDL5。三个任务接收同一份族引用，页面继续常驻；恢复其他设备时只在此重新声明并接回相应名单。
- `cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake` 为版本入口。Windows 2.2.0 的 17 项自有依赖均从 GitHub 按表中完整提交构建，发布构建不使用源码覆盖。CDL5 桌面模块不需要 DmaProxy 内核接口目录。
- `Residences.cmake` 保留原九官邸并增加激光器、CDL5 目标及导入路径；`ImportResidences.cpp` 导入对应静态插件。CDL5 只开启桌面 UDP 模块，明确关闭 DMA；Windows 构建不引入 DMA 驱动或寄存器映射。链接库不意味着创建设备实例。`lidar_link_ui` 与 `lidar_link_residences` 仅负责链接，不持有业务对象。
- 多官邸并用时，先开启所需 HandleCore/TaskCore 可选项，再配置共享库。每仓独立构建也会启用自身必需模块；发现已创建目标但缺必要模块会明确报错。
- Collector/协议专项通过 `ResidenceHeaders.cmake` 读取同一固定版本的头文件，不配置官邸 GUI；无额外版本表。
- 部署扫描保留原九官邸并增加 RayshiningDevice、cdl5Device 及三个共享 QML 模块的导入路径，继续收齐 QtQuick.Dialogs 等间接依赖。Qt 样式仍由应用入口提供，本轮不更新旧交付包。

CDL5 是完整 DAQ 族成员，沿用 collectorFor、begin 验型、锁、重试、完成帧消费、单卡测试与取消链。应用装配10 kHz/Profile 7的240×240三通道官邸；库另提供4 kHz/Profile 9的500×128和5 kHz/Profile 8的450×128独立类型。2026-11-03 板卡已刷入10 kHz逻辑，活动寄存器和实际帧头验证与该页面匹配；历史4/5 kHz规格仍有效，但本运行包未装配相应页面。接收允许网卡合并后的 32 字节整记录批次，不把 DMA 的 1024 字节发送块长当作接收上限。ADC0/1/2 各有一张功率谱和独立小端 double 文件；任务保存与设备页试采保存均复用既有机制。连接仅选网卡，端点固定为 Windows 192.168.100.200:55200 ↔ 板端 192.168.100.100:55200。各 ADC 独立显示非均匀风速/CNR 和风廓线，以每帧实际斜距绘图。零风速频率由 cdl5-wind.ini 逐通道提供，缺失时仍能显示 CNR。

共享网口的 `PcapCard` 仍为可选 TaskUI 参考表单，当前四台实物网口页面使用型号固定参数，只选择网卡并显示只读端点。`PcapForm` 放在可选 PcapForms，共用网卡枚举、校验和构参。HandleCore 在 HandleBase.h 定义 ResourcePhase，并以静态目标唯一生成其元对象；Pcap/SimGimbal 的 Qt 信号实现仍各自唯一编译。可选传输模块继续按需开启；连接阶段及同步关闭通知见维护约束。

## 公共库固定版本

| 仓库 | 提交 |
|---|---|
| [HandleCore](https://github.com/Lateef-ZHOU/HandleCore) | `5afbfc6b2ee5b9c8a4e1138e8c2ab7a2d02b0e56` |
| [Algorithm](https://github.com/Lateef-ZHOU/Algorithm) | `7351b500b7954eaf6f800c5a3096c171c3af7509` |
| [DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore) | `19faa99f7db47f25b568c7e1ed4e1c49c24e2fc9` |
| [UICore](https://github.com/Lateef-ZHOU/UICore) | `17ec443437bf4f3b4f5ac4df8bde2ec6707e7e66` |
| [ChartCore](https://github.com/Lateef-ZHOU/ChartCore) | `91b9b6dd37bf943217725318d98c245e3bb08aa5` |
| [TaskCore](https://github.com/Lateef-ZHOU/TaskCore) | `ad721fabdaa68375eb58fcdcae9c6c1ffa1c66e4` |

现行值以对应 CMake 声明为准。每仓提供 README、LICENSE、第三方声明和 Windows/Linux Actions。Qt 由消费环境提供，官邸界面基线为 Qt 6.11.2；硬件官邸的 Windows CI 使用显式启用的预装依赖 runner，不自动安装/分发 Npcap。

2026-10-29 本轮升级包含公共下拉框、单曲线图例、种子模块控制与分组排版，以及连接信号驱动的初查/轮询/断开清理。当时 HandleCore 的 false 通知改为所属线程促断前同步发出（现已由 ResourcePhase 取代），DeviceCore 配套区分业务撤单与线程结束后的状态刷新。五库已发布，主程序从远端固定版本构建验证；原启动入口更新，不发布新 Release 或改动既有运行包。

## 维护与验证

在对应仓库修改和验证后提交，经授权推送，再升级应用固定版本；本地 FetchContent 源码覆盖只用于联调，交付前清除并验证远端拉取。主程序 2.0.0 发布到 master 和同名版本标签，simonly、旧 sim-ui 和 Docker 交付未动。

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

TaskCore 可选 TaskUI 提供 SimOnlyTaskModule/SimOnlyTaskRunSection 参考分区；三个计划与独立协程仍各归其官邸。SimCard 的两套入口共用字段和图窗；WindFieldSource 按实际类型暴露只读属性，仍由具体设备按值持有。旧 sim-ui 和 Docker 交付包保留原版，不再作为后续仿真功能的同步分支。

2026-10-31 地址对照后发布：激光器与 CDL5 已恢复 GitHub HTTPS 固定提交；激光器端点同为 Windows 192.168.100.200 ↔ 板端 192.168.100.100（55100），不要求给系统网卡配置这些地址。主程序不新增临时长度日志或改变接收逻辑。

2026-11-03 本地整理：ResourcePhase 合入 HandleBase.h，UICore 的 QML 登记同步适配；上述 HandleCore/UICore 固定提交尚未推送，当前构建分别以 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE 和 FETCHCONTENT_SOURCE_DIR_LIDAR_UICORE 指向相邻源码。发布时须先推送两库再清除覆盖验证远端。
