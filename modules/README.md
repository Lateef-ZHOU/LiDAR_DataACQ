# 模块与官邸

2026-10-26 用户定：公共库与九个官邸均为独立公开仓库，采用 MIT（2026 周涛 / ZHOU TAO）。应用只保存装配和集成验证，FetchContent 固定完整提交，不保留外部源码副本或转发头。

## 公共职责

| 仓库/目标 | 内容 |
|---|---|
| HandleCore / `Lidar::HandleCore` | 线程、连接、通用收发；Serial、Pcap、SimGimbal、SimCard 默认关闭，按需启用 |
| DeviceCore / `Lidar::DeviceCore` | Device、Collector、DeviceLock、原子运行槽 |
| TaskCore / `Lidar::TaskCore` | 协程/等待器、GMB/DAQ 族能力和收集契约；核心仅 Qt Core |
| TaskCore 可选目标 | `DAQSaving` 文件工具，`TaskSupport` 任务业务，`TaskUI` 参考分区/预览，`PcapForms` 网口输入适配；均默认关闭 |
| UICore / `Lidar::UICore` | 基础控件、Section、ModulePage、WorkbenchWindow；不认识具体设备/任务 |
| ChartCore / `Lidar::ChartCore` | 2D/Surface 绘制器、QML 图窗、绘图参数与值类型 QML 适配 |
| Algorithm / `Lidar::Algorithm` | 几何、风廓线、风场、谱数学；不依赖设备或 QML |

模块归属不改变运行时所有权：族基定义标准能力，官邸实例持有自身状态。TaskCore 不实现三个固定编排。

## 官邸清单

| 仓库 | QML 模块 | 提供页面 | 固定提交 |
|---|---|---|---|
| [SqafDevice](https://github.com/Lateef-ZHOU/SqafDevice) | `Lidar.Sqaf` | `SqafModule` | `165ab8b37dd254f6a36725825f4508f40cdea82a` |
| [McztDevice](https://github.com/Lateef-ZHOU/McztDevice) | `Lidar.Mczt` | `McztModule` | `e940df5c160fbde52b6f3f801a0ba5314364be58` |
| [SimGimbalDevice](https://github.com/Lateef-ZHOU/SimGimbalDevice) | `Lidar.SimGimbal` | `SimGimbalModule` | `3cf8dda1bf31ca9fd6329599a2d829e0adf80094` |
| [HfnlDevice](https://github.com/Lateef-ZHOU/HfnlDevice) | `Lidar.Hfnl` | `HfnlModule` | `652ce0d972855b413fc57409ff03313d3d5a08ed` |
| [LidarQDevice](https://github.com/Lateef-ZHOU/LidarQDevice) | `Lidar.LidarQ` | `LidarQ450Module`, `LidarQ640Module` | `2df8dc4b46633cafd3dff8ed160d515907cdaa06` |
| [SimCardDevice](https://github.com/Lateef-ZHOU/SimCardDevice) | `Lidar.SimCard` | `SimCardModule` | `cb9230e21b0a1db0d13c6052b77b6adcb6bc8a1d` |
| [FixedTask](https://github.com/Lateef-ZHOU/FixedTask) | `Lidar.FixedTask` | `FixedTaskModule` | `8759a44825b8d738e698dafe78c7a5f0b51219ea` |
| [CycleTask](https://github.com/Lateef-ZHOU/CycleTask) | `Lidar.CycleTask` | `CycleTaskModule` | `08242e4cca89226789f22f51514a4461aaef8459` |
| [SnakeTask](https://github.com/Lateef-ZHOU/SnakeTask) | `Lidar.SnakeTask` | `SnakeTaskModule` | `6be7e5179294c1be8d55be5f410a52e75c149aa1` |

每仓同时维护具体后端、型号 Collector/协议/处理逻辑、页面及控制区。SqafDevice 包含 Pelco-D 适配；LidarQDevice 共用模板但输出两个不同设备类型；SimCardDevice 保留历史窗口、随机序列和 SimCardWire 成帧，纯数学仍来自 Algorithm。

后端 final 类型由页面通过 Qt attached 对象唯一创建，QObject parent 为该页；不恢复中央工厂、Hub 或运行时加载框架。设备借出 `family` 族引用；任务接收 GMB/DAQ 族列表，自持参数并在启动时生成快照，三个计划和协程相互独立。ModulePage 仅调整可视父项。

## 主程序与依赖接入

- `include/UI/Workbench/Workbench.h` 只持引擎；`Workbench.qml` 硬编码七设备、三任务并将族引用交给任务和虚拟卡。页面继续常驻。
- `cmake/HandleDependency.cmake`、`ModuleDependencies.cmake`、`ResidenceDependencies.cmake` 是版本入口，均用 HTTPS 与完整提交。
- `Residences.cmake` 创建本应用选定的九个目标并收集 QML 导入目录；`ImportResidences.cpp` 显式导入九个静态插件。`lidar_link_ui` 与 `lidar_link_residences` 仅负责链接，不持有业务对象。
- 多官邸并用时，先开启所需 HandleCore/TaskCore 可选项，再配置共享库。每仓独立构建也会启用自身必需模块；发现已创建目标但缺必要模块会明确报错。
- Collector/协议专项通过 `ResidenceHeaders.cmake` 读取同一固定版本的头文件，不配置官邸 GUI；无额外版本表。
- 部署扫描包含九个官邸及三个共享 QML 模块的构建导入路径，继续收齐 QtQuick.Dialogs 等间接依赖。Qt 样式仍由应用入口提供。

共享网口的 `PcapCard` 放在可选 TaskUI，`PcapForm` 放在可选 PcapForms，避免三个设备仓库重复维护；前者纯 QML，不直接依赖抓包驱动。HandleCore 的 Pcap/SimGimbal 以静态目标唯一提供 Qt 信号实现，解决多个消费库共同链接时的重复定义，不改收发、重连、关闭逻辑。

## 公共库固定版本

| 仓库 | 提交 |
|---|---|
| [HandleCore](https://github.com/Lateef-ZHOU/HandleCore) | `379401c85f0da11adde9a2f6fde8fe767fbae707` |
| [Algorithm](https://github.com/Lateef-ZHOU/Algorithm) | `00244abaf8fdabb6ad6bf2d2b875af4e60522a4f` |
| [DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore) | `5c63ec5c501d83a15daa65a41dca438ee4ff330f` |
| [UICore](https://github.com/Lateef-ZHOU/UICore) | `bc9f330c8442169c4dd0fc10b5b7fbb5e7eeecb8` |
| [ChartCore](https://github.com/Lateef-ZHOU/ChartCore) | `223182769dcb51b6c591892edbe1655cf12219cd` |
| [TaskCore](https://github.com/Lateef-ZHOU/TaskCore) | `6dd2ee91d12a4e7dbb0f30cbb771c4b2b1de7ad8` |

现行值以对应 CMake 声明为准。每仓提供 README、LICENSE、第三方声明和 Windows/Linux Actions。Qt 由消费环境提供，官邸界面基线为 Qt 6.11.2；硬件官邸的 Windows CI 使用显式启用的预装依赖 runner，不自动安装/分发 Npcap。

## 维护与验证

在对应仓库修改和验证后提交，经授权推送，再升级应用固定版本；本地 FetchContent 源码覆盖只用于联调，交付前清除并验证远端拉取。主程序本轮仅本地提交，sim-ui 和 Docker 交付未动。

每仓测试逐个编译公开头，创建真实页面，验证唯一具体后端的父对象与同步销毁；不打开实物设备。主程序继续维护跨官邸的 `tests/device-lifecycle`、`tests/collector-data`、`tests/serial-protocol` 和 `prototypes/sim-surface`，后者覆盖真实仿真、图表、三任务和保存。实际结果见 [维护操作](../docs/maintenance/validation.md)。

线程关闭、首启 makeSelf、重试、消费、普通取消保留已完成帧和退出不排空等裁定均保持。
