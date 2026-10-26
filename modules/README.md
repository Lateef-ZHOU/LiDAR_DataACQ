# 公共模块边界

2026-10-26 用户定：五个公共模块已分别建立公开 GitHub 仓库，均采用 MIT（2026 周涛 / ZHOU TAO）。主程序以 FetchContent 固定完整提交引用；本目录仅保留接入说明，不再保存模块源码副本或转发头。HandleCore 的固定提交及可选模块保持不变。

| 模块/目标 | 内容 | 依赖 |
|---|---|---|
| 外部 `Lidar::HandleCore` 及可选模块 | 线程、连接、通用传输/执行机制 | Qt Core；串口/抓包按开关引入系统库 |
| `Lidar::DeviceCore` | DeviceBase、Device 模板、Collector、DeviceLock、收包时间别名 | HandleCore、Qt Core |
| `Lidar::TaskCore` | DeviceCoro/等待器、GMB/DAQ 族能力、族 Collector、DAQ 的 QThread 族基及线程内消费契约 | DeviceCore、Algorithm；不依赖 QML/图表/应用文件格式 |
| `Lidar::Algorithm` | 几何、径向风、风廓线、风场及谱合成数学 | 标准库、Qt Core 的容器/数值工具、OpenMP；不依赖设备或 QML |
| `Lidar::UICore` / `Lidar.UI` | 基础控件、Section、ModulePage、WorkbenchWindow、TabPane、Rail、LogSection | Qt Quick/QML；不认识设备、任务或具体图表 |
| `Lidar::ChartCore` / `Lidar.Charts` | 2D/Surface 绘制器、QML 图窗、图表配置和值类型的 QML 适配 | Algorithm、UICore、Qt Quick、GuiPrivate、ShaderTools |

## 官邸分仓前的接口收尾（2026-10-26 用户定）

- 每个具体后端保留 final，通过自身 `qmlAttachedProperties(owner)` 由 Qt 附加对象机制按页面创建并缓存。QML 官邸持有精确类型只读引用，QObject parent 为页面；没有中央工厂、全局设备名单或额外所有权缓存。设备页面仅借出只读 GMBDeviceBase / DAQDeviceBase 的 `family` 引用供接入，不要求使用者认识具体页面类型。
- 任务官邸独持累积时间、停稳、运动速度、世界角与保存设置，启动时固定快照，经族基 collectorFor 创建只读请求。任务不读取设备页设置、不计算所有卡的输入范围交集，也不在 C++ 缓存表单。参考任务输入为累积 1..3600 s、两轴任务速度 0.1..360 °/s（默认 10）；型号仍负责既有协议检查、量化或钳制，不携速度的定位协议不使用该参数。
- TaskBase 登记族对象身份和 retiring 撤单，不保留设备页面映射；预览通过族的只读 withinTravel 与 mounting 查询，绝不创建 Collector。三个具体计划页、运行协程及本轮锁/取消/消费链保持独立。
- TaskCore 的核心仍只需 Qt Core。AcqSaver 作为 DAQ 附加目标 Lidar::DAQSaving；TaskBase 作为 Lidar::TaskSupport；共用设置、运行控制、预览与族专用面板作为 Lidar::TaskUI。附加目标默认关闭，是可选参考实现，不要求其他任务官邸继承。保存路径、格式、独立线程与不排空策略保持。
- 设备 QML 直接继承 UICore 的 ModulePage，按需使用族控件，不再强制 DeviceModule/GMBModule/DAQModule 层级。UICore 的 WorkbenchWindow 只接收两组 ModulePage 列表；应用 Workbench.qml 静态声明七设备、三任务并传入族引用，不再使用 QMLDeviceHub。切页仍常驻，布局尺寸和末尾日志保持。
- 虚拟卡参数归 SimCardConfig，自持 450×200、60 m 门距、频点斜率 1 和计数上限 65535，不依赖国耀类型。角度历史仍在图表内；官邸约定 worldHistory 方法，经后端的直接 QML parent 在主线程取数，后台仅处理快照，无阻塞取数或额外图窗指针。
- 国耀后续使用一个仓库输出 450×200、640×128 两个不同设备类型，共用协议与模板；本轮不创建或发布官邸仓库。其余官邸各自分仓，具体类型注册和创建随各官邸发布。

## 应用保留的内容

`include/Device` 保留具体型号协议、Collector、Device、处理 lambda 工厂及官邸 QML；具体型号的业务分区/页面仍在应用中，共用族控件位于 TaskCore 可选界面目标。`include/Task` 只保留三个具体任务的计划页与独立协程；共用业务和页面是 TaskCore 的可选实现。TaskCore 提供设备族能力，任务官邸组合这些能力；不将三种固定编排收入公共核心。

TaskCore 可选目标 `Lidar::DAQSaving` 中的 `Acquisition/AcqSaver.h` 负责既有 LiDAR 路径和文件格式。单卡测试入口由具体官邸生成会话名，再与本次设置一起按值交给 DAQ 公共测试协程；族层不引用保存工具。DAQ 官邸重写 run，在线程内创建处理 lambda 和 QObject 锚点；族层组合 Device，提供初始化交接及同步关闭。结果直接发官邸信号，不再持有 QObject worker 或转发结果信号。

`include/Device/DAQ/Sim/SimSpectrumGenerator.h` 负责历史窗口、随机序列、累积及 SimCardWire 成帧；其唯一生产用户是虚拟卡。内积、几何投影和高斯展宽等数学仍在 Algorithm，未改变数值和随机序列行为。

安装姿态仍属于具体云台实例，分族接口位于 TaskCore 不改变运行时所有权。QML 官邸仍独占具体后端；ModulePage 只调整可视父项，不接管已有 QObject 的所有权。

## 类型和界面边界

Algorithm 使用 `std::chrono::system_clock::time_point`，不包含 Device/RxTime 头。DeviceCore 和图表消费侧各自以 `using RxTime` 指向同一标准类型，不产生封装或转换。

Qt 6 能为完整值类型生成元类型；不在多个消费者处重复声明同一 QMetaType 特化。`ChartTypes.h` 只在图表边界声明 QML 外来值适配，维持 RxTime、WorldPoseHistory、VerticalWindProfilePtr 原样转交。TaskCore 可选 `Lidar.TaskUI` 的 `TaskQmlTypes.h` 在可选界面边界登记 DeviceBase、GMBDeviceBase、DAQDeviceBase 与 TaskBase；DeviceCore / TaskCore 导出 QObject 元数据供工具读取，不因此链接 Qt Qml。

主程序仍为 QML 模块 `Lidar`，公共模块为 `Lidar.UI`、`Lidar.Charts` 和可选的 `Lidar.TaskUI`。跨模块显式 import；类型名不变。公共资源地址分别为 `qrc:/qt/qml/Lidar/UI/` 、`qrc:/qt/qml/Lidar/Charts/` 和 `qrc:/qt/qml/Lidar/TaskUI/`，应用地址保持 `qrc:/qt/qml/Lidar/`。着色器资源继续使用 `/shaders`。Qt Controls 样式配置归应用入口 `src/qtquickcontrols2.conf`。

## 接入和验证

消费方先启用所需 HandleCore 模块，再引入 `cmake/HandleDependency.cmake` 与 `cmake/CoreModules.cmake`，按需链接 `Lidar::TaskCore` 或 `Lidar::DeviceCore`。Algorithm 可以单独 FetchContent，无需 HandleCore。各库复用已存在的上游目标，缺少时拉取自己的固定依赖；不反向引入主程序。主程序在 cmake/ModuleDependencies.cmake 统一声明版本并按需创建目标，模块默认不运行其独立测试。

打包扫描同时给 windeployqt 提供UI、Charts、TaskUI 三个公共模块的构建导入目录，确保能继续找到 QtQuick.Dialogs 等间接依赖。

需要界面时再引入 `cmake/UIModules.cmake`，对程序调用 `lidar_link_ui(target)`，并向自己的 qt_add_qml_module 传 `IMPORT_PATH ${LIDAR_QML_IMPORT_PATHS}`。该函数只链接公共库并显式导入 UI、Charts 及已启用的 TaskUI 静态 QML 插件，不承担业务装配；动态 Qt 同样需要这一步。独立构建由消费方传入 CMAKE_PREFIX_PATH，不在模块中硬编码本机 Qt 路径。

- `tests/module-boundaries`：只查找 Qt Core，逐头编译 Algorithm/DeviceCore/TaskCore；检测未加载 Qt GUI/QML，并运行值类型契约验证。
- `tests/device-lifecycle`：线程、取消、消费、三任务序列和启动快照。
- `tests/collector-data`、`tests/wind-profile`、`tests/spectrum-save`：帧收集、数学及应用文件格式。
- `prototypes/sim-surface`：真实官邸/QML、历史源、图表、任务和保存集成。
- `prototypes/rhi-spectrum`：只依赖 Algorithm/UICore/ChartCore 的独立 Surface 原型。

本轮不改变线程关闭、连接重连、Collector 首启/重试、副本与消费规则；不新增退出排空，也不修改 sim-ui 与 Docker 交付。

## 公开仓库与版本

下表记录本次接入；现行构建以 `cmake/ModuleDependencies.cmake` 为准。

| 模块 | 固定提交 |
|---|---|
| [Algorithm](https://github.com/Lateef-ZHOU/Algorithm) | `00244abaf8fdabb6ad6bf2d2b875af4e60522a4f` |
| [DeviceCore](https://github.com/Lateef-ZHOU/DeviceCore) | `5c63ec5c501d83a15daa65a41dca438ee4ff330f` |
| [UICore](https://github.com/Lateef-ZHOU/UICore) | `bc9f330c8442169c4dd0fc10b5b7fbb5e7eeecb8` |
| [TaskCore](https://github.com/Lateef-ZHOU/TaskCore) | `fbb085a91601dd99fbc26cb5c3e0ee664975502b` |
| [ChartCore](https://github.com/Lateef-ZHOU/ChartCore) | `223182769dcb51b6c591892edbe1655cf12219cd` |

各仓库的 README、LICENSE、第三方依赖说明和 Windows/Linux Actions 随源码维护。消费方选 Qt 前缀；UICore/ChartCore 当前最低为 Qt 6.11.2，ChartCore 使用 GuiPrivate，Qt 升级必须重建并验证。只改一个库时先在该库验证和提交，经批准推送后再更新本应用固定版本；标准 FetchContent 本地源码覆盖仅用于开发，发布须验证真实远端拉取。
