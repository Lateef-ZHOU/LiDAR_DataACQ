# Collector 工厂、直接解析 double 与共享验证

## 当前入口（2026-11-12）

GMB 的目标与驻留测试已迁入 `TaskCore/tests/gmb_collector.cpp`，CTest 名为 `gmb_collector_contract`。使用已校验的 GMBParameters 直接构造实例；重试从 parameters 构造新实例，目标从 parameters.target 读取。覆盖出圈重置连续驻留、重试从零、停止回报不自行完成及完成冻结。旧 createPrototype/makeSelf/target() 测试和 `--gmb-dwell` 入口已删除。

下面的 DAQ 原型测试及性能数据保留历史依据；probe.cpp 中剩余 DAQ 测试仍依赖旧接口，不是当前版本的验证入口。本轮未运行该历史程序。现行通道处理、保存与实例生命周期分别由 TaskCore 的 processing_contract、saving_contract 和本项目 device-lifecycle 覆盖。

## 历史接口与验证记录

Handle 仍交 `QByteArray`，Collector 收到每包后直接解码到自己的 double 数组。国实的 `HfnlFrame` 包含 `hom` / `cdl`，国耀两规格及虚拟卡各保存一份 `QVector<double>`。族基不提供统一谱读口；具体 `constFrame()` 返回 const 引用，未完成时为空。引用不能超过 Collector 寿命；需要跨队列或延长寿命时按值复制 QVector，保留隐式共享份额。完成后 feed 不再修改该帧。

## 数据与共享测试

具体型号不再公开构造入口：只读请求用 `C::createPrototype(...)`，需要进料时从原型调用 `makeSelf()` 取得已分配收集区的可写实例。协议命令检查直接使用原型；不通过去除 const 或复制 Collector 来构造运行对象。

在仓库根执行，CMake 路径见[维护操作](../../docs/maintenance/validation.md)：

```powershell
& $lidarCmake -S tests/collector-data -B build/collector-data -G 'Visual Studio 18 2026' -A x64
& $lidarCmake --build build/collector-data --config Release --parallel 4
& (Join-Path (Split-Path $lidarCmake) 'ctest.exe') --test-dir build/collector-data -C Release --output-on-failure
```

旧云台驻留入口已删除，现行验证入口见上方说明。

测试不连接硬件、不写采集文件，Release 使用 `/W4 /WX`。覆盖：

- 七个生产类型（四种采集卡规格、三种云台）的构造访问限制、createPrototype / makeSelf 精确返回类型以及 const 对象不能 feed；同一类型不增加角色标志。
- DAQ 族基构造没有默认上下文：用非抽象、可正常析构的派生夹具检查漏传上下文时默认构造被删除，显式传入上下文或 `{}` 仍可构造；避免漏接参数静默变成空配置。
- 七种具体 Collector 仍不可复制、移动或赋值，共享指针份额仍可复制、移动及赋值；DAQ/GMB 族层不重复声明禁令，由 Collector 基类统一约束。断言使用非抽象且可正常析构的具体类型，避免以族基 protected 析构导致的失败冒充对象身份约束。云台 Clock 在族基和具体类型上均不可公开访问，kMinHold 保持公开。
- 原型和多个运行实例身份独立；云台重试不继承原观测，DAQ 重试完整进料后与原帧有不同存储地址，原型保持初始状态、原结果不被改写，配置和消费上下文保留。
- 云台首次进圈后再 makeSelf，重试的首个圈内样本重新开始等待；旧尝试和原型不受影响。停止回报后即使超过 hold 也不能自行完成，圈外回报不推进完成时刻，中途出圈再入圈保留首次起点；完成后继续 feed 圈内/圈外样本都不改实测结果。此处验证 Collector 的判定与工厂，Device 看门狗的 CAS/取消时序仍由 device-lifecycle 覆盖。
- 国实大端 64 位元素：有符号 21 位 I/Q 极值、平方求和、CDL 低 42 位及无效高位；独立打包输入并逐元素比对。
- 1200 字节包内跨过 HOM/CDL 分界；包首地址故意未对齐。元素不跨包是硬件约定，半元素、空包与超过剩余容量的包整包拒收，不保存半元素或部分写入。
- 两种国耀规格的包头、帧号替换、倒序包、非法长度与包序、主机序 quint16 加宽；包序 1 的时间戳规则不变。
- 虚拟卡长度校验和未对齐整帧 quint16 读取。虚拟 Handle 的量化与数据类型保持原状。
- 未完成不交付、完成帧不可再写、按协议确定的帧时间（未完成时换帧可更新）、重试工厂保留上下文但重置帧时间和收集区、数组按值共享、消费者写入时分离以及共享份额跨 Collector 寿命存活。

国耀仍沿用原来的计数判齐，没有新增分包位图或去重；这套测试不把重复包风险当作已解决。线程发布、取消保留完成帧与看门狗隔离由 [device-lifecycle](../device-lifecycle/README.md) 覆盖。实际 worker 出图数组与 Collector 共享、各型号数值、小端 double 文件和 QML 链由 [sim-surface](../../prototypes/sim-surface/README.md) 覆盖；保存失败与异步保活由 [spectrum-save](../spectrum-save/README.md) 专项测试覆盖。

## 收包侧微基准

`collector_feed_benchmark` 仅测运行实例构造和 feed，不测拟合、网络等待或 GPU。原型和输入预先建立，计时从 makeSelf 开始，包含运行对象及完整数组的分配、清零；预热 10 帧，再测 200 帧。另跑一帧逐包计时，避免逐包读钟干扰整帧数据。输出 JSON 分别给出构造、整帧 feed 和单包 feed 的 p50 / p95 / p99 / max（微秒）。

```powershell
$collectorOldPath = $env:PATH
try {
    $env:PATH = 'C:\CPPLibrary\Qt\6.11.2\msvc2022_64\bin;' + $collectorOldPath
    & .\build\collector-data\Release\collector_feed_benchmark.exe
} finally {
    $env:PATH = $collectorOldPath
}
```

同一个基准驱动可用 `-DCOLLECTOR_BASELINE_INCLUDE=<历史 include 目录>` 构建另一份 benchmark，以比较历史 Collector。这个选项只影响基准目标，不影响数据测试和主程序。2026-10-18 对照基线为 `44f09f6`，只从该提交提取 DAQCollector、HfnlRunSide、LidarQRunSide、SimCardRunSide 四个头，其余使用未变的共同依赖；历史副本与输出保存在 `C:/Users/lateef_zhou/.codex/lidar-maintenance/2026-10-17/collector-double/`，不参与生产编译。

以下为 2026-10-18 的历史实测，单位微秒，不代表本轮工厂整理后的性能测量：

| 型号 | 旧整帧 feed p50 | 新整帧 feed p50 | 新单包 feed p95 |
|---|---:|---:|---:|
| 国实 HOM/CDL | 7.9 | 24.1 | 0.2 |
| 国耀 450×200 | 3.8 | 17.7 | 0.2 |
| 国耀 640×128 | 3.6 | 16.2 | 0.2 |
| 虚拟卡 | 1.1 | 17.2 | 17.4 |

国实使用 1200 字节包，国耀使用型号包长，虚拟卡一次提交整帧，单包数字不能跨型号直接比较。新构造 p50 分别为 34.1 / 4.4 / 4.1 / 4.6 微秒，不包含在 feed 中；分配与清零改在 Collector 创建时执行，已计入独立字段。亚微秒单包结果接近本机计时粒度，不能据此推算真实网络极限吞吐；完整分布以 JSON 为准。

结果仅反映本机收包侧增加的转换工作，不能拿新旧 feed 相比声称整条处理链提速。旧版 worker 的解包成本未包含在旧 feed 中；新版已删去这次解包及其谱数组分配。国实/国耀省掉了整帧原始字节的组装和再次读取；旧 SIM 原本用 QByteArray 隐式共享接住整帧，不能宣称省掉了它原先不存在的深拷贝。真实硬件的突发收包、丢包和长时间运行仍须另测。

2026-10-23：SIM 内部报文增加 quint64 请求号头，命令与结果共用，makeSelf 重试取新号；验证未对齐载荷解析及旧请求结果拒绝。头只属于虚拟线协议，不进入 double 数组或保存文件。

2026-10-23 增补：累积时间覆盖 int 最小/最大值、零、合法值；验证三种协议的范围钳制、国实启动包不变与安全时限、SIM 秒数及重试身份、两规格国耀的 AA01 大端命令及 makeSelf 保参。

2026-10-25：createPrototype 不分配整帧数组由私有构造与工厂源码核查；constFrame 对未完成对象本就返回空，不能单靠该读口证明容量为零。没有为验证新增生产容量读口、友元或角色状态。运行实例的独立性与可进料性按上述运行测试验证，取消、首启、旧完成消息和任务序列由生命周期专项覆盖。

2026-11-04：进料接口改为 const optional<Feed>&，公共 feed 拦空，实际 onFeed 取值。现有数据解析及 GMB 驻留测试保留；增加复用 cdl5Device/tests/collector.cpp 的独立目标，覆盖 CDL5 三种规格和三通道解析。DeviceCore 独立测试另外验证空输入、完成冻结，以及不可复制载荷的 optional 引用原样传递。
