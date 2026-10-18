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
- **onStream 默认实现核查（2026-10-18，仅说明未修改）**：当前 optional<FeedType> 表示“这一口可交给 Collector 的数据”；if constexpr 在编译期选择 QByteArray 原样转交或 nullopt（不喂）。GMB 覆写为解码返回 PanTiltModel；默认空值不能替代此实现。该分支来自 9a56f363（2026-09-16），时刻参数及 (void)at 来自 b42efcb5（2026-09-28）；(void)raw/(void)at 仅显式丢弃表达式以标注参数未使用，不清空、转换或复制数据。源码还以析构期间的虚调用解释默认体；这是现有设计理由，默认体本身不能证明线程与析构安全，若调整纯虚/默认策略，须先核对停止接收及回调退出的生命周期，不直接删体。
- **共享和验证**：QVector 提供隐式共享，constFrame 的名字或顶层 const 不能单独阻止消费者触发 detach；只读引用由 Collector 寿命覆盖，异步消费者按值保活并 const 访问。验证国实字节序、I/Q 功率与双通道分界，国耀包序与换帧，入口错误类型/错误规格、重试/取消/多卡部分完成，以及无数据读口的族基交付。解析前移仍需比较收包回调耗时和丢包，不能逐包照搬整帧 OpenMP；拟合/风反演仍在 worker。仿真噪声、累积、饱和及计数量化不随存储类型自动改变，取整策略仍待明确。
- **GMB 验证补充**：实施时检查三型号 Collector 交错在发送命令前被拒收；正确型号的到位/驻留、重试、取消及断线完成一次。检查无任务、运动中、驻留及任务结束后的连续回显、角度图和 currentWorld，确认到位最后一笔不重复入图；保留任务从完成 Collector 取实测位形再形成 DAQ 上下文的路径，以及虚拟采集卡从实时 currentWorld 查询指向的独立路径。

### 设备关停与纯虚流钩子（2026-10-18 静态核查，未实施）

- **用户要求**：先核查是否保证回调退出后才析构设备；若能建立此前提，考虑将 Device::onStream 改为纯虚，由 DAQ 原样转交、GMB 解码返回，避免默认空体掩盖漏写。本轮只检查和提出方案，不修改实现。
- **可用的停止机制**：Device::close 调 Handle::stop，依次发停止请求、调用 connBreak、wait 等待收包线程退出。onData/Device::dispatch/onStream 在接收线程同步执行，主线程提前调用 close 且 wait 成功返回后，这条直接回调链已退出。Pcap 用 breakloop，串口用促断标志配合 100 ms 读超时，虚拟句柄向自身事件循环排队退出；当前回调/合成若已开始，等待其结束，不能将请求停止视为已经退出。不能从收包线程自身调用等待自身的关停。参考 [QThread::wait](https://doc.qt.io/qt-6/qthread.html#wait)。
- **现状缺口**：Workbench 按 engine → taskPage → hub 销毁，任务先于设备撤销，但 Workbench/DeviceHub 没有在成员设备析构前统一关闭接收线程。三种 GMB 无提前 close 的设备析构；Hfnl/LidarQ 析构只 cancelTest + stopWorker，停的是计算线程；SimCard 析构首句 close，早于其成员销毁。其余设备依赖 Device 最后声明的 Handle 成员析构停线程，该顺序只保护 Device 自己的成员，不能保护先销毁的型号/族层状态；Sqaf 的两轴回显缓存、Mczt 的报警状态、GMB 的成员均受此边界影响。默认 onStream/decodeStream 既不会等待已进入的回调，也不能证明跨线程析构安全，现状不能直接改纯虚。
- **建议的关停顺序（待实施）**：由实际所有者在设备仍完整时先取消任务与各卡测试，阻止新启动，停止并等待全部接收线程；采集卡先于云台关停，确保虚拟卡不再查询将被销毁的云台。随后完成必要的结果交接并停止/等待 DAQ 处理线程，最后才开始设备成员析构。主程序可在 DeviceHub 析构体内完成对尚存活成员的关停（外层 taskPage 已先撤任务）；独立实例/探针也须在设备离开作用域前走相同契约。最派生设备和 Handle 的幂等停机可保留兜底，但不把基类析构中才 join 当成主要保证；不通过延时、强杀线程或改成员顺序冒充提前关停。
- **队列边界**：接收线程 wait 不会排空主线程的角度投递、完成回调、连接通知，也不意味着 DAQ 队列中的拟合/落盘已完成。现码投递绑定设备/worker QObject 上下文；对象析构会移除其待处理事件，但这不能保护已经执行中的直接回调。析构阶段不启动嵌套事件循环或调用 processEvents；需保留的已完成帧先在对象完整时交给处理器，处理器关停须与该交接顺序配套，不能把所有排队事件直接丢弃等同于已保存。参考 [QObject 析构](https://doc.qt.io/qt-6/qobject.html#dtor.QObject)。
- **可行的接口收紧**：上述停止顺序建立后，Device::onStream 可改纯虚；DAQDevice 实现 final 原样返回 QByteArray，GMBDevice 保留 final 解码/投递/返回 PanTiltModel。optional 仍保留，表示无有效角度或两轴尚未配齐时不喂 Collector；它不再承担“漏实现”的默认行为。GMBDevice::decodeStream 也应随之改纯虚，否则型号漏写解码仍会静默返回空。两处均由编译器强制实现，DAQ onConsume 与 GMB onStream 的不同触发时机不变。
- **规则与模式补充（2026-10-18 用户定规则，具体结构待实施）**：区分成员依赖、析构中的虚派发、外部线程在途回调三件事。用户要求析构不调用非 final 业务虚函数，已写入协作约束；把调用藏入非虚 stop 或 lambda 不会消除间接虚派发（当前 Handle::stop 内部仍调用 connBreak）。行业对应做法是 RAII 管理资源、显式 shutdown 分离关停与销毁，以及 ScopeGuard/自定义删除器把关停自动绑定到所有权。当前值成员装配建议用所有者中的关停守卫先于设备成员销毁，执行完整期关停；守卫的清理调用链也须满足非虚固定操作或合法 final 的规则，不能只包一层现有调用就称收紧完成。无需为此改成堆分配，也不新增任意函数清理栈。基类析构晚于派生成员，不能在那里执行捕获派生 this 的“清理清单”；资源清理动作须在资源建立时确定，执行时依赖仍活着。停止/等待应落实到资源对象的固定操作，运行期解析虚函数只在设备完整期使用。参考 [C++ Core Guidelines C.82](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#c82-dont-call-virtual-functions-in-constructors-and-destructors)、[R.1](https://isocpp.github.io/CppCoreGuidelines/CppCoreGuidelines#r1-manage-resources-automatically-using-resource-handles-and-raii-resource-acquisition-is-initialization) 与 [Qt QScopeGuard](https://doc.qt.io/qt-6/qscopeguard.html)。
- **预析构协议方向（2026-10-18 用户定，未实施）**：用户要求 PreDestruction 普通虚调用先进入最末端 final 类的覆写，再由各层显式衔接父层；末端析构必调及每层必接续目前以项目纪律检查，见下文。不是要求入口总先执行基类逻辑，不以该误解要求改成非虚入口。相关模式参考：[Boost.Signals2 deconstruct](https://www.boost.org/latest/doc/html/boost/signals2/deconstruct.html) 的删除器先调用 adl_predestruct，再实际删除对象；其调用时点不同于当前末端析构入口，不因此引入 Boost 或改成共享堆所有权。[.NET Dispose 模式](https://learn.microsoft.com/en-us/dotnet/standard/garbage-collection/implementing-dispose) 也有幂等清理及派生层调用父层的协议，但其终结器语义不能直接套到 C++。
- **预析构的语言边界**：显式 Base::~Base() 是真实析构，会销毁成员并结束子对象寿命，随后自动析构会重复销毁；幂等函数体不能使它成为清理预演。对象完整时，普通虚调用进入最终覆写；最末端析构体中也能调用本层的 PreDestruction 覆写，只有真正进入父层构造/析构阶段时，派发才受该阶段限制。显式 Base::PreDestruction() 仅限定这一次调用，不是进入基类析构；其内部其他未限定虚调用仍遵循对象当时的构造/析构阶段。final 不会让父层构造/析构重新派发到末端，也不自动要求末端新增覆写。纯虚/override/concept 不能检查函数体，从而保证每层必调父实现、末端析构必调用或实现幂等。强制父调用需受控的模板组合或额外静态分析，微软有对应的 [CA2215](https://learn.microsoft.com/en-us/dotnet/fundamentals/code-analysis/quality-rules/ca2215) 规则作为案例。纯虚可以另有定义，但构造/析构期间的纯虚派发不会自动退为空实现，不能以此绕过生命周期约束。参考 C++ 草案 [class.dtor](https://eel.is/c++draft/class.dtor)、[class.cdtor](https://eel.is/c++draft/class.cdtor)、[class.virtual](https://eel.is/c++draft/class.virtual)、[class.abstract](https://eel.is/c++draft/class.abstract)。
- **入口纪律与顺序（2026-10-18 用户定，未实施）**：当前采用项目纪律要求参与预析构协议的末端 final 类在析构函数体的第一个动作调用 PreDestruction，并在新增/修改类时检查，不要求用 C++ 规则强制检查函数体。预析构先停止相关执行源并等待在途回调退出，再完成必要交接和依赖清理，最后由普通析构释放 RAII 成员；不能先清理子层状态再让父层停线程。每层显式接续父层清理、清理幂等同样需要检查；幂等不能代替并发同步。该入口仍已进入真实析构阶段，不等同于所有者在设备完整期先调用，不能将调用纪律视作下面并发边界已获证明。具体钩子实现及验证尚未进行；此前所有者/守卫方案仍只是技术备选，不擅自替换用户当前选择。
- **concept 可检查的级别（2026-10-18 论证及独立编译验证，未接入实现）**：C++20 可检查公开无歧义继承、完整类的 final/抽象/虚析构等类型属性，以及调用表达式的参数、返回型和 noexcept。固定为可访问、无重载的 `void PreDestruction() noexcept` 时，还可比较 `decltype(&T::PreDestruction)` 与 `void (T::*)() noexcept`，排除仅继承父实现或仅 using 引入；若协议基类已声明同签名 virtual，该本层声明构成覆写。检查的是声明，不保证已有函数定义，更不检查实现内容。不能检查析构体是否显式编写、是否调用预析构及首句位置、是否先 wait 再清理、是否接续父层或幂等。requires 不执行待测表达式，noexcept 也不是函数体不会抛异常的证明。检查必须在类型完整后由 static_assert 或受约束模板入口实际触发，不会自动检查所有派生类；不能在 CRTP 基类实例化时直接要求尚未完整的末端类型满足这些条件。外部 concept 受访问控制限制，不为方便检查擅自公开 protected/private 钩子或引入 friend。参考 [requires 表达式](https://eel.is/c++draft/expr.prim.req)、[成员指针类型](https://eel.is/c++draft/expr.unary.op#3) 和 [类型属性](https://eel.is/c++draft/meta.unary.prop)。本机 MSVC C++20 `/permissive- /W4 /WX /Zs` 的 11 项 static_assert 通过，覆盖继承/using、本层覆写、非 final、私有钩子，以及“无析构调用仍通过”和“仅有函数声明仍通过”的反例；未修改项目 C++ 实现、未运行项目构建四件套。
- **回调寿命的严格区分（2026-10-18 继续论证）**：当前 Device 的 dispatch_ 先于 handle_ 声明，逆序析构能保护本层闭包及运行槽；Handle 构造按值接收回调并存入自己的 onData_，并非借用 dispatch_ 对象。真正借用的是闭包捕获的 this，onStream/decodeStream 可访问更早销毁的型号/族层状态，因此闭包存活不能单独证明目标状态存活。用户明确预析构先停止 Handle 并等待，再接管和清理资源；这能补足顺序，且无需增加收包路径的转发。若要给出不依赖编译器优化的完整并发证明，优先在真正进入设备析构之前完成 stop/wait；末端析构首句等待虽早于成员销毁，也不能只用这一点排除析构入口与外线程虚调用的 vptr 竞争。构造/析构写入相同 vptr 的情况亦不可泛化成可移植同步保证，参考 [ThreadSanitizer 的 vptr 竞争案例](https://github.com/google/sanitizers/wiki/ThreadSanitizerPopularDataRaces#data-race-on-vptr) 和 [C++ 数据竞争规则](https://eel.is/c++draft/intro.races)。改为空回调不能撤回已经开始或已取出旧目标的调用；直接并发改写 std::function 还会产生数据竞争，原子转发也仍需等待在途调用退出。日志目前未发现同等的提前销毁缺口，须保持其晚于所有调用源退出的顺序。入口调用纪律见上文；未修改实现，完整并发安全性尚未完成验证。
- **验证计划**：用可控接收回调验证关停必须等回调退出、派生成员销毁前无在途访问；覆盖回调内关停误用、连接建立/重连期间停机、云台持续回报、虚拟卡正在合成、反复连接断开、设备独立销毁及主窗口退出。检查主线程排队回调与完成帧处理次序，增加漏写钩子的编译失败验证，再执行既有四件套；真实硬件阻塞唤醒与关闭耗时仍需硬件条件。本轮没有运行上述测试，未改变代码。

### 回调生命周期清单（2026-10-18 静态核查，未改实现）

- **范围和口径**：以 master `0688f2e` 的 `src/`、`include/` 为生产范围，另查 `prototypes/`；检索保存的可调用对象、C 函数指针、lambda、协程续体、Qt 连接/排队、线程入口与绘图回读。以下按责任链分 7 组，不把每个实例、类型别名、同步算法谓词或普通虚覆写计成独立业务回调。纯虚流钩子、类型化 Collector 与 onConsume 新链尚未实施，本节评估现码。

| 回调链 | 持有/执行及访问对象 | 当前结论与依据 |
|---|---|---|
| 收包循环 → Handle::Sink | Pcap/Serial 的栈上 feed 仅在同步接收循环内使用；两个虚拟句柄的定时器持 sink，作用域在接收线程连接对象内 | 四种末端 Handle 析构先 stop/wait；同步回调不会越过接收循环返回。虚拟定时器绑定 conn 上下文并弱持 conn，循环退出时停表；命令/quit 排队另持连接强引用。其跨线程停止仍须遵守前述设备完整期要求。见 HandleBase、PcapHandle、SerialHandle、SimGimbalHandle、SimCardHandle |
| Handle::onData → Device::dispatch_ | 设备交给 Handle 的闭包捕获裸 this，在接收线程同步调用 onStream 和 Collector::feed | **存在前述关停过晚缺口**：Device 拥有 Handle 只能保护本层，不能保证派生状态销毁前回调退出。明确的实例是 Sqaf 两轴缓存和 Mczt 报警状态；不能把默认空钩子视为修复 |
| Device::State::done → RunAwaiter → Resumer | 完成闭包弱持等待器账本；Resumer 弱持 Cell，Cell 保存数据与唯一协程续体 | 当前完成经 GUI 排队、取消在 GUI 执行；回调局部强持账本/Cell，恢复前 exchange 清续体，避免恢复造成自身销毁后再次访问。等待结束后的迟到回调不会恢复旧帧。该结论依赖现有单线程调用，不是通用并发安全保证 |
| DeviceLock::bell → Resumer | 锁只保存捕获 Resumer 的取消铃，不捕获 promise/等待器裸 this | ring 先复制闭包再调用，允许同步恢复时换铃；同样靠弱 Cell 与一次性续体失效。arm、ring、resume 当前都在 GUI 路径，bell/Cell/账本无并发写保护，不能把 const ring 或 shared_ptr 解读成任意线程可调用 |
| SimCardParams::worldPose → 云台 | SimCardDevice::mountAndStart 捕获 GMBDeviceBase 引用，SimCardHandle 采样时跨线程查询 currentWorld | 当前 DeviceHub 先声明全部云台、最后声明虚拟卡；虚拟卡析构首先 close/wait，先于任何云台析构。主程序与探针的现有装配顺序覆盖借用期，currentWorld 的快照受 mutex 保护。**这是共同所有者安排寿命，虚拟卡并不直接拥有云台**；独立实例若打破顺序，裸引用没有失效保护 |
| SimCardParams::scenes → SceneSlot | 闭包强持独立 SceneSlot，槽中原子 shared_ptr 发布不可变场景历史 | 不捕获设备 this，读取后持有自己的历史/场景份额，属于数据独立保活；无需为查询延长整个设备寿命 |
| DeviceLog::poster → 日志 | 裸捕获日志 this；AcqTask 与 PcapNetworkCard 保存 showMsg | 当前 TaskPage 中 task 晚于 log 声明，task 先销毁；网卡设置成员先于 DeviceBase 的 log 销毁。Handle 借用日志引用也在 log 之前停止/销毁。这些现有调用位置未发现悬空路径，但 poster 本身不是可任意外传的弱回调 |

- **协程借用设备的另一端**：弱 Cell 仅防止“设备晚回调已经结束的等待”，不保护协程帧持有的设备引用。Workbench 中 taskPage 先于 hub 销毁；AcqTask 的 coro 是最后成员，设备测试协程由末端 DAQ 析构提前 cancelTest，当前装配满足任务先退场。DeviceBase::~DeviceBase 的 dropLock 仍会摇铃；若未来允许外部活跃任务借用某设备却先独立销毁该设备，取消链可经 RunAwaiter 析构回到已经拆到基类的设备。不能把晚期 dropLock 当作任意销毁顺序的兜底，需在完整期撤任务/取消并封闭借用边界。
- **Qt 路径**：生产 C++ 的连接均有 receiver/context，未发现无上下文 connect、显式跨线程 DirectConnection、BlockingQueuedConnection 或析构里 processEvents；worker 的图表信号自动排队到 GUI，完成/角度消息显式绑定设备上下文。DAQ 的计算投递捕获 worker/Collector 强引用及值参数，不捕获设备 this。Qt 自动断连只覆盖指定的发送者/上下文，不保护 lambda 额外借用的第三方对象；disconnect 后旧队列事件仍可能送达，也不会等待已经执行中的普通回调。参考 [QObject connect/disconnect](https://doc.qt.io/qt-6/qobject.html#connect-4) 与 [Qt 跨线程连接](https://doc.qt.io/qt-6/threads-qobject.html#signals-and-slots-across-threads)。
- **额外的绘图反向访问**：ChartLabelLayer 保存父图表裸指针，在 paint 中读轴/刻度并调 paintMarkLabels；它不是保存的 std::function，也不是信号槽。父图表拥有文字子 Item，Qt Quick 绘制同步时 GUI 阻塞；现有 GUI 线程销毁模式下未发现并发拆状态路径。SurfaceRenderer 只在 synchronize 读取 Item 并复制显示快照，不在 render 阶段回拉 Item。遵守 [QQuickPaintedItem::paint](https://doc.qt.io/qt-6/qquickpainteditem.html#paint) 和 [QQuickRhiItemRenderer::synchronize](https://doc.qt.io/qt-6/qquickrhiitemrenderer.html#synchronize) 契约，不由图表手工终止 Qt 渲染线程。原型中的临时测试 lambda 只在其局部测试作用域执行/停表，未引入额外持久业务回调链。
- **新增待验证的轮次问题**：DeviceBase.h 的完成投递体先无条件 watchdog_.stop，再执行 st->done；弱账本只使后者失效。如果旧帧已经摘出运行槽并排队、GUI 在送达前取消旧等待并启动新 run，旧消息仍可能停止新 run 的看门狗。属于代码推导出的跨轮次副作用，尚未做运行复现；实施时用受控投递次序验证，处理业务代际，不能只修协程悬空。国耀常发流本来不设看门狗，不能只测该卡来排除此问题。
- **独立落盘线程边界**：AcqSaver 的三个入口使用 std::thread(...).detach()，传入的数据/目录/字符串均按值持有，没有回调设备或任务；未发现该路径的设备悬空访问。它们不属于 DAQ worker 的 join 范围，当前退出流程没有等待全部写盘完成的机制；后续关停方案应另行明确如何等待已接受的保存完成，不把“计算线程已停”写成“已落盘”。
- **本轮结果**：仅静态检查和官方契约核对；没有修改实现、运行复现或执行构建四件套。优先收敛 Device/Handle 提前关停、协程主线程约束及任务先于设备退场；保留上述虚拟卡共同所有者边界、业务轮次与落盘完成待验证项。

### 其他功能

| 事项与来源 | 已定边界/当前状态 | 恢复时要解决 |
|---|---|---|
| SFTP 预上传，10-14“总体方不要求，后续版本加” | 任务页入口已删，业务上传层未实现；保留 IPv4Field 因网卡仍使用 | 调度、半文件保护、双目录与积压策略落地，见下文 |
| 设置持久化与日志落盘，10-14“后续一起做” | 设置范围是设备对象的设置及任务落盘目录；日志是 DeviceLog 面板条目的文件副本 | 存储格式、保存时机、恢复/失败策略未定 |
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
