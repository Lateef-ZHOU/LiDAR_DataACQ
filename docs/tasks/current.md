# 当前进度（2026-12-12）

> **主仓入口：** 桌面 QML 已退役；现行应用为板端 HTTP 总控。本地 master 已合入只依赖 Web 的开机入口；未切换板卡服务。

## 板端 Web 移植

- 正式装配以 Windows 3.3.2 的铭辰、CDL5、业贤温控、镭晟激光器和单轴、环形四轴、蛇形四轴为准。板卡总控 `8780` 已通过 .174 部署 `c6c8f1e`。CDL5、业贤温控、铭辰转台分别使用 `8769`、`8770`、`8771`，从总控在浏览器新标签打开，设备页无跨设备切换栏。温控使用 USB 1.3，铭辰继续使用原 `McztDevice` 和 `PcapHandle`。切换验收结束时三台设备均未连接。 [维护验证](../maintenance/validation.md)
- 接入顺序为板端设备状态与 Web 回显，随后是铭辰和 CDL5 的任务联动。设备连接、轮询、命令校验与任务协程由板端运行。Web 表单保存草稿，提交结果通过板端状态和日志回传。`/spectra` 沿用四路完整原谱和首门，浏览器 Worker/WASM 从扣本底开始计算。eMMC 原谱保存和部署验收尚未接入。
- 总控管理设备连接与任务生命周期，任务在板端复用原协程及同一转台和 DMA 设备。单轴实机已通过同点定位、两设备占用、1 秒收谱与出图、首帧停任务、销毁与资源释放验收。环形实机重测已搁置，第四束 `sync` 待验。蛇形四轴实机联调待做。 [维护验证](../maintenance/validation.md) · [环形重测待办](../maintenance/backlog.md#暂缓环形四轴实机重测2026-12-12-用户定)
- 转台 Web 设备页已接入两轴回读和趋势，手动控制的首批开放项待定。 [待办](../maintenance/backlog.md#待办web-转台设备页的手动控制2026-12-12)
- 已经 .174 按顺序连接和断开温控、转台、CDL5。温控实时回读、转台两轴实际回报、CDL5 已连接空闲与断开释放均通过。`ebaaf71` 的 `gimbal.js` 已单文件上板，先打开转台页再连接可在同标签页直接显示 `eth0`。 [维护验证](../maintenance/validation.md)
- 已用 `4f2156c` 完成 CDL5 单卡实板复验。浏览器收到 1 帧完整的 1 秒谱，首帧后发送一次 STOP，确认 3D 功率谱出图并截图，再断开采集卡。控制与 DMA 句柄均已释放。 [维护验证](../maintenance/validation.md)

## 已完成

- 板端已部署环形逐束同步和蛇形往返端点同步，SD 启动归档已更新。每次运行共用一份会话，每个浏览器独立收齐连续四束后按同步位反演。本地回放和板端空闲检查通过，尚未用新版执行实机扫描。 [维护验证](../maintenance/validation.md)

- 四个板端设备官邸和三个任务官邸已提供 HTTP 页面。UICore 提供共享界面样式和 Web 绘图，FamilyCore 提供共用任务表单。HTTP 入口可从相邻官邸源码打包，通过本地替身和实采谱离线回放验证。 [装配约定](../../modules/README.md#官邸的-qml-与-http-入口) · [维护验证](../maintenance/validation.md)

- Windows x64 3.3.2 UDP-only 已正式发布，注释标签 `v3.3.2` 指向构建提交 `9d687a6`。ChartCore `d3d20ad` 将径向风热图两轴桶宽下限改为 4 个逻辑像素。远端固定依赖构建、装配和解压包 8 秒启动均通过，三份附件已核对远端 SHA256。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.2) · [维护验证](../maintenance/validation.md)

- Windows x64 3.3.1 UDP-only 已正式发布，注释标签 `v3.3.1` 指向构建提交 `7c97024`。包含 CDL5 双轴热图抽稀、五种谱源和新版历史长度。13 项远端固定依赖、四设备三任务、12 个 CDL5 图页及解压包 8 秒启动通过。三份附件的远端 SHA256 都与本地一致。主程序、CDL5、BridgeCore 等相关仓库可匿名访问。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.1) · [维护验证](../maintenance/validation.md)

- Windows x64 3.3.0 UDP-only 已正式发布，注释标签 `v3.3.0` 指向构建提交 `eb04a66`。干净目录从 13 项远端固定依赖构建，四设备三任务、12 个 CDL5 图页和解压包 8 秒冒烟通过。运行 ZIP、源码与许可 ZIP 和 SHA256 清单已上传，远端三份附件均与本地核验值一致。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.3.0) · [维护验证](../maintenance/validation.md)

- Windows x64 3.2.0 实测版已发布，标签 `v3.2.0` 对应 `b89f079`。以 GitHub 的 18 项锁定提交完成空目录构建、四设备三任务装配和发行 ZIP 解压冒烟。该版发布时使用同一可执行文件作为本机启动入口。[Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.2.0)

- Windows x64 3.2.1 UDP-only 已正式发布，注释标签 `v3.2.1` 指向构建提交 `3354b95`。运行包 ZIP、第三方源码与许可 ZIP、SHA256 清单均已上传，远端三份附件的 SHA-256 均与本地一致。运行包解压后的干净 PATH 8 秒冒烟通过。 [Windows Release](https://github.com/Lateef-ZHOU/LiDAR_DataACQ/releases/tag/v3.2.1) · [维护验证](../maintenance/validation.md)

- 本机默认入口 `build/run_LiDAR_DataACQ.cmd` 已切到 3.2.1 解压目录。实际启动的前台截图确认四个设备页和三个任务页，运行约 8 秒后程序与启动脚本均已退出。未连接设备或启动任务。 [维护验证](../maintenance/validation.md)

- 3.2.1 在 `192.168.128.174` 的有线「以太网」完成两项实机只读验收。铭辰转台水平角、俯仰角和世界角持续回读，镭晟型号及设备状态可回读，温度、电流和电压趋势持续更新。[维护验证](../maintenance/validation.md)

- CDL5 绘图随 Windows 3.3.0 交付。镜面斜距结束编辑后按三路各自的首个可见门重绘，热图和风廓线沿用已有历史。功率谱可在同一帧的原始、均值、均值＋Hann 和均值＋高斯谱之间切换，15 m 混合图先分别处理再拼接。发布使用 FamilyCore `eaf89bd`、ChartCore `d01ca75` 和 CDL5 合并提交 `8eb94ae`。 [维护验证](../maintenance/validation.md)

- 角度图、风羽图和遥测图按点数保留数据。空图和单点显示一个名义采样间隔，多点横轴按最早和最新保留样本确定。组合图转发绝对横轴目标，各图自行跑动画。

- HandleCore 已以 `6f5b22e` 为代码基线本地回冻。主程序仍固定 `be2d310`。用本地 `2e9275d` 覆盖后，Windows Release 构建及 8 秒离屏启动通过，标准错误与基线一致。验证见[维护操作](../maintenance/validation.md)。

- DeviceCore 已以 `de19e67` 为代码基线本地回冻。配套源码验收通过，固定依赖留到发布前更新。验证见[维护操作](../maintenance/validation.md)。

- HandleBase 以空实现结束预析构链，Handle 先调用 close 再显式接续 HandleBase。Device 和 DAQ 先清理本层，再向各自直接传输层或设备父层接续。各覆写层直接用 ObjectPolicy 核对声明和必需基类。传输层明确传入 HandleBase，各末端官邸同时核对 HandleBase 和 DeviceBase。

- 借用的设备、族和传输基类使用 protected 析构，DMA 连接仅由工厂配置的删除器销毁。StationaryObject 对非 final 层统一检查 protected 析构。TaskBase 的公开虚析构暂时单独断言，已记入待办。

- 云台面板定位和停止都经 Device::send 用空令牌直发；手动定位不装运行槽、不启看门狗。任务走 begin，撤单或关闭时只为摘到的运行单尝试发送停机命令，连接状态由 Handle 判定；云台两条路径共用型号 Collector 的静态 buildStop。关闭和析构先由 teardown 向原单回报空结果，再调用 dropLock。

- 视强的 worker 在串口连接 Released 时清空两轴读数。自动重连后收到本次连接的两轴才发布完整位形，原任务继续等待。

- 三族的 FamilyDevice 直接继承具体 Device 和族接口，并借出设备视图。DAQDevice 与 GMBDevice 分别实现验型、下单和撤单。镭晟与 TCM232 的串口、UDP 后端经 OthDevice 接入，OthFamily 拒单，撤单为空操作。

- 对象分类、头文件尾部断言及复制/移动宏已统一写入[代码规范](../maintenance/working-agreements.md#objectpolicy-与特殊成员)。固定身份类型使用 `DISABLE_COPY_MOVE`，只禁复制或移动时分别使用对应宏。

- DeviceCore 的运行、设备和族基头，以及 HandleCore 的传输、协议头和测试夹具头，均在类型所在文件末尾做分类检查。受限析构的身份对象和抽象协议接口单独检查构造、赋值或析构边界；具体值对象与公开析构的身份对象使用共享 ObjectPolicy。

- 设备归还锁、主动关闭、试锁回滚和协程结束统一由 `DeviceBase::dropLock()` 摘锁。空槽直接返回；摘到令牌先发 `Released`，再响旧令牌的铃。promise 先取走自己的令牌，再逐台归还设备锁。设备取消回调同步返回后才销毁协程帧。

- 等待器统一接收锁和请求表 `RunAwaiter<FamilyT>::Requests`。每项按 `SingleRequest<FamilyT>{prototype, device}` 聚合初始化。请求按值复制或赋值，`device.get()` 取得当前绑定的设备；赋值时绑定随原型一同更新。协程头末尾用共享 ObjectPolicy 对六类做静态断言，单头编译即可检查。等待器按下标调用 `request.begin(done, lock)` 下单，析构时对保留的请求调用 `request.stop(lock_)` 撤单。单卡测试在启动时填好会话设置，多卡任务在定位完成后逐束填写实参，再从可写原型构造只读请求。云台定位和单卡测试传一项，多卡按选中顺序传入。设备下单和看门狗重试通过本型号 makeSelf 取得独立的 Collector 指针，由运行状态持有。收齐后由旧状态在所属线程向 onConsume 和完成回调交付只读份额。下一单重新计时，空槽超时直接退出。

- DeviceCoro 本轮收尾。持锁名单决定独占范围，已连接且未被占用的设备可以直接接单。promise 按持锁名单逐台试锁。相同设备可重复持同一令牌，拒锁时归还已通过试锁的前缀。等待器在每次 `begin()` 前检查本批已提交的设备，遇到重复即停止下单。启动预检把每台采集卡的族引用和它签发的参数指针存入同一项，按用户选择顺序组成动态请求表。每束定位完成后填写各项实参，把锁和整张表交给等待器。另有一份包含云台与采集卡的持锁名单，供 promise 试锁、回滚和释锁。三个任务共用此入口。本轮有效回报可以覆盖同一设备的旧结果；空回报结束整组，收齐时按提交顺序交付各台的最新结果。等待中直接析构会向全名单撤单。任务取定位结果的实测位形，由本轮选中的云台换算世界角。

- `RunAwaiter<FamilyT>` 用同一张请求表下单和接收结果。下单时移出原型，`Device::start()` 通过 `makeSelf()` 创建本轮实例，原型可以是上次完成的 Collector。全员接单后，主线程回调调用 `SingleRequest::submit(result)` 覆盖对应项。写入非空结果后，等待器用 `SingleRequest::settled() const` 检查是否收齐。提交期间由局部强引用持有只读句柄，全员接单并装好取消铃后移交等待器。回调只借用请求表，取出句柄值后释放自己的临时强引用，通过局部只读句柄恢复。等待器自己的强引用保留到析构。生产协程每单在独立语句里直接 `co_await` 临时等待器。`await_resume()` 在未收齐时返回空表，收齐后按原序移动交付 `Requests`。临时等待器析构时先复位续体份额，再向表内设备逐台撤单。成功后表已移走，拒收、取消或提交抛错时原表在析构阶段撤单一次。

- 三个任务的全功能页和仿真页共用 `runChanged(TaskRunState)` 的进度快照。定位、采集同步上报已知进度；结束刷新在出队时发布当前任务状态。

- 任务与单卡测试按值接收 `lock` 和设备名单，DeviceCore 在 `std::coroutine_traits` 中逐项检查两者的声明类型。promise 按引用改写帧内指针。拒锁时先回滚，业务以 `if (!lock) co_return;` 结束。任务和单卡测试在协程调用返回时用 `done()` 判定，同步结束就清槽，挂起就保留。对本次启动的任务，`TaskBase::start()` 返回任务是否仍在运行。协程按值持有设备名单，业务直接读取形参，promise 自持设备引用名单，负责试锁、失败回滚和释锁。

- 风廓线帧仅以距离映射为模板参数，每层为 `std::optional<LinAlg::ColumnVector<3>>`。风羽与仿真场景入环时把测量时刻和原帧份额存为墙钟元素，历史按元素时刻排序和抽取。反演和仿真填完逐层风矢量后发布只读共享指针。保存由调用方传入同步帧时间，原帧的测量时刻可与文件时间不同。
- FamilyCore 的采集帧和风廓线文件使用 `JsonDocument<2>` 保存 `frame` 和 `channels`。文档继承根 `JsonObject<2>`，构造时只接收成员。`AcqSaver` 创建会话目录并将最终路径传给 `save(path)`。文件流在 `save` 内部打开、写入并关闭。节点写出失败时逐层返回 `false`，停止写入后续字段和数组元素。`save` 确认文件关闭且流状态正常后返回 `true`，失败返回 `false`，中断时文件可只含部分 JSON。`JsonObject<N>` 按值持有 `JsonMember` 数组。`JsonMember` 是值对象，字段名按值复制，多态节点以只读份额共享。空指针省略该字段，显式 `JsonNull` 写为 `null`。`saveWind` 和 `saveProfile` 分别显式接收 WindChannel 和 ProfileChannel。型号元组按原顺序展开为通道引用，另传帧时间、设备名和采集参数。两种 JSON 均写入 `frame.card`。径向风与 CNR 由 `AcqSaver::JsonNumber` 共享原始定长数组写出，谱行、坐标和风层直接从本帧遍历。

- 采集卡与三个任务统一传递 `RxTime`。保存路径为 `<根>/<设备_会话时间>/<类型_帧时间>.json`。任务与单卡测试共用 `sessionDir(设备名, 会话时间)` 生成完整目录名。`fileName(类型, 帧时间)` 生成文件名，类型取 `wind` 或 `profile`。会话时间取本地开始时间到秒，文件名和 JSON 帧时间取本地帧时间到毫秒。

- `JsonDocument::save(path) const` 在每次保存时创建局部 RapidJSON Writer，向目标文件逐段写入 UTF-8 JSON。后台线程在建目录失败时记录目录、路径和原因，文档保存失败时记录目标路径。功率谱、径向风以及风廓线的水平风向、水平风速和垂直风速均按 12 列对齐。非零有限值写六位整数尾数和三位有符号指数，零与缺测分别写为右对齐的 `0` 和 `null`。CNR 使用六位有效数字的通用格式，逐点轴坐标保留 17 位。

- 本地开发版各云台统一通过 `worldOf` 将实测位形换算为世界角，实时回显与任务、落盘口径一致。天顶附近及越顶后的角度连续性已列入[待办](../maintenance/backlog.md)。

- `Device<HandleT, CollectorT>` 统一从普通或 const 左值借出 `const HandleBase&`，右值调用在编译期拒绝。安装标定经 `deviceView().handleView().logMessage(...)` 发出失败日志。
- 通过族基和具体设备，仅非 const 左值可调用 `deviceView()` 借出同一对象的 `DeviceBase&`。族基保留删除的右值重载，`FamilyDevice` 只声明左值覆写。`TaskBase` 据此构建协程的设备名单，协程经 `tryLock()` 和 `releaseLock()` 管理锁。仿真卡也经此入口读取挂载云台的身份与连接状态。
- 设备生命周期与 simonly 回归恢复通过；主程序 Release 构建与 CTest 通过。
- `SimCardParams::sourceKey` 改为对象地址，仅比较连接身份；`SimCardDevice` 删除 `objectOf` 与 C++ `destroyed` 注销链，新增 `removeGimbal`，两个 QML 页面按连接阶段注册/注销云台。
- `GMBFamily` 直接持有安装标定并实现 `setMounting()` / `mounting()`，`mounting()` 按值返回；`GMBDevice` 不再保存标定或覆写这两个接口，失败日志仍保持原提示。
- 设备生命周期探针的 QML 夹具改为 `property var gimbalWatcher: Connections`，修复 `QtObject` 内不能直接声明 `Connections` 的语法问题；生命周期专项恢复 8/8。
- promise 私有持有本帧的只读令牌份额，业务从协程形参取得令牌。`DeviceLock::holder()` 按值返回占用者名称。
- `GMBCollector::measured()` 改为按值返回 `std::optional<PanTiltModel>`，删除 `const &` / `const &&` 重载；`TaskBase` 和测试改为值快照语义。
- `GimbalModel::distance` 改为 `axisDistances`，基类返回逐轴误差数组；`GMBCollector` 直接消费数组并分别判定 pan/tilt 容差，测试和探针同步迁移。
- 完成 DeviceCore 与 FamilyCore 全部生产头文件逐文件审查；除已修复的重复空锁检查外未发现新的生产控制流或对象寿命错误，已清理失效注释与无效包含。
- `FamilyBase.h` 移到 DeviceCore，`DeviceCoro` 和 `RunAwaiter` 直接依赖 `FamilyLike`；删除 `AwaitableDevice` 结构约束，FamilyCore 保留具体族与算法。
- 删除 `LockRequest` 和 `HeldLock`；调用方创建 `DeviceLock` 并直接交给协程，`promise_type` 继续负责加锁、失败回滚与释放，异步协程按值持有令牌。
- `startTest` 的保存目录改用 `std::filesystem::path`；官邸 Qt 槽仍接收 `QUrl`，只在边界转换为标准路径，族层不再依赖 `QUrl` 或 `QDir`。
- `onConsume` 从 `DAQDevice` 迁入四个官邸，删除 `profileTypes` 和族级四束历史；各官邸定义具体结果元组与风廓线信号。族层提供单卡测试与收包入口，官邸从收集器取结果交给绘图和保存。
- `DAQFrames.h` 统一风廓线帧、径向风/CNR 和风廓线反演入口，删除 `RadialWind.h` 与 `WindProfile.h`，行为不变。
- 删除 `DAQChannel`/`TypedDAQCollector`，四个官邸持有具体 Frame 的收集状态。采集结果复用 `AcqSaver::WindChannel` 的通道名、原谱、径向风和 CNR。实物型号另持去本底谱供绘图。反演结果用 `AcqSaver::ProfileChannel` 将通道名与风廓线配对后交给绘图和落盘。
- `windAt`/`hasValidGrid` 从 FamilyCore 迁入 `LidarForward`，风场读取归仿真官邸，族层 `WindProfile` 只保留多波束反演。
- 单调轴公开继承非模板反查接口 `MonotonicMapping`，由它要求实现纯虚 `indexAt()`。点数由 `Mapping<Count>` 提供。`MonotonicMappingLike` 在 `MappingLike` 上追加公开、无歧义地继承 `MonotonicMapping` 的要求。仿真通过帧已有的共享轴对象 `frame.axis` 反查分数下标。线性轴直接按步长换算，零步长返回 0。风廓线查询支持递减轴与负缩放，在把反查结果转为数组下标前检查有限性。
- 各轴公开继承 `Mapping<Count>`。模板点数、静态 `count` 和 `at()` 下标均为 `std::size_t`，点数须为正。每项坐标对应一个数据点，末点通过 `at(count - 1)` 读取。插值和反查以首末点为界，图的 `rangeStop` 使用末点坐标。Qt 配置和需要有符号下标的 OpenMP 循环在各自入口转换。表生成器声明静态坐标项数 `size`，用静态 `makeCoordinates()` 给出坐标，表轴直接以 `size` 为点数。`TableMapping<Generator>` 可直接用于任意顺序的表坐标。`MonotonicTableMapping` 共用同一份坐标和正向查值，在编译期校验坐标有限且单调，提供反查。`MappingLike` 只检查点数、公开继承与默认构造。`LinearMappingLike` 单独识别线性轴。保存对其他轴按 `at()` 写出逐点坐标。绘图沿用现有的线性轴和坐标表分支。
- `Grid2D.h`、`Array1D.h` 和 `AxisMapping.h` 归 Algorithm，ChartCore 和 FamilyCore 直接使用。`Array1D<Axis>` 用静态轴确定长度，元素固定为 `double`。DAQ 功率谱 `PowerSpectrum<Range, Frequency, Wind>` 继承仅带行列轴的双精度网格，频点与风速映射要求同长度。`Grid2D` 共享行轴对象 `rowAxis`，列轴参数通过 `ColumnAxisType` 读取。网格基类保留受保护的构造和析构。`smoothAverage<Axis>()`、`smoothHann<Axis>()` 和 `smoothGaussian<Axis>()` 生成窗向量，交给 `smoothAlong<Axis>()` 做单轴平滑，返回同一具体类型的只读共享网格。带时间的风廓线帧由 ChartCore 的 `DataArrays.h` 提供。
- GMB 请求改为启动预检逐束构造，三个任务协程只接收有效 `GMBParameters` 集合；QML 预览与正式启动共用 `paramsFor`，删除 `withinTravel`。DAQ 参数跨官邸归属与误递问题单列待办，本轮未改 DAQ 请求链。
- `WorldPoseHistory`/`WorldPoseHistoryPtr` 从 `GimbalModel.h` 移至 ChartCore 的 `ChartTypes.h`；角度图、QML 转交和仿真采样行为不变，通用容器策略待绘图库框架整理时统一处理。
- 风羽空图的上下界取自同一个轴的首个可见门和覆盖终点，有帧后两界都按帧的投影高度计算。无遮蔽时保留起始高度，遮蔽时以首个可见门归零。
- 3.1.1 将 CDL5 第 480 m 的镜面门作为绘图 0 m，距离轴与风羽高度均从 0 开始；3.1.0 绘图使用去噪谱，径向风/CNR 也由去噪谱拟合，采集 JSON 仍保存未去噪原谱及全量轴。镜面遮蔽只归图页配置，不进入帧或 Collector。
- Math 的 `LinAlg::Matrix<Row, Col>` 要求行列数均为正。同尺寸矩阵可逐元素加减，`matrix * scalar` 可数乘，`matrix / scalar` 在除数绝对值小于 `1e-12` 时返回空。它也可与 `Matrix<Col, RightCol>` 相乘，返回 `Matrix<Row, RightCol>`，内维由类型匹配。`transpose()` 返回 `Matrix<Col, Row>`。`LinAlg::solveByPivotedGaussianElimination()` 按列选主元做高斯消元，直接接收系数方阵和右端列向量，返回可选的解列向量。
- `LinAlg::SquareMatrix<N>` 继承 `Matrix<N, N>`，提供单位矩阵、行列式、代数余子式和求逆。三阶及以下按余子式展开行列式，高阶用选主元消元。
- `LinAlg::RowVector<N>` 和 `LinAlg::ColumnVector<N>` 分别是 `Matrix<1, N>` 和 `Matrix<N, 1>` 的别名。`SO3` 公开继承 `SquareMatrix<3>`，分量通过只读的 `operator()(row, col)` 访问。
- Algorithm 的 `LeastSquaresFit<N, SampleCount>` 在编译期确定参数个数和样本数，`fit()` 借用定长观测视图，按值传入 `ParameterRanges` 并返回 `const ParameterRanges`。范围对象固定上下界，通过 `applyDelta()` 将 LM 增量加到当前值并钳位。每轮在参数副本上评估候选，整组误差下降后直接写回相同区间内已校验的值。纯虚函数 `predict()` 返回 `ColumnVector<SampleCount>`，与观测列向量相减后用 `LinAlg::norm2()` 计算平方误差。主循环调用 `evaluate()` 返回雅可比矩阵和预测列向量，`normalEquations()` 分别组装系数方阵和右端列向量，交给 `LinAlg::solveByPivotedGaussianElimination()` 求参数增量。径向风按频点数实例化 `GaussFit` 并借出定长谱行。高斯预分析生成初值，范围对象拒绝非有限初值时交回原估计结果。峰宽下界为 `1e-6` bin，目标序列按零基频点下标拟合。
- 3.2.0 的 CDL5 按线性多普勒换算 `v = 0.775 × (fMHz − 80)` m/s。6、15、30、60 m 四路采集和风廓线 JSON 各保存完整的 240 门和均匀轴。图页为 6m、15m（混合）、30m，显示时把 15 m 完整结果与 60 m 槽下标 60 起的结果拼接。显示风速轴为 −90～90 m/s。
- CDL5 按槽使用 `DAQCollector::makeSmoothedRowFit()`。各槽去本底后沿完整的距离轴做三门均值，再从同一份均值谱生成 Hann 7 点和高斯 3 点两路。Hann 谱用现有估计器起步，最多粗拟合 5 轮。高斯谱接收粗拟合的 `GaussianParams`，其正式拟合结果用于出风与 CNR。各槽分别反演风廓线，显示拼接使用已计算的结果。
- 2.5.3 铭辰任务到位的水平容差调为 0.2°，俯仰仍为 0.05°，停稳等待不变。

- 2.5.2 铭辰俯仰定位和扇扫使用 0°～180°，上下行按同一报码方向换算。水平安装时世界角实时回显保留越顶分支。CDL5 图页依次为 6m、15m（混合）、30m。

- 2.5.1 的 CDL5 将 15 m 近段与 60 m 远段接成 420 门，与 6 m、30 m 两路一起显示和保存。该版功率谱按实际斜距绘制，Windows 发行构建固定 FamilyCore、ChartCore 和 CDL5 的远端提交。
- Windows 2.5.0 四设备测试版已通过用户测试。该发行版接入 CDL5 60 m 硬件槽和铭辰 −90°～270° 本机俯仰测试范围，按 GitHub 完整提交固定依赖。实体 CDL5 已更新 PS/PL，正式 BridgeCore 的重启和四个硬件槽实测见 BridgeCore 的验证记录。

- GMB 收包解码链统一 `std::span<const unsigned char>`：FamilyCore `4196d13`、Mczt `3ff65f7`、Sqaf `4e2c4bb`、SimGimbal `76987c1`、主程序 `d557e06`
- 具体云台收集器归官邸、两轴速度强制携带、官邸直接实现命令虚函数（详见各仓 README）
- 上下文文档精简与归档；冻结机制简化为用户显式确认
- Algorithm 删除 `LinearArray.h` 并冻结；ChartCore 轴配置迁入 `SurfaceGrid`
- 采集容器迁入绘图库：`Grid2D`/`Array1D`/`TimedArray1D`（`Spectrum`/`RadialWind`/`CNR`/`VerticalWindProfileUnit` 已删除），映射改名 `LinearMapping`/`NonLinearMapping` 并放宽为单调。FamilyCore、ChartCore 与 CDL5、HFNL、国耀和仿真采集卡已联调，现有图页和落盘继续使用各自的通道顺序。
- DAQ 上行进料统一为 `std::span<const unsigned char>`。各型号按包同步解析或将需留存的字节复制到自己的收帧缓冲。
- DAQ 请求的 `sessionDir` 使用 UTF-8 的 `std::string`，保存层写路径和 JSON 时转换为 Qt 字符串。
- DAQ 请求的 `saveRoot` 使用 `std::optional<std::filesystem::path>`，空值表示不落盘。界面入口转换本地目录，保存层在拼接文件路径时转换为 Qt 路径。

## 验证基线

| 范围 | 结果 |
|---|---|
| Algorithm CTest | 4/4 |
| ChartCore CTest | 4/4 |
| FamilyCore CTest | 16/16 |
| cdl5Device CTest | 4/4 |
| HfnlDevice CTest | 1/1 |
| LidarQDevice CTest | 1/1 |
| SimCardDevice CTest | 4/4 |
| 主程序 CTest | 8/8 |
| 设备生命周期 CTest | 8/8 |
| 主程序 Release | 整编零警告 |
| 主程序冒烟 | 8 秒存活，stderr 与基线一致 |
| simonly CTest | 11/11 |
| simonly QML lint | 返回 0 |

以上为 [维护操作](../maintenance/validation.md) 已记录的最近验证结果，本轮只核对源码、Git 与文档，未重新执行构建或硬件测试。

## 剩余事项

- 业贤温控 Web 的设定、回显和保存设定待接入。
- CDL5 半 bin 频点偏移待确认
- 程序自行定位系统 Npcap，免启动脚本
- 保存线程进程退出时可能崩溃（2026-11-09）
- 激光失联时板端关光兜底
- start 在线替换的旧任务处置标志
- 所有采集卡逐型号评估功率谱归一化
- 暂缓项见 [待办](../maintenance/backlog.md)
