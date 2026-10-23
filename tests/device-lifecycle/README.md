# 设备类型、完成交付与预析构验证

本探针只连接自己创建的虚拟设备，不连接真实硬件、不写采集文件。生产接口不为测试开放内部状态。

在仓库根运行（CMake/CTest 路径见 `docs/maintenance/validation.md`）：

```powershell
& $lidarCmake -S tests/device-lifecycle -B build/device-lifecycle -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/device-lifecycle --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/device-lifecycle -C Release --output-on-failure
```

覆盖：

- 末端清理本层工作并接续预析构，不重复关闭父层线程；DAQ 层先停处理线程、取消本层测试协程，再接续 Device 停收包并统一 retiring。新增检查取消时 worker 已退出、父层连接仍有效、停机命令只发一次，retiring 时单卡锁已归还。屏障检查通知时线程已退出、派生状态未清理，通知及取消/解锁仅一次；构造注入异常验证末端析构未执行时仍关停 worker。没有第二条逐级停止链。
- 无看门狗的发送失败拒收且不重复回调；单卡累积秒数与保存参数显式进入协程，后续调用方编辑不改变连续两帧的快照，停止重开采用新值。保存目录覆盖中文、空格、#、% 的 URL 往返；非本地和空 URL 在启用保存时拒收，不占锁、不下发。

- Handle 工作线程经真实 Device → GMB onStream 投递后修改测试源时刻，GUI 处理队列时检查 anglesReady 收到原始 RxTime，连最小刻度都不丢失，且发布仍在主线程。
- 手动发送失败在实际层记录：串口错误词长和未连接各只报一次，虚拟云台非法命令返回失败；随后有效定位/停止成功且底层不报成功。三种实际 QML 调用与世界角转换另由 sim-surface 验证。
- concept 正反例：本层覆写、继承父实现、错误签名、非 final/抽象类型，以及所有末端/父层/公共基类均不向外开放预析构；两个纯虚钩子补齐后可构造。
- 四个场景各 12 轮：阻塞中的收包回调遇到具体类型销毁、经基类指针虚析构、建连未完成时关停、重连间隙关停。信号量控制次序，检查回调退出后才清理、成员销毁时无在途访问，取消/放锁/清理只发生一次。
- 阻塞中的 DAQ worker 必须退出后才清理设备；实际 begin → 收包完成 → onConsume 排队链路被覆盖，实际销毁等待 worker 后才清理。
- Handle 连接/断开日志与设备收包日志直接共用 Handle 信号，真实 QML Connections 处理器调用测试审计对象断言当前线程为主线程；主线程不处理事件时 QML 不提前执行，顺序正确且没有重复。
- 同一处理器直接监听 TaskBase，验证任务设置、停止操作和工作线程发出的任务日志在 GUI 线程处理，既不遗漏也不重复。
- 虚拟云台连断 5 轮；销毁后积压的角度消息不再发布。另将已完成帧留在 GUI 队列后销毁 DAQ，确认不再交付/消费。
- 具体设备测试夹具 运行虚拟云台和虚拟采集卡，收到一帧完整、经 worker 处理的谱后，在测试采集仍运行时销毁，重复 3 轮。
- Collector 工厂正反例：具体类型必须精确返回自身 shared_ptr，返回族基的工厂不能进入流水线。国耀两规格、三种云台互为不同类型；具体设备测试夹具 四种采集卡的 12 组错配及三种云台的 6 组错配在 begin 入口拒收。
- 受控收包屏障将旧完成消息留在 GUI 队列，再启动新尝试；覆盖有/无看门狗的新尝试，确认旧完成只消费一次且不停止新表。检查错误类型不发送启动命令、worker 在非 GUI 线程收到完整帧，帧携带的上下文保持不变。
- 收包 feed 阻塞时触发超时替换，旧 feed 退出后不能消费已作废的尝试。两卡等待覆盖全部成功、B 失败、整组取消；A 已收齐但 GUI 尚未收到完成消息时仍会处理一次，失败/取消不恢复旧等待。
- 实际 FixedTask 驱动虚拟云台到位并启动采集，验证开采前朝向、保存根目录、会话目录和 sync 已进 Collector；在 onConsume 触发时停止任务，帧仍进入 worker。测试处理器只审计上下文，不启动落盘。
- FixedTask / CycleTask / SnakeTask 各自拥有设置，并直接提供 TaskBase 日志信号；轮流取得同一云台/采集卡的锁，其他页启动被拒，停止空闲页不影响正在运行的页，拥有者停止后释放设备。此项在移动等待时停止，不实际落盘。

- 三种具体任务各在移动、采集等待中经 `std::unique_ptr<TaskBase>` 销毁；检查对象释放、设备解锁、未完成帧不消费，以及迟到消息处理安全。

新增入口检查覆盖三种任务的最后一束超行程、错误束数和非有限角度，必须在任何卡启动前拒绝并释放锁。实际虚拟云台验证 lockMatches/canEngage 的离线差异、持有者/异令牌/空令牌，以及 mountingChanged 在每次成功写入后通知一次、拒绝时不发。标定族写口每次拒绝只记录一条具体原因，C++ 成功写入不发界面操作日志；三型号具体信号、成功文案及计划预览响应另由 sim-surface 的真实 QML 页面验证。

独立 CTest 项 `task_sequences` 使用真实虚拟云台及两个受控采集卡，不伪造到位时间。约一分钟完成，超时上限 120 秒：

- 定点连续 4 束，移动仅一次，无同步与会话切换；循环验证两轮并进入第三轮；蛇形验证初始 0、两个完整往返并进入下一段。
- 两卡分别完成，确认先完成卡已经进入 worker，而协程仍等待整组；逐束检查实测位形、sync、保存上下文和成功计数。
- 端点束仍使用原会话，下一束使用端点组完成时的新会话；非同步束不切换会话。
- 非零安装方位下传入世界角，验证 worker 得到实际到达姿态；启动后修改调用方角度列表/高度及保存开关，验证协程仍使用本次快照。
- 三种协程均拒绝占用同一设备的竞争任务；移动/采集等待中停止后释放全部锁，同一任务重启从 0 开始且不遗留方向/首次状态。
- A 完成但消息仍在 GUI 队列时停止任务或断开 B，已完成 A 仍消费一次，未完成 B 不消费。

下列两个目标不参加正常构建，**必须编译失败**。检查 MSVC C2259 指向 MissingStream::onStream / MissingDecode::decodeStream，不能把任意编译错误视为通过：

```powershell
& $lidarCmake --build build/device-lifecycle --config Release --target reject_missing_stream --parallel 4
& $lidarCmake --build build/device-lifecycle --config Release --target reject_missing_decode --parallel 4
```

析构首句的屏障测试验证回调退出早于成员清理，不证明任意析构入口与跨线程虚派发都安全。外部不调用预析构，不维护“关停但仍存活”的设备阶段；新增/修改设备仍须检查析构首句、所有执行源先停并等待、父层显式接续，以及任务/设备和卡/云台的声明依赖顺序。真实串口/Npcap 的阻塞唤醒与耗时需硬件验证，测试不代表 detached 落盘线程已等待完成。

2026-10-23 新增 sim_sampling_checks.h：固定延迟窗口、GUI 计时/取数、后台合成/交付、角度和风场在窗口内变化、高频角度帧数分配、缺数据静默、取消/替换/断开、析构中后台交付以及旧请求结果拒绝。使用真实 AngleChartItem、SimCardHandle、SimCardConn 和 SimCardCollector；测试应用为 QGuiApplication，离屏运行，主线程等待后台时不泵事件。

2026-10-23：生产 DeviceHub 删除，测试夹具仅在测试内持有具体型号。新增在任务仍运行时主动销毁云台/采集卡的检查，验证任务同步取消、候选撤销、虚拟卡断开及存活设备放锁；不靠固定成员顺序。QML 所有权与生产装配另由 sim-surface 探针验证。

同日角度查询迁移：线程专项的虚拟卡夹具改经真实 QML 函数转交图表窗口，后端归各自 QML 对象拥有，不再调用已删除的图表登记接口。检查三种云台均不暴露 angleHistory 属性；精确时刻、固定窗口与数据有效性检查保留。完整 SimCardModule → GMBModule → AngleChartItem 路径及到点前销毁图窗的行为由 sim-surface 覆盖，不为原 C++ 夹具保留生产回退接口。
