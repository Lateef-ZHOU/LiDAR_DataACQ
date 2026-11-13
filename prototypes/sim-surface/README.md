> 历史原型：本目录保留早期接口快照，已不适配当前 DAQ 和风廓线接口，不作为当前构建/验证入口。2026-11-14 原帧直传改造使用 Algorithm、FamilyCore、ChartCore、各采集卡的独立测试，以及主程序 tests/laser-assembly.cpp、tests/wind-profile/probe.cpp 覆盖；不为本原型恢复旧视图或兼容接口。下文结果均为当时记录。

# Surface 主程序 Direct3D 探针


2026-10-26：适配设备组合结构，按族 QObject 查找唯一具体后端、按 backend.device 查询状态与日志。数值检查直接运行与官邸 run 相同的处理工厂，核对四种规格的谱数组共享、跨帧四束环、结果信号和保存格式；不恢复旧 QObject worker。766 项全部通过，证据见维护操作的“族组合 Device 与线程内处理闭包”。

2026-10-25：设备元对象检查改为只读 isOpen/isLocked/holder，共用原 statusChanged，并确认后端及 QML 官邸不再提供 status 文案属性。标签仍通过真实页面验证未连接、连接、三任务占用/停止和主动断开后的提示及颜色；文案现在由 CollectionTab 生成。此次实际执行范围见维护操作，不将保留的完整用例计作本轮已运行。

2026-10-25：图表参数不再是 DeviceBase 契约。组件夹具通过具体官邸的 Qt 元对象调用 chartParameters()，与 QML 使用同一入口；缺少入口时立即报告失败，不增加基类默认实现或型号参数缓存。

2026-10-17：用户已确认主程序效果，批准彻底移除 VTK。当前仅保留共享 QRhi Surface；旧图、颜色表、设备成员/属性/谱信号接线及 VTK 构建打包依赖已删除。主程序、独立原型和本探针都使用 Direct3D11。

## 历史试用步骤（已停用）

1. 连接虚拟云台；在虚拟采集卡“架设与风场”选择它，连接并开始采集。
2. “功率谱 3D”支持无 Roll 旋转、整幅视图滚轮缩放、三轴刻度、曲面网格和固定 SSAA。
3. 功率范围两端相等时全范围、不钳；例如先把上限设为 1000，再将下限设为 30，观察平顶。
4. 没有颜色图选择和 X/Y 数据域控制。尺寸在设备实例化时给定；HOM 为 80 门×160 频点。

[接口与分层](../rhi-spectrum/README.md)是现行说明。SurfaceChart.qml 保存最新 double 原谱、Z 范围，并决定何时提交；绘制层只保存处理后的高度，负责相机手势和无参视角复位。2D 不设独立控制器，QML 只创建绘图器、布局和接线。主窗口 4× MSAA 用于 2D 几何，Surface 固定宽高各 2 倍 SSAA，两者不混用。

## 历史验证记录（非现行入口）

2026-10-18 分层迁移验证：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-18/chart-layers/`。在线 **74 项通过**，包含 2D 隐藏采样完整、风速/CNR 悬停与 Y 轴联动不回发、真值首列、原谱共享、无参复位不准备/上传高度、全部型号页面，以及真实 Workbench 创建/销毁。2D 与 Surface 的实际截图已检查。主工程 Release /W4 零警告，69 个单头零诊断，qmllint 仍只有 3 条既有提示，8 秒离屏 stderr 与基线一致。

450×200 谱经实际 QML 控制器重放，100 ms / 16 ms 节拍各 120 帧均上传 120 次；QML 调用连同钳值、轴准备的 CPU 中位耗时约 0.2 ms/次。字段 `qml_submit_and_prepare` 包含整个同步提交，不再把它标成纯 C++ 准备时间；不包含完整 GPU 时间，也不等于纯跨语言成本。

原 run.ps1 仅随历史源码保留，不用于当前版本构建。当前绘图验证运行 ChartCore 的独立测试；通道处理与保存运行 FamilyCore 的 processing_contract、saving_contract；端到端装配及历史采样分别见主程序 tests/laser-assembly.cpp 和 tests/wind-profile。不要用下文历史通过数量代替现行验证结果。

探针编译真实设备和 QML 页面；独立绘图夹具 Probe*Charts 只在测试目标中接外部设备，并使用生产 TabPane。真实官邸由 Workbench 检查覆盖，包括各卡谱信号、隐藏收报及恢复一次显示。检查：

- 三个任务 QML 官邸独持设备选择、时间和落盘草稿，实际控件编辑所属官邸；预览直接用所选 QML 云台，运行按钮统一经官邸 start 提交快照。C++ 仅保留登记/运行状态；设备退场清理候选并撤单，三个计划页、唯一 plan 与独立协程不变。设置日志与后端运行日志在模块公共日志合流。

- 四台网口模块各自持有表单初值，后端旧 network 属性删除；实际端口控件只编辑所属 QML 状态，相同提交不重复记日志，重建分区保留草稿。真实连接按钮用非法网卡下标验证拒收反馈，不打开真实网卡；输入解析及自动重连种子由 device-lifecycle 受控传输检查。

- 虚拟云台速度由真实 SimGimbalModule 持有，两分区共用设置，旧属性与无参连接入口删除。用真实滑块提交与角度回报斜率检查离线输入、连接通知前改速、在线单轴修改、占用拒改、重复连接不重置和重连采用当前设置。阻断状态通知模拟界面尚未获知断开的发送失败，检查保留旧值且只报失败；抢锁模拟首次同步失败，检查关闭连接并归还锁。C++ 非有限值拒收、极大有限值钳制及分区重建保值也覆盖。

- 铭辰速度由真实 McztModule 持有，控制区使用型号创建参数；实际滑块提交更新模块，模拟占用时保留旧值，重建分区不重置设置。手动定位和型号控制显式带速度；任务启动快照、速度字节及重试指令保持另由 device-lifecycle 验证。
- DAQ 后端已无 save/accum/saveDir/saveDirText 及族级范围属性。型号交范围、累积初值和目录初值，DAQModule 独持设置；真实累积输入、保存复选框和目录控件编辑官邸状态，设置日志仅发一次，目录保留完整 URL。启动统一为 startTest(accumSec, save, folder)，旧 onTestStart 不再暴露；国耀下发统一为 sendParams(accumSec)，旧 onSendParams 不再暴露。停止只暴露 cancelTest，同一按钮连续点击仍安全，每次操作只由 QML 记录一次成功日志。

- 三种云台的定位模板及铭辰扇扫模板按值交入行程，旧设备范围属性不存在；实际输入框上下限与初值正确。只读查询覆盖边界、越界与非有限角度；真实任务预览切换云台后正确区分负俯仰余量，不创建 Collector 或启动任务。手动发令仍覆盖超限与离线拒绝。
- 国实 HOM/CDL、两种国耀及虚拟卡 Collector 解析的 double 精确值、处理闭包共享同一谱数组、亚频点小数谱反演、所有型号及小数谱的小端 double 文件契约。
- 在线虚拟卡产谱、Direct3D11 后端、钳值平顶、原谱保持不变与实际画面像素。
- 切到 2D 页时原谱继续接收、停止准备和上传；恢复、窗口隐藏和最小化后只提交最新帧一次。
- 100 ms / 16 ms 节拍各重放 120 帧，经过真实 QML 门控；检查最新帧呈现和空闲不自激。
- 自动量程、空帧、常量帧、极大 double 钳值；各型号真实页面在不连接硬件的情况下成功实例化和绘制。
- 七设备与三任务继承 ModulePage，所有左侧内容共用 TabPane、右侧共用 Rail 和末尾日志；窗口只摆现成页面。验证设备与任务族继承、唯一精确后端及所属 QObject、十页原有尺寸、各型号子页数量、单页隐藏标签栏、日志总在业务分区之后；切页不重建，显示/隐藏遵循生产图表门控。
- TaskModule 提供公共草稿与三个公共业务分区，官邸直接创建唯一 planPage。重排真实页面分区，确认计划、预览、运行及后端身份不变；漏供计划拒绝创建，空设备族允许把内容推迟到官邸。具体后端错型号拒收、模块退场撤单及独立协程回归保持。

- 实际 Workbench 的七设备和三任务设置、日志独立；所有标签等宽同排，设备靠左、任务靠右，名单统一显示主名称与副名称。实际窗口截图保存在结果目录 task-0/1/2.png。

2026-10-20 名称与等宽标签回归：Direct3D11 在线 **179 项通过**，stderr 仅有 PASS。覆盖所有官邸名称字段、任务页完整显示、虚拟卡架设名单、国实协议副名、等宽标签及切页稳定；实际任务页截图已核对。本机字体下，等宽标签使窗口最小宽度为 1686 逻辑像素，取代下述旧验证中 1440 的布局目标。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/device-labels-tabs-2026-10-20/`。

2026-10-20 任务拆页回归：在线 **135 项通过**，stderr 仅有 PASS，新增检查位于 `workbench_checks.h`。已查看单轴、环形、蛇形三页的实际截图；对应设置和选卡信息清楚，十个顶部标签可见且组间留白正常。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-pages-2026-10-20/sim-surface/`。完整任务族基/官邸拆分尚未进行，本次不改绘图算法、协议或保存格式。

上一阶段证据目录：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/vtk-removal/`。当时在线 52 项通过，并验证了去 VTK 后的构建与发行依赖。

上一阶段的 1100×760 逻辑像素、450×200 重放准备中位耗时约 0.146 ms，使用的是当时的 C++ 控制器；测量边界与当前完整 QML 提交不同，不直接用于判定迁移提速或减速。

上一阶段的 OpenGL 对照和五种尺寸共 570 项 D3D11 核心测试保存在 surface-integration 目录，属于此前集成验证；本轮未改变共享绘图算法，不重复宣称这些是本轮新测试。真实硬件联调、长期运行、跨屏 DPI 移动与强制设备丢失仍待具备条件后验证。

构建目录中少量退役的自动生成文件因自动审批拒绝删除而暂留；已不在当前目标、资源清单、链接或发行包中，不是运行依赖。源码、构建规则、维护探针和发行目录已完成去 VTK。

2026-10-18 接口整理回归：证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/chart-cleanup-2026-10-18/`。主工程 Release 清理整编 /W4 零警告；69 个单头 /W3 零诊断；qmllint 仅原有 3 条提示；8 秒离屏 stderr 与基线逐字节一致。独立 450×200 原型 114 项、在线探针 78 项全部通过；新增非整倍数时间窗下原生/QML 创建一致性和复位接口范围检查。三轴文字、相机操作不重传、2D 隐藏历史与联动、Surface 隐藏恢复、所有型号页面及 Workbench 生命周期均通过，已查看本次 2D/3D 截图。两个 double 待办及其数据链实现保持不变。未重做硬件联调、长期运行或多屏 DPI 验证。

2026-10-18 设备预析构回归：同一在线探针 78 项通过，含 Workbench 创建/销毁。独立 gimbal/card 由 QScopeGuard 在完整期依次关停采集卡、云台，再进入设备析构。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/predestruction/sim-surface/`；未改变图表算法或协议。


2026-10-18 日志迁移回归：在线 93 项通过，含新增 15 项日志检查。`log_checks.h` 直接创建生产 LogSection，验证最近 50 条、接收时间、隐藏继续收报、页间隔离、网卡/设备/任务信号接线及源/页面销毁顺序，不开放生产测试属性。图表与 Workbench 原有检查同时通过；证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-logging/sim-surface/`。


2026-10-18 Handle 日志源回归：在线 98 项通过，其中 20 项日志检查；实际 LogSection 直接监听 Handle，主线程消息同步处理、工作线程消息交回 GUI，消息排队期间销毁页面/Handle 安全，未增加生产测试接口。所有型号页面及 Workbench 生命周期回归通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/handle-log-source/sim-surface/`；QML 函数实际运行线程由 `tests/device-lifecycle` 的真实 Connections 处理器另行断言。

2026-10-18 任务日志源回归：在线 105 项通过，其中 27 项日志检查。真实 TaskPage.qml 经只读 task.logSource 直接监听 AcqTask；TaskPage 的日志信号和转发已移除。新增检查覆盖任务页实例化、任务操作日志只到一次、页面校验与角度/时间/保存设置日志使用同一来源、销毁 QML 页后 C++ 任务仍可用，以及排队消息遇到 AcqTask 先销毁。原有 Handle、QML 历史缓存和 Workbench 生命周期检查也通过，运行 stderr 仅有 PASS。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-log-source/sim-surface/`。

2026-10-18 类型化 Collector 回归：在线 105 项全部通过，stderr 仅有 PASS。两种国耀分别使用具体 Device/Collector/Worker，解码检查直接给 worker 只读 Collector；国实、国耀、虚拟卡的 double 数值、旧 uint64 文件字节、所有型号页面、真实虚拟采集及 Workbench 创建/销毁继续通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/typed-collector/sim-surface/`。本轮不改绘图算法、解包位置或文件格式；多卡失败/取消保留帧及看门狗交错另由设备专项探针验证。

2026-10-18 解析前移回归：在线 110 项全部通过，构建零警告，运行 stderr 仅有 PASS。新增未完成国实帧不发谱，以及 HOM/CDL、国耀两规格、虚拟卡的 worker 输出直接共享 Collector double 数组；数值检查使用 const 访问，避免测试自身触发分离。旧 uint64 文件逐字节兼容、实际虚拟采集、QML 图表/日志与全部页面生命周期保持通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/collector-double/sim-surface/`；解析边界和收包开销另见 [Collector 测试](../../tests/collector-data/README.md)。Handle 字节输入、模拟量化和绘图算法未变，本轮不重做外观审美比较或硬件实测。

2026-10-18 double 文件回归：在线 114 项全部通过，构建零警告，运行 stderr 仅有 PASS。旧 uint64 字节对照已替换为新契约：HOM、CDL、国耀 450×200 / 640×128、SIM 的实际 worker 输出及小数谱，保存文件均逐字节匹配小端 double；无文件头、尺寸和路径保持。图表/日志/页面生命周期回归通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/double-spectrum-save/sim-surface/`，共享保活和失败写入另由 [保存专项](../../tests/spectrum-save/README.md) 验证。该版本不兼容旧文件，不改变退出等待。


2026-10-20 预析构入口内收回归：在线 Direct3D11 的 114 项全部通过，重新构建零警告。独立实例移除 QScopeGuard，依靠 engine → card → gimbal 的自然析构顺序；DeviceHub 同样不再外部调用预析构。此入口约束取代上文 2026-10-18 的提前关停约定，历史结果保留。实际虚拟采集、所有页面和 Workbench 生命周期检查通过；证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/private-predestruction-2026-10-20/sim-surface/`。硬件唤醒耗时与退出排空不属于本轮验证。


2026-10-20 Task 分层回归：Direct3D11 在线 135 项全部通过，重新构建零警告，stderr 仅有 PASS。真实 TaskPage.qml 直接使用 FixedTask / CycleTask / SnakeTask，并加载各官邸提供的主区和计划区；日志直接监听任务自身的 TaskBase::logMessage。检查族接口提供的页面地址、三种实际类型、旧 shape/logSource 接口删除、设置与日志独立、十标签布局及切页保留，三张实际任务页截图已核对；全部设备图表、共享数据、保存与 Workbench 生命周期回归保持。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-layers-2026-10-20/sim-surface/`。之后仅调整公共时间提示文案和源码注释，最终主程序构建/lint/冒烟另见维护操作；硬件并行未测。


2026-10-20 世界角计划与 Collector 边界回归：Direct3D11 在线 195 项全部通过。真实官邸 QML 持世界角输入，修改方位、高度或云台安装标定均刷新计划表；保持输入顺序，无 C++ 计划缓存。三个任务页的开始按钮经实际 QML 列表传入 C++ 协程，连接并收到有效位形回报后启动，停止均释放云台和卡。既有图表、保存、日志、十标签和页面寿命检查保持通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-plan-lock-2026-10-20/sim-surface/`；完整移动/采集顺序及实际位形传递由 device-lifecycle 的 task_sequences 单独验证。

2026-10-20 标定直接写口回归：Direct3D11 在线 217 项全部通过，构建零警告，stderr 仅 PASS。新增 22 项通过三种生产 GimbalSection.qml 检查：setMounting 返回实际写入结果，旧 onApplyMounting 入口已删，三个角一起提交，成功文案由 QML 格式化且仅一次；虚拟云台持锁时不写入、仅底层记录拒绝原因，放锁后可再次提交。没有开放生产测试属性。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-qml-2026-10-20/sim-surface/`。

2026-10-20 手动命令回归：Direct3D11 在线 263 项全部通过，构建零警告、stderr 仅 PASS。新增 46 项覆盖三型号实际 QML 的离线/越界拒绝、旧定位入口删除，视强/铭辰 20 个实际操作按钮的失败日志仅一次；虚拟云台验证锁冲突、底层成功静默、QML 成功文案仅一次、安装角非零时世界角按钮驱动正确到位以及停止。测试只连接虚拟设备。最终证据为 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/gimbal-command-qml-2026-10-20/sim-surface-final/`；同目录早期 sim-surface 是包含误选折叠按钮的失败测试记录，不作为通过依据。

2026-10-20 安装标定专用通知回归：Direct3D11 在线 267 项全部通过，构建零警告、stderr 仅 PASS。三型号通过实际 QML 写口验证族基纯虚 mountingChanged 到官邸 Qt 信号的派发，每次成功写入通知一次；虚拟设备另验持锁拒绝时不发。速度修改仍发对应属性通知，不发标定通知。真实 TaskPlanView 检查标定写入只重算一次，速度变化不重算。已有页面、日志、绘图和三种任务启动/停止回归保持通过。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-signal-2026-10-20/sim-surface/`；未连接真实硬件。

2026-10-20 完整标定值回归：Direct3D11 在线 277 项全部通过，构建零警告、stderr 仅 PASS。新增 10 项检查三个型号的 WorldModel 信号值不随后续写入改变、实际标定输入框直接采用载荷、页面重建从完整 mounting 属性恢复，以及计划预览使用传来的姿态。测试故意让通知值不同于设备当前值，区分消费载荷和回读设备；非零三轴标定下的世界目标定位继续通过。最终证据为 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/mounting-value-2026-10-20/sim-surface-final/`；早期 sim-surface 记录了缺少三个必填 value 初值的失败，补齐后重跑通过。Qt 值接口位于业务层，未改变几何模型或连接真实硬件。

2026-10-20 官邸绘图模板回归：Direct3D11 在线 **294 项全部通过**，最终构建零警告、stderr 仅 PASS。新增 17 项通过真实 Workbench 的七台设备检查完整模板原样转交、旧绘图配置属性已删除，以及三种云台的实际角度图在组件完成前获得本型号窗口/采样间隔。虚拟卡探针和真卡页面均用官邸提交的完整模板创建，不在测试装配层另补参数；隐藏历史、曲面恢复、采集与任务链继续通过。已查看本次 2D/3D 截图。最终证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/gimbal-chart-template-2026-10-20/sim-surface-final/`；首次 sim-surface 运行同样通过，但编译有测试局部变量遮蔽警告，修正后重跑为最终记录。未连接真实硬件。

2026-10-20 RxTime 边界回归：Direct3D11 在线 **296 项全部通过**，构建零警告、stderr 仅 PASS。角度样本以 RxTime 经真实 GimbalCharts 接线到 AngleChartItem；新增检查 QML var 回交 C++ 后仍为原 RxTime 类型，微秒以下的一个原生时钟刻度也精确保留，以及绘图器仅提供 RxTime 输入、没有旧 double 时间入口。设备读数、页面模板、隐藏历史、采集和三种任务继续通过。证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/rx-time-boundary-2026-10-20/sim-surface/`。

2026-10-21 风廓线整帧回归：Direct3D11 在线 **307 项全部通过**，构建零警告、stderr 仅 PASS。新增检查覆盖国实两路、国耀两规格、SIM 的实际 Collector → worker → 排队信号产物；统一只读帧保留末束原生时刻、完整层表，QML 持有原对象与原数组。另验虚拟真值首列复用、绘图环覆盖及份额释放、垂直风速仍在帧内，以及风羽/真值页隐藏收数后实际渲染。最终证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/wind-profile-unit-2026-10-21/sim-surface-verified/`，两张风羽截图已查看。前一轮像素检查误将最右侧风羽裁出统计范围，改为真实绘图区后重跑通过；生产图未为此修改。Layer 布局和阻塞采样未实施，硬件精度未验证。


2026-10-21 等间隔 ENU 回归：在线 **310 项全部通过**，最终构建零警告、stderr 仅 PASS。真实风和虚拟真值均使用 RxTime＋起始高度＋正层间距＋ENU 向量列表，删除 WindLayer。新增直接检查生产风羽图元的四向来风、垂直分量不改变水平风羽以及单层静风/缺测区分；原有 worker → QML 整帧共享和实际像素检查保持。两张风羽截图已查看，证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/wind-enu-grid-2026-10-21/sim-surface/`。网格/插值与保存专项另见 tests/wind-profile，未连接硬件。


2026-10-21 QML 模板统一回归：Direct3D11 在线 **333 项全部通过**，最终探针构建零编译警告、stderr 仅 PASS。新增检查覆盖七台设备分区模板完整转交、四个网口页直接借用各自 net 且保持 C++ 所有权、实际端口输入写入与设备通知回读，以及三个任务预览持有本页创建的 plan、实际罗盘使用官邸指定的路径样式。原有计划编辑/安装标定联动、三种任务开始停止、隐藏图表及页面析构检查均通过，已查看三页截图。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-template-assembly-2026-10-21/`，最终构建为 online-final-build.log；首次构建的测试变量遮蔽 C4456 已修正，未将其计入零警告结果。未连接真实硬件。


2026-10-21 任务业务分区回归：Direct3D11 在线 **352 项全部通过**，构建零编译警告、stderr 仅 PASS。TaskBase 提供三份公共业务模板，TaskPage 仅装配；检查实际设备选择、保存路径与时间输入写入、三页状态独立、分区排列、运行与预览借用同一计划。三种任务的实际开始按钮读取最新角度，非法角度在取锁前被拒绝，恢复有效输入后可启动，实际停止按钮取消并释放设备。已有数据/图表/日志/页面寿命回归通过；已查看三页截图。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-business-sections-2026-10-21/`，协程序列与生命周期专项见维护操作，未连接真实硬件。


2026-10-21 任务分区列表回归：Direct3D11 在线 **368 项全部通过**，构建零编译警告、stderr 仅 PASS。TaskPage 用一个 Repeater 接收任务族决定的顺序，只保留 provider/consumer 接线；Workbench 不再分别转交四份分区。新增重排和创建/销毁计数检查，原有真实输入、计划预览、启动停止及日志检查保持通过。最终证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/task-section-list-2026-10-21/sim-surface-final/`。首轮日志测试沿 QObject 子树漏找 Repeater 委托，已改为沿真实视觉树定位并重新验证；首轮 sim-surface/ 不作为通过依据。三个计划页与协程未改；未连接真实硬件。


2026-10-21 WorkbenchPage 合并回归：Direct3D11 在线 **407 项全部通过**。七设备与三任务统一使用公共页，主区模板和日志源直接传入，检查各页主区及日志只装配一份、设备 480/0 与任务 560/12 的宽度/边距、侧栏和最小宽度保持。计划提供者后置时，计划、预览、运行分区各创建一次，初始化已有同一 plan，编辑不重建，销毁完整释放；原有启动/停止、图表、日志和生命周期回归通过。最终探针清理整编及增量构建零编译/MSBuild 警告、stderr 仅 PASS；证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-page-2026-10-21/sim-surface-final/`，主程序四件套及首轮构建问题见维护操作。未连接真实硬件。

2026-10-21 公共页直接实例化回归：Direct3D11 在线 **428 项全部通过**，探针构建零编译/MSBuild 警告，stderr 仅 PASS。pages 的八项字段同层存放，十个 WorkbenchPage 均直接归页面栈；切页和状态刷新后页面与主区实例保持，原有尺寸、窗口最小宽度、唯一计划接线与实际任务启停检查通过。已查看单轴和蛇形页截图；证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-direct-page-2026-10-21/sim-surface/`。内部模板和业务未改，未连接真实硬件；主程序四件套与配置提示见维护操作。

2026-10-21 标签状态直连回归：Direct3D11 在线 **465 项全部通过**，构建零编译/MSBuild 警告，stderr 仅 PASS。标签通过 statusSource 直接绑定原设备/任务，检查实际状态点与提示的初始值、连接、三种任务占用/停止和设备断开；断开卡后任务仍通过原有排队收尾恢复空闲，无关设备标签不变。旧 Workbench 状态表和当前页接口已删，当前页由 QML 持有；pages 与全部页面实例在状态变化后保持，原有计划、日志与图表检查通过。已查看环形任务页截图；证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/workbench-state-binding-2026-10-21/sim-surface/`，主程序四件套与设备回归见维护操作。未连接真实硬件。

2026-10-23 主线程采样回归：Direct3D11 在线 **489/489** 通过，最终构建零编译警告、运行 stderr 仅 PASS。虚拟卡经真实 QML 角度历史连续合成，实际谱的钳值、隐藏恢复、三种任务启停及页面先于设备销毁保持通过；已查看实时曲面截图。历史与时间夹具执行完再创建实采唯一角度源，避免临时图表覆盖弱引用及人工时间样本污染实采历史。证据在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/main-thread-sampling-2026-10-23/sim-surface-final/`；首轮 `sim-surface/` 的夹具冲突失败不计作通过，生命周期/取数线程专项见 tests/device-lifecycle。未连接真实硬件。

2026-10-23 QML 设备所有权回归：在线 **534 项通过**，包含官邸内创建 final 业务对象、顶层无 backend/device/task 读口、预览使用 QML 云台接口、跨线程日志经模块后只显示一次、QML 入口启动原有协程，以及运行中删除 QML 云台/采集卡模块后任务取消、虚拟卡撤引用与父树释放全部业务对象。页面尺寸、常驻身份、唯一计划和三种预览仍通过。证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-device-hub-2026-10-23/`。

切回 Surface 页的测试现在明确等待最新帧及恰好一次准备完成；此前仅等 GPU revision 与已有准备次数相等，可能在 StackLayout 更新可见性之前被旧帧提前满足。此修正不放宽断言、不改变生产绘图逻辑。


2026-10-23 QML 三级设备回归：Direct3D11 在线 **568/568**，编译零警告，stderr 仅 PASS。覆盖精确后端类型和工厂返回、禁止直接创建、跨族拒收、七个模块唯一后端、页面即官邸、公共布局/日志、唯一计划、运行中删除模块及原有数值/隐藏恢复。已核对国耀与虚拟卡设备页、单轴任务页、实时曲面截图。证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-device-families-2026-10-23/online-verified/`；四件套与生命周期专项见维护操作。未连接真实硬件。

2026-10-23 角度查询归 QML 官邸：Direct3D11 在线 **581/581**，编译零警告，stderr 仅 PASS。实际 SimCardModule → GMBModule → AngleChartItem 路径保留 WorldPoseHistory 原类型与亚微秒 RxTime；缺窗口/非候选模块返回空，移除前面的候选后仍取所选云台，累积开始后删除图窗不会完成或消费错误帧。原有连续出谱、平顶、隐藏恢复、日志、三任务与模块退场检查保持通过，已查看实时曲面截图。图表专项的人工乱序时刻仍与在线采样隔离；不再依赖任何后端图窗登记。证据：`C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/2026-10-23-qml-angle-query/online-final/`；首轮夹具未隔离人工时间，失败记录留在 online/，不计作通过。未连接真实硬件。
