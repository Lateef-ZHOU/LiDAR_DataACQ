# 待办与停点

2026-10-17 从历史裁定重新整理。这里记录未完成事项，不代表已获准同时开工。用户问“下一步”时先看本页，当前停点优先；其余顺序不构成新排期。

## 当前停点：主程序验收通过，VTK 清理完成

**来源与最新裁定**（2026-10-17）：用户认可独立原型外观，随后明确六项实施要求：演示源移出控制器；double 列表，绘图按实例尺寸 reshape、短帧优先补零；去掉 VTK 业务容器；移除颜色图和 X/Y 控制；控制层保留原谱并负责窗口状态门控；新版接主程序，双方确认没问题后才删 VTK 及业务层/监听钩子。Z 通过绘制层钳值，min==max 表示不钳/全范围；不再支持 X/Y 数据域缩放。

**当前实现**：生产和独立程序共用 `Chart/Surface`。SurfaceChart.qml 保存原谱与量程，并判切页/窗口隐藏/最小化后调用 presentLatest，SurfaceItem 负责补零、钳值、归一化及绘制，独立 DemoSource 供样机。worker/算法/落盘入口统一 QVector<double>；旧整数文件格式仅在 IO 出口转换。长帧取前 N 项、空帧全零；非有限值不更新画面。各型号仅保留共享高度面。原型已经验收的三轴字顶朝轴、无 Roll、按尺寸换算网距、固定配色与 SSAA 延续。

**本轮完成**（2026-10-17 用户确认主程序效果后授权）：删除 Spec3D 对照图、颜色表、设备中的旧图成员/属性/谱信号连接、可见性监听和 QQuickVTKItem 初始化。先从 CMake 删除 VTK 查找/链接/自动初始化，再以无 VTK 配置整编；打包和在线探针同样去依赖，主窗口显式使用 D3D11。既有 2D 图的窗口 4× MSAA 保留，Surface 固定 SSAA 不变。后续用户明确“缓存不用管”，不继续清理旧构建缓存；最新议题是下面的 2D / 3D 分层收敛。

**待具备条件再测**：真实硬件谱、长期运行、实际跨屏 DPI 移动、强制设备丢失。HOM 型号当前为 80 门×160 频点，不能据先前口头 160×80 改协议。在线探针验证虚拟设备，不等于硬件联调。

**入口**：[接口与分层](../../prototypes/rhi-spectrum/README.md)、[在线验证](../../prototypes/sim-surface/README.md)、[技术说明](project-context.md)。历史选型与 AA 隔离比较保留在各专题中，不再作为未定选项重开。

## 图表分层已完成（2026-10-18 用户定）

用户明确要求 2D 删除独立控制器；3D 原谱/Z 范围归 QML，旋转缩放仍由 C++ 绘图器监听，视角复位为无参函数。本轮已经实施。

- QML 直接创建 AngleChartItem、Wind2DItem、WindBarbItem、SurfaceItem，required configuration 在组件完成前设定，运行后不重配。2D QML 只装配、布局和接线；环形历史与手势都留绘图器，隐藏仍接收全部历史。
- SurfaceChart.qml 独持原生 QVector<double> 与 Z 范围，只在新数据/量程变化且可见时提交。绘图器只有处理后的 float 高度；resetCamera()、拖转、滚轮不重传原谱或准备高度。
- 设备只发布固定规格和 GUI 线程数据信号，云台实时读数独立订阅；风廓线时刻在 C++ 出口转为 epoch 秒。虚拟真值首列从当前业务快照补发、沿用生成时刻。
- 删除 C++ 图表控制器、旧 QObject 属性、chartItems 清单、ChartHolder、SurfaceViewport 与 Workbench 摘还流程；QML 引擎仍先于设备销毁。原型和主程序共享同一套实现。

此前 Qt 6.11.2 隔离实测表明，QML var 保存 + 可见判断 + 同类型转发约 1.29 µs/次，隐藏保存约 0.74 µs；不同列表尺寸同量级，源释放和 GC 后仍可转交共享数据。它只衡量传递，不代表整个主程序提速。原始证据仍在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/qml-forwarding/`。不转 JS 普通数组，不索引改写输入。

当前实现与验证记录见 [共享绘图库](../../prototypes/rhi-spectrum/README.md) 和 [在线探针](../../prototypes/sim-surface/README.md)。硬件实采、长期运行、多屏 DPI 和强制设备丢失仍按上面的边界保留，未冒充本轮已测。

### 分层复查后的整理（2026-10-18 用户定）

用户授权按复查结果整理绘图库；两个 double 相关待办暂不实施。

- 创建配置统一 QVariantMap；角度/风羽的 C++ 构造与 QML 设置共用校验和初始化，容量统一使用浮点除法。设计窗仅保留在基类；删除无人使用的 Wind2D/Surface 带参构造与 WindBarbConfig。
- 时间锚、悬停方向/轴侧收为私有；折线数据归具体绘图器，基类只读。2D resetView 收为内部双击操作。Surface 不再用只供自身连接的 viewChanged 信号。
- 删除 QML 重复准备计数和生产接口的 sourceFrame；快照 revision 继续决定是否上传。探针直接比较期望高度/量程及 GPU 版本；排版读取移到测试工具，不在 SurfaceItem 暴露。接收计数和性能统计仍有原型/验收调用者，保留。
- 保留具有线程交接/时间转换职责的设备信号和只负责 UI 装配的 QML 转发。清理借出/摘还及每张 2D 图必须配 QML 的旧注释，不改变数据链与外观策略。
- 新增非整倍数时间窗回归，核对原生构造与 QML 创建保留相同历史；其余沿既有图表与设备验证入口执行，本次 Release /W4、69 个单头、既有 lint/离屏基线均通过，独立原型 114 项、在线探针 78 项通过，见共享绘图库和在线探针说明。

## 已搁置的功能

### 功率谱保存与绘图统一为 double（2026-10-18 新增待做）

- **来源/意图**：用户指出“数据保存需要的 uint64 和绘图需要的 double 不统一”，建议统一 double。本轮仅登记，不变更对外文件格式。
- **现状**：三类 worker 解析后已给出 QVector<double>，算法、QML 与 AcqSaver 入口同型；AcqSaver::doSaveSpec 另建 QVector<quint64> 才写文件，小数会拒绝落盘。现有码值（国实 HOM 两个有符号 21 位量平方求和、CDL 42 位；国耀/虚拟卡 16 位）都在 double 精确整数范围内。GPU 归一化后用 float 属于显示表示，不需随落盘格式改动。
- **额外发现**：doSaveSpec 对非 const 的 spec 做 range-for；本机 Qt 6.11.2 的 QList::begin() 会 detach，输入仍被其他消费者共享时会再复制整份 double 数据。它和新建 uint64 数组是两个独立开销，恢复本项时一起处理，不能仅按“参数按值传递是浅拷贝”推断全程没有深拷贝。
- **恢复时要定/验证**：double 作为内部与新文件统一表示；现有 .bin 无文件头且 uint64/double 同为 8 字节，不能靠长度分辨新旧，须明确格式标识及历史文件读取策略；同步格式说明、读取脚本/样例、文件验证。二进制类型变更不能继续声称逐字节兼容旧文件。此项尚未实施。

### 解析前移 Collector，直接收集 double 谱（2026-10-18 新增待做）

- **来源/意图**：Collector 直接收集 double 成品，省去字节整帧的中间写入/读取。国实直接解码 HOM/CDL，国耀按包序转换到 double 槽。frame() 目前本就是隐式共享，不能把改动收益称为省掉它的一次深拷贝；也不能先攒完整字节帧再转换却声称消除了组帧缓冲。
- **当前代码（尚未实施下列方向）**：DAQCollector 接收 QByteArray，并在族基保存字节缓冲、提供 frame()；三类 worker 取字节后转换为 double。DeviceBase 本身无 Collector，运行槽在 Device<HandleT, CollectorT>，DAQDevice 当前选用的是族基 DAQCollector。协程等全部卡成功后逐卡回送 consume；dynamic_pointer_cast 发生在 DAQDevice::consume，worker 收到的已经是具体型号 Collector。虚拟卡发出拥有存储的 QByteArray，Collector 赋值本来就是共享，并非借用视图。
- **表示与边界（2026-10-18 用户定）**：硬件包边界按完整元素对齐，不实现跨包拼接半个元素；保留载荷长度校验。国实使用带 HOM/CDL 字段的具名结构，各字段为 double 数组，国耀为单数组。DAQCollector 不再提供统一谱数据读口或保存统一谱缓冲；各具体 Collector 提供只读 constFrame()，族基交付路径不读取谱。Handle 暂时继续传 QByteArray，DAQCollector 保持非模板，feed/onFeed 用现有动态多态；本阶段不引入 variant，也不推进按进料类型模板化。此前虚拟卡从生成到交付直接共享 QVector<double> 的方向暂缓，不能通过隐藏旁路绕过本次边界。
- **入口与运行类型（2026-10-18 用户定）**：协程仍通过 DAQDevice 的族接口提交请求，由 DAQDevice::begin 在装运行槽、发送启动命令前用 dynamic_pointer_cast 核对具体 Collector，再转交 Device 的具体类型 start；不在 Device 再增加族基 start 重载。失败沿拒收路径返回。Device 内部运行槽改持具体型号 Collector，采集、重试和消费均保持具体类型，只在向协程报告结果时上转族基。动态转型集中到每次外部启动的低频边界，删除消费端的再次转型与协程回送消费流程；任务仍使用 DAQDeviceBase 多选列表，不受型号组合限制。
- **消费上下文与完成处理（2026-10-18 用户定）**：consume 需要的实测世界朝向、保存根目录、会话目录及 sync 标志在启动采集前放入 Collector，作为不可变的本次采集上下文。设备收齐后自行调用内部完成/消费虚钩子，将具体 Collector 交给自己的 worker；协程只等待、计数和决定下一束，不再充当结果回送者。用户已明确：某卡已完成后，即使其他卡失败或任务取消，已完成卡仍处理并保留数据，整组任务报告失败。
- **工厂契约（2026-10-18 用户定）**：具体 Collector 必须支持 const makeSelf()，精确返回 shared_ptr<自身具体类型>，保持不可变上下文而清空收集状态，重试不再转型。移除族基固定返回型的虚工厂，使用 C++20 concept 对进入设备流水线的具体类型约束；现有 CollectorLike 已有 same_as<shared_ptr<C>> 检查，可与采集卡族归属约束合取。非模板族基的普通虚函数不能替所有派生类声明不同的 shared_ptr<Self> 返回型，不能将此写成 shared_ptr 的虚返回协变。若以显式末端类继承模板实现，工厂仍必须返回末端类型，不能返回模板父类。
- **国耀规格类型（2026-10-18 用户定，未实施）**：两种规格在语法上视为不同设备，使用共享的 LidarQCollector/LidarQDevice 模板实现，分别形成 LidarQ450x200Collector、LidarQ640x128Collector 及相应设备类型。规格以模板配置区分行列与 UDP 包长度，包数等派生量继续计算，避免重复配置。这替代了前一版“同一类型加启动时规格检查”的方案；不同规格交错时由入口 RTTI 拒绝。处理链也须保持对应的具体 Collector 类型，不能在 worker 接口退回共同族基。模板参数是国耀规格，Handle/DAQCollector 的字节进料约定不变。
- **Qt 实现核查**：moc 不支持类模板中的 Q_OBJECT；设备以及需要信号的 worker 使用非模板末端 QObject 类声明 Q_OBJECT、Q_PROPERTY、Q_SIGNALS，采集与算法流程留在模板实现，QML 页面继续共用。DAQ 的 onConsume 采用模板运行层的虚函数契约，由具体设备在 Q_SIGNALS 中覆写，沿用 Handle::connectionChanged 的现有做法；核对具体 shared_ptr 参数的队列连接/元类型支持，并明确计算 worker 为接收上下文。参考 [moc 限制](https://doc.qt.io/qt-6/moc.html#limitations) 与 [线程信号规则](https://doc.qt.io/qt-6/threads-qobject.html#signals-and-slots-across-threads)。
- **DAQ 完成与线程（2026-10-18 用户定）**：收包/采集线程只取得本轮完成权并提交完成消息；主线程收到后先调用 onConsume 虚信号，将具体 Collector 排队交给处理器（当前 DAQWorker），再调用完成回调向协程交结果；处理器负责后续计算、绘图数据输出与保存，任务不等待拟合/落盘完成。发信号本身可跨线程不代表所有连接都自动排队或所有槽都安全，不能据此把消费触发移回收包线程。保留单槽 CAS、旧尝试作废和只完成一次的机制；未完成/取消的采集尝试不消费，已经完成的帧不因整组失败而丢弃。朝向等上下文在卡启动前确定，单卡测试 pose 为空、sync 为 false；帧时刻仍在收包时生成。
- **GMB 同步跟进（2026-10-18 用户定，未实施）**：共享 Device 的调整同时覆盖 GMB，保持两族同构异形：GMBDevice::begin 接收族基 Collector，入口一次验型后交给 Device 的具体类型 start；运行槽、重试和 makeSelf 均保持具体类型，结果交协程时才上转。当前三种云台均直接构造同一个 final GMBCollector，简单增加转型无法识别型号错配；方案改为云台族基加型号具体 Collector，共享到位/驻留判据与重试构造逻辑，GMBDevice 同步接收 CollectorT。云台族仍保留统一 target()/measured() 位形读口，供任务计算实测世界朝向，不能照搬 DAQ 删除统一谱读口的改动。
- **GMB 连续流与两族钩子（2026-10-18 用户明确）**：GMB 没有处理器，拿到回报后由 onStream 解码并提交绘图；DAQ 收齐整帧后由 onConsume 提交处理器，再输出绘图数据并保存。时机不同，明确保留两个不同钩子，不给 GMB 添加到位后的图表消费或处理器。现码 GMB onStream 在接收线程解码，将同一位形返回给 Collector 判到位，同时排队到主线程的 publishPose 换算世界角、更新 currentWorld 并发 anglesReady。每次有效回报都走此路，独立于运行槽，空闲、运动和驻留期间均持续更新，完成路径不重复绘制最后一笔。两族同步入口验型、具体类型运行及完成机制，不能据“同构”统一绘图触发时机；接收时刻与真实回报密度保持不变。
- **流钩子现状（2026-10-18 已实施）**：设备预析构保证收包回调先退出后，Device::onStream 与 GMBDevice::decodeStream 已改成纯虚；DAQ 显式原样返回 QByteArray，GMB 解码返回 PanTiltModel。这项生命周期收紧已完成，不代表 Collector 类型化、解析前移或 onConsume 新链已经实施。
- **共享和验证**：QVector 提供隐式共享，constFrame 的名字或顶层 const 不能单独阻止消费者触发 detach；只读引用由 Collector 寿命覆盖，异步消费者按值保活并 const 访问。验证国实字节序、I/Q 功率与双通道分界，国耀包序与换帧，入口错误类型/错误规格、重试/取消/多卡部分完成，以及无数据读口的族基交付。解析前移仍需比较收包回调耗时和丢包，不能逐包照搬整帧 OpenMP；拟合/风反演仍在 worker。仿真噪声、累积、饱和及计数量化不随存储类型自动改变，取整策略仍待明确。
- **GMB 验证补充**：实施时检查三型号 Collector 交错在发送命令前被拒收；正确型号的到位/驻留、重试、取消及断线完成一次。检查无任务、运动中、驻留及任务结束后的连续回显、角度图和 currentWorld，确认到位最后一笔不重复入图；保留任务从完成 Collector 取实测位形再形成 DAQ 上下文的路径，以及虚拟采集卡从实时 currentWorld 查询指向的独立路径。

### 设备关停与纯虚流钩子（2026-10-18 已实施，用户定）

- **协议**：六种末端设备的析构首句调用 `PreDestruction() noexcept final`；普通虚调用先进入末端，每层清理后显式调用父层实现。不能手动调用 Base::~Base() 作预演，也不在基类析构中派发业务清理。
- **停止先于清理**：末端先调用 `stopForDestruction()`，设置不可恢复的主线程终止标志并调用 Handle::stop/wait；DAQ 随后 quit/wait 处理线程。两种执行源均已退出后，才停虚拟风场定时器、取消测试协程、撤当前运行槽并通知空结果、释放锁。Handle 的同步 onData/onStream/feed 已随接收线程返回。停止请求不是等待完成；已进入的合成/计算必须做完才能退出，不能强杀线程。
- **完整期入口**：DeviceHub 析构体在成员设备仍完整时主动调用上述入口，先四台采集卡、再三台云台；虚拟卡不会再查询正在析构的云台。独立 sim-surface 原型用 QScopeGuard 在设备销毁前同样关停。末端析构再幂等调用；此首句纪律本身不构成析构入口与虚调用并发的可移植证明，新所有者仍须提前调用。
- **可编译约束**：DeviceLifecycleLayer 检查公开派生、可访问虚/noexcept 析构和本层自己的无参 void/noexcept PreDestruction；FinalDevice 再检查 final、非抽象。Device、DAQDevice、GMBDevice 的构造体检查本层，六个末端定义后检查 FinalDevice。concept 不检查定义内容、不检查析构首句、父调用、等待顺序或幂等；后三项继续靠纪律与验证，不能声称已由语言规则强制。
- **钩子与迟到消息**：Device::onStream、GMBDevice::decodeStream 均纯虚。DAQ 的 final 覆写原样转交字节；GMB 的 final onStream 解码、向 GUI 排队并把同一位形喂 Collector。关停后拒绝 open/start/send/consume，忽略排队的连接、完成和角度投递；普通 close 的可重连语义不变。Handle::stop 禁止等待自身线程、检查 wait 返回值；设备预析构还检查所属线程。四种具体 Handle 的 connBreak 固定为 final。
- **析构兜底边界**：DeviceBase 析构不再 dropLock/触发取消；取消移到完整期预析构。DAQ 基类析构保留独立 worker 的 quit/wait，覆盖派生构造抛异常时末端析构不会执行的情况；没有业务虚派发。构造过程中不启动访问派生状态的收包线程。
- **验证入口**：`tests/device-lifecycle/` 包含屏障阻塞的收包回调/计算 worker、重复预析构、取消与放锁、建连/重连间隙关停、虚拟云台反复连断与迟到角度、实际 DeviceHub 虚拟采集运行中销毁，以及两个漏写纯虚钩子的预期编译失败目标。执行结果见维护操作。
- **未覆盖的硬件边界**：真实 Npcap/串口阻塞唤醒与断网退出耗时仍待硬件联调。现有方案依赖其 connBreak 最终使同步接收循环返回；没有用固定睡眠代替等待。停止时只等待已在执行的 DAQ 工作，不承诺排队任务全部处理完成，也不包括 AcqSaver 的 detached 落盘线程；后两者的交付/等待语义不在本轮改变。

### 回调生命周期清单（2026-10-18 核查，设备预析构已落实）

- **范围和口径**：最初以 master `0688f2e` 核查 `src/`、`include/` 与 `prototypes/`，本次按预析构改动更新相关结论；检索保存的可调用对象、C 函数指针、lambda、协程续体、Qt 连接/排队、线程入口与绘图回读。最初按责任链分 7 组，其中日志回调已于同日改为 Qt 信号，保留该行说明迁移结果；不把每个实例、类型别名、同步算法谓词或普通虚覆写计成独立业务回调。纯虚流钩子已实施；类型化 Collector 与 onConsume 新链尚未实施。

| 回调链 | 持有/执行及访问对象 | 当前结论与依据 |
|---|---|---|
| 收包循环 → Handle::Sink | Pcap/Serial 的栈上 feed 仅在同步接收循环内使用；两个虚拟句柄的定时器持 sink，作用域在接收线程连接对象内 | Device 预析构先 stop/wait，四种末端 Handle 析构幂等再调；同步回调不会越过接收循环返回。虚拟定时器绑定 conn 上下文并弱持 conn，循环退出时停表；命令/quit 排队另持连接强引用。其跨线程停止仍须遵守前述设备完整期要求。见 HandleBase、PcapHandle、SerialHandle、SimGimbalHandle、SimCardHandle |
| Handle::onData → Device::dispatch_ | 设备交给 Handle 的闭包捕获裸 this，在接收线程同步调用 onStream 和 Collector::feed | **已修复当前装配的关停时点**：DeviceHub 在完整对象上调用 PreDestruction，所有末端设备先等待收包退出再清理，成员析构前已无在途接收回调。独立所有者仍须遵守完整期调用协议 |
| Device::State::done → RunAwaiter → Resumer | 完成闭包弱持等待器账本；Resumer 弱持 Cell，Cell 保存数据与唯一协程续体 | 当前完成经 GUI 排队、取消在 GUI 执行；回调局部强持账本/Cell，恢复前 exchange 清续体，避免恢复造成自身销毁后再次访问。等待结束后的迟到回调不会恢复旧帧。该结论依赖现有单线程调用，不是通用并发安全保证 |
| DeviceLock::bell → Resumer | 锁只保存捕获 Resumer 的取消铃，不捕获 promise/等待器裸 this | ring 先复制闭包再调用，允许同步恢复时换铃；同样靠弱 Cell 与一次性续体失效。arm、ring、resume 当前都在 GUI 路径，bell/Cell/账本无并发写保护，不能把 const ring 或 shared_ptr 解读成任意线程可调用 |
| SimCardParams::worldPose → 云台 | SimCardDevice::mountAndStart 捕获 GMBDeviceBase 引用，SimCardHandle 采样时跨线程查询 currentWorld | 当前 DeviceHub 先声明全部云台、最后声明虚拟卡；Hub 在设备析构前先对采集卡、再对云台调用 PreDestruction；虚拟卡先 stop/wait，先于任何云台关停。主程序与探针的现有装配顺序覆盖借用期，currentWorld 的快照受 mutex 保护。**这是共同所有者安排寿命，虚拟卡并不直接拥有云台**；独立实例若打破顺序，裸引用没有失效保护 |
| SimCardParams::scenes → SceneSlot | 闭包强持独立 SceneSlot，槽中原子 shared_ptr 发布不可变场景历史 | 不捕获设备 this，读取后持有自己的历史/场景份额，属于数据独立保活；无需为查询延长整个设备寿命 |
| 下层日志 → 页面（原回调已移除） | 设备业务直接发本台 Handle::logMessage，网卡设置信号接到 Handle；QML 经 device.logSource 直接监听。任务页经 task.logSource 直接监听 AcqTask::logMessage，设置与校验也发同一信号；LogSection 保存最近 50 条与接收时间 | DeviceLog、poster、保存的 showMsg、logRequested、自身中继、Handle→Device 与 AcqTask→TaskPage 日志转发均已删除。Handle 对象仍属 GUI，Qt 将工作线程发出的消息交回 GUI 执行 QML；发送者/页面销毁自动断连，仍不能替代收包线程的预析构等待 |

- **协程借用设备的另一端**：弱 Cell 仅防止“设备晚回调已经结束的等待”，不保护协程帧持有的设备引用。Workbench 仍按 engine → taskPage → hub 销毁；AcqTask 的 coro 是最后成员。设备测试协程、当前 run 和锁现在由预析构在完整期取消，DeviceBase 析构不再摇铃。外部任务仍须先于借用设备销毁，不能因等待器的弱引用而放任整个任务长期持有已销毁设备。
- **Qt 路径**：预析构新增终止门，忽略旧连接/完成/角度消息；生产 C++ 的连接均有 receiver/context，未发现无上下文 connect、显式跨线程 DirectConnection、BlockingQueuedConnection 或析构里 processEvents；worker 的图表信号自动排队到 GUI，完成/角度消息显式绑定设备上下文。DAQ 的计算投递捕获 worker/Collector 强引用及值参数，不捕获设备 this。Qt 自动断连只覆盖指定的发送者/上下文，不保护 lambda 额外借用的第三方对象；disconnect 后旧队列事件仍可能送达，也不会等待已经执行中的普通回调。参考 [QObject connect/disconnect](https://doc.qt.io/qt-6/qobject.html#connect-4) 与 [Qt 跨线程连接](https://doc.qt.io/qt-6/threads-qobject.html#signals-and-slots-across-threads)。
- **额外的绘图反向访问**：ChartLabelLayer 保存父图表裸指针，在 paint 中读轴/刻度并调 paintMarkLabels；它不是保存的 std::function，也不是信号槽。父图表拥有文字子 Item，Qt Quick 绘制同步时 GUI 阻塞；现有 GUI 线程销毁模式下未发现并发拆状态路径。SurfaceRenderer 只在 synchronize 读取 Item 并复制显示快照，不在 render 阶段回拉 Item。遵守 [QQuickPaintedItem::paint](https://doc.qt.io/qt-6/qquickpainteditem.html#paint) 和 [QQuickRhiItemRenderer::synchronize](https://doc.qt.io/qt-6/qquickrhiitemrenderer.html#synchronize) 契约，不由图表手工终止 Qt 渲染线程。原型中的临时测试 lambda 只在其局部测试作用域执行/停表，未引入额外持久业务回调链。
- **新增待验证的轮次问题**：DeviceBase.h 的完成投递体先无条件 watchdog_.stop，再执行 st->done；弱账本只使后者失效。如果旧帧已经摘出运行槽并排队、GUI 在送达前取消旧等待并启动新 run，旧消息仍可能停止新 run 的看门狗。属于代码推导出的跨轮次副作用，尚未做运行复现；实施时用受控投递次序验证，处理业务代际，不能只修协程悬空。国耀常发流本来不设看门狗，不能只测该卡来排除此问题。
- **独立落盘线程边界**：AcqSaver 的三个入口使用 std::thread(...).detach()，传入的数据/目录/字符串均按值持有，没有回调设备或任务；未发现该路径的设备悬空访问。它们不属于 DAQ worker 的 join 范围，当前退出流程没有等待全部写盘完成的机制；后续关停方案应另行明确如何等待已接受的保存完成，不把“计算线程已停”写成“已落盘”。
- **本轮结果**：Device/Handle 提前关停与纯虚钩子已实施，测试见上节与维护操作。保留虚拟卡共同所有者约束、业务轮次看门狗与独立落盘完成两个待办；本轮的终止门只处理预析构后的迟到消息，没有顺带改变正常取消/重启的轮次协议。

### 其他功能

| 事项与来源 | 已定边界/当前状态 | 恢复时要解决 |
|---|---|---|
| SFTP 预上传，10-14“总体方不要求，后续版本加” | 任务页入口已删，业务上传层未实现；保留 IPv4Field 因网卡仍使用 | 调度、半文件保护、双目录与积压策略落地，见下文 |
| 设置持久化与日志落盘，10-14“后续一起做” | 设置范围是设备对象的设置及任务落盘目录；日志是 QML 面板条目的文件副本，当前仅在 LogSection 中保存最近 50 条 | 存储格式、保存时机、恢复/失败策略未定 |
| 风羽图垂直速度，10-14“不急” | 反演和文件已有 w，现有图与风廓线信号未带 w | 改图数据、风羽图元、推送三处；视觉形式由风羽旁 Bar 或风羽本体承载，具体形态仍需定 |
| 多任务，09-14提出、10-14确认后续做 | 工作台目前一个任务；设备锁已有。需求包括“铭辰配国实、视强配两张国耀”同时存在 | 多任务页面布局、设备冲突与反馈、各任务目录；上传凭据届时上提装配根 |
| 独立标定页，09-14“设备标签页右边，先不急”、10-02先理解、10-14保留 | SiteCalibration 算法已在，界面和选点评分未做 | 测量输入、坐标约定、可达选点与质量指标，见下文 |
| 专业仿真软件数据接入，10-14建议、等老师采纳 | 更真的模型由专业软件做，本程序采集它的输出 | 哪款软件、文件还是流、格式和节拍均未定 |

### SFTP 恢复约束

已选 SFTP、用户名和无口令私钥，不保存密码。实现拟调用 sftp.exe：程序旁 Win32-OpenSSH 免安装包优先，系统 PATH 版兜底。每轮新连接，失败整轮重来；“定时”与“积压”先到者触发，不保活。

AcqSaver 将接收两个目录和两个开关，路径加设备层；半截文件用排他打开保护，Windows 需明确 dwShareMode=0，不能把 QFile 默认共享当排他锁。服务器只收 IPv4，用户名按 Linux 规则，私钥只选择并存路径、不写入日志。旧界面可从 `97c9d31` 的 SaveSection.qml / TaskPage.h 查证；当前删除不是丢失实现，不要仅把旧界面恢复就称完成。

### 标定页恢复约束

测量模型是 `R_meas = R_base × R_gimbal × R_offset`，需同时分离安装姿态和测量设备贴装偏差。现有算法返回 base、offset、是否解出 offset、残差和成功标记；至少需要足够样本。**残差小不保证激励充分**，只转水平或所有点俯仰相同会留下不可辨识方向。

每点需完整三角，不能省翻滚；要确认手机方位是真北还是磁北，以及三个角的符号约定。磁偏差可能进入最终安装方位。算法提出可用相邻关节旋转的对数向量 b 构造 `H = Σ(|b|² I - bbᵀ)` 给选点打分，候选在设备可达行程内挑选；D/E 最优及质量数属于历史研究，评分函数还没进仓库。不要把旧 AppConfig 名称或探针结论写成现成 UI 能力。

## 硬件与标定条件

- 10-14 用户记录：当前版本视强云台、两张国耀卡还未上实机，设备被占用；协议在旧版程序通，不等于当前链路已验过。恢复设备条件后再测，出现问题再查链路。
- 铭辰扇扫起止码不交换顺序，伺服接受情况待实机；视强自检开关待实机确认。
- 国耀换算中的门距/频率到风速占位等待实测回填。模型、文件中的数值不可替代设备标定。

## 早期研究与想法：保留，不擅自提升优先级

- **MLE/MLEM 谱拟合**：2026-07-21 笔记记载有实现价值、排在硬件联调之后。当前仍为 GaussFit；旧建议是先评估加权拟合，再决定完整迭代/去卷积。须用实测谱核实统计假设，比较同门重复估计散度与 CNR 的关系。收益和算法路线是历史研究结论，重启时重新验证，不直接照改残差权。
- **拟合质量指标**：10-14 初步设想，与 CNR 同图，先讨论量纲和量级；尚无定稿指标或实现。现有低 CNR 门返回值不自动判有效。
- **Docker、平台接口、总数据库、环境模型标定**：属于数字样机后续边界。Docker 尚需无界面入口与 Linux 构建；不能从旧远程开发记录推断这些已完成。
- **依赖许可**：旧笔记记录过 Qt Graphs/Quick 3D 与 Npcap 分发问题。它们是选型/交付时按具体版本核实的事项，不沿用旧笔记“内部使用零义务”等过度概括作法律结论。

## 迁移发现的待核对差异

- 原单头生成器使用 /W3，主程序 Release 是 /W4；原“四件套零警告”不能简写成所有目标都已以 /W4 检查。迁移保留工具行为并明确口径，是否统一待后续维护决定。
- 文档生成脚本是历史模板填充器，部分版本/示例文案可能落后于最后代码。重生成前核对输入与版本，不能把语法通过视为正文正确。

## 已完成或明确否决，不再作为下一步

| 事项 | 收口依据 |
|---|---|
| QML 模块导入、lint 接入与基线 | 10-08 用户定；同模块不 import Lidar，基线仅 Workbench 的 3 条 missing-property |
| 云台整圈模型、协议角、双轴反解 | 10-08 用户定；代码已按本机模型统一 |
| 缩放三入口、唯一钳位 | 10-09 `29a01f6`，现码保留 |
| QVariantAnimation 过渡与实机观感 | 10-13 已替换并检查连滚、滚中拖、拖中滚 |
| 拖动惯性、平移叠加剩余动画 | 10-13 实机后否决；拖动截断，松手无惯性 |
| 时间窗与容量 | 10-14 最新数据锚、固定设计窗、环 1.1 倍；此刻锚被推翻 |
| 曲线色与剖面标题 | 10-14 曲线固定色按背景调可读性；标题斜距 |
| 时钟检查、删除协程睡眠 | 10-13/14 已盘清；驻留归云台收集器 |
| 图表规整数据性能、云台状态栏、任务页连接状态 | 10-14 复盘已结；连接状态在合集圆点一处显示 |
| 虚拟卡真实累积、连接分支差异、开采前指向检查 | 10-15 完成；最后检查已入两支，主线 `8fe18e7` |

新增搁置项写明日期、用户意图、已做/未做、待定问题；完成后保留一行证据即可，不附整段聊天。
