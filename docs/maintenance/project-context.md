# 技术说明

带日期的裁定按时间倒序。2026-11-14 之前的完整原文见[归档](../archive/project-context-2026-11-19.md)。

## 2026-11-19：GMB 解码链接入只读字节视图（用户定）

GMBDevice::onStream 直接将 Handle 的 std::span<const unsigned char> 交给型号 decodeStream，不再创建 QByteArray。铭辰上行帧、亚安 Pelco 成帧校验和仿真协议均同步改用只读 span；Pelco 接收帧缓存使用 unsigned char。解码只在收包线程同步借用输入，排队到主线程的内容仍是解析后的 PanTiltModel 与 RxTime。发送侧协议词汇和 DAQ 的 assemble 输入类型不变。HandleCore、DeviceCore 未修改。

## 2026-11-18：HandleCore 依赖内容名统一（用户定）

DeviceCore、FamilyCore 与主程序统一使用 FetchContent 内容名 lidar_handle_core；本地源码覆盖键为 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE。固定提交保持现值；发布前配套更新已列入待办。

## 2026-11-18：Device 空令牌与看门狗说明（用户定）

tryLock 收到空令牌时仍先经过 canEngage；只有设备已连接且锁槽为空，才返回 true 且不落槽、不发通知。非正时限表示不设看门狗、不自动重试。

## 2026-11-17：占用者名称边界（用户定）

LockRequest 与 DeviceLock 名称使用 UTF-8 std::string，设备 holder() 返回 optional<std::string> 的独立值。DeviceLock::holder 仅允许左值调用，借出 const std::string&。

## 2026-11-17：Device 上行视图边界（用户定）

Device::onStream 接收 std::span<const unsigned char>，onData 直接传入原视图。GMB 型号解码器已同步改收 span（2026-11-19）。DAQ 的 assemble 仍在族入口以 fromRawData 同步借用。

## 2026-11-17：Collector 启动与撤单命令的所有权（用户定）

Collector::buildStart/buildStop、型号 stopCommands 和 GMB 集合工厂返回拥有字节的 std::vector<std::vector<unsigned char>>。Device 保留局部集合并直接以只读引用交 Handle 同步发送。

## 2026-11-17：收包裁决收紧（用户定）

RXRuling 只保留 Decode（同步借用上传）和 Drop（基类无动作）。Pcap 在自己的 onRX 中构造拥有型 ARP 应答。

## 2026-11-17：Pcap 相关（用户定）

包含 Windows 网卡枚举取数、PcapConn 资源身份与析构、Pcap 连接参数归属、onTX 与 Pcap 接入整理。详见原文或各仓 README。

## 2026-11-15：按半个最小帧长分块上传（用户定）

串口按 Pelco 最小帧长（7 字节）的约一半分块调用 onRX，减少单次上传的响应延迟。

## 2026-11-14：Handle 传输接口（用户定）

TX 的 send/onTX/connSend 统一 const vector&；RX 用 span。批量发送入口为 std::span<const std::span<const unsigned char>>。串口枚举/文本/成帧接收均改用标准库类型。Pcap 删除主体中转复制。

## 2026-11-14：DAQ 静态帧与边界（用户定）

功率谱、径向风和 CNR 分别使用 Spectrum<Spec>、RadialWind<Spec>、CNR<Spec>，固定数组禁止复制和移动。DAQChannel 只接收已填满的非空 unique_ptr<Spectrum<Spec>>。四束历史、公式、阈值、重试和取消保持。功率谱创建轴配置只分配一次。

## 2026-11-14：族模型与算法归属（用户定）

FamilyCore/DAQFamily 现持有 DAQChannelSpec、RadialWindCalculation 和 WindProfile；GMBFamily 现持有 GimbalModel 与 SiteCalibration。Algorithm 留下 Matrix、SO3、GaussFit、LinearArray、WallClockHistory、ObjectPolicy。ChartCore 通过 Lidar::FamilyModels 轻量入口读取族数据契约。

## 2026-11-14：DeviceCore 与 FamilyCore 边界（用户定）

DeviceCoro.h 已从原 TaskCore 移入 DeviceCore。FamilyBase/FamilyLike、GMB/DAQ 族及保存、可选任务参考业务和 QML 保留在 FamilyCore（原 TaskCore 本地更名）。

## 2026-11-14：删除 WindField.h（用户定）

仿真真值统一为 VerticalWindProfileUnit<SimCardChannelSpec>。匀强、线性剪切的生成收回 SimCardDevice 的 WindFieldSource::field<Spec>。

## 2026-11-14 风廓线传输现状

WindProfile::Calc 产出的具体 VerticalWindProfileUnit<Spec> 以只读共享份额经 DAQDevice::Profiles、官邸 profilesReady、QML 送达 WindBarbItem<Frame>。

## 2026-11-13 对象分类与跨库大数组传输（用户定）

Algorithm 的 ObjectPolicy.h 提供 DISABLE_COPY、DISABLE_MOVE、DISABLE_COPY_MOVE 和 ValueObject / StationaryObject。固定数据帧、旧 LinearArray/LinearArray2D、风场帧和墙钟历史禁止复制/移动。

---

## 当前设备与采集链

归还设备锁、设备主动关闭、试锁回滚和协程退出统一经 `dropLock()` 处理本台锁槽。摘下非空令牌后先发 `Released`，使监听者可回读当前占用或取得新锁；随后检查并调用旧令牌的取消铃。销毁协程时先归还锁，等同步回调返回再销毁帧。GMBDevice 和 DAQDevice 经 CollectingFamilyDevice 接单，FamilyDevice 绑定 Device 与对应的纯 C++ 族接口；Device 直接继承 Handle 和 DeviceBase，持有运行槽，唯一 QObject 来自 Handle。onStream/onConsume 是虚函数；族对象不另持 Core，也没有 DAQ 处理线程。

任务撤单和主动关闭只为原子摘到的运行单发送 `buildStop()`。空槽时关闭仍会归还设备锁。云台的显式手动停机在空槽且在线时通过型号命令停止点动、扇扫和循环，有活动定位单时只撤单发令一次。

手动控制的镭晟与 TCM232 使用 OthFamily。OthDevice 通过 FamilyDevice 将 `Device<HandleT, OthCollector>` 与 OthFamily 绑定。镭晟和温控共用具体的 OthCollector，其 onFeed 为空、settled 恒为 true。族接口 begin 总是返回 false，stop 为空操作；手动收包经公共 Device 交给型号的 onStream，关闭时先释锁，激光器随后发送一次关光命令。

官邸 paramsFor 签发型号 Collector 原型，型号子类持只读预参。协程在主线程逐束更新 DAQCollector::runtime；CollectingFamilyDevice::begin 核对型号，Device 验锁后由原型 makeSelf 生成独立尝试。看门狗从当前尝试重建，仅复制其配置。分包采集卡收到首个有效包时才分配整帧缓冲，完成后以只读份额消费和回报。

DAQ 型号在 assemble 中凑帧并解析为通道元组，DAQChannel<Spec> 构造时在收包线程计算径向风/CNR；主线程消费时发信号、提交独立线程保存、维护四束环并反演风廓线。

AcqSaver::saveWind 显式接收 WindChannel，saveProfile 显式接收 ProfileChannel。官邸展开异构元组，按原顺序传各通道的只读引用，另传帧时间、设备名和采集参数。promise 按名单顺序逐台试锁，遇到拒锁时回滚已取得的前缀。RunAwaiter 按请求表顺序提交，每项在 `begin()` 前按设备身份与已提交前缀查重，重复或拒收即结束本批。收齐后移动返回设备和完成帧组成的请求表。末端析构体先执行预析构。

## 程序与目录

程序用于激光测风雷达采集、处理、显示及虚拟设备仿真。当前为 Windows 原生 GUI，MSVC / C++20 / Qt 6.11.2 / QML，2D 图自绘、3D 谱图用 QRhi Surface / Direct3D11；串口用 libserialport，原始网卡通信依赖 Npcap。

| 位置/仓库 | 责任 |
|---|---|
| Algorithm | 几何、径向风、风廓线和风场数学 |
| HandleCore | Qt Core 传输、线程、连接与可选串口/Pcap/仿真机制 |
| DeviceCore | Device、Collector、锁与运行槽 |
| FamilyCore | 协程/等待器、设备族能力、可选保存/任务业务/族 UI |
| UICore、ChartCore | 通用页面/控件/工作台，以及绘图窗口 |
| SqafDevice、McztDevice、SimGimbalDevice | 三种云台官邸 |
| HfnlDevice、LidarQDevice、SimCardDevice | 三个 DAQ 仓库 |
| FixedTask、CycleTask、SnakeTask | 各自计划页与独立协程 |
| `include` | 主程序启动壳与静态官邸装配 |
| `cmake/`、`tests/`、`prototypes/` | 固定依赖版本、跨模块验证和原型 |

## 设备与任务详细说明

设备所有权与公开入口由 QML 官邸承担。ModulePage 统一持有左侧 TabPane、右侧收缩栏与末尾日志。末端内部以只读精确类型属性拥有唯一 final C++ 后端。Qt 元对象登记：最近的元对象基类实际是 DeviceBase。

任务开始时快照设备名单、波束计划、时间与保存设置，并取得一台云台及多张采集卡的锁。运行中改设置只影响下次启动。TaskBase 是抽象族基，FixedTask / CycleTask / SnakeTask 直接继承它。状态通过 `runChanged(TaskRunState)` 按值送入 QML 官邸，罗盘、计划表和按钮读取同一次通知的快照。结束回调在主线程出队时发布当前状态，覆盖停止后立即启动下一轮的情形。

## 历史裁定

2026-11-14 之前的历史裁定（Handle 收发视图、发送裁决、接收裁决、族模型归属、官邸分仓、QML 分层、设备选择、任务页装配等）见[归档](../archive/project-context-2026-11-19.md)。
