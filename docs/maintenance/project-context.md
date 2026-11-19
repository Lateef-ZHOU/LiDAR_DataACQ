## 2026-11-19：GMB 解码链接入只读字节视图（用户定）

GMBDevice::onStream 直接将 Handle 的 std::span<const unsigned char> 交给型号 decodeStream，不再创建 QByteArray 适配。铭辰上行帧、亚安 Pelco 成帧校验和仿真协议均同步改用只读 span；Pelco 接收帧缓存使用 unsigned char。解码只在收包线程同步借用输入，排队到主线程的内容仍是解析后的 PanTiltModel 与 RxTime；发送侧协议词汇和 DAQ 的 assemble 输入类型不变。HandleCore、DeviceCore 未修改。

## 2026-11-18：HandleCore 依赖内容名统一（用户定）

DeviceCore、FamilyCore 与主程序统一使用 FetchContent 内容名 lidar_handle_core；本地源码覆盖键为 FETCHCONTENT_SOURCE_DIR_LIDAR_HANDLE_CORE。宿主可先声明指定版本，再按任一顺序加载 HandleCore/DeviceCore；同名依赖只准备一次，已有 Lidar::HandleCore 目标直接复用。DeviceCore 原构建目录清除旧 LIDAR_HANDLECORE 覆盖键，主程序继续沿用原有正确参数，不加双名兼容。

固定提交仍保持现值；当前 DeviceCore 需要新版 HandleCore 的 vector/span 及父对象构造接口，发布前配套更新与无源码覆盖验证已单独列入待办。运行、重试、取消逻辑及之前暂缓项不变，暂不推送。

## 2026-11-18：Device 空令牌与看门狗说明（用户定）

tryLock 收到空令牌时仍先经过 canEngage；只有设备已连接且锁槽为空，才返回 true 且不落槽、不发通知。离线或已被占用仍返回 false。

非正时限表示不设看门狗、不自动重试，不改变收集完成判定；尝试仍可自然完成或被取消。正时限到点且当前尝试仍在时，经 restart 替换收集器并重发启动命令。本轮仅纠正注释与说明，运行、重试及取消实现不变，之前三项待办继续暂缓。

## 2026-11-17：占用者名称边界（用户定）

LockRequest 与 DeviceLock 名称使用 UTF-8 std::string，设备 holder() 返回 optional<std::string> 的独立值。名字仍唯一归锁持有；现有 qmlHolder 保持无效 QVariant = 未占用、QString（含空串）= 已占用。任务显示名在锁请求创建时转为标准字符串，不改任务名称接口或引入缓存，锁与取消链保持。

DeviceLock::holder 仅允许左值调用，借出 const std::string&；右值重载删除。借用不延长令牌寿命，调用方须保活令牌直到引用使用结束，设备的按值 holder 返回不受此限制。

## 2026-11-17：Device 上行视图边界（用户定）

Device::onStream 接收 std::span<const unsigned char>，onData 直接传入原视图；原字节寿命覆盖本次同步 onStream/feed 链。DAQ 的 Collector 与 GMB 的型号解码器仍在族入口使用局部 QByteArray::fromRawData 适配，同步消费而不保活原字节。DAQ 跨包数据由型号放入自有收集区，GMB 主线程投递只保留位形和时刻；本轮不改进料类型、算法、完成 CAS、重试或取消链。

Device::onData 在 onStream 返回空 optional 时不进料；有值仅表示已提供输入，不保证已通过协议和内容校验。型号 onFeed/assemble 仍负责决定是否接收这一口输入；onData 与 Collector 的注释采用同一口径。

## 2026-11-17：Collector 启动与撤单命令的所有权（用户定）

Collector::buildStart/buildStop、型号 stopCommands 和 GMB 集合工厂返回拥有字节的 std::vector<std::vector<unsigned char>>。Device 的 launch/teardown 保留局部集合，并直接以只读引用交 Handle 同步发送；返回后释放，异步队列自行持有字节。命令工厂中尚用 QByteArray 的单条协议编码器在集合出口完成转换。GMB 原命令缓存保持，按值返回会复制；没有新缓存或额外转发。

启动/重试、取消、看门狗、命令顺序和首败短路不变。以下旧的嵌套 span / Qt 命令集合记录为当时方案；当前发送类型以本条及 onTX 的 vector 约定为准。

## 2026-11-17：收包裁决收紧（用户定）

RXRuling 只保留 Decode（同步借用上传）和 Drop（基类无动作），删除无生产用户的 Reject 和基类排队实现。Pcap 在自己的 onRX 中构造拥有型 ARP 应答、捕获原连接并投递，学习与补发仍在所属线程完成；不复查当前连接或改发到新连接。对应的字节所有权、原连接保活和销毁取消测试保留。发送、重连和关闭链不变；AboutToRelease 在所属线程同步发出，先于本次关闭的停止请求与 connBreak，打开中或已失联时仍通知。下方带日期的通用 Reject 说明为历史。

## 2026-11-17：Windows 网卡枚举取数（用户定）

availableInterfaces 的 Windows 分支用 make_unique_for_overwrite<BYTE[]> 预分配 15000 字节局部缓冲，省去预先清零；仅在系统调用成功后读取返回字段，溢出时按系统返回大小扩容重试；跳过未使用的单播、任播、组播和 DNS 地址列表。仍取同一份接口元信息，按接口类型、MAC 长度及 pcap 名单筛选，名称/描述的 UTF-8 转换与原始设备标识保持。pcap 链表和系统缓冲仍由局部智能指针释放，不新增缓存；Linux 枚举及收发、ARP、重连、关闭不变。

## 2026-11-17：PcapConn 资源身份与析构

PcapConn 显式禁止复制/移动构造与赋值，只共享连接份额。构造从已接受参数建立不可变快照和 MAC 种子，pcap_close 由 private 析构统一执行；static close 保留为共享指针删除器，只负责 delete。构造失败仍由原临时 unique_ptr 释放，构造完成后再 release 并交 shared_ptr；控制块失败、正常关闭和排队原连接的最终释放均沿同一交接方式。未新增缓存或关闭链，收发、ARP、重连及接收截取上限保持。

## 2026-11-17：Pcap 连接参数归属

PcapParams 仅携带实际连接字段：原始 pcapDeviceName、hostMAC、两端 IPv4/端口、初始设备 MAC、读取超时与内核缓冲。完整 NetworkInterfaceInfo 留在枚举/UI/CLI 边界，显示名称和描述不随连接快照传递。本机 MAC 参与默认比较，换参仍沿原 Handle::open/close 实现；重连种子与原连接快照分别持有，ARP 学习不回写参数。readTimeout 由 PcapHandle::connOpen 在转换为 int 前统一检查 1～INT_MAX 毫秒范围，非法值走原连接失败路径，官邸不重复校验。kernelBufferBytes 同样在 connOpen 创建资源前统一拒绝非正值，正值原样交底层；PcapForm 只验证网卡下标、地址文本与端口，其解析失败不触碰当前连接。接收截取上限暂缓。

## 2026-11-17：onTX 与 Pcap 接入整理（用户定）

TX 的 send/onTX/connSend 统一 const vector<unsigned char>&；RX 仍借用只读 span，实际异步队列自行取得所有权。Pcap 已知 MAC 封装删除主体中转复制，ARP 补发在所属线程复用一个局部 UDPHolder；删除多余构造继承、默认析构和重复 IPv4 判断。连接创建补齐原始 pcap 到 PcapConn/shared_ptr 的 RAII 交接，不新增成员状态；ARP 队列、原连接保活、重连及关闭语义不变。相邻库与测试替身同步适配，验证见维护操作；暂不推送或更新板端。

Pcap 的 ARP 暂存返回值按现行实现澄清：MAC 未知时先将载荷存入连接的自有队列，再以 Encode 裁决发送 ARP 探测，send 返回该次探测的实际发送结果。探测失败返回 false，但不回滚暂存；调用方字节销毁后，后续有效应答仍可使原载荷按序补发。成功返回也不表示暂存的 UDP 已发送。此轮仅纠正说明并补验证，不改变收发或关闭语义。

buildFilter 的 UDP 分支显式使用 ip src host / ip dst host，消除裸 host 隐含的其他协议匹配分支；IPv4 的 EtherType 限定也由这两个条件提供，不在分支开头重复判断。仍只接收普通 Ethernet、固定 20 字节头、非分片的 IPv4/UDP 四元组；DF 可为 0 或 1，保留位、MF 和非零分片偏移拒绝。ARP 筛选、接收截取上限和原收发/重连/关闭行为保持。

## 2026-11-15：按半个最小帧长分块上传（用户定）

SerialHandle<MaxRxBytes> 的编译期参数只表示上传上限，不恢复 Framer 类型或回调对象。各协议按最小帧长的一半向下取整：激光器 13 → 6 字节，Pelco-D 7 → 3 字节；温控成帧层接受非空主体加 CR，最短 2 → 1 字节，业务报文合法性仍由上层检查。SerialConn 仍最多一次读取 256 字节，然后顺序切为不超过上限的非空 span 同步上传；短块立即交付，不等凑满，同一读取块共用原 RxTime。

每次 onRX 至多返回一帧。具体 Handle 持有接收状态和连续结果，结果只在同步派发期间借用，异步使用须取得所有权；每次 connOpen 清空旧半帧。激光器和 Pelco-D 先追加整块，再查找第一份有效帧；环形容量为最大帧长加上传上限减一，避免追加末块时覆盖尚未校验的头部。激光/温控使用触发交付块的时刻，Pelco-D 保留帧头块时刻。TX、温控 75 ms 节奏、重连和关闭链不变。

设计权衡：分块减少逐字节的回调和虚函数调用次数，并不是“永远只有一帧”的证明。变长协议的错误长度可能阻塞一个长候选，候选失败后重新找头会一次发现多个既有完整帧；单字节同样可能积压，只是后续同量输入提供更多交付机会。这里接受分块恢复更慢：剩余完整帧严格等待后续非空输入，没有新输入就保持到重连清空，不加空输入排空或定时补发。一次片段缺失或长度字段损坏也可能触发，不能据此假设整体丢包率很高。详细示例及验证见 HandleCore/docs/reference.md 和各库验证记录。下方带日期的旧方案仅供历史追溯。

## 2026-11-14：connSend 使用自有数组的只读引用（用户定）

connSend 统一接受 const std::vector<unsigned char>&，各串口、网口、DMA 和仿真实现保持同一虚接口。Encode 直接引用自有 TXRuling；SerialHandle 直接把同一数组交给 SerialConn::send，删除临时 vector 复制。RX 与 onTX 输入仍为只读 span，异步回复和定时发送队列自行持有字节。发送顺序、失败短路、重连和关闭保持。 温控定时队列持有 vector；Pcap 异步回复在排队前拥有最终字节。其余协议编码器仍可在现有边界由 QByteArray 转为 vector。使用本地源码覆盖联调，不更新远端版本，不推送。

## 2026-11-14：SerialConn 发送使用 vector 引用（用户定）

SerialConn::send 接受 const std::vector<unsigned char>&，同步调用 sp_blocking_write；完整写入才成功，负返回值与短写仍返回 false。上层虚接口 connSend 继续使用只读 span，因此 SerialHandle 在实际调用处构造临时 vector，新增一次字节复制；不宣称整条发送链零复制。不加兼容重载、转发层或成员缓存。

接收成帧接口继续使用只读 span，发送所属线程、超时、重连和关闭保持。本轮不推送。

## 2026-11-14：串口成帧接收接口使用只读 span（用户定）

SerialFramer 的 feed 输入与 deliver 输出、SerialConn::loop 回调统一为 std::span<const unsigned char>。SerialConn 使用 unsigned char 读取缓冲并直接借出有效区间，SerialHandle 同步向 sink 传递帧视图，删除两处 QByteArray 适配及 SerialHandle.h 的 QByteArray 包含。

输入只在 feed 期间有效，输出只在 deliver 期间有效；成帧器不得缓存输入视图或回调。跨读取的半帧仍存入自有缓冲，协议检查及现有缓冲容器不在本轮改写。Pelco-D 保留帧头块时间，激光与温控保留补齐帧的读取时刻。异步投递仍在入队处取得所有权，发送、队列间隔、重连和关闭行为保持。

此前成帧器 QByteArray 接口说明由本条取代。本轮不推送。

## 2026-11-14：串口枚举使用 std::vector（用户定）

availablePorts() 返回 std::vector<SerialPortInfo>；SerialPort.h 只依赖标准库和 libserialport，不再包含 Qt 头文件。亚安官邸的端口缓存同步改为 const vector，使用 empty()，在拒绝负下标后按 size_t 比较和索引。激光、温控和 Bridge 原有范围遍历可直接消费新容器，无需新增转换层。

保留端口顺序、首次缓存时机、原始字节编码、空列表和非法下标行为；不改连接、收发、重连或关闭。替代此前“串口列表暂留 QList”的说明，成帧器及 Handle 的 Qt 机制不在本轮迁移。本轮不推送。

## 2026-11-14：串口文本改用 std::string（用户定）

DataBits、StopBits、sp_parity 的 toString 返回 std::string；SerialPortInfo 的 portName、description 也改为 std::string，仍只按 portName 比较身份。枚举复制 libserialport 返回的字节，空 C 字符串指针转为空串；释放端口列表后字符串仍自有。连接使用 portName.c_str()，不再经过 Qt 往返转换。

端口信息保留库的原始字节编码：Windows libserialport 使用本地代码页，不将其误当 UTF-8。官邸/QML 及 Bridge 命令行显示边界使用 fromLocal8Bit，用户输入经 toLocal8Bit 交给串口库；规格文本为 ASCII。串口列表现已改为 vector，见顶部更新；成帧器接口不在本轮迁移。发送、重连、关闭及队列间隔保持；不推送。

## 2026-11-14：发送入口使用 vector 只读引用（用户定）

单包 `send(const std::vector<unsigned char>&)`，批量 `send(const std::vector<std::vector<unsigned char>>&)`。外层 const 引用同时限制内层修改；批量以 `const auto &` 逐条访问，参数传递和遍历不复制数组。不保留 span 发送重载。同步调用期间调用方存储有效，异步队列仍在入队处取得独立所有权。

`onTX`、`connSend` 与接收链继续使用只读 span；TXRuling 仍拥有 vector 字节。当前 Qt 命令工厂未迁移，Device 在手动发送、启动/重试、撤单三个现有边界将 QByteArray 复制为 vector；激光和温控在协议生成后做同样转换。这是边界转换成本，不是引用传参复制。Bridge 队列已有 vector，可直接传引用。顺序、首败短路、空批次、Queued、重连和关闭保持。

以下带日期的单层/嵌套 span 发送入口记录为历史方案，由本条取代；不改变内部收发视图契约。本轮不推送。

## 2026-11-14：Handle 上传只读视图（用户定）

onData(std::span<const unsigned char>, RxTime) 在收包线程同步借用字节，视图本身不保活。HandleBase 不再包含或构造 QByteArray；Decode 直接交出 RXRuling 的视图。Device/具体设备仅在现有 Qt 解析入口构造零拷贝适配，异步使用必须先取得字节所有权。发送、重连、关闭与取消链不变。 Bridge 两个方向入队时复制为标准 vector，测试替身在本地适配既有 Qt 断言。TXRuling 维持标准库支持的 vector<unsigned char>，send 的现行契约见顶部 vector 只读引用条目。

## 2026-11-14：Handle 收发视图与发送所有权（用户定）

TXRuling 公开继承 std::vector<unsigned char>，Encode 裁决持有最终报文；onTX 只同步借用 std::span<const unsigned char> 输入，返回值在 connSend 完成前存活。Queued 由实际队列持有报文，Drop 拒收。RXRuling 继续借用只读 span。connLoop 的 sink、makeDispatch、connSend、onRX、onTX 全部使用只读 span，不增加别名、成员缓冲或转发层。连接通知补齐 Q_EMIT，发送顺序、失败短路、重连和关闭行为不变。

串口成帧器、现有协议编解码器及 onData 的 Qt 边界暂留；适配只在同步调用内借用字节。Pcap 待 ARP 主体、温控定时发送和通用 Reject 回复在实际入队处取得所有权；通用 Reject 使用 vector 持有字节，异步执行直接借用该存储。协议封装器目前返回 QByteArray 时，在 onTX 返回前复制进裁决的 vector；不将局部报文作为 span 返回。

## 2026-11-14：批量发送嵌套 span（用户定）

Handle 的批量入口为 std::span<const std::span<const unsigned char>>，不保留 QList<QByteArray> 重载；外层借用命令描述符数组，内层借用每条命令字节。两层都须活到同步 send 返回，依原顺序发送，首个 Drop 或传输失败即短路；空批次成功且不发送，空报文仍交协议裁决，Queued 返回接受并继续下一条。

命令工厂仍返回持有字节或借用静态存储的集合，不能返回指向函数局部报文的 span。Device 在验锁手动发送、启动/重试、撤单三处保存命令集合并构造局部 std::vector<span> 描述符，再调用 Handle；没有新成员缓存、发送转发函数或字节复制。Pcap pending 和温控队列继续在入队处持有独立报文；发送时序、重连、关闭和取消链保持。

## 2026-11-14：单条发送只读 span（用户定）

Handle::send 的单条入口改为 std::span<const unsigned char>，只在本次同步调用内借用输入，可直接传 std::array 或其他连续字节区间。原 QList<QByteArray> 命令表入口逐条借用，不保留 QByteArray 单条兼容重载。onTX 仍使用 send 的局部 QByteArray 视图完成协议封装，修改时取得独立存储，不新增成员缓存；Encode 在局部封装缓冲析构前同步发送。

调用方负责原字节活到 send 返回；跨调用留存须在实际入队处取得所有权。Pcap 未知 MAC 的 pending 从借用输入复制完整主体，温控在补回车时构造自有队列报文。worker 排队回复原有复制保持；发送结果、命令顺序、75 ms 节流、重连和关闭保持。本轮仅本地验证，不推送。

## 2026-11-14：标准二元停止门（用户定）

HandleCore 的 stopGate_ 改为 std::binary_semaphore{0}；停止令牌、同步 AboutToRelease、connBreak、wait、重连一秒等待与关闭后清理次序保持，不新增停止状态。依赖已核查的 MSVC 14.52.37025 二元 exchange 和 Linux x86_64/libstdc++ 16（20260810）二元 strong CAS，不能仅凭符合 C++20 推断没有伪失败。标准库/架构变化须复核；ARM 未验证。详细实现依据与哈希在 HandleCore/docs/reference.md。本轮不推送。

## 2026-11-14：UTF-8 日志（用户定）

Handle 和 TaskBase 的 logMessage 统一为 const std::string&，字节为 UTF-8；派生信号、设备、族和桥接接收端同步适配。动态 C++ 日志使用 std::format，已有定点精度与十六进制宽度保留。Npcap 的本地编码错误和仍属 Qt 的名称/路径在来源处转入 UTF-8；输出到 QString 的转换集中 UICore，UI 自身仍使用 QML string。无新官邸中继或日志缓存。

跨线程排队拥有字符串副本；同步接口不延长外部引用寿命。LogText 随 UI 类型登记双向转换，保留直接调用设备信号的 UI 提示。MSVC 强制 UTF-8 执行字符集，Linux 需要具备 std::format 的标准库。收包、发送、重连、关闭、75 ms 温控节奏和业务链不变。

## 2026-11-14：发送裁决与缓冲寿命（用户定）

TXRuling 继承 std::span<const unsigned char>。send 按值接收 QByteArray，onTX 用可写引用在这份局部缓冲中保存封装结果，裁决借用其全部或部分字节。connSend 同步消费；异步队列自行拥有字节或已解析的值对象。调用方命令不被修改，不增加成员缓存；发送结果、线程、重连、关闭与取消链保持。

## 2026-11-14：接收裁决与字节所有权（用户定）

2026-11-14 接收所有权：RXRuling 改为 std::span<const unsigned char>；Handle.onData 仍以 QByteArray 零拷贝视图同步交付，视图仅在回调期间有效。同步 Collector 直接消费；原始字节跨线程留存须复制取得所有权。Bridge 两个方向均先复制，ARP 回复在构造处捕获自有报文排队；重连、关闭和原连接保活规则不变。

## 2026-11-14：DAQ 静态帧与边界（用户定）

功率谱、径向风和 CNR 分别使用 Spectrum<Spec>、RadialWind<Spec>、CNR<Spec>，固定数组禁止复制和移动。DAQChannel 只接收已填满的非空 unique_ptr<Spectrum<Spec>>，计算后发布三种只读份额；DAQChannelLike 只接受这一精确类型，不能用字段相似但不一致的对象混入。径向风与四束反演全程保留 Spec，删除动态轴副本、动态谱兼容入口及类型已保证的尺寸/同轴检查；数值、空份额和朝向检查保留。

DAQDevice::channelsReady 交付 shared_ptr<const Frame>，Frame 是通道元组，仅复制小型共享指针，不复制数组或保活 Collector 的原始收包缓冲。Qt 元类型登记及具体绘图入口归型号。四束历史、公式、阈值、重试和取消保持；保存直接遍历原数组，JSON 字段、顺序、六位有效数字、null 及不足两频点的空结果数组保持。

功率谱和径向风/CNR 入口接收具体静态帧的只读份额，直到实际绘图才借用数值 span；不生成 LinearArray 传输副本。具体 Qt 绘图类型由型号注册，公共 QML 接收这些图实例。隐藏功率谱页只保留最新的共享通道元组，显示或量程改变时才准备 GPU 数据。

功率谱创建轴配置只分配一次，显示快照共享它，不再逐帧重建轴。首帧前仍为零平面；径向风/CNR 仍有全部默认零点。QML 创建配置的规格核对保留，防止不同规格数组误接到图窗。LinearArray2D 目前仅作为功率谱创建坐标配置留用，不再承载采集帧；风羽历史与渲染算法保持。

国实、国耀、CDL5、仿真卡直接解码到最终 Spectrum 数组。原始协议字节仍由各 Collector 凑齐并校验，数据排列、字节序不改。旧 LinearSpectrumPtr/LinearSeriesPtr 传输及逐通道无类型信号已退出生产链；下方带日期的旧记录仅作历史。UICore 依赖拆分继续暂缓。

## 2026-11-14：族模型与算法归属（用户定）

FamilyCore/DAQFamily 现持有 DAQChannelSpec（Spectrum、RadialWind、VerticalWindProfileUnit）、RadialWindCalculation 和 WindProfile；GMBFamily 现持有 GimbalModel 与 SiteCalibration。Algorithm 留下 Matrix、SO3、GaussFit、LinearArray、WallClockHistory、ObjectPolicy，仅依赖标准库和 Boost，不再查找 Qt 或 OpenMP。LidarForward 属于唯一生产使用方 SimCardDevice。

ChartCore 通过 Lidar::FamilyModels 轻量头文件目标读取族的数据契约。models/ 是 FamilyCore 仓库内的独立构建入口，只传递 Algorithm；完整族运行入口另外引入 DeviceCore、Qt Core 和 OpenMP。ChartCore 使用独立 FetchContent 名 lidar_familymodels（SOURCE_SUBDIR models），不会抢占完整 lidar_familycore；两者须使用同一版本。UICore 原有 ResourcePhase 到 HandleCore 的依赖保持。

各调用方使用带 DAQFamily/GMBFamily 的头路径，旧 Algorithm 头已删除，不加转发头或运行时包装。四束历史、算法主体、数组布局、只读共享份额、保存格式与取消链不变。联调继续使用相邻源码覆盖，暂未推送，不能把本轮结果视为远端干净拉取验证。

## 2026-11-14：DeviceCore 与 FamilyCore 边界（用户定）

DeviceCoro.h 已从原 TaskCore 移入 DeviceCore；协程、锁请求、等待器只依赖 DeviceBase/RunBase，通过 AwaitableDevice 检查 begin/stop 与请求/结果类型，不反向依赖设备族或算法。FamilyBase/FamilyLike、GMB/DAQ 族及保存、可选任务参考业务和 QML 保留在原仓库，该仓库本地改名 FamilyCore，主目标 Lidar::FamilyCore，开关 FAMILYCORE_WITH_*，FetchContent 名 lidar_familycore。TaskSupport/TaskUI 保留用途对应名称。

所有本地消费方已接新名称，运行与取消链未改。本轮不推送：GitHub 仓库及旧固定提交尚未更新，远端仍为 TaskCore.git；联调必须使用配套本地源码覆盖。下方历史记录保留当时名称。

## 2026-11-14：删除 WindField.h（用户定）

仿真真值统一为 `VerticalWindProfileUnit<SimCardChannelSpec>`，使用 450 层、0 m 起点、60 m 间距及 90° 高度角，保持原真值高度网格。帧在最终地址填充后发布只读共享份额，场景历史、在途采样与真值图共用原数组；不新增包装层。`WindField.h` 与其动态 `Frame`、工厂入口删除。

匀强、线性剪切的生成收回 SimCardDevice 的 `WindFieldSource::field<Spec>`；算法层 `WindProfile::windAt` 直接采样新帧，保留 ENU 插值、边界外取端值、精确节点和缺测行为。投影后网格仍检查有限正步长；层数和规格轴由编译期约束。时域变化、随机序列、固定累积窗口、四束反演、保存格式与取消链不变。下方历史记录中 WindField/视图相关旧接口由本条取代。本轮不推送。

## 2026-11-14 风廓线传输现状

WindProfile::Calc 产出的具体 VerticalWindProfileUnit<Spec> 以只读共享份额经 DAQDevice::Profiles、官邸 profilesReady、QML 送达 WindBarbItem<Frame>。元组是通道份额的集合，不另持数据；图表只取本通道，保存线程接管相同结果帧，以及已有采集上下文和同步时间；不保活 Collector 或复制三组输出数组。WindBarbChart 按列借用时间、轴和数据完成绘制，借用不保活。仿真真值图直接接 VerticalWindProfileUnit<SimCardChannelSpec>。WindProfileView、shareWindProfile、VerticalWindProfilePtr 已从生产链删除。四束历史与算法不变，JSON 通道名称/高度轴/方向/水平和垂直风速保持。

## 2026-11-13 对象分类与跨库大数组传输（用户定）

Algorithm 的 ObjectPolicy.h 提供 DISABLE_COPY、DISABLE_MOVE、DISABLE_COPY_MOVE 和 ValueObject / StationaryObject。concept 只检查操作能力，不验证函数体或 = default；值类型允许必要的带参构造，移动可退化为复制。数学小值、配置值保持可复制；拟合实例、只读风廓线视图及大数组对象禁止复制/移动。

新固定帧、旧 LinearArray/LinearArray2D、WindField::Frame、WallClockHistory 均在最终地址构建，不整对象搬运。std 容器构建缓冲仍可移动。完成数组经 LinearSpectrumPtr / LinearSeriesPtr（shared_ptr<const ...>）穿过 TaskCore、各采集卡信号、QML 与 ChartCore；Qt 元类型登记在绘图边界。保存仍借用同一 Collector 和帧，文件格式不变。发布后禁止通过其他可写别名继续改帧，也不通过显式基类转换绕过禁令。

历史重建用新对象替换 unique_ptr；抽取借用本身不保活，追加/销毁前结束使用。指针所有权转移不会移动数组或历史。原参数、算法、重试、取消和不排空语义保持。

## 2026-11-12 向量缺测边界

Vec3 仅含三个数值，不再有 Empty/valid_。风廓线使用 LinearArray<std::optional<LinAlg::Vec3>>，缺测保留为 nullopt，零向量表示有效静风；插值在缺测邻层返回空，绘图跳过缺测，保存为 JSON null。风场与测试输入同步适配。本轮本地依赖验证，主程序固定远端版本暂不修改。

## 2026-11-05 全部桌面官邸的 UI 核查装配

当前应用在同一进程打开四个公共工作台窗口，避免17个标签挤在一行：

- 转台与任务：铭辰、亚安、仿真转台，以及单轴、环形四轴、蛇形四轴。
- 采集卡：国实双光子、国耀450×200/640×128、CDL5 4/5/10 kHz、仿真卡。
- 串口设备：镭晟激光器、业贤温控器的串口官邸。
- 网口设备：镭晟激光器、业贤温控器的网口官邸。

全部实例仍归同一 QML 引擎持有，窗口仅分别装配页面；任务接收全部3个GMB和7个DAQ族引用，虚拟卡登记全部转台。关闭窗口不单独销毁设备，进程结束由原所有权链清理；关闭全部窗口结束程序。仍需用户显式连接，不自动采集或发令。业务页和协议不变，simonly专用页仍归独立仿真应用，旧交付包不改。

# 项目技术说明

## 当前设备与采集链（2026-11-12 核对）

一个协程内任一参与设备被外部促停，会沿现有锁/完成链结束整个协程；TaskBase 的 destroyed 回调也会取消任务并移除登记，这是设计意图。Device::CollectorType 和 GMBCollector::target 已删除，目标直接读 parameters.target。单卡 runTest 持有效 DAQParameters，不保留 optional 外壳；GMB 连续驻留用一个 optional<pair<首时刻, 末时刻>> 表示，出圈整段清空，重试重新计时。

GMBCollector 独持四个 private const 配置：容差、启动命令、停止命令和看门狗时限。驻留时长直接读取 parameters.hold，由 settled 取其与 kMinHold 的较大值，不另存派生值。型号在构造时提供配置，使用公共收集接口；生命周期测试按请求拒收、参数再次提交和请求生命周期命名，实际入口与覆盖见 tests/device-lifecycle/README.md。

末端官邸经 GMBDevice / DAQDevice、FamilyDevice 继承 Device 与纯 C++ 的 GMBFamily / DAQFamily；Device 继承 Handle 和 DeviceBase，唯一 QObject 来自 Handle。onStream/onConsume 是虚函数；族对象不另持 Core，也没有 DAQ 处理线程。

官邸 paramsFor 生成不可变请求，FamilyDevice::begin 交 Device::start 按参数构造 Collector，重试同样构造新实例。Collector 的模板入口禁止引用类型 Params，按值持有 const parameters；CollectorLike 检查 feed 和 parameters 均声明于对应 Collector 基类，正常继承和 using 可用，派生类同名隐藏不可用。FamilyDevice 的模板入口继续检查 CollectorLike、Collector 的族归属及 Params 与 Request 的精确一致性，不延后到构造体检查。begin/stop 只在主线程调用，提交期间不泵事件；begin 的 true 仅表示接受，完成通知须排队到 await_suspend 返回后，stop 验锁通过后可同步交回空结果，验锁失败不撤单。

DAQ 型号在 assemble 中凑帧并解析为通道元组，DAQChannel<Spec> 构造时在收包线程计算径向风/CNR；主线程消费时发信号、提交独立线程保存、维护四束环并反演风廓线。收包计算耗时计入看门狗，待验证事项见待办。

完成帧保存入口 AcqSaver::saveFrame 只接收 `shared_ptr<const C>`，直接移交只读份额给独立保存线程，不兼容可写份额的模板推导。DAQDevice 直接调用两个保存入口，saveRoot 为空时由 AcqSaver 返回，不启动写盘线程。JSON 格式与保存行为不变，风廓线入口接收只读 Collector 及结果通道，起线程前提取已有 DAQParameters 和 frameTime；线程仅持上下文、时间及原结果份额。

RunAwaiter 成功汇总会复制设备引用、按值请求参数和只读 Collector 份额，再移动交给协程；不复制 Collector 内的采集数组。Collector::feed 在 settled 为真时不再调用 onFeed，统一冻结完成结果。DAQDevice 直接包含 FamilyBase.h，不依赖等待器的间接包含。

末端析构体先执行预析构；DAQ 取消单卡协程后接续 Device 关闭 Handle，AboutToRelease 同步撤单、释锁，随后等收包线程退出并幂等清理。两项本轮只记录的待办为“手动运动切换残留定位重试”和“收包线程计算耗时余量”。

## 历次结构记录

下列带日期内容保留当时状态；与上述现行链路不一致的旧组合、原型和处理线程描述仅用于追溯，不作为当前接口。

2026-11-09 用户定：采集卡官邸同样合为单一对象（末端 → `DAQDevice<HandleT, CollectorT>` → { Device, DAQDeviceBase }），没有处理线程。数据流：收包线程整理功率谱 → 末包 complete() 标准处理（RadialWind::Calc，OpenMP）→ 判齐 → 主线程 onConsume 显示、写帧 JSON、进四束环 → 同步位为真时主线程 WindProfile::Calc 并写风廓线 JSON。处理期间占住收包循环（下次 START 待本帧完成，迟到包由 4 MB pcap 缓冲兜住），看门狗时限须含处理余量，断开要等当前帧处理完。

2026-11-09 用户定：云台官邸合为单一对象，继承链为 末端官邸 → `GMBDevice<HandleT, CollectorT>` → { `Device<HandleT, CollectorT>`（含 Handle 的唯一 QObject 与 DeviceBase），`GMBDeviceBase`（纯 C++） }。安装标定、造斗、验型和收包接入仍在模板层；型号只解析协议、检查行程、组装命令。QML 页的 family、deviceState 都是设备对象本身；qmllint 不再对云台的 mounting/withinTravel 等访问做静态类型检查，运行时按名查找。采集卡（DAQ）仍为族对象组合持有 Core。

2026-11-09 用户定：网口 MAC 未知期间，连续下发的报文按序暂存（最多 32 条，满后丢最旧），ARP 学习后一并补发，不再只留最后一条；激光首轮合包查询仍可保留，但不再是避免丢包的前提。激光关光由后端在 AboutToRelease 同步发送，主动断开、换参重连和程序退出析构都会尝试一次；网络中断和进程被杀不在上位机可控范围，板端兜底见待办。

2026-11-03 用户定：仿真 Handle、内部协议和对应测试分别归 SimGimbalDevice / SimCardDevice；运动模型随虚拟云台迁移。HandleCore 只保留 Core、Serial、Pcap；各官邸 handle/ 可仅依赖 Qt Core 独立构建，完整官邸自动包含，不加运行时转发或配置状态。主程序及无界面验证改从官邸取得目标，运行、重连、取消和关闭保持。本轮只本地提交，不推送。

2026-11-03 用户定：Handle 上传改为纯虚 `onData(const QByteArray &, RxTime)`。`Device<HandleT, CollectorT>` 同时继承具体 Handle 和纯 C++ DeviceBase，直接重写上传；删除 Handle 的上传回调参数/成员与 Device 的 handle_、makeDispatch。唯一 QObject 来自 Handle，具体 Core 末端以信号实现 lockChanged 并提供原只读属性；族层和官邸仍组合拥有 Core，onStream/onConsume 仍是原业务回调。本轮不改协议、收包线程、CAS、重试、取消或消费次序。

末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。

2026-10-30 传输接入：当前激光器页面为 LaserUdpModule，后端直接持有 PcapHandle，经板端 BridgeCore/LaserHandle 转发 WHLS 主体；不再走 Windows 串口。串口版仍在官邸仓库，两版共用 LaserDeviceT / LaserPage，不新增设备族。Windows 192.168.1.102:55100 ↔ 板端192.168.1.11:55100，MAC 经 ARP 学习，连接首查合并脉宽/身份/状态/测量为一包，随后仍500ms查询。激光状态已为两行五列，报警只记变化日志。新版本本地固定引用、未发布；板端 SysV 服务及 SD 镜像备份说明归 BridgeCore/deploy/petalinux。

2026-10-29 下拉控件用户定：UICore 的 ChoiceBox 保留 Qt 原生选值接口，ChoiceField 在其上保留持值方确认语义；网卡、串口、脉宽、频率共用弹出规则。列表优先向下，空间不足时选择上下更充足的一侧并限制高度，长列表滚动；空候选不弹空面板，不禁用业务按钮，不增第二份选择状态。每次展开按窗口坐标重算位置，适用于滚动侧栏。当前以本地源码覆盖联调，版本与验证见维护入口及维护操作。

2026-10-28 装配、10-29 联调用户定：当前工作台只装配铭辰云台、国实采集卡、镭晟激光器和三个任务页。任务族引用仅为铭辰/国实；激光器直接继承 DeviceBase，不参与采集任务。其他官邸库仍保留，只取消本次页面实例化。激光器由 RayshiningDevice 独立提供，现仅显示和查询种子，协议接收保留放大兼容；表单归 QML，图表按完整八值快照接收（包含 SD 电流与 PZT 偏移量），确认后补查询、读取回包不查询，不自动出光。连接成功自动查一次脉宽六槽，也可手动“更新”；菜单只显示设备回报的可选数值，发送原编号，周期和确认补查不含列表。脉宽（ns）、频率（kHz）、功率（%）三行复用波束计划同款 FieldRow 对齐；空脉宽菜单留白，单位只在标签显示。按用户实测，功率发送为 0..100%，回报原值为 0..255，只在显示处乘 100/255，不以草稿覆盖实际状态。频率始终按小端 uint32 kHz 原值收发/显示；按用户要求只提供 5/8/10 kHz 下拉选项，默认 10，发送直接读控件当前值。选择不发令、不预写实际状态，回报不覆盖待发送选项。连接/断开、出光/关光、内控/外控三对按钮各铺满一行并等宽。状态栏两行五列显示出光/模式/脉宽/功率/频率，标题与数值上下对应且字重统一，下方小字型号/SN 各一行；报警在已有回报缓存发生变化时记录日志。实际脉宽按设备回报编号查设备返回的 ns 列表，缺值显示空标记，不使用待发送选项。ChartCore 对非空曲线组统一显示图例，包括单曲线场景；当前电流图显示 PA1/PA2/PA3/SD 四线，范围 0–5 A，电压图显示系统电压/PZT 偏移量两线，范围 0–30 V。两项寄存器沿用 0x31 合包查询和 float32 直接回读，任一绘图量更新仍每包只推一次完整快照。控制区不按离线或空脉宽禁用，出光时才取候选、缺失直接失败。功率复用 IntField（整数 0..100、初值 1），内外控各有直接发令按钮。删除状态查询分区，在线固定每 500 ms 查种子状态/测量；初查型号/SN，脉宽在连接成功时查一次，也可专用按钮更新。该型号仅单通道，光开关 UI 和发送接口已删，底层接收兼容不变。显式断开前尝试一次种子关光，失败仍同步关闭且不等待确认；断开清空状态和脉宽列表，保留输入及曲线历史。关光不清空显示，仍通过回报更新。现行固定版本及远端/本地来源见 modules/README.md，现行停点和证据见维护入口及维护操作；共享时间序列改造只列待办。

## 双入口官邸与独立仿真应用

2026-10-27 用户定：两个虚拟设备和三个采集任务仓库同时提供全功能/simonly QML 官邸，共用同一个具体 C++ 实现。新建独立公开应用 LiDAR_DataACQ-simonly，固定引用公共库与五官邸，不再派生主程序分支。仿真页固定设备，取消单卡试采、设备选择、保存开关和目录选择；保留累积/停稳、全部风场和历史采样，任务始终保存当前目录。JSON、CLI、设备就绪后启动及 Ctrl+C/SIGTERM 取消归新应用。全功能主程序只更新六项固定依赖，仍装配原页面；旧 sim-ui 和既有 Docker 交付不变。

具体接口与版本见 [模块说明](../../modules/README.md)，验证见维护操作。


## 官邸发布与接入（2026-10-26 用户定）

九个具体官邸已分别公开发布（MIT，2026 周涛 / ZHOU TAO）：六个设备仓库提供七种设备，国耀一仓两型号；三个任务仓库各持自己的计划和独立协程。主程序以远端固定完整提交接入，include/ 只保留 Workbench 启动与静态装配，不保存官邸源码副本。各仓拥有具体类型登记、QML 页面与独立构建/验证入口。共享网口表单转入 TaskCore 可选配套；HandleCore 的 Pcap/SimGimbal 在库内唯一编译 Qt 信号实现。运行、重试、取消与保存策略不变，sim-ui/Docker 未动。现行仓库、版本和维护入口见 [模块说明](../../modules/README.md)。

## 官邸分仓前的接口收尾（2026-10-26 用户定）

- 每个具体后端保留 final，通过自身 `qmlAttachedProperties(owner)` 由 Qt 附加对象机制按页面创建并缓存。QML 官邸持有精确类型只读引用，parent 沿 Device → 具体 Handle → Handle → QThread/QObject 构造链传入，由基类构造建立与页面的父子关系，Device 不再调用 setParent；没有中央工厂、全局设备名单或额外所有权缓存。设备页面仅借出只读 GMBFamily / DAQFamily 的 `family` 引用供接入，不要求使用者认识具体页面类型。
- 任务官邸独持累积时间、停稳、运动速度、世界角与保存设置，启动时固定快照，经族基 collectorFor 创建只读请求。任务不读取设备页设置、不计算所有卡的输入范围交集，也不在 C++ 缓存表单。参考任务输入为累积 1..3600 s、两轴任务速度 0.1..360 °/s（默认 10）；型号仍负责既有协议检查、量化或钳制，不携速度的定位协议不使用该参数。
- TaskBase 登记族对象身份；撤单走锁/完成链，QObject 销毁通知移除登记，不保留设备页面映射；预览通过族的只读 withinTravel 与 mounting 查询，绝不创建 Collector。三个具体计划页、运行协程及本轮锁/取消/消费链保持独立。
- TaskCore 的核心仍只需 Qt Core。AcqSaver 作为 DAQ 附加目标 Lidar::DAQSaving；TaskBase 作为 Lidar::TaskSupport；共用设置、运行控制、预览与族专用面板作为 Lidar::TaskUI。附加目标默认关闭，是可选参考实现，不要求其他任务官邸继承。保存路径、格式、独立线程与不排空策略保持。
- 设备 QML 直接继承 UICore 的 ModulePage，按需使用族控件，不再强制 DeviceModule/GMBModule/DAQModule 层级。UICore 的 WorkbenchWindow 只接收两组 ModulePage 列表；应用 Workbench.qml 静态声明七设备、三任务并传入族引用，不再使用 QMLDeviceHub。切页仍常驻，布局尺寸和末尾日志保持。
- 虚拟卡参数归 SimCardConfig，自持 450×200、60 m 门距、频点斜率 1 和计数上限 65535，不依赖国耀类型。角度历史仍在图表内；官邸约定 worldHistory 方法，经后端的直接 QML parent 在主线程取数，后台仅处理快照，无阻塞取数或额外图窗指针。
- 国耀已由一个 LidarQDevice 仓库输出 450×200、640×128 两个不同设备类型，共用协议与模板；其余设备和三个任务各自分仓，具体类型注册和创建随各官邸发布。应用只固定版本、装配与集成验证。


2026-10-26 公共模块已分别发布到公开仓库，应用通过 `cmake/ModuleDependencies.cmake` 声明远端地址和固定完整提交，源码不再保存在应用中；仓库、目标和边界见 [模块说明](../../modules/README.md)。模块归属不改变运行时所有权：族基定义能力，官邸实例维护状态；三个任务官邸已分别公开分仓。Algorithm 不包含 QML/Device 头，标准时间值的界面适配由消费侧提供；线程、取消与保存退出政策保持。下文带日期的旧路径/单模块说明保留其历史依据，现行路径与构建目标以模块说明为准。


这是按当前职责与数据流组织的接手说明。更新至 2026-10-23；迁移起点为 master `8fe18e7`，不是当前实现版本。用户已定的行为与代码核查结果放在一起；尚未决定的功能只在 [待办](backlog.md) 中记录。数值常量、协议字段和算法实现以对应源码为准。

## 程序与目录

程序用于激光测风雷达采集、处理、显示及虚拟设备仿真。当前为 Windows 原生 GUI，MSVC / C++20 / Qt 6.11.2 / QML，2D 图自绘、3D 谱图用 QRhi Surface / Direct3D11；串口用 libserialport，原始网卡通信依赖 Npcap。当前 CMake 明确只支持 MSVC，不要把旧 Linux 会话记录当成已具备跨平台构建。

| 位置/仓库 | 责任 |
|---|---|
| Algorithm | 几何、径向风、风廓线和风场数学 |
| HandleCore | Qt Core 传输、线程、连接与可选串口/Pcap/仿真机制 |
| DeviceCore | Device、Collector、锁与运行槽 |
| TaskCore | 协程/等待器、设备族能力、可选保存/任务业务/族 UI/网口表单 |
| UICore、ChartCore | 通用页面/控件/工作台，以及绘图窗口 |
| SqafDevice、McztDevice、SimGimbalDevice | 三种云台官邸，含型号协议与页面 |
| HfnlDevice、LidarQDevice、SimCardDevice | 三个 DAQ 仓库；国耀提供两种设备 |
| FixedTask、CycleTask、SnakeTask | 各自计划页与独立协程 |
| `include` | 主程序启动壳与静态官邸装配 |
| `cmake/`、`tests/`、`prototypes/` | 固定依赖版本、跨模块验证和原型 |


2026-10-23 用户定：设备所有权与公开入口改由 QML 官邸承担。`QMLDeviceHub.qml` 声明七个型号模块，每个模块通过无状态创建工厂把 final C++ 业务对象作为自身 QObject 子对象创建；工厂不持有设备、不维护清单。C++ `DeviceHub` 删除，Workbench.h 只启动引擎，窗口的 pages 只保存 QML 模块。任务由各自 QML 入口持有 C++ 编排对象，设备官邸向任务登记内部设备；顶层不接收 backend/device/task 属性或含业务指针的模板参数包。任务选取和发起经 QML 入口，协程内部仍走原有 Collector → 等待器 → begin 验型链，不增加逐次 QML 转发。C++ 的协议、解析、锁、Collector、worker 和三种独立协程保持。

2026-10-23 用户定：QML 与 C++ 各自分层，仅在具体官邸处连接。ModulePage 统一持有左侧 TabPane、右侧收缩栏与末尾日志，接收原生 list<Page> / list<Section> 实例，只调整可视父项，不改变 QObject 所有权；不认识业务字段或计划角色。DeviceModule 只定义设备身份，不强制图窗与连接内容；GMB/DAQ 族组织公共控制位置，具体内容允许留到官邸确定。TaskModule 提供设备选取、落盘、运行控制、每实例独立的设置与退场清理，required Section planPage 由三个官邸各自创建；预览和运行直接引用同一个计划对象。删除生产 QmlTemplate.js、viewTemplate/sectionTemplates 与 provider/consumer 装配；不保留备用入口。末端内部以只读精确类型属性拥有唯一 final C++ 后端，根属性不借出，工厂只处理 Qt 创建和 QObject 所有权。三个计划输入页及 C++ 独立协程保持。

从设计上，这是平行层级在末端组合：QML 继承页面，具体页面持有对应 C++ 业务对象，接近桥接的分离思想，但不要求两边每层严格对应。不是跨语言多重继承，也不为套用模式再增加适配层。

布局保持设备 480/0、任务 560/12、侧栏 400 和分隔线 1；单个子页隐藏标签栏，多页显示标签，全部常驻。公共页只声明一次 logMessage，末端转交后端日志一次，时间和最近 50 条只归 LogSection。QML 没有 C++ protected，日志入口和内部后端的访问边界靠源码约定，不宣称反射隔离。原生静态装配要求依赖单向：型号控制/连接分区的 settings 借用表单对象，不再声明包含自身的具体 Module 类型，避免循环类型；七个后端的精确类型属性、工厂约束和 Hub 族类型检查保留。型号参数只作创建输入，表单只有一份可编辑状态。页面关闭沿既有 retiring 与预析构链释放后端；本轮不增加动态 Tab、关停状态或退出排空。 C++ chartParameters、positioningParameters、connectionParameters 等只提供型号事实值，不提供 QML 地址。QObject 反射不构成封装边界。

Qt 元对象登记：模板中间层没有 Q_OBJECT，最近的元对象基类实际是 DeviceBase。具体型号在 Q_MOC_RUN 分支向 moc 明确该基类；普通编译仍继承完整 GMB/DAQ 模板链，避免工具把模板名当作不存在的 QML 类型。验证检查真实元对象父类、精确型号接入和跨族拒收，不关闭类型检查。

末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。 官邸在销毁 Core 前保持其业务回调依赖完整；构造时不启动收包。


2026-10-23 UI 边界：基础输入、Section、Chart 组成业务内容；公共整页、侧栏和日志从 UI/Workbench 移到 UI/Page，由设备基类和任务 QML 继承。型号不重复创建侧栏和日志，窗口只摆放模块及标签。Rail 负责滚动区和末尾日志；LogSection 继承 Section。除公共页从 WorkbenchPage 更名 ModulePage 外，原组件资源地址保持；仍用单一 Lidar 模块，目录边界通过源码审查约束。

2026-10-26 用户要求删除 `Device/Base/SoleOwner.h`：DeviceCoro.h 的 AwaiterBase::Cell 与 RunAwaiter::Orders 改由等待器私有 const shared_ptr 持有，不另建包装类型。它们承载续体/结果与设备账本，不是 Collector 或锁本身；完成回调和取消铃仍显式弱持，执行期间短暂提升。等待器仍不可复制、移动；只在等待器内长期持有强份额，不以 const 冒充禁止复制指针份额的保证。取消、一次性续体及已完成帧消费保持，迟到回调不重新进入已结束的等待。

## 设备与任务

2026-10-26 用户定：GMB/DAQ 族改为组合持有 Device。GMBDeviceBase 继承 QObject，DAQDeviceBase 继承 QThread，只有官邸实现处理线程 run。Device 独持 onStream/onConsume 回调，删除 onCompleted 虚转发；完成帧仍在主线程先提交消费、再通知等待器。DAQWorker、各型号 QObject worker、sink_、独立 QThread 成员和 moveToThread 全部删除。

每个 DAQ run 在工作线程创建局部 QObject 锚点及唯一的型号处理 lambda，排队消息只携只读 Collector 份额，不复制有状态的 lambda。风廓线环及写位置随该闭包在线程内构造、使用和销毁；闭包对官邸只发结果信号，不访问其主线程业务成员。QML 在主线程接收，跨线程 C++ 使用者也必须指定接收上下文。启动用一次 QSemaphore 交接，回调安装后才允许首帧提交，不维护运行/关闭状态位。

末端 Core 析构首句执行 PreDestruction：同步停止 Handle，撤运行槽、释放锁，再销毁派生状态。非 final 传输类和 Device 模板不在析构中调用预析构。DAQ 仍先 quit/wait 处理线程、取消单卡协程，再销毁 Core。任务由完成回调和锁取消链结束；删除 retiring，QObject::destroyed 仅负责移除登记与虚拟卡借用，此时族对象仍存活。

族层的 device 属性借出既有 DeviceBase 机制面，无状态缓存和逐方法转发。QML 状态、名称、日志从 backend.device 读取；安装姿态、信号、型号规格与 objectName 仍归官邸。任务文件名及虚拟卡采样源标识取族对象 objectName，历史查询取族对象的 QML parent。锁、CAS、重试、取消、已完成帧保留、退出不排空政策保持；资源阶段按下述 2026-11-02 裁定更新。makeOnStream/makeProcessor 等回调工厂不再强制类外定义。


2026-10-23 云台行程边界：范围常量保留在各型号配置/词汇中，GMBDevice 不再保存 panMin/panMax/tiltMin/tiltMax，也不提供 getter 或构造参数；官邸对应的四个 Qt 属性已删除。C++ 官邸以 positioningParameters() 交型号行程，QML 官邸选择定位区并给铭辰控制区交相同范围。创建参数按值保存 double，组件创建后 QML 属性自持数值，无需设备成员为参数保活；族层仅决定连接、定位、控制的顺序。

TaskPlanView 将转换后的云台角交给官邸的只读 withinTravel(pan, tilt)，不再自行比较四个上下限。查询与 makeMoveCollector、手动发令共用型号的角度判据，查询不创建 Collector、不成帧、不发令、不拿锁或写日志。生产链由独立协程请求 Collector，再经等待器 begin 提交，保持生成与提交分离；QML 只做转换、预览及手动操作。铭辰预览仅调用 withinAngles，实际运动的 withinTravel 复用相同角度判据并额外检查速度；虚拟型号判据直接检查角度值，不在查询中归一化或钳值。

### 任务页与任务对象

2026-10-20 完成任务两层整理：TaskBase 是抽象族基，负责设备身份登记、启动校验、启停、协程所有权、运行进度和 logMessage。FixedTask / CycleTask / SnakeTask 直接继承它，各自实现一个独立 run 协程并提供业务名称与束数。2026-10-23 装配转归各自 QML 官邸，删除 C++ 主区、分区及计划模板接口。旧 AcqTask、TaskShape、C++ TaskPage 和重复进度转发已删除。三个任务 QML 入口分别拥有具体任务，Workbench 只接模块页面。

任务开始时快照设备名单、波束计划、时间与保存设置，并取得一台云台及多张采集卡的锁。运行中改设置只影响下次启动；当前协程参数是本次运行的不可变输入，不是第二份可编辑设置。另一任务占用同一设备时拒绝启动，停止空闲任务不取消其他页。TaskBase 由独立协程退出时排队确认已结束；CollectionTab 直接绑定任务 running，Workbench 不生成或转发标签状态。QML 所有者销毁时释放业务子对象，设备先按锁/完成链撤单，随后 QObject 销毁通知移除借用，不依赖兄弟模块销毁顺序；每个 final 任务析构首句 cancelRun()，在自身参数拆除前撤销挂起协程并释放锁。

顶部设备组靠左、任务组靠右，“设备”在最左、“任务”在最右。2026-10-20 用户定：每个设备官邸通过 displayName()/subtitle() 提供主名称与副名称，UI 需要完整标识时统一以“主名称 · 副名称”组合，不因是否撞名区别处理。任务的云台/采集卡名单、虚拟卡架设列表、运行范围和涉及设备身份的提示均保留副名称；QML 名单交付 name/subtitle 两个字段。国实副名称为“网口 · UDP · HOM|CDL”；两张国耀主名称均为“国耀采集卡”，副名称分别含 450×200、640×128。所有设备及任务标签等宽，取最宽标签的自然宽度，主名称按粗体预留，切页不改变宽度；窗口最小宽度随标签内容计算。

2026-10-23 页面装配：七设备和三任务自身就是继承 ModulePage 的页面。窗口 Repeater 只创建容器，把已有模块设为可视子项，不创建第二份页面或外层 Loader；QObject 所有者仍为原声明者。pages 只存模块，currentPage 仅归窗口，标签绑定模块状态，页面全部常驻。设备主区 480/0、任务 560/12、侧栏 400、分隔线 1 与最小宽度汇总保持。主区和运行区共用唯一 plan，TaskBase 状态及排队收尾不变。

Task 目录持有 TaskModule 公共任务页、三个官邸、计划输入与预览。TaskModule.sections 按设备选取、唯一 planPage、落盘、运行控制排列实际分区对象；每个实例独持所选云台/采集卡、累积/停稳时间、保存开关及目录。具体官邸只提供计划、预览样式和后端接线。TaskRunSection 从同一个 planPage 读取世界角并调用官邸 start，末端组装完整快照；预览经 settings.gimbal 查询所选 QML 云台。日志和侧栏由公共页面继承，不增加 Task 专用日志缓存。

2026-10-23 用户定：任务的设备选择、累积时间、停稳等待、保存开关和目录 URL 只由各自 QML 官邸持有；业务分区编辑同一份草稿，运行按钮统一调用官邸 start。官邸一次交入所选设备身份、世界角、时间、保存参数及运动参数，C++ 校验登记身份、重复选择、停稳范围与保存 URL，转换为设备族引用、chrono 和 optional<QDir> 后按值进入现有协程。设备登记保留，撤单走锁/完成链，销毁通知只移除登记；登记只存身份映射，不存选中状态，QML 候选及选择使用 GMBModule/DAQModule 的类型化引用，销毁时自动失效，退场通知再移除空项并清理选择。累积输入范围仍取全部已登记卡的交集，与是否勾选无关；实际值由 Collector 按协议钳制。预览直接取 QML 所选云台，删除 C++ 选择回读、表单属性/成员/通知及旧选择槽。三个计划页、唯一 plan、独立协程与排队收尾不变。设置日志归 QML，运行失败仍由实际检查层报告。

启动边界为 `TaskBase::start(gimbal, cards, worldAzimuths, worldElevation, accumSec, settleSec, save, folder, movement)`。官邸对象只用于在已登记表中匹配，运行链保存设备族引用，不保存 QML 参数包。停稳等待允许 2–600 秒，由 GMBCollector 按首次和末次圈内样本的单调钟间隔判断；中途出圈不重置起点，完成仍要求新的圈内回报。未启用保存时忽略目录，启用时要求有效非空本地 URL。初值/边界由 C++ 的 settingsParameters 只读属性按值交入，不成为后端可编辑状态；名称和副名称也直接读后端常量属性，工厂不再汇总描述。注册的两个族表只留设备引用与弱官邸身份；QObject 销毁通知在锁/完成链收尾后移除登记，随后 deviceRemoved 让 QML 清理候选、勾选与已选云台。选择按对象身份匹配，列表删项不会改变其他设备的含义。任务由独立协程退出时排队收尾，锁释放与普通取消保留已完成帧均保持。


三个官邸直接声明 planPage 和主区 Page，TaskPlanView 与运行区引用同一计划实例，创建不依赖分区排列顺序。没有模板地址、provider/consumer 或通用依赖接线。TaskQmlFactory 只创建精确 final 类型并确定 QObject 所有者，末端内部只读属性持有，不向顶层借出。Fixed/FixedTaskPlan.qml、Cycle/CycleTaskPlan.qml、Snake/SnakeTaskPlan.qml 保持独立，环形和蛇形不抽共享 FourBeamTaskPlan。计划保存世界方位角与高度角，预览按输入及安装标定刷新，经 mounting().gimbalAngles() 和 withinTravel 判断可达性，不创建 Collector、不排序；PathStyle 只影响画法。

官邸 start(worldAzimuths, worldElevation) 组装完整快照交 C++ start，检查束数/有限值并将运动参数转换为 GMBMoveParameters；各自协程取得锁后按输入顺序调用 gimbalOf(WorldModel) 与 collectorFor()，在任何采集指令之前验完全部目标。没有自动排序，不把预览的云台角作为任务入参。运行中的 Collector 原型与世界角快照只属于该次协程，UI 后续编辑不修改它们。

Collector 既是请求载体也是结果载体：协程生成 → RunAwaiter 提交给族基 begin → GMBDevice<HandleT, CollectorT> 的 final 实现验型 → Device::start。GMB 族基及模板层 collectorFor 均为 const；具体型号的 const makeMoveCollector 继续负责行程检查、运动参数处理和协议命令组装，不套用 DAQ 的静态工厂直调方式。无需重复写 begin 检查。等待器仍返回带 Collector 的结果，任务读取 measured()、经 worldOf() 换成实际世界朝向，再为各卡生成带当次朝向、sessionTime 和保存上下文的 Collector。不合并生成/提交，不添加 goWorld 工厂重载，不缩减成 bool 结果。

DAQ 的生成入口同样命名为 collectorFor(accumSec, context)，与 GMB 统一表达“只生成 Collector”。模板层直接调用具体 Collector 的 createPrototype，外部通过族接口调用；任务与单卡测试均把原型交等待器，再经 begin 验型启动。生成和提交保持独立，不保留旧 acquire 兼容入口。

### DAQ 启动参数与界面边界（2026-10-23 用户定）

DAQFamily 不再提供 prepare、accumMin 或 accumMax；具体官邸生成 acquisitionParameters 值，DAQControl 创建时接收，任务 QML 对已登记各卡取范围交集。界面约束不代替协议约束：国实、国耀、虚拟 Collector 在构造时将累积时间钳入型号范围，makeSelf 保留实际值。国实只用于看门狗，固定双包不变；国耀 buildStart 返回 AA 01 和大端 uint16 秒数，与手动下发共用编码。每次 begin 发参是软件路径变更，实卡重复设置的效果和首帧参数生效时刻仍待接机确认，不声称参数设置会重启一帧。

DAQModule.qml 独持单卡累积时间、保存开关和目录 url，DAQControl 编辑官邸的同一份状态；控件不另存，C++ 也不缓存。型号 acquisitionParameters 仅交范围、默认累积值和当前工作目录的初始 URL，原默认目录不变。开始按钮调用 startTest(accumSec, save, folder)，后端在启用保存时校验非空本地 URL、转换 QDir，然后把累积秒数及可选目录按值交入协程；后续编辑只影响下一次启动。界面直接显示文件 URL，不拆解百分号编码，旧 saveDirText 与所有设置属性/写口/通知已删。国耀手动下发同样显式接收 sendParams(accumSec)，仍由协议层钳制并编码。设置变更日志由 QML 官邸发出，启动失败由实际检查层记录。单卡停止只保留公开 cancelTest()，函数体直接 testCoro_.reset()；空槽、已结束及运行中协程都走同一入口，不增加状态判断。QML 停止按钮调用 cancelTest 并记录操作日志，预析构使用同一取消逻辑；末端仅通过同名槽接入 Qt 元对象，旧 stopTest/onTestStop 删除。任务设置也已迁入各自 QML 官邸，见前述启动边界。onConsume 仍在具体构造函数直接接 worker。

### 一束数据怎样通过程序

任务按计划取得一台云台和若干采集卡的占用令牌，先确认设备具备开采条件。云台移动并满足收集器的到位/驻留判据后，任务把实测世界朝向、保存根目录、会话目录和 sync 写入各卡 Collector 的不可变 DAQParameters，再同时开采。每张卡收齐后，在主线程先发 onConsume，将具体 Collector 排队交给自己的 worker，再通知协程。全部卡成功后才计一束、开始下一束；任一卡失败或任务取消时整组仍失败，但已完成卡的数据继续处理。没有独立的协程“停稳睡眠”阶段。

单卡测试走相同采集与处理链，但没有云台位形输入，不生成方向完整的风廓线。虚拟卡的谱依然受其实际架设云台的指向影响；这与“测试模式不做风廓线”是两件事。

### 各层边界

2026-10-24：HandleCore 公开独立库提供核心和可选串口 `Lidar::HandleCore` / `Lidar::Serial`，本项目 `cmake/HandleDependency.cmake` 默认从 `https://github.com/Lateef-ZHOU/HandleCore.git` 拉取并固定完整提交，主程序及探针共用。通用 SerialHandle<Framer> 实现 conn 四口，onRX/onTX 保持纯虚；SerialPort 提供参数与枚举，额外依赖 libserialport，核心仍只需 Qt Core。应用 PelcoDHandle 负责四字节命令封装和单帧 RX，PelcoDFramer 先按协议拆分串口块，所有完整帧同步交给原 Sink；半帧状态按值随连接生灭。成帧器用固定七字节窗口并保存各字节的读取块 RxTime，支持噪声重同步，不承诺硬件字节时刻。重连时自然重建状态；HandleBase、Device 所有权、关闭和裁决链不变。波特率接收正整数，流控和有限写超时显式交入；原 9600/8N1/无流控/500 ms 默认保持，256 字节块和 100 ms 读取超时不变。写口互斥保护主动命令与 Reject 回包，读取独立。Windows/Linux 使用同一实现；见 [依赖说明](handle-dependency.md) 和 [协议验证](../../tests/serial-protocol/README.md)。

同日 PcapHandle/PcapProtocol/PcapInterfaces 迁入可选 `Lidar::Pcap`，依赖 libpcap >= 1.10.0。应用仅保留 PcapForm 表单适配。worker 在原单句柄上收包、解析及更新 ARP 原子快照；所有实际发送在所属主线程，主动 send 同步返回结果，ARP 应答和学习后补发深拷贝排队、弱持原连接，重连或关闭不续命旧连接、不改发新连接。HandleBase 和串口源码不变。Windows 用 pcap 名单配合系统适配器取得名称/MAC，Linux 从 AF_PACKET 取得 MAC；没有 QML 依赖，也未扩展 VLAN、其他链路头和分片。

| 类型 | 拥有和执行 | 不承担 |
|---|---|---|
| `Handle<Param, Conn>` | 连接资源的工作线程、收发、到料时刻、连接重试 | 任务的业务完成判据 |
| `Collector<Feed>` | 一次操作的参数、收集状态、完成判据、启动/停止指令、超时值；具体 DAQ Collector 解包并保存 double | 长期设备身份、页面状态、拟合与风反演 |
| `Device<Handle, Collector>` | 当前运行槽位、锁校验、看门狗、结果交付 | 谱算法、任务循环 |
| `GMBDevice` / `DAQDevice` | 对外设备族接口、begin 验型、设置与 GUI 数据出口；DAQ 管理 worker 并触发 onConsume | 跨设备任务编排、拥有 QML 图表 |
| `DeviceCoro` | 一组设备占用、异步等待与协程帧寿命 | 业务波束计划 |
| `TaskBase` | 设备身份登记、启动校验、启停、协程持有、进度和运行日志 | 具体波束遍历规则 |
| `FixedTask` / `CycleTask` / `SnakeTask` | 业务 QML、各自唯一 run 协程；输入与预览由页面持有 | 解码采集卡帧 |

Device 模板层提供组合所有者使用的 C++ 机制入口，未注册 Qt 槽；族和官邸保持外部业务入口，QML 只读机制属性。

设备状态文案归 CollectionTab；DeviceBase 只提供按需回读的 isOpen/isLocked/holder。QML 官邸以 deviceState 转交机制面，标签订阅连接/锁完成事件再生成提示与颜色；不保存另一份状态。不再用 statusChanged、finished 或属性绑定中转。具体阶段和独立协程收尾见下文 2026-11-02 裁定。

运行槽位是原子 shared_ptr，空表示无当前操作。DAQ/GMB 的 begin 仅在外部族入口 dynamic_pointer_cast 一次，错型号在装运行槽和发送命令前拒收；内部 Device 持具体 Collector，完成结果交协程时才上转族基。const makeSelf 精确返回 shared_ptr<自身类型>，由 CollectorLike 与族归属 concept 合取约束；每次启动/重试都清空收集状态、保留配置和不可变消费上下文，不再通过族基虚工厂或重试转型。发送启动报文失败时，有看门狗则沿既有重试恢复；没有看门狗时撤销仍在槽内的请求并返回拒收，避免无限等待。若收包已抢先完成并摘槽，则保留已经排队的结果，避免重复完成。

2026-10-25 用户定：Device.start 将原准入条件分开报告，缺少 Collector、canEngage 不通过、已有未结束请求各记录一次设备日志并返回 false；判定顺序、状态更新和发送策略不变。未连接与占用不符仍合用一条拒绝文案，实际发送失败继续由 Handle 独自报告。日志源接口和 connectionChanged 的既定边界保持。

2026-10-25 用户定：七种具体 Collector 使用私有配置构造函数，静态 createPrototype 返回 shared_ptr<const 自身>；实际原型对象以 const 构造，DAQ 谱数组默认为空，不做 reserve/resize。DAQ createPrototype、GMB makeMoveCollector 和族级 collectorFor 均交只读份额。makeSelf() const 只读不可变配置，新建可写对象后分配并清零自己的数组：国实为 HOM/CDL 两路，国耀两规格和虚拟卡为单路；云台只有小型内嵌观测，每次重置即可。Device 在主线程首次提交和看门狗重试时调用 makeSelf，数组备齐后才发布给收包线程；完成时仍以 shared_ptr<const Collector> 交 onConsume 和等待器。不加角色标志、第二种类型或收包时懒分配，已完成结果仍可作为新请求的只读原型。

makeSelf 的并发前提是实现只读不可变配置、不访问 worker 正在写入的收集区；正常返回必须交出非空、独立的新对象及初始收集区，不能返回原对象。启动与重试直接使用返回对象，不以空份额表示工厂失败；DoneFn 的空结果才表示取消/失败。const 本身仍允许读取收集区；CollectorLike 对工厂仅检查 const 对象上可调用及返回 shared_ptr<自身类型>，不能验证非空、独立性、函数体或读区隔离。上述行为是工厂实现契约，不是 const 或 concept 自动保证。工厂中 new 后立即交 shared_ptr 管理，以兼容私有构造且不增加 friend 或构造钥匙类型；相较 make_shared，对象与控制块分开分配，换取原型不再占有整帧数组。

2026-10-25 用户定：CollectorLike 同时检查 feed 的成员指针类型，确保其声明来自 Collector<Feed>；正常继承和单纯 using 保持可用，同名隐藏或重载拒绝接入流水线。公共 feed 仍在 onFeed 前后检查 settled，不增加完成标记。settled 为 false 包括初始和正在收集两种情况；完成后不再进料，主线程与处理线程可以持只读份额。Collector 基类禁止对象复制移动；具体型号的私有构造另行限制外部直接构造，调用方只能取得工厂返回的共享份额。

看门狗仅在 timeoutMs() > 0 时启用，非正值（包括 NoWatchdogMs）均不设表。重试通过 makeSelf、CAS 替换和 buildStart 开始新尝试，不发送 buildStop；停机命令仍只在撤单路径发送。命令表是否为空不决定是否启用看门狗，不以常发流等型号特征推断该策略。

国耀 Collector/Device/处理工厂 以几何配置为模板参数，450×200 和 640×128 是不同类型，UDP 长度和包数由配置派生。需要 Q_OBJECT 的设备使用非模板末端类声明信号和属性，模板保留共享流程。三种云台各自实现 final Collector 子类，按 GMBParameters 构造；共享到位/驻留实现与 measured() 读口，目标位形从 GMBParameters 读取，仍可进入同一个 GMBFamily 接口。混合采集名单继续使用族基，不限制采集卡组合。

收包线程先执行 `onStream`，再尝试给当前收集器喂料。因此云台空闲时仍更新角度。完成结果要以原子比较交换确认它仍是当前一轮，旧轮迟到结果不会完成新轮；完成回调回到主线程。普通停止则撤掉运行槽位、发送停止指令并以空结果通知等待者。撤单不以 isOpen 预判：始终将 buildStop 命令交给 Handle，连接或发送失败由 Handle 报告，并继续以空结果通知等待者。预析构进入 Handle.stop 时先同步撤单并发送，随后才促断等待；已撤销的运行槽不会再次发送。空命令表仍不发送、不报失败。Device 的 onStream 是必传回调：DAQ 原样交回字节，GMB 解码并返回位形，型号级 decodeStream 保持纯虚。

DAQ collectorFor 为 const，直接调用具体 Collector 静态工厂；单卡测试的会话目录名在循环前生成。处理 lambda 归 run 局部作用域，见上方组合与线程边界。

完成权由收包线程 CAS 摘槽确定。赢得完成权的消息自持帧，主线程调用 onConsume 回调，将只读完成帧排队给线程内锚点，然后调用等待者。取消或其他卡失败使等待者失效，不撤回这个帧；取消/重试先摘槽则旧尝试 CAS 失败、不消费。完成消息仅在 run_ 为空时停看门狗，不另存计时器所属状态；新启动即使不设看门狗，也先清理旧表。GMB 不安装完成消费回调，角度已由 onStream 连续发布，到位不重复绘制。

运行槽有四条修改路径：主线程 start 确认空闲后 store，stop 经 teardown 用 exchange 摘空；收包 dispatch 喂完后 CAS 摘空以赢得完成权；主线程看门狗 makeSelf 后 CAS 替换旧状态。只有主线程装入新状态，收包线程只能摘空，因此完成消息在主线程连续判空、停表期间不会出现新的启动；此处不泵事件，也不在两步之间调用业务回调。若读取到非空后 worker 才摘空，本条消息保留计时器，由后续完成消息或单次超时处理空槽。捕获的 st 只负责本次交付，不拿当前 run_ 替代结果，不用 run_ 判空来过滤已完成帧。

句柄连接资源由具体连接对象持有；工作线程持强引用，其他线程通过原子 weak_ptr 提升后使用。参数变化时重启连接，关闭要打断阻塞/事件循环并等待线程退出。不能为了访问资源提前拆掉这份寿命保证。

2026-11-02 用户定：HandleCore 定义 ResourcePhase（AboutToAcquire、Acquired、AboutToRelease、Released）。连接和锁分别使用 connectionChanged(phase)、lockChanged(phase)。Handle 主动 stop 在所属线程促断前同步发 AboutToRelease，Device 撤单/释锁、激光 QML 尝试关光并停表；其余连接阶段来自 worker，完成阶段回读事实。每次重连也发 Acquired/Released，但不发 AboutToRelease，重连策略与任务保留不变。锁只在实际变化后通知 Acquired/Released。删除 DeviceBase.statusChanged 和 finished 状态中转，三个只读属性不另设缓存；QML 官邸借出 deviceState 供标签回读。任务只由自身独立协程退出排队通知收尾，不依赖设备状态。同步收尾槽不得重入启停、销毁对象或泵事件，自动重连的 Released 不用于撤单。

### 设备预析构（2026-10-20 用户定）

Handle 上传（2026-11-03）：Device 直接实现 onData 虚函数，不再通过 makeDispatch 构造上传闭包。Handle 内部为连接循环构造的 std::function 回调 仍承担字节裁决，不与对外上传混淆。等待器完成回调、取消铃和异步投递各自保留原有生命周期职责。

本轮同时核查上层回调：AwaiterBase 在挂起时现场创建 Resumer，交给完成和取消通道，按用途持有且弱观测 Cell；DeviceLock.ring 的局部复制保护同步恢复导致的换铃；State.done 在重试时保留旧、新尝试各自的完成份额；SimCard 的 capture 随重连参数和当前连接快照保存，deliver 移入工作线程连接并在事件循环退出后撤销。上述均非固定闭包的闲置成员副本。Task retiring 接线、Qt 排队闭包与绘图局部 lambda 无同类成员重复，串口/Pcap 的局部桥接负责不同的调用签名，保持现状。

外部通过正常析构释放设备；经 DeviceBase 指针销毁时，虚析构进入末端 final 类。末端析构首句调用私有 PreDestruction，父层 protected 实现仅供继承链显式接续，不存在外部可用的预析构入口。QML 所有者正常释放业务对象；运行借用先由锁/完成链撤销，登记引用在 QObject 销毁时移除。独立原型仍按 engine → card → gimbal 逆序销毁。

关停入口只属于线程源：Handle.stop 负责所属线程/禁止自等待检查、促断及同步等待。DAQ.stopWorker 负责处理线程 quit/wait。最终 Core 或独占它的桥接器先同步关闭来源，再清理被访问状态；不保留 stopReceiving 等薄转发、第二条停止链或状态位。Qt 销毁会移除排队消息，但不能替代在途上传的同步等待。

处理线程退出时局部处理 lambda 与 QObject 锚点在该线程内销毁；主线程同步 wait 后继续取消与销毁，不迁移线程归属，不排空保存。

现有 DAQ 处理器只持计算数据和风廓线环，不含定时器、套接字等依赖所属线程事件循环的资源。wait 成功返回后不再有处理线程访问，主线程因此可执行这些资源的清理。此依据与 Qt 对“确认对象未在处理事件时可从其他线程删除”的说明一致，见 [Qt 线程与 QObject](https://doc.qt.io/qt-6.11/threads-qobject.html#per-thread-event-loop)；不把接管解释为任意 QObject 的线程归属自动改变。DAQDevice 先声明 QThread、后声明 const unique_ptr 处理器，确保等待线程退出后，处理器在主线程析构时 QThread 对象仍存活，随后才销毁 QThread；独占持有方式及关闭逻辑保持。

本次实际依赖核查：视强 decodeStream 在收包线程读写 echoPan_/echoTilt_，铭辰读写 status_；它们在末端预析构中都未被改动，由 Device 关停保证随后成员销毁安全。虚拟云台解码不访问派生数据。采集卡 onStream 只转交字节，DAQ 处理 lambda 只读已完成 Collector、写闭包自己的风廓线环，只借官邸发结果信号；官邸预析构先等待处理线程退出。虚拟卡 SceneSlot/型号参数/历史查询均在主线程，后台只用采样快照。今后应按这些访问依赖和清理边界审查，不能只因存在继承层或虚函数就追加重复关停。

`DeviceLifecycleLayer`/`FinalDevice` 在各层内部接收实际成员指针类型，检查本层声明和类型属性，不公开私有入口；析构首句、先等待后清理、父层接续仍靠纪律与针对性测试。测试覆盖具体类型/基类指针销毁、在途回调与 worker 屏障、积压完成和角度消息随设备销毁失效。完成消息只在 run_ 为空时停看门狗，不能停止仍在运行的新尝试。真实硬件阻塞唤醒仍待实测。退出允许放弃积压帧及未结束的保存，不新增排空、保存等待、全局关停禁入或结果汇报；普通任务取消保留帧不等于程序退出保证全部落盘，完整裁定见待办“退出收尾的范围”。

### 锁与销毁

2026-10-25 用户定：DeviceLock 的 arm/ring 仅在主线程调用，ring 在当前调用栈同步执行回调，可能立即恢复协程。回调实现须保证依赖存活或安全失效，并允许同步重入和重复触发；当前等待器捕获的弱引用保证 Cell 销毁后静默返回，DeviceLock 不代管任意回调的依赖寿命。局部回调副本只保活当前调用，const 不代表线程安全；回调非空也不代表等待仍有效。

RunAwaiter 的空原型在 begin 被拒收后，仍会进入析构收尾。析构统一把空 Collector 和未完成 Collector 交族 stop，出示原锁走既有验锁撤单：已启动的同组请求撤销，不撤销其他令牌的请求；已完成帧的消费链不变。不新增运行标记、锁或转发。makeSelf 的非空返回契约与外部空原型的拒收路径分别处理。

2026-10-25 后续修正：每项调用 begin 前先用 exchange 将输入原型移出账本，临时份额维持至 begin 返回；等待期间空项表示尚未收到本轮结果，只有完成回调可以填回结果。因此，输入原型即使已经 settled，也不会被当成本轮完成，取消时仍沿空项撤单。设备与结果的对应关系继续保留，全部回调完成后仍复制结果名单到 Cell；不把“移出原型”解释为删除整个结果账本。promise_type::locked 已删除，DeviceCoro::locked 直接检查 held()。

2026-10-25 用户确认：Device 首启保留 makeSelf。shared_ptr<const Collector> 是只读输入，Device 必须按不可变配置创建独立的新收集区供收包线程写入，不能在调用者提供的对象上进料，也不复制旧收集状态。等待器移出原型只消除自身在等待期间对输入的留存，不将该输入变为 Device 的可写对象；云台重复使用原型、已完成输入复用和看门狗 makeSelf/CAS 均保持。

RunAwaiter 的构造与提交分别位于构造函数和 await_suspend → onSuspend。当前生产调用在同一个 co_await 表达式内连续执行，二者之间没有排队或异步等待，但构造函数只接收请求，提交时才取得完成回调，因此原型暂存在现有 orders_ 槽中。每项调用 begin 前移空该槽，调用返回后等待器不再持有已提交原型；结果回调另填本轮成品。不在构造函数发令，不另增原型成员或留存到整个等待期。

2026-10-24 用户定：Device.send 保留 canEngage 准入检查，拒绝时统一记录“设备未连接或正被占用，指令未下发”，不重新读取 isOpen 区分日志。通过准入后，实际发送失败仅由 Handle 报告；teardown 不检查连接、不因发送失败中止本地撤单。isOpen 仍供准入及界面状态读取，不新增状态缓存或发送模式。

`DeviceLock` 是身份令牌，不是互斥量。对象禁止复制、移动及赋值，shared_ptr 份额仍可共享。令牌在构造时接收并只读保存 holder，名称随锁存在；取消铃仍可由协程换装。DeviceBase 仅持有共享锁，holder() 从锁读取，tryLock 只接收锁，不另存名称。释放一台设备的份额不会清空其他持有者所见的名称。任务创建时尝试占用全部设备，部分失败会释放已取得的部分。设置写口和操作入口统一用 DeviceBase 的两级只读判断：lockMatches 只验占用令牌，canEngage 再要求连接。GMB setMounting 直接使用 device().lockMatches，不再设置 canWriteMounting 等逐操作虚检查口；离线标定仍允许。空令牌允许未被任务占用时的直接操作，并不创建实际占用。

`DeviceCoro` 负责占用的获取与释放；等待器用可失效的单一所有者单元避免销毁后回调恢复协程，同一等待只恢复一次。主动关闭、取消、页面销毁要能解除等待；瞬时掉线保持 Handle 自动重连及原重试机制。QML 官邸持有业务对象；设备按上述预析构链等待线程、同步撤销跨设备借用，然后清理其依赖状态。

2026-10-25 用户定：LockRequest 按值成为成员协程的第一个显式形参，promise 从帧内请求移动接管设备名单和 holder，协程体不再使用移出后的请求内容；名单只由 promise 保留用于试锁回滚和结束放锁。DeviceCoro 的裸句柄构造为 private，外部仅接收协程返回对象，不能直接交入空句柄或重复接管句柄。

AwaiterBase 仍先执行 onSuspend，接受全部请求后才登记续体和取消铃。完成回调经 Device 排队到主线程，在 await_suspend 返回后到达；提交期间不泵事件，不支持 begin 内同步完成。C++ 在调用 await_suspend 前已经挂起协程，延迟登记用于避免提交过程中重入并销毁等待器。恢复前 exchange 摘掉续体，拒收路径从未登记，因此 await_resume 仅移动返回结果。弱引用失效与空续体共同防止迟到或重复恢复；正在执行的回调可暂时保活 Cell/账本，不能宣称其寿命与等待器严格相同。

2026-11-17 用户定：AwaiterBase 构造须分配 Cell，不声明 noexcept；构造失败允许向外传播，协程体内仍沿既有 unhandled_exception/final_suspend 收尾。单设备 RunAwaiter 用 emplace_back 在最终账本位置构造 Order，避免临时 Order 再次复制请求中的 const 成员。仅删除这一次构造中转，成功时整本复制到 Cell 的行为及等待器分层保持，不新增异常诊断。

2026-11-18 用户定：AwaitableDevice 拒绝引用类型的 Request，保证账本请求槽按值持有；普通及 const 值类型不受影响，不自动去引用或新增副本。unhandled_exception 吞掉协程体未处理的异常，随后经 final_suspend 放锁；仅纠正旧注释，不改变异常处理策略。等待器合并、成功账本复制和异常诊断继续暂缓。

2026-10-25 用户定：完成汇总改为 allCompleted，仅判断本轮结果份额是否全部非空；非空成功成品由 Device 完成链保证，不再调用各 Collector 的 settled。析构仍保留空项或未 settled 时撤单的判断，覆盖部分拒收后尚未提交的原型。HeldLock 在 await_resume 移动交出暂存令牌；单设备 RunAwaiter 直接初始化基类、就地加入唯一账本项，避免 initializer_list 的额外 shared_ptr 复制。两处都只减少份额交接，不改变锁持有者、数据所有权或等待器分层。全部接收才挂起不代表采集数据原子回滚，已完成帧在整组失败或取消后仍由设备消费。

析构仍先摇取消铃、再无条件 destroy；安全取消要求协程体收到空结果后退出、不得再次挂起，到达 final_suspend 不由 ring 自动保证。持有者只能在帧挂起或结束时销毁它，不能从帧正在执行的同步回调中删除自身。等待器分层、账本成功复制、异常吞掉策略和现有取消链未改；暂缓事项见待办。

旧 DAQDeviceBase::consume、消费端再次转型、AcqTask::deliver 与单卡测试的消费回送已删除。运行时类型保护集中于 DAQ/GMB 的 begin；任务不读取 DAQ 谱数据，worker 直接接收具体 Collector。DAQCollector 不再保存统一字节缓冲或提供 frame()，仅共用进料契约、消费上下文与帧时刻。各型号 constFrame() 返回自身成品的 const 引用；未完成返回空对象。引用随 Collector 存活，异步信号/保存按值持有 QVector 的共享份额；完成之后不会再进料。

DAQCollector 的对象复制/移动禁令由 Collector 基类统一提供，本层不重复声明；四种具体采集卡规格与共享指针份额的身份约束由 tests/collector-data 编译期断言验证。族基构造要求派生构造显式交入已由官邸 paramsFor 校验的 DAQParameters，没有默认参数静默补空配置；现有型号已显式转交。frameTime 由型号按协议写入当前帧的到料时刻，未完成时允许随换帧更新，完成后公共 feed 不再改写。makeSelf 保留不可变 DAQParameters，重新建立初始帧时间与独立收集区，不复制旧尝试的观测；parameters() 只读借出请求参数，引用不得超过 Collector 寿命，异步消费通过持有完成份额保活，不增加共享上下文对象或有效标志。

### 到位和任务形状

到位比较的是各关节圆周差的最大值，目标类型是 PanTiltModel。驻留使用单调钟，任务页的“停稳等待”就是收集器的 hold，最低 2 s，不额外叠加型号等待或协程睡眠。

GMBCollector 不重复声明复制/移动禁令，对象身份约束由 Collector 基类统一提供；三种具体类型仍不可复制、移动或赋值，共享指针份额不受限制。Clock 是私有计时实现，kMinHold 仍是公开业务下限；编译期验证见 tests/collector-data。

**现行且历史已接受的边界**：第一次进入容差圈记起点，以后圈内样本更新末次时刻；中途出圈不清除起点。达到起止时长便可完成，因此不是“连续留在圈内这么久”。改成连续驻留属于行为变更，不能当无争议修复。

停止回报不会推进末次圈内时刻，单独调用 settled 不随时间流逝变成完成。完成后公共 feed 不再写入实测位形；makeSelf 只复制不可变配置，重试重新开始到位观测和计时。针对性验证见 tests/collector-data 的 gmb_collector_dwell；该用例不替代 Device 看门狗 CAS 与取消链测试。

当前任务相位是 Idle / Moving / Acquiring。定点只做逐束产物，循环按 `0→1→2→3` 重复，在 3 采集后触发风廓线计算并更新 sessionTime。计划的空目标原因是超出设备行程，不是几何反解无解。细节查三个具体任务的 run 协程与各型号 makeMoveCollector。

**蛇形顺序（2026-10-20 用户澄清）**：先单独采集 0，不触发风廓线计算、不更新 sessionTime；随后循环执行 `1→2→3→2→1→0`，在循环内的 3 和 0 采集后分别触发风廓线计算、更新 sessionTime。转向时不重复采集端点。首个 0 属于循环前的准备段，应由顺序代码表达，不应为合并不同任务形状而在循环中维护 first、stride 等编排状态。

**当前实现（2026-10-20 用户定）**：TaskBase::start 通过虚函数进入 FixedTask::run、CycleTask::run 或 SnakeTask::run，一种官邸对应一个顶层协程。定点移动在采集循环外；循环用正序循环；蛇形先采 0，再以正向、反向两段循环表达往返。没有 TaskShape、nextBeam、syncAt、first、stride、at；普通循环下标和 GUI 进度保留。moveTo/acquireAt 仅构造等待器，所有 co_await 留在具体协程，共用原有本帧锁与取消铃。

开采前把 sync 放入端点束的 DAQParameters，各卡完成后通过 onConsume 交 worker 计算；协程在该束全部卡成功后更新 sessionTime，下一束才使用新会话。协程不等待 worker 的风廓线计算完成，普通取消或整组失败不撤回已完成卡数据。

## 坐标与数据

### 先区分位形和朝向

位形包含每根关节转到哪里；朝向是整体旋转，多个位形可以具有同一朝向。协议解码后、到位判据和设备行程都用本机位形，不能绕经 SO3 再拿典范角代替实测关节量。

- 对外角量用度；SO3 的 exp/log 与局部三角运算使用弧度。不要再建一套“全栈弧度”转换。
- Joint 的窗长都是整圈：方位/水平为 [0, 360)，高度/翻滚/俯仰为 [-180, 180)。构造折进窗，不把俯仰 120° 坍缩成另一支。设备可达行程另由设备层约束。
- `intrinsicXYZ` 反解选择高度在 [-90, 90] 的典范表示，极点将第三轴折入第一轴；返回值恒有解。PanTilt 取前两轴，忽略目标翻滚。
- `worldOf` 使用安装姿态把关节位形转成 WorldModel；`gimbalOf` 反向生成目标位形。WorldModel 作为下游载体是用户已定：类型同时明确参考系，不换成裸方向向量。
- 世界角在俯仰越过 90° 时出现方位跳 180°、高度折返，是表示变化；到位判据不受此折返影响。

协议 ↔ 本机角的边界在型号 Vocab：铭辰俯仰为 `90 - code/100`，平视上报码 9000；视强 Pelco-D 俯仰码为 `(36000 - angle*100) % 36000`，0 为平视、抬头为正。铭辰俯仰行程 -2～92°，视强和虚拟为 0～90°。不要从厂家手册里的原点解释再给上层加转换。

视强预置位设置/调用/删除分别为 0x03/0x07/0x05；200 设置为实时回传、调用为查询，211 设置关自检、调用开自检。铭辰扇扫起止各自换码，不调换顺序。这些功能在当前版的硬件确认状态见待办；厂家原件位于 `docs/sqaf/`、`docs/mczt/`。

### 谱与风

谱是行主序矩阵：行是距离门，列是频点。Handle 继续交 QByteArray；各具体 Collector 在收包回调内直接解成 QVector<double>，没有整帧字节中转。worker 通过 constFrame() 只读成品，继续执行拟合、风反演、出图和保存，不再二次解包/分配谱数组。

- 国实的 HfnlFrame 含 hom/cdl 两个数组；累计元素偏移决定通道，支持一个合法包跨通道分界。HOM 为大端字中的两个有符号 21 位量平方求和，CDL 取低 42 位；都先明确整数含义，再精确转 double。空包、非 8 字节倍数或超过剩余帧容量的包整包拒收，不保存半个元素。时间戳取第一包有效数据的到料时刻。
- 国耀按包序直接写入 double 单数组，载荷仍是主机序 quint16，包头仍按大端解析。两规格的长度、魔数、包序检查、帧号变更重置计数和包序 1 盖章保持。既有不做包去重、换帧不清数组的取舍不变，不能据本轮改造宣称解决了重复包计数问题。
- 虚拟句柄仍合成并发送一整帧 quint16 字节；SimCardCollector 校验长度后一次加宽为 double。采样噪声、累积、饱和和量化不变，没有增加绕过 Handle 的共享旁路。

**采集方式与帧边界（2026-10-18 用户澄清）**：国实是命令触发的单次发送，发完本次数据后停止；缺包导致收集器无法收齐，看门狗超时后丢弃本次未完成收集器、重新启动采集。这是现有协议特性与恢复方式，不列为“旧采集尾包混入新采集”的待修问题，也不据此要求新增 abort 命令。国耀是常发流，代码使用功率谱 ID（包头 FrameID）区分帧，ID 变化时重置计数、按 PacketIndex 写入本帧位置，收齐后交付；帧间区分机制已经实现，不是尚待补齐的功能。该澄清不改变上述包校验、计数或重试实现。

所有现有设备整数功率均在 double 精确整数区间内。2026-10-18 用户定：新功率谱文件统一小端 IEEE 754 double，无头、行主序、现有路径和尺寸保持；不兼容旧 uint64 文件，未来需要时另写转换工具。AcqSaver 按值保活后 move 给独立线程，全程 const 校验/写出，不分离共享谱、不另建整数数组；非有限或负数拒绝，允许小数及大于 2^53 的有限值。编译期约束当前直接写入平台为小端 binary64，检查建目录、打开、完整写入与 flush，失败报 Qt 诊断日志。flush 不等于断电持久化；同日后续用户明确不增加 detached 退出等待，接受进程退出时保存中断。验证见 tests/spectrum-save/README.md。

2026-10-26 用户定：AcqSaver 的径向风、风廓线保存同样检查建目录及打开结果；文本写完显式 flush，检查 QTextStream 状态，再检查 QFile::flush，失败就地记录路径和诊断。Qt 文本流内部刷新导致的失败归写入失败，后续显式文件刷新失败单独记录。不增加结果回传、保存管理器或退出等待。径向风入口以非 const 值参数接收 channels 后 move 交线程，写入函数仍以 const 值参数持有共享数组；风廓线继续共享 const 整帧，调用者只提交非空帧。dateText 仅内部单次使用，已并入风廓线 Date 写出并删除公开口；其余三个格式化入口仍供任务及 worker 使用。小端 double、文本字段顺序、小数位、NaN、路径及本机日历时间格式均保持。

2026-11-01 用户定：非均匀图表和保存能力已接入 Windows 程序。AcqSaver 保留均匀 `RadialChannel`（tag + ws/cnr，旧格式无位置）与均匀风廓线入口；新增 `NonuniformRadialChannel`（tag + 斜距 ranges + ws/cnr）及 `NonuniformVerticalWindProfilePtr` 重载。径向风文件追加每通道 `Range<小写tag>`，风廓线原 `High` 字段直接取 heights；位置均以米为单位，分别沿用六位/四位小数。仅非均匀提交入口检查长度相等及位置有限严格递增，整组失败不触碰文件，IO 不重复校验。没有均匀化转换、额外高度数组、源对象回调或退出保存排空。CDL5 三路物理风速/CNR 与反演仍待中频等参数确认；现行原谱保存未改变。

线协议和虚拟量化未变。绘图的短帧补零只属于显示层，Collector 未完成的帧不会送去反演。解析为串行逐包工作；收包微基准及硬件验证边界见 tests/collector-data/README.md。

径向风使用 GaussFit 的高斯峰参数，峰位经型号斜率/截距转成 m/s；CNR 按高斯峰积分与整行噪声底计算。`RangeGate::rangeOf(k)` 是唯一门到斜距入口，即 (k+1) × 门距，型号常量在对应 RunSide/Config 中。

风廓线使用实际世界方位/高度角组成设计矩阵；高度为斜距 × sin(高度角)，不是 cos。风场坐标是 ENU（东、北、上），气象风向是“来向”，水平分量为 u = -speed·sin(direction)、v = -speed·cos(direction)。反演、真值和文件遵守同一口径。

2026-10-21 用户定：共同产物 `VerticalWindProfileUnit` 按值保存 `RxTime at`、`startHeightM/heightStepM` 和 `vector<LinAlg::Vec3> winds`，发布为 `shared_ptr<const VerticalWindProfileUnit>`。第 i 层高度为 start + i × step，单点也保留实际步长；不保存结束高度或高度/速度/方向数组。空帧、非有限起始高度或非有限/非正步长不可采样或入图，单层采样取唯一向量。windAt 按高度直接定位相邻点，ENU 线性插值，覆盖外取端值，精确节点不受相邻缺测影响。缺测现使用 std::optional<Vec3> 的 nullopt，与有效零向量区分（2026-11-12）。WindProfile::Calc 接收末束 RxTime，直接存最小二乘解出的 ENU；起始高度和步长仍来自实际平均高度角与距离门间距。worker → 设备 → QML → 风羽图及保存共享同一帧。VerticalWindProfilePtr 的 Qt 元类型声明和 QML 匿名登记与数据类型同放 VerticalWindProfile.h，独立 VerticalWindProfileQml.h 已删除（2026-10-21 用户定）；登记不展开数组、不转换时间。JSON 风文件保留字段/路径/精度，保存时才计算 HSpeed/HDir/VSpeed 与 High，不创建中间数组；当前 JSON 缺测输出 null。

国耀主配置中的 `DBinDist`、`Freq2WsSlope` 值 1 是待实测标定的已知占位，不凭常识回填；虚拟卡使用其明确配置的几何和换算参数。远端低 CNR 仍可能拟合出数值，不能称为已知“纯噪声门”或把有返回值当有效测风。

### 时刻与时长

| 来源 | 用途与约束 |
|---|---|
| 串口/网卡到料时间 | 帧时刻；pcap 使用其接收时间，串口在到料处盖章 |
| 收集器保留的帧时刻 | 谱、径向风落盘；风廓线用末束帧时刻，同时用于图和文件 |
| 任务/单卡测试会话时刻 | 会话目录和“运行自”；任务换组时可建立新会话 |
| steady_clock | 云台驻留、虚拟电机推进、累积窗、风场演化 |
| 图表出生时一次墙钟 | 无数据时间窗的初始锚，此后只随数据推进 |
| 虚拟场景/帧的生成时刻 | 虚拟传感器的到料盖章、真值列时间；不是绘图自行取当前时间 |
| 日志墙钟 | LogSection.qml 收到消息时生成，与数据时刻独立 |

2026-10-20 用户定：RxTime 是 system_clock::time_point 值，按值复制保留已取定的到料时刻。云台 onStream → 主线程投递内换算 → anglesReady → QML 全程传 RxTime；由 AngleChartItem::append 在内部转横轴 double 秒。Qt/QML 原类型登记与别名同放在 RxTime.h，删除独立 RxTimeQml.h（2026-10-21 用户定）；该头直接依赖 Qt Qml，注册无字段、无转换接口，QML 持有的原值不经 Date 或秒数中转。排队不重取 now，不引用收包栈变量。

DAQCollector 同样保留原始 RxTime，风廓线帧携带它跨线程传递。只有 AcqSaver 将其转换为本机日历时间用于文件名和 Date，避免与会话目录差 8 小时；风羽图自行转横轴秒数。绘图和保存不另取“现在”代替数据时间；QTimer 是驱动机制，不是新的时间语义。

## 显示层

### 轴的单位

QuickChartItem 只做 double 比例运算。刻度、界、全跨度和悬停解释由子图负责，单位不能在底座猜测。

| 图 | 横轴 | 纵轴 |
|---|---|---|
| 云台角度 | epoch 秒 | 度，固定 0～360 |
| 风羽/风场真值 | epoch 秒 | 实际高度米，各列带自己的高度网格 |
| 风速/CNR 剖面 | m/s 或 dB | 内部为门格 [0, rowCount)，刻度和悬停转成斜距米 |
| 3D 功率谱 | 行/列索引及谱值，按现有面板 | 量程索引上界是维度 - 1；维度用于面板和数组大小 |

剖面纵轴标题与悬停为“斜距 (m)”。各图的换算已经统一；不要重新开一个“整理遗留单位”的任务。

### 时间窗与缩放

时间轴用一个固定设计窗，锚在 `lastX_`：出生时读一次墙钟，收到更晚数据时 `noteLastX` 只前进不后退。界是 [锚 - 设计窗, 锚] 外扩到完整桶；问界不读钟。风羽窗 24 h、真值窗 1 h，角度窗由创建期配置传入。

环容量按名义节拍取设计窗的 1.1 倍；真实节拍偏快导致左端露空、偏慢导致环内更老数据不在窗里，是当前设计允许的现象。禁止恢复“界只看已收到的数据”或“每次用此刻当锚”：前者单点退化，后者空闲操作时漂移。

分桶是以绝对零点对齐的 2 的幂档位。跨度上限依据满视口的界宽，一次计算，不迭代互调。精确算法与数值边界以 `QuickChartItem.h` 的注释为准。

三个入口决定视口如何落地：

- `showView`：拖动/复位，截断动画，直接显示。
- `glideToView`：滚轮，先算定并钳好目标，再平滑走过去；连滚从目标视口累计，动画从当前显示值重新起步。
- `reconcile`：数据/尺寸变化，重钳显示值和动画终点，不打断动画。

只有一道 `clampView`。动画用 QVariantAnimation，160 ms、OutCubic；QRectF 的四个字段分别存两个轴的 lo/hi，并非几何矩形。每帧搬运插值结果，不重新钳位。拖动优先于未完成过渡，松手无惯性；惯性方案已实机试过并否决。

### 网口表单与运行快照

2026-10-28 用户定：国实与国耀两种规格的连接区只选择网卡，IP、端口和 MAC 固定在型号配置。国实维持 192.168.0.3:8080 → 192.168.0.2:8080；国耀改为 192.168.1.102:57568 → 192.168.1.10:57568，两者设备 MAC 均为 00:11:22:33:44:55。国耀不回复 ARP，已知 MAC 直接进入现有 UDP 发送路径。铭辰固定设备 192.168.6.6:2000、本机 192.168.6.10:1000，不指定 MAC，继续使用 ARP。

四台网口设备的 open(interfaceIndex) 均在 C++ 用型号常量构参，QML 只持网卡下标。各连接区直接排列网卡选择、只读“设备端点 ↔ 本机端点”和连接/断开；摘要从 C++ 配置读取，不显示 MAC，也不另存可编辑参数。TaskCore 可选 PcapForm 共用枚举快照和校验，空表/非法下标、非法 IPv4/MAC 或端口越界均报告失败。读超时和内核缓冲仍取族级常量，连接与重连机制不变。网卡列表在首用时枚举，热插拔后需重开程序。

各设备的网卡选择只用于下一次显式连接，在线或占用时编辑不改变运行参数。Handle::params_ 按值保留已接受的自动重连种子，PcapConn::params 是该连接只读身份，arp 是连接独有学习态；这些不是 UI 设置副本。当前连接中显式提交不同参数仍停止旧连接并重新启动；同参数运行中或自动重连间隙拒收，旧快照不变。PcapHandle 为拒收记录原因，QML 根据 bool 仅在接受时记“连接请求已提交”；实际连通成败由后台报告，不把启动线程成功当作设备连接成功。close 直接调用，任务、Collector 和协议处理保持。

### 面板日志

视强仅由 QML 持有 serialPortIndex、hSpeed、vSpeed、preset；连接时 open(serialPortIndex) 检查端口下标，并从 SqafConfig 取固定 9600/8N1/无流控规格，不再暴露线路参数选项或缓存表单副本。端口枚举表首用时固定，运行/重连快照仍归 Handle。八个点动方向接收所需轴速度并按原范围钳制，预置位检查 1~255；控制设置、日志、任务 Collector 与收包解析保持。激光器同样只选端口，固定 115200/8N1/无流控，不提供刷新按钮。两种串口连接区均显示波特率、数据位、停止位、校验和流控；显示从实际构参读取，QML 不硬编码第二份规格。

铭辰设备页的 panSpeed/tiltSpeed 草稿由 McztModule 保存，controlParameters 提供范围、步距和初值；编辑只改草稿及记录设置日志，不按占用状态拒改、不立即发令。手动定位由 GimbalSection 调用 issueGoTo(pan, tilt, panSpeed, tiltSpeed)，扇扫/循环只交所用轴的速度。定位经 paramsFor 检查及规范化参数，再由 Device::start 验锁；扇扫及循环经型号 issue 调用 Device::send 验锁。手动命令均不持锁，被任务占用时仍拒收。三个任务使用任务页自己的两轴速度启动快照，协程按束保存 GMBParameters，重试沿用该参数，不回读设备页。铭辰必须收齐定位速度，有限值检查、0.1°/s 量化及各轴范围钳制留在 C++；后端不缓存第二份草稿。

虚拟转台的 Handle、内部协议与纯两轴运动模型归 SimGimbalDevice 的轻量 Lidar::SimGimbal 目标，不依赖设备族 PanTiltModel/QML，入口负责通用数值和报文检查；虚拟卡执行机制归 SimCardDevice。具体契约见 [Handle 依赖](handle-dependency.md)。

虚拟转台 panSpeed/tiltSpeed 草稿由 SimGimbalModule（精简页为 SimGimbalSimOnlyModule）持有，controlParameters 提供默认 30/20 °/s、0.1 °/s 步距和 120 °/s 上限。编辑只修改草稿，即使在线或被占用也不发令，不改变当前运动。手动定位显式传入目标和两轴速度；任务使用任务页自己的启动快照。paramsFor 拒绝缺失或非有限速度，按原范围钳制、量化后写入 GMBParameters::speeds，Collector 将目标和速度编码成一条 GoTo，重试复用本次请求。Device 仍负责发令验锁，Handle 在一个工作线程事件中更新电机限速和目标；返回成功仅表示提交，不是到位确认。open() 只连接并启动回报，SimGimbalParams 仅保存起点与周期；不再有 setSpeeds、单独调速命令或连接后补发，重复连接仍不重置电机。

QML 命令入口使用动作名：视强、虚拟云台和虚拟卡统一 open/close，末端 Qt 槽显式调用模板父层。虚拟卡 open 直接完成所选云台和采样参数的组装，setMount 在已连接时共用该入口，不再另包连接函数。四台网口的 open 只收网卡下标，在 C++ 按型号常量构造 PcapParams；close 直接断开，无连接请求信号中转。视强使用 storePreset/recallPreset、enableSelfCheck/disableSelfCheck、enableAngleRealtime/setAngleQueryMode、queryPan/queryTilt 和八个 move 方向命令；铭辰使用 scanPan/rotatePan/scanTilt。onStream/onConsume 以回调接入，decodeStream 型号虚接口保持，协议成帧、校验和成功/失败日志职责不变。

云台手动命令遵循“失败就地记录并返回 false，成功由最终 QML 调用处记录”。GimbalSection 的世界角按钮先读取 mounting 值并调用其 gimbalAngles，再把云台角传给 bool issueGoTo；C++ 只做位形转换、行程校验、成帧和发送，不再持 goWorld/goGimbal 文案包装或 what 参数。issueStop 直接作为 Qt 槽，旧 stopMotion/onStopMotion 也已删除。共用发送函数的方向点动、预置位、查询、自检、扇扫与循环同样返回 bool，由 SqafControl/McztControl 的操作处记录成功。Device::send 保持连接/锁失败诊断；Handle 对网口发送错误、串口短写/错误/非法词长及虚拟云台非法命令/投递失败补齐就地日志。成功是发送接口返回成功，不等于云台到位；网口已有的 ARP 暂存/学习行为未改变。

安装标定由 GimbalSection.qml 一次提交三个角到具体云台的 bool setMounting(double, double, double)，槽将 WorldModel 交给 GMBDevice 模板实现。族基声明 mounting/setMounting 标准契约及 mountingChanged 信号；模板层保存唯一标定值、验锁、写入并通知。失败直接调用具体 Device 继承的 Handle.logMessage，不再按名字查找信号；QML 仅在成功时格式化成功日志。worldOf/gimbalOf 通过 mounting() 读取同一份标定。WorldModel 的 Qt 注册保留在 GimbalModel.h，不恢复三个标量 getter 或通用 taskSettingChanged。

设备日志的唯一 C++ 信号源是本台 Handle，Device 各层直接发继承的 logMessage；表单设置日志由 QML 官邸直接发出。QML 官邸内部监听并向继承的 logMessage 转发一次，公共页 logSource 为模块自身；顶层不取得 Handle。任务同样把 TaskBase::logMessage 转发到自己的 QML 入口，交继承的公共日志。没有 logRequested、自身中继或额外 C++ 缓存。

Handle 继承 QThread，但对象本身仍在 GUI 线程创建并归属该线程，run 才在工作线程执行。型号解码与 Handle 可从工作线程直接发射消息；Qt 6.11.2 的 QML 信号通知机制将处理自动送回对象所属线程。线程归属不移动，收包线程与回调先退出、设备再清理的预析构协议仍必须遵守。对应事实见 [Qt 6.11.2 QQmlData::signalEmitted](https://github.com/qt/qtdeclarative/blob/v6.11.2/src/qml/qml/qqmlengine.cpp#L268-L317)；测试观察 QML 函数实际执行线程，不再约束 C++ 信号发射线程。

UI/Page 中的 LogSection 是公共页唯一日志历史持有者，收到消息时加本地 hh:mm:ss，保存最近 50 条纯文本。隐藏仍接收，组件重建从空历史开始；不向下层注入日志回调。

### 主题、线程与可见性

图表构造时读取自己的 palette，并接 paletteChanged；Qt 负责父项/窗口变化时的调色板继承。收到变化即更新颜色并请求重绘，不靠数据刷新顺带换色。曲线色不归 Theme：绘制时用 `ChartColor::legibleOn` 调亮暗，使其与背景对比至少达到既定 3:1，图例和风羽色带同样处理。

2D 几何与文字分层，新 Surface 也将曲面与注记分开。主程序和独立程序都使用 D3D11；主窗口保留 4× MSAA 用于 2D 几何，Surface 离屏目标另用固定 SSAA。隐藏页在 StackLayout 中恢复可见后的补画已用 windows 平台像素探针验证；offscreen 软件场景图不能验证这些几何节点的像素结果。

### 图表分层与 3D Surface 接口（2026-10-18 用户定）

原型和主程序外观均已获认可；用户批准并已实施彻底去掉 VTK。强制基本高度面、Z 范围钳值、无 Roll 旋转与整幅视图缩放；X/Y 始终显示全部数据域，不做行列裁剪或轴域缩放；固定配色，无颜色选择。图表不是 VTK 外观复刻。研究依据见[最小需求与成本](3d-graphs-vs-qrhi.md)，当前实现见[共享图表说明](../../prototypes/rhi-spectrum/README.md)。

- worker 的谱信号、RadialWind/GaussFit、AcqSaver 及新谱文件统一 double，Qt 隐式共享。全链已不含 VTK 容器、旧图或对照接线。物理协议和反演公式保持，文件格式见上方“谱与风”。
- `SurfaceChart.qml` 是唯一 3D 控制器：required rows/columns/maxPower 指定实例规格；内部 var 保存原生 QVector<double>，同时保存 Z 范围和 dirty 状态。`updateSpectrum(values)` 覆盖最新原谱，`setRange(low, high)` 成对更新量程；仅在有效可见、窗口可见且非最小化时提交。隐藏后恢复只补最新一帧。QML 不索引、枚举、修改或展开原谱，Qt 以隐式共享容器跨语言传递。
- `AngleChartItem`、`Wind2DItem`、`WindBarbItem` 直接注册为 QML 类型，`configuration` 为创建期必填规格表，组件完成后拒绝重配。2D 不设独立控制器；QML 只布局、接设备信号和双剖面联动，不缓存输入。角度/风羽环及手势状态在绘图器，隐藏也逐条接收；风速/CNR 仍共用斜距视口和悬停，接收端不回发。
- 官邸接线（2026-10-25）：型号 QML 直接声明原生图窗，从内部 C++ 后端自身的 Q_INVOKABLE chartParameters() 取得固定规格并连接数据通知；DeviceBase 不承担绘图契约。国耀参数生成由型号模板共用，两个末端声明同名 Qt 入口。ModulePage 只摆放 mainPages，没有设备或任务的模板地址/参数包，也没有工厂 describe。图表由 QML 页面拥有，隐藏仍保持实例，配置与原始数据边界不变。原型组件装配通过具体对象的元对象入口取参数，不恢复基类虚接口。
- 设备分区（2026-10-23）：DeviceModule 排连接与控制区，GMBModule 增加公共定位和型号控制，DAQModule 使用公共 DAQControl 并允许型号扩展内容。官邸内部把后端或 network 接到连接/控制组件。连接区现用 UICore ConnectionSection 统一纯布局；无用户的 PcapCard 已删除，HfnlControl/LidarQControl 已合并。
- 创建配置（2026-10-18 用户定）：各图均以 QVariantMap 交固定规格；角度/风羽的 C++ 构造与 QML setter 共用私有 configure，容量统一用浮点比值计算。设计窗仅住 QuickChartItem，派生类通过只读口取得；不保存整份配置表副本。Wind2D 与 Surface 只保留有调用者的 QML 创建入口。时间锚、悬停方向/轴侧均为基类私有状态；折线数据归具体绘图器，SeriesChart 通过只读虚口绘制。
- 2D resetView 只供内部双击使用；Surface 视角变化直接刷新坐标与曲面，没有仅供自接的信号。QML 不再另计“准备次数”，以显示快照 revision 为唯一版本；提交接口不带诊断帧号。原型仍显示接收计数，探针从实际高度、量程和 GPU 版本判断最新帧，不靠生产帧号断言。
- worker 数据经设备 QObject 排队转到 GUI 线程再交 QML。风廓线使用 VerticalWindProfilePtr，Qt/QML 只转交整帧，WindBarbItem 的定长环保留原份额；数组和 RxTime 不在途中转换。绘图按起始高度与层间距计算高度，以 hypot(u,v) 控制羽毛/颜色，以水平分量归一化确定杆朝向，垂直分量不参与水平风速。云台 anglesReady 同时供读数与角度图订阅，不依赖图表存活。虚拟卡 publishTruth() 补发同一只读帧。
- `SurfaceItem::setData(values, low, high)` 是绘制入口。固定行列解释行主序：短帧补零、空帧全零、超长只取前 N 项；原谱不变。两端相等（包括非零相等）表示不钳并从参与显示的值求范围；常量正谱用 [0,value]、常量负谱用 [value,0]，全零用 [0,1] 防退化。非有限数据或无法表示的跨度拒绝本次显示，保留旧图。double 钳值/归一化后才转 GPU float。只在原谱或范围变化时准备高度；相机重绘不再计算高度。
- `SurfaceItem` 保存已准备快照、相机、调色板与注记子 Item；快照只含钳值/归一化后的 QVector<float> 高度、实际 Z 范围、网格与版本，**不保存原始 QVector<double>，也不保留输入引用或回调**。renderer 同步这份显示快照并上传 GPU，不接触原谱。因钳值信息不可逆，修改 Z 范围需由控制器重新提交原谱；旋转/缩放/resetCamera 只改相机并重绘，不调用 prepareSurface，也不更新高度版本。Qt 管输出附件。隐藏恢复分工是：控制层补推最新原谱，绘制层沿常规初始化恢复资源；二者不互相代管。
- `SurfaceAxes` 三轴同算法：轴向 u、相机视线 d，法线 n=normalize(d−u·dot(d,u))，由 u×n 的两个符号统一选择投影向下、水平时向左的文字 down/离轴向量，再求 right=n×down。沿轮廓选宿主边；字顶朝轴、基线平行、正面朝相机，不镜像，允许顺轴或逆轴阅读。Scene 先放三维线和文字，再投影/避让成 Frame；优先级统一为轴名、端点、中间刻度，不给 Z 特例。保留轴向压缩，极窄文字隐藏；注记为叠加绘制，不与曲面做深度遮挡。
- 网格与坐标轴同读 palette.text；世界尺寸 2×2×1.4。较长水平边约十格，以行列数和世界长度换算至少一格的整数步长，零点对齐，不随视角跳档。曲面 shader 同次计算网线，无额外线几何或共面深度冲突。固定 SSAA 宽高各 2 倍物理像素，Qt 线性缩小；按实际目标/输出比例将导数换回最终像素，保持线宽和过密淡出。尺寸/所属窗口/DPR 变化共用一个更新机制。
- 各设备的谱信号只接自己的 Surface；双通道各有独立 Z 范围。页面和图表页仍常驻，QML 创建并销毁 Item；不再有设备 chartItems 清单、借还或 C++ 图表控制成员。设备属于 QML 官邸，Connections 随接收页面销毁自动断开；跨设备运行借用在关闭时由锁/完成链撤销。主程序与独立程序编译同一份头、QML 控制器和 shader；DemoSource 只存在独立程序。

行列来自型号配置。国耀 450×200、640×128，CDL 400×80；HOM 当前是 **80 距离门×160 频点**，此前用户列举的 160×80 也作为通用绘图库测试尺寸，不据此交换采集协议维度。真实硬件谱、长期运行、多屏 DPI 移动与强制显卡丢失仍未完成验证；普通资源释放重建不等同显卡故障。旧图、业务层/监听钩子、构建和打包依赖已删除；CMake 移除了查找、链接、自动初始化和专用警告宏，程序入口显式选择 D3D11。

## 仿真链路

### 用户已经划定的范围

本轮数字样机在现有程序中提供虚拟风场、虚拟云台、虚拟探测器和标准功率谱/风产品样例。总体方将我们视为传感探测子系统，接口按本机参数输入与文件交换描述。Docker、平台报文接口、总数据库和专业外部模拟器另议；不把演示模型包装成实测精度模型。

### 场景、句柄和处理线程分工

`WindFieldSource` 是主线程可编辑的时域描述，SimCardDevice 每秒生成一份 const 风廓线。SceneSlot 按值持定长环和对应探测器参数，追加和窗口查询都在主线程，无锁、无共享可变槽；历史与真值图共享只读整帧。

2026-10-24：应用 LidarSimCardHandle 接入库 SimCardHandle<SimSpectrumGenerator>，Handle 对象和累积 QTimer 都在主线程。接到命令即固定 RxTime 起止时刻，单发 PreciseTimer 到点同步调用 capture(begin,end)，从所选云台的角度图和场景历史取齐输入。没有独立采前 prepare；到点 capture 调用 readAngles：虚拟卡后端通过自己的 QObject parent 同步调用 SimCardModule.worldHistory，传入所选云台的 QML 官邸；该官邸经 GMBModule.worldHistory 读取已有 AngleChartItem。GMBModule 从首个 mainPages 子页的 contentItem 取得已有角度图，不另存指针或创建新图。选择按官邸对象身份匹配，不用会随移除变化的数组下标。GMB 后端删除 angleHistory_、属性读写口与图表反向登记，不保存图窗或另一份角度历史。currentWorld、latestWorld_ 及对应 mutex 删除，publishPose 薄转发删除，主线程投递内直接换算并发 anglesReady。AngleChartItem 的 worldHistory 作为 QML 调用口，返回原有 WorldPoseHistory 值；元类型和匿名 QML 登记与模型同放 GimbalModel.h。QML 只转交整段历史，不转换时间或拆解元素。角度图同原始 RxTime 保存对齐历史，worldHistory 返回窗口起点的前值及窗内变化，拒绝不足/乱序/非有限数据；三个型号的历史保留一小时，显示窗仍两分钟。

输入以角度值、探测器参数和 const 风廓线份额跨线程传递，移动进绑定原连接上下文的闭包，无输入元类型登记或信号中转。SimSpectrumGenerator 按值内嵌连接，构造、使用及销毁均在工作线程，随机状态跨请求保留；库只执行强类型合成接口，不知道历史或 LiDAR 模型。**功率谱仍在 Handle 工作线程合成并量化为 quint16**，不再回访设备或 QML，也不等主线程。缺数据静默不产帧；既有看门狗按原规则换 Collector 重试。SimCardWorker 是之后的另一个线程，继续通过 onConsume 处理 double 成品、反演并发布绘图/保存。

虚拟线协议的命令/结果带请求号，每次 Collector 构造（含 makeSelf 重试）取得新号，onFeed 同时校验长度和请求号。取消、重试期间已经在算的旧帧不能进入新 Collector；普通取消仍保留已经完成的帧。停机先在主线程停定时器并撤未投递请求，再退出 Handle 工作线程；后台只用已取得的输入，无主/子线程取数互等。设备退场同步撤销任务和虚拟卡的借用，不依赖 QML 兄弟对象销毁顺序；图窗先销毁则查询返回空数据，Qt 上下文负责清除尚未执行的投递，不为此新增预析构状态位或排空流程。

主线连接表示虚拟设备上电，需要显式连接；sim-only 在装配时自动连接。风场节拍独立于连接，从出生就演化，并持续给真值图送列；不能把“风场一直存在”推成“全部虚拟设备必须默认运行”。

### 数学模型与真实累积

- 风场水平均匀、按高度分层，层间线性插值 ENU 分量；WindFieldSource 在仿真官邸生成匀强/剪切输入，均返回标准风廓线帧，不再维护另一套带高度的层表。
- 时域有定常、正弦摆动、线性过渡、随机起伏。随机起伏是种子确定相位的六谐波函数，不是持久随机游走；时间尺度按 √2 展开。风场描述改动重置其时域零点，地面变化作用整列，剪切梯度不变。
- 每门按斜距、波束高度和方向求径向风，再把它转为谱峰位置。谱是噪声底加高斯峰；目标 CNR 包含距离衰减、双程消光、近场重叠和温度环境折减。温度项是声明了假设的模型，尚非实测标定。
- 累积是求和，N 帧信号/噪声底按 N 增长，相对噪声按 1/√N 下降，最终受 16 位计数上限限制。长时间累积饱和是预期现象，不自动归为算法错误。
- 当前“真实累积”在到点时回看场景史：按每张场景覆盖时长折算帧数，分别合成并逐频点相加，最后统一饱和；各片不能先独立 16 位截断。它不是句柄阻塞循环采样，也不是逐激光脉冲模拟。
- 指向与风场都按历史前值保持，在任一变化点分段；帧数累计后取整，不把高频角度回报间的短片段分别舍成零。相同指向合并。随机噪声源住连接，最新场景种子变化时重置。
- 虚拟云台两轴各按限速匀速走圆周短程，到点停；没有梯形加减速。每条 GoTo 同时携带目标与两轴限速，停机清目标。自有 POD 线协议保持与真实句柄相同的收发形态，不伪装厂家报文。

虚拟源每秒按当前竖直门距网格生成一帧：450 层、60～27000 m，层间查询按 ENU 分量插值，覆盖高度外取端值。历史与真值图持有同一个只读帧及层数组；图保留 1 h 设计窗的历史份额，源保留最大累积窗加边界余量，两个环的容量各司其职，不复制帧内容。源的 SceneSlot 用 VerticalWindProfileHistory 定长环，探测器/折减/种子按值放在对应槽，时间直接取帧的 RxTime。固定累积窗、角度和风场历史共用 RxTime，不把 steady_clock 的纪元直接当成到料时间；单调钟仍只负责风场演化和计时。若历史不覆盖窗口起点或顺序无效，本次不产帧。界面延迟不会把查询窗口滑到回调执行时刻。

### 产物与证据的使用

`docs/sim/数据格式说明.md` 定义 SIM-IN-01～05、SIM-OUT-01～03、命名与样例；`docs/sim/数字样机框架文档.md` 解释假设、交付边界和验证。协议/文件改动同步这些面向接收方的说明，不能只改维护文档。

历史链探针在默认 10 m/s、270°、累积 2 s、云台 120°/s 的场景下，48 s 得到 3 份风廓线；模型 CNR ≥ -10 dB 的 66 门内风速 RMS 约 0.36～0.46 m/s、风向最大误差约 6～8.5°。这些是既定场景的历史基准，不是本轮重新实测、产品全范围精度承诺或总体方验收指标。当前验证状态及探针入口见 [维护操作](validation.md)。

2026-11-04：DeviceBase 不再提供 logSourceObject。GMB/DAQ 的 device 属性适配在模板层直接返回具体 Core；QML 监听该对象的连接阶段与日志。设备 logSource 自引用属性及 C++ logSource() 删除；公共日志组件的 logSource 输入仍用于指定页面信号源。

### 2026-11-04 设备身份与占用查询

DeviceBase 独持构造时传入的公开 const displayName/subtitle；具体 Core 的 Q_PROPERTY 直接引用成员。holder() 返回 optional<QString>，nullopt 为空闲，有值为占用（可为空名称）。Device 与激光器模板仅在 Qt 属性边界将其转换为无效 QVariant 或 QString；不公开锁令牌，不另存占用状态，isLocked 接口与属性删除。CollectionTab 仍在连接/锁完成阶段回读，速度编辑同样以 holder 是否存在判断占用。任务自己的名称接口不变。

2026-11-04：tryLock 先检查 canEngage，随后 lock_ == lock 同时涵盖重复加同一锁与双方为空；不再另判 !lock。只有实际装入新锁才发 Acquired，未连接和异锁仍拒绝。

2026-11-04：Device 删除 HandleType 与 FeedType，OnStream 直接使用 CollectorT::Feed。CollectorType 仍供 DAQ/GMB 族模板取型；移除后显式传 Collector 的方案触发当前 MSVC 对结构体模板参数与协变返回的编译错误，已最小复现。用户确认暂留 CollectorType，避免扩大改动，不增加编译期类型提取或调整协变接口。qmlHolder 保持，仅为具体 Core 的 Q_PROPERTY 将 optional<QString> 包装为 QVariant；顶部占用标签及铭辰/虚拟云台调速控件读取，无动态指针转换或额外状态。


## 设备标签命名（2026-11-05 用户定）

主标题使用“功能族·厂家”，副标题仅保留型号或必要规格，不显示串口、网口或 UDP。用户可见云台统一称“转台”，C++/QML 类型名与协议不改。

| 主标题 | 副标题 |
|---|---|
| 转台·铭辰机电 | MCZT46 |
| 转台·亚安 | YS3081 |
| 转台·仿真 | 双轴 |
| 采集·国实双光子 | HOM/CDL |
| 采集·国耀 | 450×200 或 640×128 |
| 采集·国实CDL5 | 4 kHz、5 kHz 或 10 kHz |
| 采集·仿真 | 450×200 |
| 激光·镭晟 | RS-1550-300-MINI |
| 温控·业贤 | TCM232 |

串口与网口官邸共用身份名称；型号回报仍原样显示，激光器标签保留现有产品型号，不擅自改写其设备回报 1550-ACI-MP。三个任务页的主副标题保持。全部标签等宽、自然宽度上限160逻辑像素，窄窗可等宽缩至96；主副标题超长省略，悬停显示全文和状态。软件保留全部型号库，当前页面装配不变。

## 2026-11-05 表单视觉边界（用户定）

UICore 统一 DoubleButtonRow、FormStyle、FormLabel、Readout/ReadoutRow。成对操作整行等宽，间距 8；表单行距 6、普通/宽标签 120/160、读数标题间距 2。FieldRow 用 wideLabel 选预设，FieldStrip.Col 用 weight 表达复合输入列的相对宽度，调用者不重复声明通用像素值。长单行文字统一省略并悬停显示全文，段落继续显式换行。

转台、激光与温控读数共用普通字重、Consolas 13 pt；温控设定/保存、开/关及转台成对操作补齐公共按钮行。保留九宫格方向键、脉宽更新按钮、激光身份信息前 20 像素留白和已定组间距。业务参数、草稿、回报格式、查询/缓存/绘图与发送仍归官邸，未修改通信和采集行为。


### 说明、信息行与连接区（2026-11-05 用户定）

HintText 统一说明段落的字体、浅色与换行；Subheading 统一小标题，间距仍由业务页面决定。InfoRow 用于型号/SN 等单行信息，长值省略并悬停全文，compact 用于激光身份区。ReadoutValue 统一读数字体，也供现有 FieldStrip 的当前折减接入。

ConnectionSection 只组合 FieldRow 与 DoubleButtonRow，接收 label、选择控件及两个 Action，不持有设备、枚举列表或选中值，不执行命令或日志。普通串口/网口官邸采用它，虚拟设备的连接与风场布局保留。激光身份前 20 像素留白、各组自定间距、方向键和脉宽更新按钮不变；查询轮次、缓存与绘图链路未改。无用户的 TaskUI/PcapCard 删除。

### 多行文字与任务预览（2026-11-05 用户定）

FormLabel.multiline 统一正常正文的换行和限宽；HintText 在同一规则上提供浅色小字号说明。InfoRow.multiline 仅让值列换行。温控错误正文保留正常字色字号，CDL5 三规格径向风提示接入 HintText，虚拟卡风场/探测器普通行距接入 FormStyle。

任务预览运行信息接入 InfoRow，状态圆点保留本地业务接线；五列表格 Cell 复用 FormLabel。表格尺寸/间距、当前束高亮、方向键、脉宽更新按钮及既定组间距保持。设备选取 RadioButton/BoolField 长名称规则本轮暂不改；不新增业务状态或装配框架。

### 滑块、路径与输入宽度（2026-11-05 用户定）

SliderField 的读数复用 ReadoutValue，保留右对齐、紧凑宽度及原提交行为；PathField 复用 FormLabel，保留中间省略和限宽，路径选择不变。DAQ 累积输入与亚安预置位输入删除局部 80 像素期望宽度，由 FieldRow 分配；国耀下发按钮、特殊布局和组间距不变。悬停提示策略统一继续暂缓，不新增控件层或业务状态。


## 2026-11-05 空分组与绘图控制区整理

UICore 仅显示有页面的设备/任务组名，最小宽度不再计入空组标题及其间距。ChartCore 功率谱底部说明使用 HintText，双输入范围列使用公共两倍权重；保持三个控制分区与4像素外侧间距。角度图图例统一称“转台水平”“转台俯仰”。设备选择项长文字继续暂缓，业务参数、特殊布局和既定组间距不变。
## 2026-11-05 保存路径展示

公共 PathField 改为禁用输入框，用 QUrl 转换本机路径，显示不含 file:///；中间省略与悬停全文保留，浏览按钮仍是唯一修改路径的入口。用户澄清第二项为径向风：NonuniformWind2DView 创建时按 specification.ranges 完整门位列表生成零值，悬停可选中每一门；CDL5 三个规格由型号提供默认混合门位，真实回报按帧头模式整帧替换，显式空数组仍清空。全部 ADC 的风速/CNR 同样处理。风廓线参数及历史不变。

## 2026-11-05 编辑完成提交（用户定）

TaskCore 公共 DAQControl 删除国耀“下发”按钮，每次合法编辑完成提交累积值；其他型号仅更新草稿。公共 GimbalSection 四列依次放标题、实测读数和目标输入，删除两处前往按钮及重复标题。编辑完成提交相应坐标系两轴，世界角按当前安装姿态转换；界面不判断返回值，设备原有验锁与失败日志保持。回报与草稿独立，标定和停止保留。


## 2026-11-05 连接行距与默认累积收敛

2026-11-05 用户定：ConnectionSection 删除局部间距入口，亚安串口去掉覆盖；桌面设备与任务默认累积统一1秒，显式参数保持。CDL5 三规格径向风页删除等待提示和外层布局，标定缺失由官邸日志报告。其他布局不动；Windows 增量构建、八秒冒烟及四窗装配通过，更新原入口，本地固定依赖、未推送。
国实和 CDL5 原本已默认1秒，本轮补齐国耀、虚拟卡和任务。取消提示栏不取消标定检查：未标定时 CNR 继续更新，风速标定要求写入日志，风廓线生成条件保持。


## 2026-11-05 按钮提示与布局复用

2026-11-05 用户定：双按钮气泡统一独立实例与400ms悬停，温控双列复用ReadoutRow，铭辰/亚安成组按钮展开多余外层布局。业务、特殊布局及既定组间距不变。Windows增量构建、UICore测试3/3、八秒冒烟与四窗装配通过，更新原入口，仅本地提交、未推送。
两种转台的按钮行间距继续来自Section的FormStyle.rowSpacing；温控的查询、75ms冷却和整轮绘图不变。

## 2026-11-05 字段分类与设备持久化操作（用户定）

公共UI按只读、仅设定、回报加输入三类组织：Readout、FieldStrip.Col、ReadoutField。布局与字重、间距由UICore负责；回报值、输入草稿及动作仍归官邸。

温控和激光的型号/SN置于首排，统一纵向读数。温控调节温度/风扇启动温度合法编辑完成且值改变即设定；“设为开机默认”只保存设备当前值到非易失存储，重启恢复，不读取或另行提交草稿。激光脉宽/频率/功率为标题、设备回报、输入三行，保留脉宽刷新及明确出光/关光、模式按钮，编辑不触发出光。转台四角定位复用相同公共读数输入列；安装标定、业务校验、查询绘图和既定组间距保持。

2026-11-05 激光操作分组：删除激光控制栏，将脉宽/频率/功率与输出、模式操作并入激光状态，以横线分组。输出读数下面是出光/关光，模式读数下面是内控/外控；出光仍显式提交参数，编辑不出光。温控错误状态保留，统一为纵向Readout，长文本省略并可悬停查看。

2026-11-05 温控分组：型号/SN保留在温控1首排；错误状态仍解码为文字，以纵向Readout放入调节温度和输出开关同一行。风扇1按启动温度、实际温度、实际转速三列排列。使用现有ReadoutRow，不新增设备信息分区或公共控件；设定、持久化、回报和查询绘图保持。

## 表单分隔、气泡与预览状态行（2026-11-05）

2026-11-05 用户定：UICore统一FormSeparator与FormToolTip，保留原主题留白、独立气泡及400ms延时；任务预览状态行复用FieldRow。业务、按钮横纵排布和组间距保持。增量构建、UICore 3/3、四窗装配及八秒冒烟通过，原入口更新，仅本地提交、不推送。


### 2026-11-13：静态风廓线原地填充与只读发布（用户定）

当前定义以此条取代上述旧的动态 VerticalWindProfileUnit 描述。Algorithm/DAQChannelSpec.h 的 VerticalWindProfileUnit<Spec> 直接公开继承静态通道规格与 array<optional<Vec3>, Spec::rangeGateCount>，构造时固定 const 时间和高度角；删除职责重叠的 WallClockArray 中间层。反演直接创建最终帧并逐门填入，完成后发布 shared_ptr<const Frame>，不得保留可写别名继续修改。Spectrum、RadialWind 和风廓线整帧显式禁拷贝，也不提供逐元素搬运的移动；历史替换共享指针，保留外部旧份额的寿命。WallClockElement 和历史窗口语义保持。

Qt/QML 与 AcqSaver 的统一接口仍交 VerticalWindProfilePtr，内部为持有原帧的只读 WindProfileView，只在边界记录时间/轴并借用原数组，不复制风矢量。虚拟风场的动态高度网格独立放在 WindField::Frame，禁拷贝，保留动态缓冲转移的移动构造，发布后只读；不伪装为采集通道。WallClockHistory 显式禁拷贝，保留缓冲转移的移动操作。保存格式、重试及取消链不变。
