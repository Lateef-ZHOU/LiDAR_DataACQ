# 设备生命周期与请求交付验证

> **历史混合测试源。** 保留设备生命周期与任务协程用例。原构建依赖 QML 图表与页面，随桌面入口停用；复查旧测试请使用历史提交。

本目录使用当前 DeviceCore / TaskCore 参数接口，覆盖连接、请求、完成交付、锁和取消。生产族模板直接继承 Device 与纯 C++ 族接口，唯一 QObject 来自 Handle；请求以参数提交，首次启动和重试都据此创建新 Collector。

`probe.cpp` 的少量组合对象和流回调仅用于注入受控收包、阻塞屏障和销毁审计，不代表生产官邸仍持有独立 Core 或回调成员。`family_contracts.cpp` 检查 GMBFamily / DAQFamily 为非 QObject 的族接口，以及生产官邸的继承关系。

任务专项直接消费 `runChanged(TaskRunState)` 的参数，按阶段、束号和交付数检查三种编排。停止并立即重启后，定向分派任务对象上遗留的排队刷新，逐条检查当时发出的阶段、束号和会话时间；设备断开后再核对空闲快照。同步完成探针在取得设备锁后直接返回，连续两次核对启动返回 false、任务空闲且帧内令牌已释放。单卡测试另核对已挂起时重复启动不会新增采集请求。

## 运行入口

在主程序根目录使用已配置的 `build/virtual-lifecycle`；首次配置、Qt 路径及本地模块覆盖见 [维护操作](../../docs/maintenance/validation.md)。库处于本地未推送状态时，沿用相邻仓库源码覆盖，不把固定提交解释为已可从远端拉取。

```powershell
& $lidarCmake --build build/virtual-lifecycle --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/virtual-lifecycle -C Release --output-on-failure
```

| CTest | 程序参数 | 主要覆盖 |
|---|---|---|
| `device_lifecycle` | 无 | 收包退出屏障、同步关闭、重连、销毁、日志线程、族请求和取消链 |
| `task_sequences` | `--task-sequences` | 三种真实任务编排、逐束参数快照、同步点及会话切换 |
| `run_awaiter_rejection` | `--rejected-requests` | 验锁拒收、部分启动回滚、他人请求不被误撤；GMB 非法参数拒绝 |
| `device_coro_contracts` | `--coro-contracts` | 锁请求接管、排队完成、析构取消、迟到回调、空批次及试锁失败 |
| `run_awaiter_requests` | `--request-resubmission` | 同参数再次提交、结果对应、完成次序和部分拒收 |
| `run_awaiter_handoffs` | `--awaiter-handoffs` | HeldLock 交接、单设备成功/取消、多设备结果汇总，并回归等待器场景 |
| `daq_request_lifecycle` | `--daq-request-lifecycle` | 参数构造、独立重试实例、主线程消费、单卡快照、销毁与取消 |
| `start_replacement` | `--start-replacement` | 在线替换、计时策略、旧完成与新看门狗、陈旧收包 CAS |

`run_awaiter_requests` 给已连接并持锁的 A、B 顺序下单。B 分别收到空指针和另一型号的 Collector 原型。两种情况下，B 报告拒收时 A 已发出一次启动命令；整组返回空结果后，A 已发出一次停机命令，B 的启动次数为零，两台设备均已释锁。

虚拟转台连接采用无参 open；任务序列显式传入 30/20 °/s，定位速度来自本次请求，不再来自连接初值。设备页草稿编辑、持锁定位拒绝和下一次定位采用新速度由 SimGimbalDevice/tests/smoke.cpp 在两种真实 QML 页面验证。

## 保留的有效场景

- **关闭与资源寿命**：独立 Handle 的关闭、重复关闭和重新打开；经具体对象或基类虚析构，等待在途收包回调退出后再释放其依赖。建连及重连等待中的关闭各用屏障控制，四类场景各运行 12 轮。子进程验证外线程关闭与收包线程自等待均被拒绝。
- **连接通知与任务取消**：close 和换参 open 在同步 AboutToRelease 阶段撤单、放锁；旧的排队连接通知不得撤掉重新连接后的请求。参与设备销毁会取消整项任务并移除登记，虚拟卡同步撤销被销毁转台的借用。任一参与设备被外部促停即结束整项任务是设计要求。
- **锁与等待器**：校验令牌身份、异令牌拒绝和重复归还。两台设备归还同一令牌时，同一回调可收到两次通知。部分拒收会撤单，其他令牌持有的运行槽受验锁保护。设备联调用例覆盖挂起、完成和取消。回调跨越等待器寿命的用例位于 DeviceCore 的 `tests/coroutine.cpp`，直接使用 RunAwaiter。
- **请求与完成结果**：同一参数取消后可以再次提交并产生新结果；两台设备任一先完成都须等待另一台，返回结果与消费的份额一致。四种 DAQ Collector 直接以参数构造，核对上下文与独立重试实例；族 begin 只接本族请求参数。
- **消费和排队消息**：主线程先消费再通知等待者；旧完成消息不停止新请求看门狗，已失效尝试不能越过 CAS 消费。普通取消或另一设备失败仍保留已经完成的帧；设备销毁后尚未处理的排队完成可以丢弃，不增加退出排空。
- **在线替换与发送失败**：离线/异令牌在准入处拒绝；同锁或空闲设备允许在线替换。正时限重新起表，非正时限停止旧表；无看门狗的发送失败仍接受请求，后续由显式取消收尾，不补可靠性机制。
- **参数快照与日志**：单卡累积、姿态、会话和保存目录随启动固定，重启才采用新值；非法保存 URL 在下单前拒绝。铭辰速度、世界角转换、安装标定验锁和任务输入校验继续覆盖。Handle/任务日志经 QML 在主线程接收，角度投递保留原 RxTime。
- **三种编排**：单轴连续采集，环形每束同步，蛇形先 0 后往返并在端点同步。两者都在一次运行内沿用同一会话，重启换会话。两卡分别完成，检查逐束实际朝向、sync 和会话；移动或采集等待中取消/销毁后释放全部锁，重启从初始束开始。该入口使用真实虚拟转台驻留，约一分钟，上限 120 秒。
- **虚拟采样**：`sim_sampling_checks.h` 使用真实角度/风场历史与仿真器，检查固定累积窗口、主线程取数、后台合成、缺数据静默、随机序列以及取消/替换/关闭。这里的后台线程属于仿真 Handle，不是已经删除的 DAQ 处理线程。

GMB 到位、连续驻留、出圈再入圈、停止回报不自行完成、重试计时从零及完成冻结，由 TaskCore 的 `gmb_collector_contract` 单独验证。本目录不再保留旧 `--gmb-dwell` 入口。通道计算与 JSON 保存分别由 TaskCore 的 `processing_contract`、`saving_contract` 覆盖。

## 编译期拒绝验证

正常探针保留 DeviceLock、CollectorLike、等待器及预析构访问约束的静态断言。另有两个不参加默认构建的负例，必须因指定原因编译失败：

```powershell
& $lidarCmake --build build/virtual-lifecycle --config Release --target reject_missing_arguments --parallel 4
& $lidarCmake --build build/virtual-lifecycle --config Release --target reject_missing_decode --parallel 4
```

- `reject_missing_arguments`：ProbeCore 测试夹具没有传必填构造参数（MSVC C2512）。这是夹具构造约束，不是生产 Device 必须接收回调。
- `reject_missing_decode`：MissingDecode 未实现 GMB 派生类所需的解码及 Qt 信号纯虚接口（MSVC C2259）。不能将其他编译错误算作通过。

## 验证边界

探针只打开受控传输与虚拟设备，不连接真实硬件、不写采集文件；网卡用例只枚举和校验参数。它验证既有异步交付与取消契约，不证明真实串口/Npcap 的阻塞耗时，也不等待 detached 保存完成。

收包屏障检查不能代替新增型号的析构顺序审查。手动运动切换残留定位重试、收包线程计算耗时余量仍按原待办处理，本次不修改运行链路。各次实际执行结果见维护操作，历史验证记录保留当时名称。
