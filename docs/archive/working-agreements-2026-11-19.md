## 2026-11-18：HandleCore 与 DeviceCore 受控冻结（用户定）

两个库生产代码及构建入口冻结。修改前先读各仓 AGENTS.md，运行 Git 公共目录内从已复审提交安装的 freeze-runner.py；仓库本地 freeze.trustedRef 固定独立信任提交，不能从候选 .freeze.json 自动取信任值。不得改 build/_deps、复制源码、切未审查依赖或绕过钩子规避冻结。

流程为独立的限定解冻记录提交 → 范围内候选提交/验证 → 单独复审 → 再次冻结记录提交。最后一步只改 .freeze.json，保留原授权和范围，补齐批准结论、日期及实际验证证据，baseline 指向准确候选；不得直接改基线消除差异。新检查器回放整个状态链，提交前分别检查 HEAD、索引、工作区和新文件；受保护路径带 assume-unchanged/skip-worktree 时明确拒绝且不自动清除。reference-transaction 在 prepared 阶段按实际新提交及父链检查，必须保留信任提交与所有既有状态转换提交；冻结 baseline 须为实际直接父提交。两个钩子共同安装，单纯 --no-verify 不能跳过引用更新检查。授权内普通候选提交可以 amend；本机本地分支及 detached HEAD 受检查，正常切分支、远端跟踪引用和标签边界见各库规则。正常冻结作业拒绝待复审，候选构建和测试独立运行。更新可信检查器需要旧规则核对与新规则复审，不自动晋升信任提交。

两个本机钩子在调用时用 git rev-parse --path-format=absolute --git-common-dir 解析同一可信启动器；启动器不切换目录，检查当前工作树自己的索引和文件。关联工作树共享安装与信任配置，不另存副本。引用整理仅放行可确认的 files 后端零散副本清理，逻辑引用不变且继续校验历史；真实分支删除仍拒绝。区分依赖该后端的锁时序，条件不明则拒绝，升级 Git 须重跑引用整理和真实删除验证；细则见两库 AGENTS.md。

可信启动器、检查器及 CI 首次提取入口统一用 Git --no-replace-objects 读取原始对象与历史；人工提取安装也使用该选项，不删除或改写现有替换引用，不改变调用者环境。冻结记录即使 JSON 语义未变，其格式差异也纳入路径范围检查；候选阶段只有 scope 明确包含 .freeze.json 才允许纯格式修改，再次冻结后授权失效。实际状态转换仍须独立提交。

未跟踪的受保护文件仅适用 HEAD 已提交的解冻范围。索引或工作区出现再次冻结记录时，该范围立即失效。本机升级从仓库本地唯一的 `freeze.trustedRef` 起步。只读预检由旧策略核对到再次冻结提交，再由已复审的新检查器核对所有本地分支和游离 HEAD。成功提示和位置凭据由外层在最终复核通过后一起输出。单独执行升级时须交入该次预检凭据和两个独立复审的 Git blob ID。安装前重查原信任、目标、启动器、检查器和全部位置。公共启动器与信任配置分两步写入。Git 仅编辑本次的私有配置副本，持有安装锁的进程负责最终发布；恢复使用同一把锁，按实际配置恢复对应版本并清理本事务的临时文件。维护期间暂停其他分支、工作树与信任写入。命令与首次迁移步骤见两库 AGENTS.md。

测试源码 cpp/h/hpp 与指定说明文件可补强；tests/CMakeLists.txt、测试脚本/配置、检查器及治理回归都受保护。测试和文档不得削弱契约。之前暂缓项、Linux 系统依赖保持，固定依赖提交仍在发布前配套更新。

检查不证明文字中的授权真实或测试一定执行，同权限本机仍可改配置/钩子。GitHub 强制保护和 FREEZE_TRUSTED_COMMIT 设置留到下一步；本轮没有远端设置或推送。信任与状态转换提交必须保留原 SHA；已冻结候选由冻结记录的父链固定，后续 PR 合并方式与远端保护配套确定。冻结不是发布验收。

## 2026-11-18：等待器请求类型约束（用户定）

AwaitableDevice 禁止引用类型的 Request；RunOrder 按值保存请求，普通及 const 值类型保持可用，不自动去引用、不增加状态或参数副本。unhandled_exception 只按现有行为吞掉协程体未处理的异常，随后经 final_suspend 放锁，注释不再承诺协程体不抛。等待器合并、成功账本复制和异常诊断继续暂缓，运行、重试和取消逻辑保持，暂不推送。

## 2026-11-17：等待器构造边界（用户定）

AwaiterBase 构造会分配 Cell，删除 noexcept，构造失败沿现有异常路径传播和收尾；不增加捕获或诊断机制。单设备 RunAwaiter 直接 emplace_back 构造账本项，避免临时 Order 再次复制请求中的 const 成员。等待器分层、成功账本复制和 unhandled_exception 策略保持暂缓，运行、重试与取消逻辑不变，暂不推送。

## 2026-11-17：锁名称借用与进料校验边界（用户定）

DeviceLock::holder 仅从左值借出 const std::string&，拒绝普通及 const 右值调用；借用不保活令牌，使用期间由调用方保证令牌存活。DeviceBase::holder 继续返回独立的 optional<std::string> 值，不新增缓存或转发。Device 只检查 onStream 是否提供输入，协议及内容有效性仍由型号 onFeed/assemble 判断。RxTime、运行、重试及取消逻辑保持，暂不推送。

## 2026-11-17：Collector 参数约束收紧（用户定）

Collector 在模板入口禁止引用类型 ParamsT，请求参数按值持有；CollectorLike 要求 parameters 与 feed 都声明于对应 Collector 基类，正常继承和 using 可用，同名隐藏拒绝接入。只增加编译期约束和验证，不增加状态或包装；RxTime 的重复声明暂时不动，运行、重试及取消逻辑保持，暂不推送。

## 2026-11-17：设备父对象沿构造链传递（用户定）

两个 Device 模板在初始化列表直接调用 HandleT(parent)，删除构造体的 setParent。Handle 继承 QThread 构造，各传输/协议层继承构造或在原有初始化构造中接续传入 parent，由 QObject 建立对象树；不新增 parent 成员或补接函数。默认无父对象构造保持，已有预析构链仍负责关闭并同步等待，不能由对象树删除替代线程关闭。发送、验锁、重连、通知及取消链不改，暂不推送。

## 2026-11-17：铭辰速度编辑只改草稿（用户定）

McztControl 删除两轴速度编辑时的占用检查，编辑仅更新 QML 草稿及设置日志，不发令，也不改变当前运动或已有任务快照。手动定位、扇扫和循环发令时读取草稿，定位由 Device::start 验锁，扇扫及循环由 Device::send 验锁；命令传入空令牌，被任务占用时仍拒绝。型号校验、量化、任务独立速度和重试保持。本条取代下方 2026-10-23 的铭辰速度编辑占用拒改约定，不新增状态或转发，暂不推送。

## 2026-11-17：虚拟转台速度改为定位参数（用户定）

虚拟转台编辑速度只修改 QML 草稿，不检查占用、不立即发令；手动定位取设备页草稿，任务定位沿用任务页独立启动快照，最终由 Device 统一验锁。paramsFor 检查并保存两轴速度，Collector 的一条 GoTo 同时携带目标与限速，重试不回读界面。保留现有有限值检查、钳制和量化，不新增速度缓存或转发。

删除虚拟转台 setSpeeds、单独 SetSpeed 命令及连接完成后的速度补发。open() 不再接收速度，连接参数仅有起点与回报周期；编辑草稿不影响当前运动，后续定位成功提交后才应用新值。本条取代下方 2026-10-23 的即时调速/连接同步约定，以及 2026-11-11 中虚拟转台忽略定位速度的约定。铭辰、视强行为、运动算法、重试及关闭链不变；暂不推送。

## 2026-11-17：占用者名称使用 UTF-8 标准字符串（用户定）

DeviceBase::holder 返回 optional<std::string>，DeviceLock 的 const 名称和 LockRequest 名称统一为 std::string；不在 getter 中转换，不另存设备侧名称。未占用仍返回 nullopt，持有空名字的有效锁仍返回有值的空字符串。既有 qmlHolder 将 UTF-8 字符串转为 QString/QVariant；任务显示名接口暂留 QString，仅在构造锁请求时转换。锁身份、通知、运行、重试和取消链保持。

## 2026-11-17：onStream 接收只读字节视图（用户定）

Device::onStream 的输入统一为 std::span<const unsigned char>，与 onData 一致；onData 直接转交原视图，删除 Device 层的 QByteArray 适配及包含。返回类型仍为 optional<CollectorT::Feed>，判空、同步进料、完成 CAS 和主线程消费顺序保持。

DAQ 的 Collector 进料与 GMB 的 decodeStream 尚使用 Qt 字节接口，仅在对应族入口以 fromRawData 同步借用，不复制字节、不延长输入寿命；型号跨包留存仍须写入自有收集区，GMB 排队只携带解析后的位形和时刻。本轮不迁移 Collector::Feed、assemble 或 decodeStream 的签名，不新增缓存或转发。验证见主程序 docs/maintenance/validation.md；仅本地修改，不推送。

## 2026-11-17：Collector 命令集合与发送类型统一（用户定）

Collector::buildStart/buildStop、型号 stopCommands 及 GMB 命令集合工厂按值返回 std::vector<std::vector<unsigned char>>。Device 启动、重试、撤单保留局部集合并直接交给 Handle 同步发送，不再构造 Qt 到 vector 的第二份批次。GMB 原有不可变命令缓存保留，值返回复制缓存；不将本次类型统一描述成全链零复制。底层单条编码器暂仍使用 QByteArray 时，在型号集合工厂出口转换，官邸不再重复转换同一批次。

命令字节、顺序、失败短路、空批次、验锁、看门狗先发后启停及取消行为保持；异步队列仍在入队时取得所有权，不新增包装或成员状态。下方同日旧条目中的 Collector 暂缓范围由本条更新；其他待办不动。

## 2026-11-17：Device 验锁发送集合（用户定）

Device::send 接受 const std::vector<std::vector<unsigned char>>&，验锁通过后直接调用 HandleT::send(commands)，不再接收或转换 Qt 命令表。调用方对同步调用期间的字节寿命负责，异步入队取得所有权仍归 Handle。现有 Qt 协议工厂在官邸调用边界适配，不另抽包装或存缓存；Collector 启动/重试和撤单的命令接口及转换暂时保留。验锁、日志、发送顺序、首败短路、空批次、重连与关闭行为保持。

## 2026-11-17：DeviceBase 名称字符串（用户定）

设备名称构造参数使用 const std::string&，displayName/subtitle 为 public const std::string，按 UTF-8 独立持有；不存借用引用。构造链和具体型号直接使用标准字符串，QML MEMBER CONSTANT 属性复用现有 UI 转换，并在现有页面绑定中以 String(...) 明确转为显示文本；UICore 的匿名外部类型登记只帮助工具识别原 std::string。需要 QVariant/QString 的现有界面边界显式转换，不添加缓存或 getter。任务自身名称、DeviceLock 和 holder 本轮不改；此前 public const QString 名称约定由本条更新。DeviceCore 审查三项已暂缓，见待办，不随本轮改动落实。

## 2026-11-14：静态规格与保存保活范围（用户定）

径向风计算统一读取 Spec，不提供独立的运行时波长或零风速覆盖参数。绘图抽稀直接使用起点、步进和数量，不分配无数据的占位数组。采集保存线程只保留采集上下文、时间、设备名和通道结果只读份额；不为保存延长 Collector 及其原始收包缓冲的生命周期。四束历史、计算公式、保存格式和取消链保持不变。

## 2026-11-14：FamilyCore 头文件目录（用户定）

FamilyCore/include 内按 DAQFamily、GMBFamily 分组，AcqSaver 归 DAQFamily，FamilyBase.h 留在公共根目录。消费方直接包含族目录下的头文件，不加旧路径兼容头或子目录搜索入口。只整理物理目录与引用，业务、重试和取消逻辑保持。

## 2026-11-14：协程归 DeviceCore、设备族归 FamilyCore（用户定）

DeviceCoro.h、RunAwaiter 迁入 DeviceCore，使用实际提交/撤单接口的编译期约束，不依赖 FamilyBase。原 TaskCore 更名 FamilyCore，族继承约束留在本层。可选任务参考业务和 UI 保留现有用途，不在本轮迁移。运行、重试、取消及保存行为不变。本轮仅本地验证，不推送或改名远端仓库。

## 2026-11-14：删除 WindField.h（用户定）

仿真真值统一为 `VerticalWindProfileUnit<SimCardChannelSpec>`，使用 450 层、0 m 起点、60 m 间距及 90° 高度角，保持原真值高度网格。帧在最终地址填充后发布只读共享份额，场景历史、在途采样与真值图共用原数组；不新增包装层。`WindField.h` 与其动态 `Frame`、工厂入口删除。

匀强、线性剪切的生成收回 SimCardDevice 的 `WindFieldSource::field<Spec>`；算法层 `WindProfile::windAt` 直接采样新帧，保留 ENU 插值、边界外取端值、精确节点和缺测行为。投影后网格仍检查有限正步长；层数和规格轴由编译期约束。时域变化、随机序列、固定累积窗口、四束反演、保存格式与取消链不变。下方历史记录中 WindField/视图相关旧接口由本条取代。本轮不推送。

## 2026-11-14 风廓线只读接口与依赖整理（用户定）

DAQDevice::invert 补 const；WindProfile 删除无用头文件，WindBarbItem 补齐直接依赖。四束历史、算法、保存格式和共享指针传输不变。本轮不推送。

## 2026-11-14 风廓线分配与保存收尾（用户定）

删除风羽历史构造时的重复分配；保存直接遍历原帧，不生成风向/水平速度/垂直速度临时数组。风廓线保存线程只持已有采集上下文、同步时间和结果只读份额，不持 Collector，不新增包装层。四束历史、算法、保存格式和 detached 退出行为保持；清理直接依赖并纠正四束约束的旧注释。本轮不推送。

## 2026-11-14 风廓线原帧直传（用户定）

DAQ、绘图和保存直接传递 shared_ptr<const VerticalWindProfileUnit<Spec>>，删除 WindProfileView/shareWindProfile，不新增数据包装。具体通道元组与 Qt 信号登记留在官邸；每张风羽图只保留自己通道的原帧，临时 span 不跨历史修改保存。仿真真值直接传 WindField::Frame。四束历史、反演算法、缺测与静风、保存格式、重试及取消链保持。此前绘图边界包装视图的停点由本条取代。本轮仅本地，不推送。

## 2026-11-13 仿真直接持有风场帧（用户定）

SimSceneStamp 与 SimSamplingInput 直接持有 shared_ptr<const WindField::Frame>，复用原帧网格检查和 windAt；场景历史和在途采样通过共享份额保活，不复制风矢量。只有真值绘图通知在现有边界创建 WindProfileView；重复发布保留同一时间与数组，不要求视图对象地址相同。DAQ、绘图、保存边界下一步再整理，四束历史、合成与反演算法、随机序列保持。本轮不推送。

## 2026-11-13 风廓线接口整理（用户定）

VerticalWindProfileUnit 删除 heightAt，只提供高度起点和步进；构造函数的 noexcept 取决于 Spec 默认构造是否不抛异常。测试直接验证高度轴与异常规格，DAQChannelSpec.h 删除无用的 <utility>。数据布局、四束历史和算法不变，本轮不推送。

## 2026-11-13 通道规格与借用入口（用户定）

DAQChannelSpec 要求可默认构造且非 final，保证帧能继承并初始化规格。Spectrum::row 仅从左值借出只读 span，拒绝右值调用；视图不保活原谱，越界仍返回空。数据布局、四束历史和算法保持不变。

## 2026-11-13 数组传输收尾（用户定）

仿真首段谱通过移动接管存储。角度采样窗口一次构建，以 WorldPoseHistoryPtr 跨 QML 和后台保活，空份额表示无有效窗口。风场工厂只收网格参数，不要求空白数据帧。WindProfile::Calc 与 solve 合并，绘图轴配置直接构造。四束完整 Collector 历史、算法、随机序列及取消链不变。DAQChannelSpec.h 按 Spectrum → RadialWind → VerticalWindProfileUnit 排列。本轮不推送。

## 2026-11-13 对象分类与跨库大数组传输（用户定）

Algorithm 的 ObjectPolicy.h 提供 DISABLE_COPY、DISABLE_MOVE、DISABLE_COPY_MOVE 和 ValueObject / StationaryObject。concept 只检查操作能力，不验证函数体或 = default；值类型允许必要的带参构造，移动可退化为复制。数学小值、配置值保持可复制；拟合实例、只读风廓线视图及大数组对象禁止复制/移动。

新固定帧、旧 LinearArray/LinearArray2D、WindField::Frame、WallClockHistory 均在最终地址构建，不整对象搬运。std 容器构建缓冲仍可移动。完成数组经 LinearSpectrumPtr / LinearSeriesPtr（shared_ptr<const ...>）穿过 TaskCore、各采集卡信号、QML 与 ChartCore；Qt 元类型登记在绘图边界。保存仍借用同一 Collector 和帧，文件格式不变。发布后禁止通过其他可写别名继续改帧，也不通过显式基类转换绕过禁令。

历史重建用新对象替换 unique_ptr；抽取借用本身不保活，追加/销毁前结束使用。指针所有权转移不会移动数组或历史。原参数、算法、重试、取消和不排空语义保持。

## 2026-11-12 Vec3 缺测（用户定）

Vec3/Mat3 只存分量，不内置有效位或 Empty。风廓线每层用 std::optional<Vec3> 表示有无值，静风零向量仍有效；向量运算直接计算。Vec3 支持二元减法、一元取负，Mat3 支持右侧数乘。此前 Vec3 缺测哨兵说明由此取代。

# 协作与设计约束

2026-11-12 用户定：删除 GMBCollector 派生出的 hold_，settled 直接取 parameters.hold 与 kMinHold 的较大值，保持最小驻留约束。DAQDevice 不重复判断 saveRoot，统一由 AcqSaver 入口决定是否启动保存线程。纠正 begin 提交时机与参数校验的旧注释；运行、保存、重试和取消链不变，此前两项待办继续搁置。

2026-11-12 用户定：AcqSaver::saveFrame 只接受满足 DAQCollectorLike 的 `shared_ptr<const C>`；删除可写份额兼容和 remove_const 类型处理，测试收齐后再交只读份额。保存格式、独立线程、重试和取消链不变，不增加退出排空；此前两项待办继续搁置。

2026-11-12 用户定：一个协程管理多个设备，任一参与设备被外部促停即结束整项协程，不切换设备继续运行。保留 TaskBase 销毁通知里的 cancelRun 和原锁/完成取消链。删除无用户的 Device::CollectorType 与 GMBCollector::target，目标直接读 parameters.target；旧 GMB 测试迁到 TaskCore 的参数构造接口。单卡 runTest 只接收已校验的 DAQParameters；连续驻留首末时刻改用一个 optional<pair>，保持出圈清空、圈内样本推进、重试从零和完成冻结语义。GMBCollector 的五个不可变配置收为 private；生命周期测试名称与断言文案按现行请求参数接口统一，保留有效场景，不再用旧原型或处理线程说明描述现状。此前两项运行待办不变。

2026-11-12 用户定：通道改为概念：DAQChannelLike（静态 name / wavelengthM / zeroWindMHz + spectrum / radialWind / cnr），族层标准实现 DAQChannel<Spec>（继承规格常量、构造即算径向风 / CNR，无虚函数）。收集器分两层：非模板族基 DAQCollector 只给参数与帧时刻；TypedDAQCollector<Channels...> 持有 optional<tuple<Channels...>>。DAQDevice 与 AcqSaver 按元组下标编译期展开，四束反演取同一路即同一类型，删除运行时轴一致检查与按下标取过去帧通道的越界隐患。取代同日“抽象基类 + TypedDAQChannel<Spec> 虚函数”的做法。

2026-11-12 用户定：通道规格收紧为类型：DAQChannel 改为抽象基类，名称、零风速参考、激光波长由虚函数读取，功率谱两条轴只能取自规格；官邸以静态常量写一份 Spec（DAQChannelSpec 概念约束），由 TypedDAQChannel<Spec> 实现虚函数并在构造时算径向风 / CNR，型号只交数值。一帧通道为 DAQChannels = vector<shared_ptr<const DAQChannel>>；激光波长下放到 Spec，DAQCollector 不再持有。CDL5 起始 bin 改为常量 FirstBin，帧头不符即拒收该帧。

2026-11-11 用户定：删除“零风速参考须落在频带内”的运行时判断：这是可静态判断的硬件配置问题，不在软件职责内。RadialWind::inBand 删除，径向风照常换算；radialReady 去掉“已标定”参数，四束可用判据只留距离轴一致，页面删去对应提示。硬件配置错误由硬件方负责，软件不自揽。

2026-11-11 用户定：手动前往与任务启动改收两个速度 double（issueGoTo(pan, tilt, panSpeed, tiltSpeed)、start(..., panSpeed, tiltSpeed)），删除动态解析 speedsFromQml 与各页 moveParameters()；不带速度的型号（视强、虚拟云台）在 paramsFor 中忽略速度。GMBParameters::Speeds 保留。

2026-11-11 用户定：收集器 = 参数 + 型号常量。造一只收集器所需的一切只来自 const Params& 与型号常量，不得有参数之外、需要随重试连带复制的输入（含测试替身）；需要可变时限、闸门等的测试，应让它们成为测试收集器自己的参数。

2026-11-11 用户定：参数模板下放到 RunBase：Collector<FeedT, ParamsT> 持有公开的 const ParamsT parameters；CollectorLike 要求能由 const Params& 构造；删除所有 makeSelf，看门狗重试以 std::make_shared<CollectorT>(旧斗->parameters) 另造新斗。两族收集器删除各自的 parameters_ 与 parameters() 读口。

2026-11-11 用户定：原则修正：“代客解引用害人害己”的说法作废，改为“谁消费谁判断”——数据有效性由它的消费者判断，而消费者不一定是最终业务方。Device 是 onStream 结果的消费者，在 onData 判空（空即这口不进料）；Collector::feed / onFeed 改收 const FeedT&，只收有效的一口。Device::start 对空收集器份额判空同属此例。此前引用该说法的旧条目以本条为准。

2026-11-11 用户定：GMBMoveParameters 改名 GMBParameters；云台到位判据改为须连续在圈内：距离大于容差即清空起点与末次时刻、重新计时，落在容差边界上算在圈内。

2026-11-11 用户定：停机不再以“有 run”为前提：Device<HandleT, CollectorT> 要求子类实现 stopCommands()；teardown 在连接打开时无条件发停机命令（有 run 用其 buildStop，否则用 stopCommands），断联（AboutToRelease）促停由 DeviceCore 负责。完成回调允许为空（空 = 调用方不关心结局）。云台族删除型号的 issueGoTo(optional) 与 issueStop 虚函数：设备页前往经 paramsFor 后走 Device::start（空回调、看门狗重发），停止即撤 run。

2026-11-11 用户定：参数无效在生成参数时拦下：DAQParameters / GMBMoveParameters 只能出示通行证（DAQParamsKey / GMBParamsKey，构造受保护、族基 protected 继承）构造，字段只读，官邸 paramsFor 以 *this 出示；收集器以 const Parameters& 公开构造，删除静态工厂 create 与云台 makeMoveCollector；begin 不再复核，直接 make_shared<CollectorT>(parameters)。不用 friend。

2026-11-11 用户定：族基改名：GMBDeviceBase → GMBFamily，DAQDeviceBase → DAQFamily（继承 FamilyBase 后即族这一层，避免与 DeviceCore 的 DeviceBase 混淆）。取代同日 FamilyBase 条目中“改名待定”的说法。带日期的旧条目保留原名。

2026-11-10 用户定（凑帧归官邸）：原始帧缓冲及判断凑齐的状态量都由官邸收集器维护；DAQCollector 只要求官邸实现 assemble(QByteArrayView, RxTime) -> optional<vector<DAQChannel>>，空表示未凑齐，settled 当且仅当已返回通道。RxTime 形参是为官邸按协议定帧时刻（如国耀取包序 1）。取代同日“族层持有缓冲、store/restart”的做法。

2026-11-10 用户定（收包与解析分离）：DAQ 收集器收包期间不做解析与换算，只校验、去掉不属于数组元素的包头（帧内数组元素如 CDL5 帧头记录原样保留）并 store 放置字节；凑齐整帧由官邸 decode 解析为通道，DAQChannel 构造即处理，settled 为通道已存在。族层查越界、官邸查格式；解析后释放原始缓冲。

2026-11-10 用户定：设备族共同接口抽为 FamilyBase<Request, CollectorBase>（device/begin/stop），族基 GMBDeviceBase / DAQDeviceBase 继承并定下参数、自身不带模板；共同实现抽为 FamilyDevice<HandleT, CollectorT, FamilyT>（device 返回 DeviceBase&、stop 转 Device::stop），各族模板只写 begin 与族特有逻辑；RunAwaiter 以 FamilyLike 约束。族基是否改名为 GMBFamily / DAQFamily 待用户再定。

2026-11-10 用户定：DAQ 收集器不设 processed_ 之类的状态位；是否已处理由 DAQChannel::processed()（径向风与 CNR 长度等于门数）判断，process 幂等，settled 为每路都已处理。

2026-11-10 用户定：族模板层直接继承 Device 后，收包与消费改为 Device 的私有虚函数 onStream（纯虚）/ onConsume（默认不消费），由 GMB/DAQ 族模板覆写；取代 Device 作为被组合对象时“构造时显式传 onStream/onConsume 回调”的做法。

2026-11-10 用户定：成员函数一律在类内定义，不写类外 inline 成员定义（含类外模板成员定义）。两个类互相需要对方完整定义时，改用回调解耦（如 ChartLabelLayer 的绘制回调、SurfaceRenderer 的取数回调），不保留类外定义。命名空间级的自由函数不受此条约束。

2026-11-10 用户定（二维线性数组）：功率谱显示真实斜距与频率，取代 ChartCore d698067“功率谱使用距离门下标”的裁定。Algorithm 提供 LinearArray2D<T>（长扁平数组 + 行列数 + 两条轴），DAQChannel.spectrum、spectrumReady、功率谱曲面与 RadialWind::Calc 都用它；径向风与 CNR 的轴由算法取功率谱行轴。首帧前的坐标轴由型号绘图参数给出（CDL5 频率按默认起始 bin 15）。LidarQ 与仿真卡的占位频率轴照标“频率 (MHz)”。

2026-11-10 用户定（暂定）：CDL5 频率轴按 (起始 bin + n)·Δf、无半 bin 偏移，待同学确认交付上位机口径与 FPGA FFT 是否半 bin 频移后再定，见待办。

2026-11-10 用户定（波长与抽稀）：频移→风速系数由激光波长计算（相干多普勒 v = λ·f_D/2，系数 λ/2），波长放在采集卡族基 DAQCollector，各通道不再各写系数；LidarQ 与仿真卡按 1.55 μm。ChartThinning::thinUniform 改收 LinearArray（个数取长度），径向风图常驻门格轴成员；删除 20 亿隐式点检查。频率轴（freqStartMHz/freqStepMHz）与 CDL5 功率谱绘图待用户另行说明。

2026-11-10 用户定（线性数组）：Algorithm 提供 `LinearArray<T>`（继承 std::vector<T>，带 start/step），凡传达等间隔位置 + 逐点数值的签名都用它表达。风廓线帧为 {时刻, LinearArray<Vec3>}，WindProfile::Input 的径向风、DAQChannel 的径向风与 CNR（各自一个线性数组）、radialReady 信号与径向风图 setData（QML 不透明值）都用它；RangeGate 删除，探测器这类只有两个数的地方就地写 起点 + k·门距。容器为 std::vector；暂不另设只含几何的轴类型。

2026-11-10 用户定：各采集卡的斜距与频率都是等间隔，DAQChannel 用起点 + 步长表达（rangeStartM/rangeStepM、freqStartMHz/freqStepMHz），帧 JSON 与风廓线 JSON 同样写起点与步长；radialReady 去掉斜距，风廓线统一为均匀 VerticalWindProfilePtr，ChartCore/Algorithm 一并改为起点 + 步长并删除非均匀类型。距离口径统一为每门起点、第 0 门在 0 m（取代 RangeGate 原 (k+1)·门距 约定）；起点由各卡通道规格显式给出。

2026-11-10 用户定：课题组不再使用 CDL5 旧规格，cdl5Device 只保留 PL 0x26110401（Profile 7、10 kHz、ADC0 的 6/15/30 m 均匀三路），删除 FourK/FiveK 与三路 ADC 旧 TenK、分段门距和帧头统一门距标志；型号模板拍平并改名为 Cdl5Device / Cdl5Module / Cdl5Collector。目前各采集卡的距离与频率轴均为等间隔。

2026-11-10 用户定：DAQContext 并入 DAQParameters{accumSec, pose, saveRoot, sessionDir, sync}，形制对齐 GMBMoveParameters；DAQCollector 只存 parameters()。采集卡官邸提供 paramsFor(accumSec, pose, saveRoot, sessionDir, sync)，累积时间越出型号范围记录原因并返回空、拒绝启动（不再在 Collector 中悄悄钳制）；begin 以同一判据复核，单卡测试与 TaskBase::start 发令前预验。DAQCollector 保持直接继承 std::vector<DAQChannel>（Collector 的模板参数是进料类型，不是数据类型）。

2026-11-09 用户定（DAQ 第二步）：采集请求改为按值参数 DAQParameters{accumSec, context}（DAQDeviceBase::Request），协程按卡保存它；族口 begin 经型号静态 create(const DAQParameters&) 直接造完整、可写的 Collector 交 Device，删除 collectorFor、只读原型、begin 验型与 Device 只读原型的 start 重载。累积时间超出型号范围仍由型号钳制。makeSelf 只供看门狗重试。两族请求形制至此一致（GMB 另有 paramsFor 型号校验）。参数形制与钳制已由 2026-11-10 条取代。

2026-11-09 用户定（DAQ 族第一步）：DAQDeviceBase 同 GMB 改为纯 C++ 旁支，删除处理线程；`DAQDevice<HandleT, CollectorT>` 同时继承 Device 与族基，官邸直接继承、删除中间 Core。DAQChannel（名称、门数 × 频点数、每门距离、每频点频率、零风速参考、频移→风速系数及谱/风/CNR）放在 DAQCollector 之前，DAQCollector 直接继承 std::vector<DAQChannel>；型号只给通道规格并整理功率谱，收齐末包调用 complete()，由族基在收包线程按通道串行做标准处理后才判齐。主线程消费：按通道发 spectrumReady/radialReady/profileReady，族模板用 Boost circular_buffer 存最近 4 帧，同步位为真时逐通道反演风廓线（同一距离轴、均已换算风速才反演）。写盘只由 AcqSaver 的帧与风廓线两个函数负责：每帧 `<会话>/<帧时间>.json`、风廓线 `<会话>/profile_<同步时间>.json`，英文键、6 位有效数字、缺测 null；官邸不参与写出。DAQ 的 device() 返回 DeviceBase&（不用协变：MSVC 对结构体模板实参报 C2062）。请求仍是只读原型，第二步改为参数请求见待办。

2026-11-09 用户定（云台瘦身）：删除 GMB 的 collectorFor 与只读原型。GMBMoveParameters（目标位形、停稳、可选速度）放在 GMBCollector.h，充当原轻量 Collector 的请求职责；官邸 paramsFor(target, hold, speeds) 做型号校验与量化，任务协程发令前对全部波束调用，任一为空即拒绝启动；手动 issueGoTo 同样收参数并复用该判据。族口 begin(参数, done, lock) 由型号 makeMoveCollector 直接造完整、可写的具体 Collector，经 Device 新 start 重载装入，不再 dynamic_cast，启动不 makeSelf；看门狗重试仍 makeSelf。RunOrder 拆为 request 与 result：请求保留到等待器销毁，结果只由完成回调填入，析构只对结果为空的项撤单、不再询问 settled。本条取代 10-20“协程经 collectorFor 生成 Collector、生成与提交分开”与 10-25“提交时把原型移出账本、析构检查 settled”。DAQ 仍走只读原型与旧 start 重载，同样改造列入待办。

2026-11-09 用户定：云台族基 GMBDeviceBase 是纯 C++ 旁支，不得继承 QObject（Qt 不支持多个 QObject 基类）。`GMBDevice<HandleT, CollectorT>` 同时继承 Device 与族基；末端官邸直接继承它，唯一 QObject 来自 Handle，不再有中间 Core 或 `device_` 指针。族基保留纯虚 `device()` 供编排取 DeviceBase，模板层协变返回自身 Device 基类；mountingChanged/anglesReady 与 lockChanged 同为纯虚契约，由各官邸显式以 Q_SIGNALS 覆写，并各自声明 displayName/subtitle/isOpen/holder/mounting/slipRing 属性，不用宏。QML 中云台以 QtObject 持有，任务与虚拟卡接收 QObject* 并交叉转换验族；删除 `device` 自引用属性和 `device.device`。末端析构首句的预析构只走 Device 链。QObject::destroyed 触发时云台族基子对象已析构，回调只能比较指针；运行借用由预析构的锁铃先行收回。DAQ 族本轮不变，见待办。

2026-11-17 澄清（用户定）：PcapHandle 在 MAC 未知时先暂存载荷，再返回本次 ARP 探测的实际发送结果。探测发送成功不表示 UDP 已发出；探测发送失败返回 false，不撤销已暂存载荷，后续有效应答仍可补发。这限定了下方历史记录中“暂存期间 send 仍返回成功”的口径，生产实现、队列顺序和容量、重连及关闭均不改变。

2026-11-09 用户定：PcapHandle 在 MAC 未知时把待发报文存入容量 32 的 boost::circular_buffer<QByteArray>，满后覆盖最旧一条，ARP 学习后从旧到新补发；暂存期间 send 仍返回成功，因为没有 ARP 应答不代表设备断开，上层把失败当作断开信号。发送间隔不归网口 Handle（温控串口节奏在其 SerialHandle 与板端桥接）。激光断开前关光改由 LaserDeviceT 在 C++ 中直连 AboutToRelease 执行，取代下文 11-02 裁定中“激光 QML 尝试关光”的落点，页面只停表。start 在线替换保持 11-04 裁定：持锁方通过 canEngage 即可直接丢弃旧请求，不通知旧回调；以后有需求再考虑 REJECT/DROP 标志（见待办）。

2026-11-04 用户定：不为幂等函数添加重复的幂等判断。releaseLock 只验锁，空槽行为由 dropLock 统一处理；权限检查不属于重复幂等判断，必须保留。

2026-11-04 用户定：设备 displayName/subtitle 由 DeviceBase 构造传入并保存为 public const QString，不再使用虚 getter 或模板层重复成员。设备占用统一为 optional<QString> holder()；Qt 属性边界转换为无效 QVariant 或字符串，QML 必须按值是否存在判断，不按空字符串判断。名称 Q_PROPERTY 使用 MEMBER CONSTANT，不新增缓存；任务名称接口本轮不改。

2026-11-03 用户定：分仓后各构建模块的公开文件直接放在自己的 include 根目录，不再用 Device/Base、Algorithm、UI/Chart 或仓库名重复嵌套。真正独立的可选模块保留模块边界，QML 控件的实际分类目录不因本次 include 整理而合并；重名公开头采用明确文件名，不增加转发头或多余搜索路径。

2026-11-03 用户定：仿真 Handle、内部协议和对应测试分别归 SimGimbalDevice / SimCardDevice；运动模型随虚拟云台迁移。HandleCore 只保留 Core、Serial、Pcap；各官邸 handle/ 可仅依赖 Qt Core 独立构建，完整官邸自动包含，不加运行时转发或配置状态。主程序及无界面验证改从官邸取得目标，运行、重连、取消和关闭保持。本轮只本地提交，不推送。

2026-11-03 用户定：删除 Handle 的 Sink 与全局 DataCallback 类型别名，使用处直接声明 std::function 的参数与返回类型；不新增替代别名，内部回调的持有、借用和关闭契约保持。

2026-11-03 用户定：收发裁决自身为 QByteArray，保留原动作及 RX 时刻；不保留 payload 成员。删除 HandleParameters concept 与 ParamType/ConnType 同义别名，具体实现直接写实际类型，通用 Device/Bridge 入口按实参推导，参数有效性由实际 start 使用处编译检查。HandleLike 保留公开继承约束，不依赖别名；不改变连接、收发、重试和取消策略。

2026-11-03 用户定：Handle 上传改为纯虚 `onData(const QByteArray &, RxTime)`。`Device<HandleT, CollectorT>` 同时继承具体 Handle 和纯 C++ DeviceBase，直接重写上传；删除 Handle 的上传回调参数/成员与 Device 的 handle_、makeDispatch。唯一 QObject 来自 Handle，具体 Core 末端以信号实现 lockChanged 并提供原只读属性；族层和官邸仍组合拥有 Core，onStream/onConsume 仍是原业务回调。本轮不改协议、收包线程、CAS、重试、取消或消费次序。

末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。

## 双入口官邸与独立仿真应用

2026-10-27 用户定：两个虚拟设备和三个采集任务仓库同时提供全功能/simonly QML 官邸，共用同一个具体 C++ 实现。新建独立公开应用 LiDAR_DataACQ-simonly，固定引用公共库与五官邸，不再派生主程序分支。仿真页固定设备，取消单卡试采、设备选择、保存开关和目录选择；保留累积/停稳、全部风场和历史采样，任务始终保存当前目录。JSON、CLI、设备就绪后启动及 Ctrl+C/SIGTERM 取消归新应用。全功能主程序只更新六项固定依赖，仍装配原页面；旧 sim-ui 和既有 Docker 交付不变。

具体接口与版本见 [模块说明](../../modules/README.md)，验证见维护操作。


## 官邸发布与接入（2026-10-26 用户定）

九个具体官邸已分别公开发布（MIT，2026 周涛 / ZHOU TAO）：六个设备仓库提供七种设备，国耀一仓两型号；三个任务仓库各持自己的计划和独立协程。主程序以远端固定完整提交接入，include/ 只保留 Workbench 启动与静态装配，不保存官邸源码副本。各仓拥有具体类型登记、QML 页面与独立构建/验证入口。共享网口表单转入 TaskCore 可选配套；Pcap 的 Qt 信号实现由 HandleCore 唯一编译，SimGimbal 的由 SimGimbalDevice 唯一编译。运行、重试、取消与保存策略不变，sim-ui/Docker 未动。现行仓库、版本和维护入口见 [模块说明](../../modules/README.md)。

## 官邸分仓前的接口收尾（2026-10-26 用户定）

- 每个具体后端保留 final，通过自身 `qmlAttachedProperties(owner)` 由 Qt 附加对象机制按页面创建并缓存。QML 官邸持有精确类型只读引用，QObject parent 为页面；没有中央工厂、全局设备名单或额外所有权缓存。设备页面仅借出只读 GMBFamily / DAQFamily 的 `family` 引用供接入，不要求使用者认识具体页面类型。
- 任务官邸独持累积时间、停稳、运动速度、世界角与保存设置，启动时固定快照，经族基 collectorFor 创建只读请求。任务不读取设备页设置、不计算所有卡的输入范围交集，也不在 C++ 缓存表单。参考任务输入为累积 1..3600 s、两轴任务速度 0.1..360 °/s（默认 10）；型号仍负责既有协议检查、量化或钳制，不携速度的定位协议不使用该参数。
- TaskBase 登记族对象身份；撤单走锁/完成链，QObject 销毁通知移除登记，不保留设备页面映射；预览通过族的只读 withinTravel 与 mounting 查询，绝不创建 Collector。三个具体计划页、运行协程及本轮锁/取消/消费链保持独立。
- TaskCore 的核心仍只需 Qt Core。AcqSaver 作为 DAQ 附加目标 Lidar::DAQSaving；TaskBase 作为 Lidar::TaskSupport；共用设置、运行控制、预览与族专用面板作为 Lidar::TaskUI。附加目标默认关闭，是可选参考实现，不要求其他任务官邸继承。保存路径、格式、独立线程与不排空策略保持。
- 设备 QML 直接继承 UICore 的 ModulePage，按需使用族控件，不再强制 DeviceModule/GMBModule/DAQModule 层级。UICore 的 WorkbenchWindow 只接收两组 ModulePage 列表；应用 Workbench.qml 静态声明七设备、三任务并传入族引用，不再使用 QMLDeviceHub。切页仍常驻，布局尺寸和末尾日志保持。
- 虚拟卡参数归 SimCardConfig，自持 450×200、60 m 门距、频点斜率 1 和计数上限 65535，不依赖国耀类型。角度历史仍在图表内；官邸约定 worldHistory 方法，经后端的直接 QML parent 在主线程取数，后台仅处理快照，无阻塞取数或额外图窗指针。
- 国耀已由一个 LidarQDevice 仓库输出 450×200、640×128 两个不同设备类型，共用协议与模板；其余设备和三个任务各自分仓，具体类型注册和创建随各官邸发布。应用只固定版本、装配与集成验证。


这些是从历史裁定提炼出的维护规则，不是对旧笔记的逐字迁移。2026-10-17 对照 master `8fe18e7` 核查；标为“现状差异”的内容没有新增裁定。

## 决策与表达

用户决定业务含义和设计取舍。接手者应先理解现有机制，再提出具体问题；不要将旧助手的建议、估时或研究结论升级为用户决定。不要为了更符合个人风格重开已决定的路线。

沟通、提交说明用中文。解释先说行为与原因，再说必要的实现细节。注释不记改名史，不重复常量数字，不留下已废弃的备选方案。需要追溯时用提交记录和证据索引。

## 抽象与对象

2026-10-26 公共模块边界已按用户裁定落地并分别公开发布，见 [模块说明](../../modules/README.md)。五个新库采用 MIT，版权为 2026 周涛（ZHOU TAO）；应用使用远端固定完整提交，不保留源码副本。各库修改须在其仓库验证、提交并经授权推送，再更新应用固定版本。模块归属不改变运行时所有权：族基定义能力，官邸实例维护状态；三个任务官邸已分别公开分仓。Algorithm 不包含 QML/Device 头，标准时间值的界面适配由消费侧提供；线程、取消与保存退出政策保持。下文带日期的旧路径/单模块说明保留其历史依据，现行路径与构建目标以模块说明为准。



- 2026-10-24 用户定：HandleCore 采用 MIT 并公开发布至 Lateef-ZHOU/HandleCore。可选模块默认关闭，消费项目各构建入口按需启用，公共 FetchContent 文件默认使用 HTTPS 远端并固定完整提交，不暗开串口。发布与依赖接入不改运行逻辑；新版本先验证并获准推送，再更新消费端版本，后续推送仍需用户指示。
- 抽象为当前真实调用者服务。先确定责任和不变量，再选择继承、模板或组合；不预留无人调用的接口、不为假想新设备增设通用层。
- 旧笔记“基类只作契约、不用 concept”已经过时。现码同时使用模板约束和设备族运行时多态；不能以旧口号删掉这些机制。
- 配置常量跟随型号或业务域，使用方同域直读；跨族边界才交必要参数。不要恢复已删除的全局 `AppConfig` 或只转交调用的中间包装。
- 对象的身份、可赋值性、寿命和存储位置分别判断。QByteArray / QVector 等具有隐式共享的值对象仍然按值使用；不能仅为“省拷贝”再套指针。
- 特殊成员遵守既有两类口径：可赋值的值类尽量用编译器默认行为；具有固定身份、不可复制移动的对象明确关门，再按寿命需要处理析构。不手写无实际意义的赋值或复制逻辑。
- 2026-10-26 用户要求删除 `SoleOwner` 封装。等待器的 Cell/Orders 以私有 const shared_ptr 持有，外部回调显式捕获 weak_ptr，执行时仅局部提升；不公开强份额或改用裸指针捕获。等待器自身仍禁止复制、移动；const 只固定指针，长期不外借强份额由封装及调用点审查保证。Collector 与锁继续按原契约共享，不将它们改成弱持有。
- 接口接收的是共享份额就传份额本身，到真正使用处再判空、取对象；避免仅为转交而解引用。这个规则不禁止实际 API 调用所需的 `.get()`。

## 封装与生命周期

2026-10-26 用户定：GMB/DAQ 族改为组合持有 Device。GMBDeviceBase 继承 QObject，DAQDeviceBase 继承 QThread，只有官邸实现处理线程 run。Device 独持 onStream/onConsume 回调，删除 onCompleted 虚转发；完成帧仍在主线程先提交消费、再通知等待器。DAQWorker、各型号 QObject worker、sink_、独立 QThread 成员和 moveToThread 全部删除。

每个 DAQ run 在工作线程创建局部 QObject 锚点及唯一的型号处理 lambda，排队消息只携只读 Collector 份额，不复制有状态的 lambda。风廓线环及写位置随该闭包在线程内构造、使用和销毁；闭包对官邸只发结果信号，不访问其主线程业务成员。QML 在主线程接收，跨线程 C++ 使用者也必须指定接收上下文。启动用一次 QSemaphore 交接，回调安装后才允许首帧提交，不维护运行/关闭状态位。

末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。

族层的 device 属性借出既有 DeviceBase 机制面，无状态缓存和逐方法转发。QML 状态、名称、日志从 backend.device 读取；安装姿态、信号、型号规格与 objectName 仍归官邸。任务文件名及虚拟卡采样源标识取族对象 objectName，历史查询取族对象的 QML parent。锁、CAS、重试、取消、已完成帧保留和退出不排空政策均保持；资源阶段以本节 2026-11-02 裁定为准。makeOnStream/makeProcessor 等回调工厂不再强制类外定义。


2026-10-25 用户定：GMB 族基与模板层 collectorFor 同为 const，保留型号的 const makeMoveCollector 虚接口；型号负责行程检查及协议组装，族入口只交出只读原型，不启动设备。const 不增加跨线程调用保证。安装标定归属、收包按值投递 RxTime/位形及预析构链保持，不增加状态或转发层。

2026-10-25 用户定：DAQ 模板层直接调用 CollectorT::createPrototype，collectorFor 为 const；只读原型、启动快照和单卡测试会话目录名保持。处理器所有权与线程形制按上方 2026-10-26 裁定执行。

2026-10-25 用户定：RunAwaiter 的完成回调只回填本轮成功成品，allCompleted 仅检查每项非空，不重复调用 settled；该前提依赖原型在提交时移出和完成通知排队到主线程。析构仍需检查空项/settled，因为部分拒收后的账本可能含未提交原型，不能一并简化。HeldLock 的临时份额以 move 交出，单设备构造直接 emplace 账本项，不经 initializer_list 复制；不新增状态、转发层或完成计数。等待器合并、成功结果账本复制和异常诊断继续暂缓。

2026-10-25 用户定：具体 Collector 的配置构造入口为 private，createPrototype 静态工厂返回 shared_ptr<const 自身>，原型不分配整帧数组；makeSelf() const 另造可写自身并备齐初始收集区。DAQ createPrototype / GMB makeMoveCollector / collectorFor 均交只读原型；Device 首启和重试仍调用 makeSelf，在发布给收包线程前完成数组分配与清零，完成后以 const 份额交给 onConsume 和等待器。只保留同一个具体类型，不加 Reserved/Unreserved 类型、角色标志或懒分配分支。工厂内部立即用 shared_ptr 接管 new 创建的对象，不为使用 make_shared 增加 friend、通行证类型或公开构造入口。函数体是否只读不可变配置、是否独立分配仍靠审查和验证，不能用 const 或 concept 代替证明。

2026-10-25 用户定：RunAwaiter 提交前必须将该项原型移出结果账本，仅完成回调能够填入本轮结果；不能用输入原型的 settled 冒充新请求的完成状态。原型只在构造至提交之间暂存，不留到等待期；账本保留设备对应关系，未交付项为空并沿既有锁撤单，不新增启动标志或其他转发。promise_type::locked 的薄转发删除。用户确认首启 makeSelf 保留：输入 shared_ptr<const Collector> 不允许接收方写入，Device 必须另造独立可写收集区供收包线程使用；移动共享份额不改变此约束。等待器分层、成功结果复制和异常诊断不变。

2026-10-25 用户定：DeviceCoro 的成员协程按值接收 LockRequest；promise 构造接管帧内请求的名单与名称，协程体不再读取这些内容，不把签名改为借用调用者请求的引用。裸句柄构造仅供内部 promise 创建返回对象。AwaiterBase 保持提交结束后才登记续体和取消铃，接受请求后的完成通知须排队至主线程、晚于 await_suspend 返回；提交期间不泵事件，不支持 begin 内同步完成。拒收返回 false；已接受请求的取消可同步交空结果。正常取消仍要求协程体收到空结果后退出，持有者不得在帧正在执行的同步回调中销毁自身。await_resume 不重复清空已摘掉或从未登记的续体。等待器合并、结果账本复制和异常诊断暂不调整，不新增状态或转发层。

2026-10-25 用户定：Device.start 在既有准入拒绝点记录失败：缺少 Collector、canEngage 不通过、已有运行请求，仍按原顺序判定并返回 false；canEngage 失败统一表示未连接或占用不符，不另读连接状态分选文案。实际发送失败由 Handle 报告，Device 不追加同一次发送的失败日志。不新增状态、错误传递层或日志中继，日志源接口和 connectionChanged 策略保持。

makeSelf 的实现必须只读取不可变配置，不访问 worker 正在写入的收集区；正常返回必须交出非空、独立的新对象及初始收集区，不能返回原对象或用空份额报告失败。DoneFn 收到空结果表示取消/失败，与工厂返回值契约不同。const 允许读取对象的其他字段，不能证明上述并发安全；CollectorLike 对工厂仅检查 const 对象上的可调用性及精确返回类型，不能证明非空、独立性或函数体。实现须靠审查，注释不得将这些纪律写成语言或 concept 自动保证。

2026-10-25 用户定：DeviceLock 以对象身份作为令牌，禁止对象复制、移动及赋值，允许共享其 shared_ptr 份额；ring 的局部回调副本用于同步恢复协程期间保活，不删除。CollectorLike 通过成员指针类型检查 feed 的声明来源，要求具体 Collector 沿用 Collector<Feed> 的入口，不以同名声明或重载绕过完成检查。型号仍实现 onFeed/settled；不新增完成状态、调用转发或验锁层。删除特殊成员不限制对象位于堆或栈，生产共享所有权与语言约束须分开表述。

2026-10-25 用户定：DeviceLock 的 arm/ring 均在主线程调用，ring 同步执行回调，const 不提供线程安全。安装者负责依赖寿命或安全失效、同步重入和重复触发，不向撤单/析构路径抛异常；现有 AwaiterBase 通过弱引用观测 Cell，不能把这一实现保证推广到任意 std::function。RunAwaiter 析构须同时接住空 Collector 与未完成 Collector，统一通过现有族 stop 出示原锁撤单，不新增状态、锁、线程转发或第二条收尾路径。

Device 的 open(params)、start、send、stop 是组合所有者使用的 C++ 机制入口，不注册为 Qt 槽或 QML 命令。官邸公开型号命令，族基公开 begin/stop；不增加逐方法转发层。

设备状态文案归 CollectionTab，C++ 不提供 status() 或文案属性。DeviceBase 的只读 isOpen 与 optional<std::string> holder 直接取 Handle 和锁，holder 无值为空闲、有值为占用（允许空名称），QML 官邸借出只读机制引用供标签在资源完成阶段回读。占用优先显示持有者，其次按连接显示空闲/未连接；不新增状态缓存，空闲不是 run_ 判据。连接和锁阶段、任务排队收尾见下文 2026-11-02 裁定。

2026-10-25 用户重申：占用者名称 holder 属于 DeviceLock，随锁构造、随锁销毁，只读且不另设改名入口。DeviceBase 仅持有锁的共享份额，从锁读取名称；不得再以设备侧缓存或 tryLock 的独立名称参数制造需要同步维护的第二份状态。创建参数不等于运行状态，设备的 const 锁份额不妨碍构造时初始化名称。

不使用 `friend`。基类可变数据通常私有，protected 数据原则上只放 const；protected 成员函数不在这条禁令内。需要派生类提供行为时通过明确的契约，不开放一组可随便改写的状态。

已有明确例外：`QuickChartItem` 的两根轴；`DAQCollector` 的帧时刻，均由代码注释说明。2026-10-18 解析前移后，谱数组由具体 Collector 私有保存，族基的字节缓冲例外已删除。绘图库的时间锚、悬停方向/轴侧及具体折线点列也已私有化，SeriesChart 仅通过只读契约绘制。

不把“契约清楚”机械理解为所有虚函数都必须纯虚。`Collector::buildStop` 的空默认实现有实际用途；必须由派生类提供的行为不能用默认空体掩盖漏写，Device 的流回调必须显式传入，`GMBDevice::decodeStream` 保持纯虚；设备须遵守下述提前关停协议。析构访问级别和是否虚析构按实际销毁路径判断，不能仅因为目前使用 shared_ptr 就忽略裸删除边界。

2026-10-18 用户定：析构清理路径不调用非 final 的业务虚函数，包含经普通成员函数间接调用；final 例外仍须保证目标实现及其依赖存活，不作为并发回调安全的豁免。该约束不禁止虚析构函数本身。清理在末端析构首句进入内部预析构链，派生状态仍未拆除；不把纯虚改成默认空体当作生命周期修复。成员按依赖顺序声明，但基类持有的线程若会回调派生类，必须另行保证回调退出先于派生状态清理，不能只依赖基类成员的逆序析构。

异步回调要同时证明对象还活着、结果仍属于这一轮、完成只发生一次。QObject 自身状态优先成员函数连接并指定 receiver；跨对象装配可用有上下文的 lambda。不要用一句“lambda 不安全”替代寿命分析。

2026-10-25 用户定：只用于交给下游的固定派发回调，不先存为本层数据成员再复制。用返回 lambda 的工厂现场构造，交接收方独持；没有循环依赖时可以类内定义；不另加逐次调用的业务转发。一次性交出的回调可 move，仍有其他消费者或承担重入保活的份额不能移空。动态取消铃、完成回调、排队消息与连接快照按各自寿命持有，不把这项整理推广为删除所有 std::function 成员。

2026-11-02 用户定：HandleCore 定义 ResourcePhase（AboutToAcquire、Acquired、AboutToRelease、Released）。连接和锁分别使用 connectionChanged(phase)、lockChanged(phase)。Handle 主动 stop 在所属线程促断前同步发 AboutToRelease，Device 撤单/释锁、激光 QML 尝试关光并停表；其余连接阶段来自 worker，完成阶段回读事实。每次重连也发 Acquired/Released，但不发 AboutToRelease，重连策略与任务保留不变。锁只在实际变化后通知 Acquired/Released。删除 DeviceBase.statusChanged 和 finished 状态中转，三个只读属性不另设缓存；QML 官邸借出 deviceState 供标签回读。任务只由自身独立协程退出排队通知收尾，不依赖设备状态。同步收尾槽不得重入启停、销毁对象或泵事件，自动重连的 Released 不用于撤单。

2026-10-18 用户要求继续收紧跨线程清理约束：清理被外部执行流访问的状态前，先停止或撤销访问源，并确认在途访问已经退出；持有回调执行者的所有权不能替代这一等待。回调依赖的对象及状态须覆盖完整调用期；若回调在提供者销毁后仍可调用，应证明它只访问独立保活的数据或能安全失效。预析构协议仍须满足这条约束，Qt 自动断连也不等于等待正在执行的调用。现有回调清单、共同所有者安排的寿命顺序以及尚未封闭的边界见待办中的回调生命周期核查。

预析构只作为析构内部清理链，不提供对象继续使用的中间阶段。末端 final 析构首句调用私有 PreDestruction，父层实现为 protected。关停按实际线程访问决定：先停源，再清本层，最后接续父层；不增加状态或重复保险。末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。

2026-10-24 用户定：每个线程源提供唯一的同步关闭入口，内部负责必要的调用约束、唤醒、停止和等待；被访问的对象在清理本层状态前直接调用源，不另包关闭薄转发。Handle.stop 负责收包线程，统一限制在所属线程调用并禁止自等待；connBreak 可能清理主线程定时器，不承诺任意线程可调。DAQ 本身是处理线程源，stopWorker 负责 quit/wait；收包回调不访问 DAQ 本层成员，不因此在 DAQ 提前重复停 Handle。各层按实际访问源逐一等待，不把这一规则扩展为所有父层线程一律提前停止。

2026-10-24 用户定：撤单始终尝试发送 Collector 的停机命令，Handle 负责连接/发送检查及失败日志；失败后仍须以空结果完成本地撤销。Device.send 保留 canEngage，只记录统一的准入拒绝，不再用 isOpen 分选文案，也不重复记录 Handle 的发送失败；空命令表仍为零发送。界面状态读口、锁和预析构顺序保持。

2026-10-24 用户定：HandleBase、独立构建与测试迁入本地 HandleCore 仓库，应用通过一处 FetchContent 声明固定提交；不保留生产头或测试副本，不自行发布远端。Handle 按传输与协议供 Windows 和 Linux 上层复用，不按部署平台区分子类；仅实际系统 API 差异允许平台适配。通用串口已迁入，具体 Pelco-D 与虚拟采集卡仍留应用。RxTime 直接 using 标准库类型，Qt/QML 登记归应用，不增加包装。首次连接、重连、同步关闭及裁决接口保持；不把同步打开可能不返回的通用假设列为缺陷。ARM 服务启动次序归部署，重连后的业务配置恢复归子类或上层桥接器。

2026-10-24 用户定：串口继续分通用收发与具体协议两层。通用 SerialHandle 的 onRX/onTX 保持纯虚，PelcoDHandle 及成帧器负责 Pelco-D 适配和状态；成帧器按值随连接保存，一次进料同步交完完整帧，不等下次读取。协议状态与细节不进入通用库；HandleBase 的重连、停止和单帧裁决保持。

`DeviceLifecycleLayer<T, Member>` 检查公开继承、虚且 noexcept 的可访问析构，以及本层自己的无参 `void PreDestruction() noexcept`；`FinalDevice` 再检查 final、非抽象。各层在类内用 `decltype(&本层::PreDestruction)` 交入实际成员指针类型，不为检查开放函数。继承实现或 using 引入仍带父类类型，不能冒充本层声明。检查声明不等于检查函数体：析构首句调用、先 wait 后清理和父层接续仍是审查项，concept 也不会自动扫描未接入检查的新类型。

QML 官邸拥有 final 业务对象，任务只登记族引用。运行借用由关闭时的锁和完成链收尾，QObject 销毁通知删除登记；不依赖兄弟页面析构顺序。官邸销毁 Core 期间自身回调依赖仍在；构造期间不得启动收包。外部仅正常析构，不开放预析构。

2026-10-18 后续用户定：退出收尾只保证生命周期安全，接受积压完成帧/worker 工作丢弃及进程结束时独立保存中断。保留现有同步预析构及在途执行源的 stop/quit/wait，不新增全局任务禁入、完成帧队列、队列排空、保存线程管理或退出结果汇报；这些不再作为必须补齐的功能。只有查明实际资源依赖错误时才提出针对性改动。普通取消/整组失败的已完成帧保留语义不变，现有写入检查与诊断日志不删除。

2026-10-23 用户定：虚拟卡主线程接命令并固定累积窗口，QTimer 到点同步取角度/风场历史，后台只处理已持有的输入。不要加入 BlockingQueuedConnection 或超时等待封装。缺历史静默不产帧，沿既有看门狗重试。GMB 不存最新世界角或图窗指针，QML 图表独持角度历史。到点取数由虚拟卡后端同步调用自己的 QML 官邸，再经所选云台官邸读取图窗；不向 C++ 反向登记图表。后端的直接 QObject parent 是所属官邸，查询只使用现有所有权关系，不另存 QML 对象或查询回调。取数与图表销毁同线程，后台不捕获图表。每次虚拟采集请求号随命令与结果传递，重试创建新号，取消/重试旧结果不能喂新斗。停止撤主线程定时器后等待后台；不新增预析构状态或退出排空。

## 设备、设置与界面

2026-10-23 用户定：任务的设备选择、累积时间、停稳等待、保存开关和目录 URL 只由各自 QML 官邸持有；业务分区编辑同一份草稿，运行按钮统一调用官邸 start。官邸一次交入所选设备身份、世界角、时间、保存参数及运动参数，C++ 校验登记身份、重复选择、停稳范围与保存 URL，转换为设备族引用、chrono 和 optional<QDir> 后按值进入现有协程。设备登记保留，撤单走锁/完成链，销毁通知只移除登记；登记只存身份映射，不存选中状态，QML 候选及选择使用 GMBModule/DAQModule 的类型化引用，销毁时自动失效，退场通知再移除空项并清理选择。累积输入范围仍取全部已登记卡的交集，与是否勾选无关；实际值由 Collector 按协议钳制。预览直接取 QML 所选云台，删除 C++ 选择回读、表单属性/成员/通知及旧选择槽。三个计划页、唯一 plan、独立协程与排队收尾不变。设置日志归 QML，运行失败仍由实际检查层报告。

2026-10-24 用户定：Pcap 收发与 ARP/UDP 协议归独立库可选模块，表单默认值、下标与校验归应用 PcapForm。保留一个 pcap_t，worker 接收，所有实际发送归所属主线程；应答队列自持字节、仅弱持原连接，旧连接失效则丢弃。单句柄并发为已接受的使用假设，不增加第二个句柄。要求 libpcap >= 1.10.0，Windows 按实际 Npcap 内 libpcap 版本判定；VLAN 等扩展暂缓，重连、同步关闭和裁决接口不变。

2026-10-28 用户定：国实和国耀的网络参数属于固定型号配置，连接 UI 只选网卡，open(interfaceIndex) 在 C++ 构造完整参数；国实沿用已定值，国耀两规格使用 192.168.1.102:57568 → 192.168.1.10:57568 和 00:11:22:33:44:55。铭辰同样只选网卡，设备 192.168.6.6:2000、本机 192.168.6.10:1000 固定在 C++，不指定设备 MAC，继续 ARP。网络摘要统一为“设备端点 ↔ 本机端点”，不显示 MAC；串口摘要统一显示波特率、数据位、停止位、校验与流控，由实际固定构参生成，QML 不维护可编辑副本。PcapForm 的同源枚举、校验，Handle 的连接/重连快照及 ARP 学习态保持，不新增状态或转发层。

2026-10-23 用户定：虚拟云台速度设置仅由 SimGimbalModule 持有，连接和调速显式传完整两轴值，控制分区占用时拒改、发送失败不写入新值，成功设置日志归 QML。C++ 保留有限值检查、范围钳制、量化和协议组装，删除旧设置属性、成员和通知；GimbalMotion 在工作线程保留生效限速。连接异步完成时由官邸按最新 QML 值对齐一次，失败则关闭该连接，避免电机以旧初值继续运行；不新增待同步状态或设置副本。Handle 必须先登记连接，再发首连通知，订阅者才能可靠发令。速度不进入定位指令、任务快照或 Collector，三个独立协程、重试与消费链保持。连接参数的初值快照不随调速回写，速度仍不参与同参重连判断；共享网口设置按本节新裁定迁移。

2026-10-23 用户定：铭辰速度设置仅由 McztModule 持有，范围/步距/默认值随创建参数交入；控件提交时按 isLocked 拒改并保留旧值，不禁用控件。手动命令显式传值，任务启动从已选 QML 官邸取得一次运动参数，QML/C++ 边界转换后按值进入协程并交 collectorFor。GMBMoveParameters 只含可选的一组两轴角速度；铭辰定位必须提供，视强定位和虚拟云台现有定位协议交空参数。运行中不回读 QML、不缓存后端设置；Collector 保留成帧指令，重试不重新取设置。C++ 检查有限值并量化/钳制，预览仅复用角度判据。三个协程、begin 验型、取消和消费链保持；虚拟云台速度随后按上条迁移，共享网口设置按本节新裁定迁移。

2026-10-28 用户定：视强串口规格固定为 SqafConfig 的 9600/8N1/无流控，QML 只选择端口，open 只收端口下标；不再提供波特率、数据位、停止位或校验位编辑。两个点动速度与预置位编号仍由 QML 独持，发令时显式传入，协议校验、任务 Collector 和解析不变。激光器固定 115200/8N1/无流控，并删除串口刷新按钮。

2026-10-23 用户定：QML 主动调用的命令使用动作名，不冠 on；on 保留给事件回调和内部虚函数钩子，onConsume 仍是完成帧通知。视强、虚拟云台、虚拟卡统一 open/close；模板父层不能直接由 QML 调用时，末端保留同名 Qt 槽并限定父层调用。虚拟卡 open 直接持连接实现，换云台复用它，不另设转发函数。四台网口随后统一由 QML 显式调用 open/close，构参留在 C++，不保留请求信号中转。协议组装、校验、发送与既有日志行为保持，不因函数短而把这些职责推给 QML。

2026-10-23 用户定：单卡取消统一公开为 cancelTest()，直接 reset 自有协程，空槽本身安全，不再用 stopTest 或 done 判断包一层。停止按钮和预析构共用该逻辑；按钮成功日志由 QML 发送，启动入口同样统一为 startTest(accumSec, save, folder)，末端只保留 Qt 元对象必需的同名槽适配，并显式限定父层调用，避免同名递归；不保留旧 onTestStart 别名。

2026-10-23 用户定：删除 DAQ 族 prepare、accumMin/accumMax 与 connectConsumer。累积范围由具体官邸按固定参数值交 QML；任务 QML 对已登记卡的范围取交集，不再向 C++ 族接口反查。实际累积时间由各型号 Collector 钳制，国耀随 buildStart 下发参数，国实固定启动命令不变。onConsume 的当前回调接入及线程内闭包见本节 2026-10-26 裁定。单卡累积时间、目录 url 与保存开关统一由 DAQModule.qml 持有，DAQControl 只编辑官邸这份状态并记录设置日志。启动时显式传入全部参数，C++ 仅在实际保存边界校验 URL 并转换 QDir，协程按值持有本轮快照；国耀手动下发统一为 sendParams(accumSec)，显式传秒数；末端同名 Qt 槽调用父层，仍复用原协议钳制与发送路径，不保留旧 onSendParams 别名。范围、默认值和初始目录只作为创建值提供，不回存 C++。任务设置随后按本节最新裁定迁入各自 QML 官邸。虚拟卡不再提供独立采前 prepare，到点按完整窗口查历史，缺失仍静默不产帧。

2026-10-23 用户定：设备由各自 QML 官邸拥有，QMLDeviceHub 管理模块清单；无状态工厂只负责创建 final C++ 子对象，不再充当 C++ Hub。顶层只见页面、名称与状态，不能通过公开属性取得内部 backend 或含设备指针的参数包。任务选取、整项任务发起经过 QML 官邸；协程内部仍直接使用设备族和 Collector/begin，不把每次提交再绕回 QML。预览也通过 QML 云台接口，安装姿态通知仍携完整值。QObject 反射不构成安全隔离，此约束针对生产源码和公开接口。

2026-10-23 用户定：QML 与 C++ 各自分层，仅在具体官邸处连接。ModulePage 统一持有左侧 TabPane、右侧收缩栏与末尾日志，接收原生 list<Page> / list<Section> 实例，只调整可视父项，不改变 QObject 所有权；不认识业务字段或计划角色。DeviceModule 只定义设备身份，不强制图窗与连接内容；GMB/DAQ 族组织公共控制位置，具体内容允许留到官邸确定。TaskModule 提供设备选取、落盘、运行控制、每实例独立的设置与退场清理，required Section planPage 由三个官邸各自创建；预览和运行直接引用同一个计划对象。删除生产 QmlTemplate.js、viewTemplate/sectionTemplates 与 provider/consumer 装配；不保留备用入口。末端内部以只读精确类型属性拥有唯一 final C++ 后端，根属性不借出，工厂只处理 Qt 创建和 QObject 所有权。三个计划输入页及 C++ 独立协程保持。

布局保持设备 480/0、任务 560/12、侧栏 400 和分隔线 1；单个子页隐藏标签栏，多页显示标签，全部常驻。公共页只声明一次 logMessage，末端转交后端日志一次，时间和最近 50 条只归 LogSection。QML 没有 C++ protected，日志入口和内部后端的访问边界靠源码约定，不宣称反射隔离。原生静态装配要求依赖单向：型号控制/连接分区的 settings 借用表单对象，不再声明包含自身的具体 Module 类型，避免循环类型；七个后端的精确类型属性、工厂约束和 Hub 族类型检查保留。型号参数只作创建输入，表单只有一份可编辑状态。页面关闭沿既有 retiring 与预析构链释放后端；本轮不增加动态 Tab、关停状态或退出排空。

2026-10-23 用户定：云台行程范围归型号常量，官邸随定位/控制分区模板按值交入 QML，族层不重复持有范围、getter 或构造参数。族层只组织分区顺序。任务预览经只读 withinTravel(pan, tilt) 复用与协程造 Collector、官邸手动发令相同的型号判据，不造 Collector、不发令或记日志；生产 Collector 的请求仍在协程内，不向 QML 暴露工厂。输入框约束用于交互，不能替代创建 Collector 和发令前的检查；不为四个 double 增加保活对象。

2026-10-20 用户定：调用链在发现失败的那一层记录具体原因并立即返回失败，上层只传递结果；成功不在中间层记操作日志，只由最终调用者记录。云台手动定位的世界角编排移入 QML：使用安装姿态值的 gimbalAngles 换算，再调用 bool issueGoTo，成功后记录原始世界角和换算结果。删除 goWorld/goGimbal 及 onGoWorld/onGoGimbal 包装和定位链的 what 文案参数。共用发送路径的停止、方向点动、扇扫及查询等手动命令也按 bool 结果由各自 QML 记录成功，不增加静默开关或第二条发送路径。

2026-10-20 用户定：安装标定由 QML 直接调用 setMounting，根据返回值只记录成功操作；拒绝原因由实际 setMounting 写口发出，QML 不重复报错。删除 applyMounting/onApplyMounting 业务中转；具体云台只保留 Qt 调用所需的三角参数到 WorldModel 转换，验锁、整体写入与通知发射留在族基。安装姿态每次成功写入后只发一次 mountingChanged(const WorldModel &)，拒绝时不发；GMBDeviceBase 声明 protected 纯虚函数，模板继承契约，三个官邸在 Q_SIGNALS 中 override，由 moc 提供实现。标定输入与计划预览直接消费载荷，不在收到通知后回读设备。初始标定通过完整 mounting 属性读取，删除三个 mount* 标量读口；2026-10-21 用户定：WorldModelQml 的值类型登记、只读角度和 gimbalAngles 换算与模型一起放入 GimbalModel.h，不再独立成文件；该头直接依赖 Qt Qml，调用方构建配置随之对齐，不增加数据状态或设备转发。删除 DeviceBase 的通用 taskSettingChanged，速度只发各自的属性通知，不触发无关预览重算。

同日收紧：DAQ/GMB 的 begin 在验型后直接 std::move(done) 交给 start，不手写只转交参数的 lambda。DoneFn 已按值接收，无需为它再引入转发引用模板；具体结果到族基份额的转换由 std::function 的可调用签名适配和 shared_ptr 隐式上转完成，不宣称消除了内部类型擦除。

2026-10-20 用户定并已实施：任务与设备同构为族基 TaskBase 和 FixedTask / CycleTask / SnakeTask 三个官邸。C++ 族基负责设备登记、启动校验、运行控制、协程持有、进度和日志；选择与落盘草稿归 QML 官邸；官邸提供持波束参数/预览的 QML 页面及各自 C++ 编排，并向顶层交主区/计划区 QML。旧 C++ TaskPage 与 AcqTask 已删除，Workbench 只装配。三个常驻页面各有设置、运行和日志，设备锁处理占用冲突。具体任务析构首句取消协程，保证先于派生状态与借用设备销毁；不增加关停状态。顶部布局和设备标签保持已定效果。

同日后续用户定：计划输入页跟随具体官邸放在 Fixed、Cycle、Snake 目录，环形与蛇形各写一份。当前波束字段相同不作为提取共享页面层的理由，不恢复 FourBeamTaskPlan。停稳等待、累积时间与设置生效提示归公共运行控制区；删除 TaskTimingFields，不为共同时间参数增加波束计划契约或页面层。按 10-21 明确的业务边界，该分区现由 Task/TaskRunSection.qml 提供，现由继承的 ModulePage 装配。

同日后续用户定：落盘属于公共任务业务，曾合入当时仍归 Task 的 TaskPage，删除仅为缩短文件而抽出的 SaveSection.qml。10-21 用户进一步明确：TaskPage 迁到顶层后，业务不能跟着搬走；落盘现作为 TaskSaveSection.qml 由任务族提供，保存开关与目录按 10-23 裁定由 QML 官邸持有。此次拆分依据业务与装配边界，不是为缩短文件增加薄壳。

同日后续用户定：每个设备官邸分别提供主名称和副名称，需要区别设备的 UI 统一组合两者，云台和采集卡遵守同一规则。国实副名称在 UDP 后标明 HOM|CDL；顶部全部标签按最大自然宽度等宽排列，保留设备靠左、任务靠右及两端组名。不要为同名设备单独加特例，也不把拼接后的字符串维护成第三份设备名称。

2026-10-20 用户定：一种任务编排必须对应一种协程函数。定点、循环、蛇形分别由 FixedTask::run、CycleTask::run、SnakeTask::run 表达，TaskBase::start 通过虚接口进入所属类型的协程；不把不同编排合并为依靠首次、方向和当前位置标志推进的通用循环。蛇形在循环前先采 0，再循环 1→2→3→2→1→0，在 3 和 0 后触发风廓线计算并更新 sessionTime。共用同步操作或等待器工厂可以，移动/采集的 co_await 与同步边界须在各自协程中直接可见。现有锁、取消、onConsume 与 worker 分工保持。

2026-10-20 后续用户定：删除 BeamPlan/RunPlan，世界角输入由各官邸 QML 持有并触发预览重算，保持人工输入顺序，不排序。协程接收世界角，调用族基 gimbalOf/collectorFor，验完全部目标再发令。Collector 必须保留在协程请求与结果链中：等待器提交给族基 begin，模板实现验型后交 Device；完成后读取实际到达位形，再生成当次 DAQ 消费上下文。不得合并生成与提交、改为只返回 bool，或新增用途重复的 goWorld 工厂入口。QML 仅做转换预览，不生成运行 Collector。验锁只用 lockMatches 与 canEngage 两级，不为每个操作另造 canDoXXX 接口。

2026-10-20 后续用户定：DAQ 的生成接口统一叫 collectorFor，与 GMB 保持一致；删除旧 acquire 名称和调用。collectorFor 只生成原型，等待器通过 begin 提交启动，保持两步分离。2026-10-25 后续删除设备侧虚工厂，DAQ 模板直接调用具体 Collector 的 createPrototype，型号只负责 Collector 工厂本身。

2026-10-18 用户定并已实施：DAQ/GMB 的族入口 begin 负责一次类型检查，内部流水线保持具体 Collector，只有结果交回协程时上转；makeSelf 的精确返回类型由 concept 约束。DAQ 消费上下文在开采前写入 Collector，成功帧由主线程先发 onConsume 给 worker，再通知协程。普通取消/整组失败不撤回已完成帧，不能恢复任务逐卡回送消费或以当前锁是否仍有效决定旧帧是否处理。GMB 继续按回报流更新图表，不新增到位后的重复消费。细节与退出排空边界见技术说明、待办。

同日用户定：Handle 继续传 QByteArray，Collector 在进料时直接解析并保存 double；国实保留具名 HOM/CDL 双数组，国耀和虚拟卡为单数组。具体 constFrame() 只读交出完整帧，族基不提供统一谱读口。硬件元素不跨包，不为半元素加拼接缓存；worker 只读成品，负责拟合/反演、出图与保存。虚拟句柄的 quint16 量化与链路不随内部存储变更。

2026-10-18 用户澄清采集协议：国实一次发送结束后停发，缺包由看门狗发现并重新采集；国耀常发流已经通过功率谱 ID 区分帧。按这两种工作方式说明现有机制，不把国实无包序或无 abort 命令自动列为协议缺陷，也不把国耀帧间区分重新列为未完成事项。具体读包规则见技术说明“谱与风”。

同日后续用户定并已实施：新功率谱直接按小端 double 落盘，保留现有路径、行主序和无头格式；异步共享数组只读使用，删除 uint64 中转和隐式分离，检查建目录/打开/写入长度/flush。只负责新数据，不恢复旧格式读写兼容，旧文件将来按需转换；退出等待按上方最新裁定保留现状。新文件可保存小数和大值，有限/非负功率约束保持；硬件与模拟量化不随落盘变更。

- 型号设备对象持有其设置并负责业务接线、固定图表规格和 GUI 线程数据出口；QML 创建并拥有图表；旧文中的“官邸”就是这个对象。“斗”是一次操作的 Collector，“灶”指设备运行槽位。新说明优先使用类名和职责。
- 任务要读取且修改会破坏运行一致性的设置，其写口验锁；不能只靠 QML 禁用控件。日志、连接状态、运行状态各自只有明确事实来源，不维护第二份 UI 状态机。
- 现场运行使用已取得的设置快照；虚拟风场属于环境，不是被任务冻结的设备设置，可以在运行期间变化。
- 可从系统或已装配对象中选择的对象用选择控件，不要求用户重输名字。设备按正常协议工作来设计；该做的报文边界、校验和与断线处理仍保留。
- 不用防抖、延时或额外状态位掩盖机制错误；机制不合适就讨论更换。采样节拍、超时看门狗、动画驱动等有明确业务含义的定时器正常保留。
- 任务结束、取消、断线、销毁必须沿同一套资源回收关系收场。历史 QWidget、QtSerialPort、Linux 守护会话的处理方式不能直接套到当前程序。

2026-10-18 用户定：面板日志只由 QML 保存最近 50 条，并在收到消息时生成 `hh:mm:ss` 墙钟；不要求反映收包瞬间。C++ 只发无时间、无缓存的 `logMessage(const std::string&)`（2026-11-14 改为 UTF-8 字节；显示转换由 UICore 登记）。同日收紧为设备各层共用现有 Handle 的 `logMessage`：DeviceBase 不再定义日志信号，也无 logRequested、自身转发或 Handle→Device 中继。2026-11-04 收紧：Device 继承 Handle 后直接调用其信号，删除 `logSourceObject`、`logSource()` 和设备的自引用 `logSource` 属性；QML 直接监听具体设备。不通过字符串元调用发送设备日志，不新增日志对象或缓存。Handle 对象与 QQmlEngine 同属 GUI 线程，信号可从收包线程发出，由 Qt 自动将 QML 处理投递回 GUI；测试验证处理线程，不要求发射线程为 GUI。网卡设置日志接到 Handle；任务日志在 2026-10-20 重整后统一为 TaskBase 的 logMessage；任务官邸仅转交 C++ 运行日志，设置日志直接由官邸发出，公共页只听官邸信号，没有 TaskPage 中转或 task.logSource 借出层。设备末端析构首句先 wait 后清理的约束保持不变。常驻页面隐藏仍收报；组件创建前的消息不重放，销毁即释放历史，切换日志源清空历史。此约定只影响面板日志，采集/位形时刻与未来日志落盘待办不变。

2026-10-20 用户定、2026-10-25 收紧接口：绘图与固定规格归具体官邸。QML 官邸声明图窗，C++ 官邸按型号常量生成 chartParameters() 值，通过自身 Q_INVOKABLE 入口交给自己的 QML；DeviceBase 不要求绘图契约，也不提供默认空实现。国耀共用型号模板生成参数，两个具体 Qt 类型只作必要的同名元对象适配。族层不保存 angleConfiguration_ 或型号规格缓存。共享绘图 QML 只消费创建参数与数据通知，不能反查设备或让顶层补型号参数。

2026-10-20 用户定：跨层数据保留业务类型，谁需要数值表示谁负责转换。云台到料时刻从 onStream、按值捕获的主线程投递到 anglesReady 均为 RxTime（publishPose 薄转发已删除）；QML 只持有和转交原值，AngleChartItem::append 接收 RxTime 后才转内部横轴 double 秒。不在设备层为绘图预转单位，不增设 double 时间重载或可供 QML 调用的秒数转换口。RxTime 仍是标准库时刻的别名，不通过 QDateTime/JS Date 中转。2026-10-21 用户定：RxTimeQml 仅登记原类型，与类型别名同放 RxTime.h，删除独立注册头；该头直接依赖 Qt Qml，调用方构建配置同步对齐，不增加字段、转换口或第二份时刻。

## QML 编写

2026-10-21 统一页面，2026-10-23 后续裁定：公共页更名 ModulePage 并移入 UI/Page，由各设备/任务 QML 继承。窗口 Repeater 只接纳现有页面，不再另建公共页或 Loader；页面常驻，布局仍为设备 480/0、任务 560/12。pages 只存 QML 模块，状态直接绑定，无 C++ pages/statuses/refresh/devices 缓存，currentPage 仅在窗口。设备状态在资源完成阶段回读，任务由协程自身排队收尾。计划由具体任务页面创建，主区与运行区共享唯一 plan，三个计划输入页与独立协程保持。

2026-10-23 UI 目录边界：UI/Controls 提供基础控件与收缩分区，UI/Chart 提供绘图，UI/Page 提供 ModulePage/TabPane/Rail/LogSection 的公共布局与日志，UI/Workbench 只管窗口、标签及模块摆放。官邸继承公共页而不重复侧栏和日志；业务分区仍留在 Device/Task，设备选取、保存、运行和启动参数组装仍由 Task 负责。QML 继续采用单一 Lidar 模块和压平资源地址，不宣称目录是运行时私有隔离。

TaskModule 只组织任务公共业务；具体计划页及预览样式由官邸决定，运行命令在末端与具体 C++ 任务连接。必填计划是创建约束，不能将 QML required 解释为 C++ 纯虚或非空指针保证。不得为了两套层级形似而添加空的 C++ 适配层；页面对业务使用组合持有，不跨语言多重继承。

2026-10-21 用户定：真实反演和虚拟风场统一发布 `VerticalWindProfilePtr = shared_ptr<const VerticalWindProfileUnit>`。帧按值保存 RxTime、起始高度、层间距与 `vector<LinAlg::Vec3>`，风向量为东/北/上三个 double 分量；删除 WindLayer，均匀网格仅存起始高度与正层间距，不同时存风速/风向派生数组。历史环只持整帧份额。同日用户定：VerticalWindProfileQml 的 Qt 元类型声明和 QML 匿名登记与数据定义同放 VerticalWindProfile.h，删除独立注册头和旧引用，不增加字段、转换或数据副本。采样按网格直接定位并插值 ENU，风羽直接取水平分量，原文件字段在保存处转换；QML 原样转交，时间表示转换也留在使用边界。2026-10-23 已改为主线程定时取历史、后台独立合成，不采用阻塞采样；累积所需的探测器参数仍按值保留。

QML 文件随所属组件放在 `include/`，由 CMake 收入同一个 Lidar 模块并压平资源。文件内部不写 `import Lidar`。嵌套组件引用外层 id 时用 `pragma ComponentBehavior: Bound`；delegate 模型字段用 required property，跨嵌套层的属性按 id 限定。

显示只读事实时正常使用绑定。控件自己也会改写的输入值要遵循现有“初始化/通知同步—提交—回读权威值”方式，提交被拒也要回读，不依赖已被控件写断的绑定。滑块按现有设计不抢焦点、不响应滚轮，松手提交；不私自加另一套防抖时钟。

QML 负责呈现和交互，不拥有设备参数的第二份事实；C++ 图表自己读取 palette，QML 不向其推送主题颜色。

## 维护上下文

- 2026-10-29 用户定：本机联调始终更新原 build/Release/LiDAR_DataACQ.exe，使用原 build/run_LiDAR_DataACQ.cmd，不另建版本目录启动脚本让用户切入口。未发布官邸改动通过原 build 的 FetchContent 源码覆盖接入；独立发版构建目录及 dist 是交付用途，不作为另一套日常运行入口。
- 2026-10-23 用户定：仅命令改名、接线和薄转发整理这类小改，更新可执行程序后只做 8 秒离屏冒烟及 stderr 基线比对，不默认重跑单头、qmllint 和全套专项；其他改动的既有验证口径保持。记录本轮实际执行范围，不借用历史通过结果。
- 改行为：更新技术说明对应段落；变更裁定记录日期与理由。
- 用户说“先记着”：立即更新 backlog，不等下一次查聊天。
- 完成待办：移入 backlog 的完成记录，写提交或验证依据；不要把整个历史累加回 AGENTS。
- 不以回查旧聊天为工作流程。已迁移约定查这些文件，实际行为查源码和 Git，外部事实查当前权威资料；缺少用户意图时简短澄清，不臆测裁定。
- 改完检查相关旧调用、旧注释、无调用者接口及构建入口，清掉本次改动留下的残余；不据此启动无关的全仓整理。
- 本机与云端提交规则见根入口。发布脚本会推送和创建 Release，不属于普通验证命令。

2026-10-24 用户定：虚拟云台的 Handle、内部协议与两轴运动模型归独立可选模块，不反向依赖 PanTiltModel/QML。库校验通用数值及指令，应用仍负责型号范围、UI 初值及坐标转换；收发、调速不重连和同步关闭保持。

2026-10-24 用户定：SimCardHandle 的计时/执行与内部命令协议归独立可选 Lidar::SimCard；风场、角度历史、输入快照及 SimSpectrumGenerator 留主项目。强类型模板接入，合成器按值随连接保存，随机序列跨请求持续；输入直接移动入原连接队列，不要求 Qt 元类型。主线程固定窗口计时取数、worker 合成，缺数据静默、请求号、取消/关闭及原消费链保持，不增阻塞取数、超时、退出排空或通用仿真基类。


## 2026-11-04：Handle 连接入口统一（用户定）

Handle 的连接生命周期统一 open/close，Device 直接继承，不保留同名薄转发。Device.isOpen 仍实现纯 C++ 族基契约；采集 start/stop、QThread 和 QTimer 方法不随之改名。setOnConsume 暂留，待族基/官邸整理再审查。


## 2026-11-04：start 在线替换（用户定）

先 canEngage 验连接/锁，再检查原型非空；删除已有 run 的拒收。通过准入即可直接 store 新状态，未完成旧请求被替换、不额外下发旧停机或通知旧回调；调用方负责旧等待寿命。worker 已 CAS 摘走的完成帧仍按原消费/通知链交付。

删除 start 开头无条件停看门狗：新时限为正时直接 start(ms) 重置，非正时 stop 撤掉旧表，停表/起表合并为 if/else，统一位于 HandleT::send 之后。发送失败只由 Handle 报告，不再在 start 内 CAS 撤销；返回 true 只表示请求已接受，非正时限不保证传输可靠性。主线程同步启动过程不泵事件，不新增运行状态、锁或转发。

### 2026-11-04：进料由实际消费端取值（用户定）

Device 将 onStream 的 optional 原样传给 Collector::feed；feed 统一拦截空值，非空时检查完成状态后原样调用 onFeed。具体解析/角度消费代码才解引用；完成后不再进料，不增加兼容重载、状态或锁。run_ 是 atomic<shared_ptr<const State>>，teardown 的 exchange({}) 原子摘走状态；原子性不等同于无锁实现。

## 2026-11-14：任务同步通知边界（用户定）

TaskBase 及登记设备归主线程，登记、启停和销毁均在主线程执行，调用期间不泵事件。日志和进度信号可在协程执行中同步发出；接收槽不得直接重入启停或销毁当前任务，需要时排队到主线程，待当前调用返回、协程挂起或结束后执行。末端析构首句 cancelRun 的要求保持，不新增状态或替代取消链。
