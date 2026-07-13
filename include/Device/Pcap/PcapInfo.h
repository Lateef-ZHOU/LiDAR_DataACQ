#pragma once
#include <algorithm>
#include <cstring>
#include <memory>
#include <optional>
#include <type_traits>
#include <QByteArray>
#include <QList>
#include <QRegularExpression>
#include <QString>
#include <QtEndian>
#include <QtGlobal>

// Windows 网卡枚举（顺序敏感）
// clang-format off  --  顺序敏感：WinSock2.h 必须在 Windows.h 之前
#include <WinSock2.h>
 // ReSharper disable once CppWrongIncludesOrder
#include <iphlpapi.h>
#pragma comment(lib, "iphlpapi.lib")
// clang-format on

// ============================================================
// PcapInfo.h — 网络词汇底座（自下而上）+ 数采设备信息 / 枚举 / 连接参数
//
// 层级自下而上（2026-07-11 用户裁"把这些层级都从下到上写好"）：
//   ① 字面量值对象 MAC / IPv4 —— 不变量进构造期（SO3 判例）：各继承 QByteArray（2026-07-12
//      终裁：与帧同底座、全线同货币；恒长 = 构造纪律，Size 为定长唯一声明点；存储即线上序）；
//      解析/格式化/判空的**唯一实现点**，原 PcapProtocol::formatIPv4 与 ParamForLineEdit 侧
//      parse/format/validate 双版本全部收编于此；
//   ② OSI 分层（2026-07-12 起自底向上重建，原游标机制同日拆除）：**层级间用继承连接**
//      （用户定向，取代原"组合非继承"——ARPPacket final : EtherFrame），层级内分支并列、
//      final 收口；**TX = 构造即完整报文**（用户裁：帧继承 QByteArray——帧"是"字节序列，
//      字段不另存、信息值从字节现取；final 层构造前算定总长并现场分配，**私有静态 fill 链**
//      沿实参链自尾向前逐段填充、至基座 move 收编——**构造函数体全空**，直接初始化构造完；
//      级联虚与 toBytes 消亡——组装即构造，wrap 返回即隐式收窄 CoW 浅拷）。**中间层抽象
//      是语义正确而非妥协**（用户定性："单独构造 EtherFrame / IPv4Packet 有什么意义？
//      构造的必是某个 final 类"）——构造参数式 + 种类分支自盖 + 意图字节进构造期。
//      **TX 全链完工**：EtherFrame（基座：Type 枚举 + 一次分配 + 信封段）→ ARP 分支
//      ARPPacket（支内 ARPRequest / ARPReply 两 final 收口）、IPv4 分支 IPv4Packet（非 final，
//      Proto 枚举由传输分支自盖）→ UDP 收口 UDPDatagram final（PDU 本名：帧/包/数据报）；
//      **RX 全链完工**（2026-07-12）：甄别口 kindOf → 叶层收编口 explicit(QByteArray) →
//      读口按消费价值现取（详见下方纪要）。
//      **基本行为随数据住帧**（用户裁"数据集合到了 Info、基本行为也归 Info"）：TX = 具名
//      类型（ARPRequest / ARPReply——报文形状升格为类型本身，不外泄处理器）+ 构造即组包；
//      RX 材料化程度按消费价值定。**全员 class**（2026-07-12 用户裁：struct 关键字废止——"C++ 里写
//      struct 没啥意义，徒增理解成本"，数据集同样用 class + 显式 public: 表达；聚合初始化 /
//      designated-init 不因关键字受损）。Rule of Zero 照旧：不写任何拷贝/移动构造；
//   ②′ Filter —— BPF 过滤器值对象（2026-07-13：**谓词 = 帧种的第三面**——构造 = TX 组包、
//      读章 = RX 甄别、谓词 = 内核预滤，三面共用同一批偏移 / 枚举 / 定长机制事实；字节谓词
//      ether[off:size]=val 取代 tcpdump 方言；**摊平范式**：各层 matchXxx 签名 = 本层 ctor
//      签名去缓冲/载荷、章由收口者报入、业务字段 any-able，业务组合收拢 buildSessionParams）；
//   ③ NetworkInterfaceInfo + availableInterfaces —— UI 组合框的轻量入口（单独住本文件的
//      原因不变：UI 不该为一个数据结构拖进 Session/Handle/Device 整套栈）；
//   ④ PcapParams（原始参数 = 应用语义唯一事实源，UI 填 → Handle 持）+ PcapSessionParams
//      （会话机器参数 = 设备名 + 过滤器，Handle 虚派发现场衍生——参数拉模式下沉 Handle–
//      Session 边界，Session 对应用语义零认知），字段即①②′的值对象。
// ============================================================

// ------------------------------------------------------------
// MAC —— 链路层地址值对象 = 定长字节序列**本身**。底座 QByteArray（2026-07-12 终裁：帧已
// 继承 QByteArray、全线同货币，"最底层不拖 Qt 容器"的初衷失效，且 mid/fromHex/toHex 原生口
// 对报文拼读确实好用——原 std::array 底座退休）；恒 6 字节从编译期类型性质改为**构造纪律**：
// 构造口全部定长自证（checked 兜底 Q_ASSERT），Size 即定长的唯一声明点（QByteArray 无编译期
// 长度可问）。全零 = 未配置占位（线上非法值兼作哨兵）。填帧 = 序列拷贝、取字段 = mid 一行。
// ------------------------------------------------------------
class MAC : public QByteArray
{
public:
    static constexpr int Size = 6; // 定长唯一声明点（ARP 的 HLEN 即此值）

    MAC() : QByteArray(Size, '\0') {} // 全零 = 未配置占位（成员/容器缺省态可判 isNull）

    // 六字节序列收编（mid / fromHex / WinAPI 缓冲等一切来源）——定长由调用现场自证，checked 兜底。
    explicit MAC(QByteArray bytes) : QByteArray(checked(std::move(bytes))) {}

    [[nodiscard]] static MAC broadcast() { return MAC(QByteArray(Size, char(0xFF))); }

    // 书写形解析（"AA-BB-CC-DD-EE-FF" / "AA:BB:CC:DD:EE:FF"）：UI/配置侧唯一入口。
    // **只此一个签名**（用户裁：不设忽略 ok 的便捷版——解析失败是调用方的问题，值对象
    // 不替它掩盖，倒逼各调用点自带检查政策）。有效性政策归正则（恰 12 个 hex 位），
    // 转换归 fromHex 一次完成（对齐串一次转字节列表——QByteArray 原生口）。
    [[nodiscard]] static MAC fromString(const QString &str, bool &ok)
    {
        QString cleaned = str;
        cleaned.remove(QLatin1Char(':'));
        cleaned.remove(QLatin1Char('-'));
        static const QRegularExpression hexRe(QStringLiteral("^[0-9A-Fa-f]{12}$"));
        ok = hexRe.match(cleaned).hasMatch();
        if (!ok)
            return {};
        return MAC(QByteArray::fromHex(cleaned.toLatin1()));
    }

    [[nodiscard]] QString toString() const { return QString::fromLatin1(toHex('-').toUpper()); }

    [[nodiscard]] bool isNull() const
    {
        static const QByteArray kNull(Size, '\0'); // 零值静态常量化，不逐调用现造
        return *this == kNull;
    }

private:
    // 定长纪律的兜底（构造体空——检查也走静态函数）：六字节不足/超出即调用方编程错误。
    [[nodiscard]] static QByteArray checked(QByteArray bytes)
    {
        Q_ASSERT(bytes.size() == Size);
        return bytes;
    }
};

// ------------------------------------------------------------
// IPv4 —— 网络层地址值对象 = 定长字节序列本身（底座 QByteArray，同 MAC 判例）：点分十进制
// 就是字节序列的逐字节十进制书写，线上形与值形合一——存储即网络序，全文件 IP 零字节序转换。
// 恒 4 字节 = 构造纪律（Size 即定长唯一声明点，checked 兜底）。全零 = 0.0.0.0 未设占位。
// ------------------------------------------------------------
class IPv4 : public QByteArray
{
public:
    static constexpr int Size = 4; // 定长唯一声明点（ARP 的 PLEN 即此值）

    IPv4() : QByteArray(Size, '\0') {} // 0.0.0.0 = 未设（成员/容器缺省态可判 isNull）

    // 四字节序列收编（mid 等一切来源）——定长由调用现场自证，checked 兜底。
    explicit IPv4(QByteArray bytes) : QByteArray(checked(std::move(bytes))) {}

    // 点分十进制解析（UI/配置侧唯一入口；**只此一个签名**——不设忽略 ok 的便捷版，同 MAC）。
    // 段宽可变（"1.2.3.4"/"192.168.001.100"）不对齐，无一次性转换可借——四段直写四遍
    // （四是协议常数不是集合，不设循环不设 lambda）；ok 只在入口置否、成功点置真。
    [[nodiscard]] static IPv4 fromString(const QString &str, bool &ok)
    {
        ok = false;
        const QStringList parts = str.split(QLatin1Char('.'));
        if (parts.size() != Size) // 段数即字节数——从定长声明点拿，不另立字面量
            return {};
        bool ok0 = false, ok1 = false, ok2 = false, ok3 = false;
        const uint s0 = parts[0].toUInt(&ok0);
        const uint s1 = parts[1].toUInt(&ok1);
        const uint s2 = parts[2].toUInt(&ok2);
        const uint s3 = parts[3].toUInt(&ok3);
        if (!ok0 || !ok1 || !ok2 || !ok3 || s0 > 255 || s1 > 255 || s2 > 255 || s3 > 255)
            return {};
        ok = true;
        const char bytes[] = {char(s0), char(s1), char(s2), char(s3)};
        return IPv4(QByteArray(bytes, Size));
    }

    [[nodiscard]] QString toString() const
    {
        const auto *b = reinterpret_cast<const unsigned char *>(constData());
        return QString::asprintf("%u.%u.%u.%u", b[0], b[1], b[2], b[3]);
    }

    [[nodiscard]] bool isNull() const
    {
        static const QByteArray kNull(Size, '\0'); // 零值静态常量化（同 MAC）
        return *this == kNull;
    }

private:
    // 定长纪律的兜底（构造体空——检查也走静态函数）：四字节不足/超出即调用方编程错误。
    [[nodiscard]] static QByteArray checked(QByteArray bytes)
    {
        Q_ASSERT(bytes.size() == Size);
        return bytes;
    }
};

// ------------------------------------------------------------
// Filter —— BPF 过滤器值对象（内核预滤谓词）。继承 QString：在本工程的地平线内过滤器"是"
// pcap_compile 的表达式串——库只收串（bpf_insn 字节码层未公开），串是**机器交付物，人不看**
// （2026-07-13 用户裁）：正确性由构造机制担保，人类界面 = 构造表达式本身。
// **谓词 = 帧种的第三面**（构造 = TX 组包、读章 = RX 甄别、谓词 = 内核预滤）：机制原语 match
// 的三元组全取既有机制事实——偏移 = 各层 kXxxOffset（TX 填 / RX 读同一批常量，抄错三面同炸
// = 交叉验证即机制）、字宽 = 重载签名本身（BPF 三宽 1/2/4 即三个数值重载；枚举经 qToUnderlying
// 落到底型宽的重载——"底型 = 线上字段宽唯一声明点"的第三个消费者，由重载决议兑现）、值 =
// 枚举常量 / 值对象字节 toHex。tcpdump 方言（arp / udp dst port…）整体不用：那是人类命令行
// 语法糖，字节谓词 ether[off:size] = val 才是机制层——手写方言 = 无机制约束的第四份平行知识，
// 被裁。
// 组合子仅 &（and）/ |（or），**构造即括号**：BPF 方言 and 优先于 or，裸串拼接漏括号 = 静默
// 错滤，类型收口灭此事故门（嵌套冗余括号无害，人不看）。带参构造私有：合法子句只能出自
// match 原语与组合运算；公开默认构造 = **恒真谓词**（空串 = 无约束——& 的单位元、| 的吸收元），
// 是 any 字段"省略子句"的机制底座。
// **谓词链摊平范式**（2026-07-13 用户令"编写要摊平、设计要系统"）：每层谓词参数 = 本层 TX
// 构造字段集去掉缓冲/载荷——matchEther(type,两址) / matchARP(op,ether 两址,四元组) /
// matchIPv4(proto,ether 两址,两 IP) / matchUDP(ether 两址,两 IP,两端口)；章参数（Type/Op/
// Proto）由收口者报入（TX"自盖"同则）且**前置必填**（2026-07-14 optional 化随判：默认实参
// 语法不许有默认者后跟无默认者，字段相对序仍对齐 ctor），业务字段全员 **any-able**
// （std::optional 带空默认，nullopt = 不约束省略子句——哨兵版 matchIf 废：0 / 全零恢复为
// 可匹配的普通线上值）；中间层 protected、叶层 public（matchRequest / matchReply / matchUDP）
// ——与 ctor 链的域格局对齐。"哪些字段关心"的业务知识不住帧类，整体收拢到调用点
// （PcapHandle::buildSessionParams）——帧类只剩纯机制，与 typeOf 读章同格。
// （Filter 自身做伴随继承链以携带"我匹配什么"的类型担保——被否：为担保复制整条帧链 =
//   平行类型体系，传"材料"不传"零件"的 ctor 链判例同样压住谓词链。）
// 假定注记：字节谓词写死偏移即 IHL=20（无选项 IP 头）——与 RX 侧 kLenOffset / kBodyOffset
// 同一假定（内核滤与用户态读共用同一张偏移表，双生更诚实）。
// ------------------------------------------------------------
class Filter : public QString
{
public:
    Filter() = default; // 恒真谓词（无约束）：& 的单位元 / | 的吸收元——any 字段的机制底座

    // ── 字节谓词原语：帧内 [offset, offset + 宽) 的大端值 == value → "ether[off:size] = 0x…"。
    // 底层不做高级分派（2026-07-13 用户裁）：**BPF 三宽（1/2/4）即三个数值重载的签名本身**，
    // 字宽分派交给重载决议——枚举调用点 qToUnderlying 落到底型宽的重载（"底型 = 线上字段宽
    // 唯一声明点"经语言机制兑现）；值对象经 QByteArray 基类引用落到序列版（任意长贪心拆段
    // ——MAC 六字节即 4+2 两段 and，IPv4 恰一段四字节版可并存）。
    // 三宽是 cBPF 指令集的硬边界（32 位累加器机，加载仅 BPF_B/H/W——[off:size] 超 4 或长十六
    // 进制串是 pcap_compile 语法错），非风格选择：tcpdump 方言的 ether host 编译后同样拆段，
    // 方言只是把拆段藏进编译器；三个数值重载恰与三条加载指令一一对应（重载集与目标机同构）。
    [[nodiscard]] static Filter match(const int offset, const quint8 value)
    {
        return Filter(QStringLiteral("ether[%1:1] = 0x%2").arg(offset).arg(value, 0, 16));
    }

    [[nodiscard]] static Filter match(const int offset, const quint16 value)
    {
        return Filter(QStringLiteral("ether[%1:2] = 0x%2").arg(offset).arg(value, 0, 16));
    }

    [[nodiscard]] static Filter match(const int offset, const quint32 value)
    {
        return Filter(QStringLiteral("ether[%1:4] = 0x%2").arg(offset).arg(value, 0, 16));
    }

    [[nodiscard]] static Filter match(const int offset, const QByteArray &value) // 序列版：4/2/1 贪心拆段
    {
        Filter f;
        for (int pos = 0; pos < value.size();)
        {
            const int w = value.size() - pos >= 4 ? 4 : value.size() - pos >= 2 ? 2 : 1;
            f = f & Filter(QStringLiteral("ether[%1:%2] = 0x%3")
                               .arg(offset + pos)
                               .arg(w)
                               .arg(QString::fromLatin1(value.mid(pos, w).toHex())));
            pos += w;
        }
        return f;
    }

    // ── any 皮：any-able 字段以 std::optional 表达"未申告"（2026-07-14 用户裁，废哨兵版
    // matchIf——0 / 全零不再兼任 any 标记，恢复为可匹配的普通线上值）。nullopt = 不约束，
    // 贡献恒真、子句省略；有值即解包转发——分派仍归四裸重载的重载决议（裸值实参不经此皮，
    // 章参数照走裸重载；签名直接 optional 化被否：裸整型对三个 optional 数值版三路可转 =
    // 重载歧义）。
    template <typename V>
    [[nodiscard]] static Filter match(const int offset, const std::optional<V> &value)
    {
        return value ? match(offset, *value) : Filter{};
    }

    // 组合子（构造即括号——方言优先级事故就此出局；恒真按代数律短路：真∧x=x、真∨x=真）。
    [[nodiscard]] Filter operator&(const Filter &rhs) const
    {
        if (isEmpty())
            return rhs;
        if (rhs.isEmpty())
            return *this;
        return Filter(QStringLiteral("(%1) and (%2)").arg(*this, rhs));
    }

    [[nodiscard]] Filter operator|(const Filter &rhs) const
    {
        if (isEmpty() || rhs.isEmpty())
            return {};
        return Filter(QStringLiteral("(%1) or (%2)").arg(*this, rhs));
    }

private:
    explicit Filter(QString clause) : QString(std::move(clause)) {}
};

// ------------------------------------------------------------
// OSI 重建完工纪要（2026-07-12 单日：游标拆除 → 自底向上重建 → 双向收口）。
// **TX = 构造即完整报文**：帧继承 QByteArray，final 层算定总长并现场分配→私有静态 fill 链
// 自尾向前填段→基座 move 收编，构造体全空；字节机制 = 直构 / 序列拷贝 / 顺序推进。
// **RX = 甄别 → 收编 → 现取**：kindOf 甄别口（文尾：线上分用键 Type→Proto/Op 复合读出 +
// 长度门，三键读章各归其层）→ 叶层收编口（explicit(QByteArray) 过境链——现场引用语义，
// 视图 / CoW 皆浅共享零拷贝；case 标签即类型担保）→ 字段读口按消费价值现取（ARP 四元组
// 整帧材料化 / UDP 只裁载荷 body / bodyView）。
// 层级：EtherFrame（基座）→ ARP 分支 ARPPacket（支内 ARPRequest / ARPReply 两 final）、
// IPv4 分支 IPv4Packet → UDP 收口 UDPDatagram final——wrap / buildARPRequest / feed 全真产出。
// 全程免检令下未编译验证——首次构建预期有待修噪音。
// ------------------------------------------------------------

// ------------------------------------------------------------
// EtherFrame —— 链路层（OSI 自底向上第一层，重建起点）。**单居民写死**：Npcap managed 模式
// 下以太/Wi-Fi 统一伪以太帧，链路层暂无第二居民（PPP 等）——层内多态等居民进场再立，抽象
// 不提前。Type 枚举 = 帧种类标签（收编原散装 quint16 常量）：数据自带类型，上层 switch
// 分派；RX 线上值可以不在枚举名单内（switch default 即 drop 门），枚举只命名本工程认识的
// 种类。**帧"是"字节序列——继承 QByteArray**（用户裁；MAC/IPv4/帧全员同底座，"是"字节
// 序列则继承字节序列）：
// 字段不另存变量、信息值从字节现取，**构造即有完整报文**——TX 单次分配：final 层构造前
// 算定总长并现场分配缓冲，**私有静态 fill 链**沿实参链自上而下、自尾向前逐段填充（传入
// 引用→填本层段→传出引用），至本基座 move 收编为 QByteArray；**构造函数体全空**（用户裁：
// 非必要不用构造体，直接初始化构造完；级联虚与 toBytes 消亡：组装即构造）。
// 帧对象可直接当 QByteArray 用（wrap 返回即隐式收窄到基类，CoW 浅拷零字节复制）；RX 侧
// 亦为此铺路——完整报文可现场引用（fromRawData 同款）后按读口取字段。
// 本层抽象是语义正确（单独构造无意义——成帧的必是某个 final 类）：构造 protected，
// 种类由分支自盖（调用方无从给定）。
// RX 已落成：typeOf 读章供甄别（文尾 kindOf），protected explicit(QByteArray) 过境收编——
// 完整线上报文原样入座（现场引用语义：视图 / CoW 皆浅共享零拷贝），字段经读章 / 读口现取；
// 公开收编口只开在甄别口担保的叶层（case 标签即类型担保）。
// ------------------------------------------------------------
class EtherFrame : public QByteArray
{
public:
    // 底型 = 线上字段宽的**唯一声明点**：写入按底型（underlying_type 显式转换）、尺寸问
    // sizeof(枚举/成员)——声明什么宽就写什么宽，不设第二个手写 quint16 与之"碰巧一致"。
    enum class Type : quint16
    {
        IPv4 = 0x0800,
        ARP  = 0x0806,
    };

    // 头长 = 两地址 + 类型字（14B）——从字段的定长声明点导出，不立字面量。
    static constexpr int HeaderSize = 2 * MAC::Size + sizeof(Type);

    // RX 读章：线上分用键现取（甄别口 kindOf 专供）——TX"种类自盖"的对偶方向。前提：kindOf
    // 已保长度 ≥ HeaderSize；不在名单内的线上值照样成值（底型齐宽），switch default 兜住。
    [[nodiscard]] static Type typeOf(const QByteArray &frame)
    {
        return static_cast<Type>(qFromBigEndian<std::underlying_type_t<Type>>(frame.constData() + kTypeOffset));
    }

protected:
    // 构造体空（用户裁：构造函数非必要不用）——缓冲自叶层经实参链传抵，fillLink 填毕信封段
    // 后 move 进 QByteArray 基类：直接初始化构造完。
    EtherFrame(QByteArray &&frame, const MAC &dst, const MAC &src, const Type type)
        : QByteArray(fillLink(std::move(frame), dst, src, type))
    {
    }

    // RX 过境收编：完整线上报文原样入座（甄别口 kindOf 已保结构长度与种类；现场引用语义——
    // 源为 fromRawData 视图或 CoW 皆浅共享零拷贝）。中间层不公开，公开收编口只开在叶层。
    explicit EtherFrame(QByteArray frame) : QByteArray(std::move(frame)) {}

    // 内核预滤谓词（摊平范式：本层 ctor 字段集——**章前置必填**[默认实参语法所迫]、业务字段
    // std::optional any-able 带空默认，nullopt = 不约束）：谓词链起点，type 章由上层分支报入
    // （TX"自盖"同则）；偏移 / 字宽与 fillLink / typeOf 同源（帧种的第三面：填、读、滤共用
    // 一份机制事实；qToUnderlying 落底型宽重载 = 字宽声明点的重载决议兑现）。
    [[nodiscard]] static Filter matchEther(const Type type, const std::optional<MAC> &dst = {},
                                           const std::optional<MAC> &src = {})
    {
        return Filter::match(kTypeOffset, qToUnderlying(type)) & Filter::match(kDstMACOffset, dst) &
               Filter::match(kSrcMACOffset, src);
    }

private:
    // 信封三字段偏移（字宽导出、链式推进——与 fillLink 顺序走笔同源；谓词与读章共用）。
    static constexpr int kDstMACOffset = 0;
    static constexpr int kSrcMACOffset = kDstMACOffset + MAC::Size;
    static constexpr int kTypeOffset   = kSrcMACOffset + MAC::Size; // 分用键居两地址之后

    // fill 链收口一环：填 [0, HeaderSize) 信封段——传入引用、填本层、传出引用。
    [[nodiscard]] static QByteArray &&fillLink(QByteArray &&frame, const MAC &dst, const MAC &src, const Type type)
    {
        auto *p = reinterpret_cast<unsigned char *>(frame.data());
        p = std::ranges::copy(dst, p).out; // 地址即字节序列——写出 = 序列拷贝
        p = std::ranges::copy(src, p).out;
        qToBigEndian(static_cast<std::underlying_type_t<Type>>(type), p); // 种类按底型写入
        return std::move(frame);
    }
};

// ------------------------------------------------------------
// ARPPacket —— ARP 报文 = 链路层的一个**继承分支**（非 final：ARP 支内再分 Request / Reply
// 两个 final 收口——RX 侧的静态类型天花板曾是本类（op 在字节里、读了才知道是哪种）；甄别口
// kindOf 落成后 op 先读后收编，叶层类型成为被担保的事实，Request / Reply 自此双栖：
// TX 构造语义 + RX 收编类型）。定长缓冲现场分配，fillBody 填本体段
// [HeaderSize, +BodySize) 后交基类 fill 链收口——构造体空，构造即有完整报文。
// 构造 protected（中间层单独构造无意义），Op 由两 final 自盖（种类字段由收口者盖的第三例）；
// 原具名工厂 request/reply 升格为具名类型 ARPRequest/ARPReply。
// 读口 sender/target：字段从字节现取（序列即存储，不另设成员）——镜像便捷构造与 RX 消费
// （feed 两判 / 学习项）共用。
// RX 已落成：定长且四元组全用——整帧材料化（收编口开在两 final 叶层，本类过境）。
// ------------------------------------------------------------
class ARPPacket : public EtherFrame
{
public:
    enum class Op : quint16 // 底型 = OPER 字段宽（2B）——写入按底型（EtherFrame::Type 同则）
    {
        Request = 0x0001,
        Reply   = 0x0002,
    };

    static constexpr int BodySize = 28; // HTYPE/PTYPE/HLEN/PLEN 固定段 + OPER + 两组 MAC/IP

    // RX 读章：OPER 现取（甄别口 kindOf 专供，前提：长度 ≥ HeaderSize + BodySize）。ARP 支的
    // 枚举细分不越静态类型天花板——op 是读出值不是类型，材料化仍到 ARPPacket 为止。
    [[nodiscard]] static Op opOf(const QByteArray &frame)
    {
        return static_cast<Op>(qFromBigEndian<std::underlying_type_t<Op>>(frame.constData() + kOpOffset));
    }

    // 读口：字段从字节现取（mid 一行——QByteArray 同底座的红利）。
    [[nodiscard]] MAC senderMAC() const { return MAC(mid(kSenderOffset, MAC::Size)); }

    [[nodiscard]] IPv4 senderIP() const { return IPv4(mid(kSenderOffset + MAC::Size, IPv4::Size)); }

    [[nodiscard]] IPv4 targetIP() const { return IPv4(mid(kTargetOffset + MAC::Size, IPv4::Size)); }

protected:
    // 内核预滤谓词（摊平范式：本层 ctor 字段集，章前置必填、业务字段 optional any-able 带空
    // 默认）：Type::ARP 章自盖，op 章由两 final 收口者报入（TX 同则），四元组偏移与读口
    // sender/target 同一批表达式——填、读、滤一张表。中间层谓词不公开，对齐 ctor 链域格局。
    [[nodiscard]] static Filter matchARP(const Op op, const std::optional<MAC> &etherDst = {},
                                         const std::optional<MAC> &etherSrc = {},
                                         const std::optional<MAC> &senderMAC = {},
                                         const std::optional<IPv4> &senderIP = {},
                                         const std::optional<MAC> &targetMAC = {},
                                         const std::optional<IPv4> &targetIP = {})
    {
        return matchEther(Type::ARP, etherDst, etherSrc) & Filter::match(kOpOffset, qToUnderlying(op)) &
               Filter::match(kSenderOffset, senderMAC) &
               Filter::match(kSenderOffset + MAC::Size, senderIP) &
               Filter::match(kTargetOffset, targetMAC) &
               Filter::match(kTargetOffset + MAC::Size, targetIP);
    }
    // 构造体空：定长缓冲现场分配（链路头 + 本体，总长构造前即知），fillBody 填毕本体段后
    // 沿实参链交基类收口；Type::ARP 自盖；Op 由 Request/Reply 收口者报入。
    ARPPacket(const MAC &etherDst, const MAC &etherSrc, const Op op, const MAC &senderMAC, const IPv4 senderIP,
              const MAC &targetMAC, const IPv4 targetIP)
        : EtherFrame(fillBody(QByteArray(HeaderSize + BodySize, Qt::Uninitialized), op, senderMAC, senderIP,
                              targetMAC, targetIP),
                     etherDst, etherSrc, Type::ARP)
    {
    }

    // RX 过境收编（中间层不公开；类型担保 = kindOf 的 case 标签，叶层收编口经此过境）。
    explicit ARPPacket(QByteArray frame) : EtherFrame(std::move(frame)) {}

private:
    // OPER 居链路头 + HTYPE/PTYPE + HLEN/PLEN 之后，sender / target 二元组依次紧随
    // （偏移全由字宽导出、逐项链式推进，不立字面量）。
    static constexpr int kOpOffset     = HeaderSize + 2 * sizeof(quint16) + 2 * sizeof(quint8);
    static constexpr int kSenderOffset = kOpOffset + sizeof(Op);
    static constexpr int kTargetOffset = kSenderOffset + MAC::Size + IPv4::Size;

    // 填本体段 [HeaderSize, +BodySize)：固定段烤死 + OPER + 四元组——传入引用、填毕传出。
    [[nodiscard]] static QByteArray &&fillBody(QByteArray &&frame, const Op op, const MAC &senderMAC,
                                               const IPv4 senderIP, const MAC &targetMAC, const IPv4 targetIP)
    {
        auto *p = reinterpret_cast<unsigned char *>(frame.data()) + HeaderSize;
        qToBigEndian<quint16>(0x0001, p); // HTYPE = 以太（非枚举的线上常数，字段宽 2B 直书）
        p += sizeof(quint16);
        qToBigEndian(static_cast<std::underlying_type_t<Type>>(Type::IPv4), p); // PTYPE：所解析的协议是 IPv4（词汇同 EtherType，按底型写入）
        p += sizeof(Type);
        *p++ = MAC::Size;  // HLEN
        *p++ = IPv4::Size; // PLEN
        qToBigEndian(static_cast<std::underlying_type_t<Op>>(op), p); // OPER 按底型写入
        p += sizeof(op);
        p = std::ranges::copy(senderMAC, p).out; // 地址即字节序列——写出 = 序列拷贝
        p = std::ranges::copy(senderIP, p).out;
        p = std::ranges::copy(targetMAC, p).out;
        std::ranges::copy(targetIP, p);
        return std::move(frame);
    }
};

// ------------------------------------------------------------
// ARPRequest —— ARP 探测请求（final）：以太广播问全网"targetIP 的 MAC 是谁"（target MAC
// 置零 = 所问即未知）；Op::Request 自盖。
// ------------------------------------------------------------
class ARPRequest final : public ARPPacket
{
public:
    ARPRequest(const MAC &senderMAC, const IPv4 senderIP, const IPv4 targetIP)
        : ARPPacket(MAC::broadcast(), senderMAC, Op::Request, senderMAC, senderIP, MAC{}, targetIP)
    {
    }

    // RX 收编口：kindOf 甄别为 ARPRequest 后整帧入座（case 标签即类型担保），四元组经读口现取。
    explicit ARPRequest(QByteArray frame) : ARPPacket(std::move(frame)) {}

    // 内核预滤谓词（叶口，公开）：Op::Request 章自盖，其余全字段透传 any-able 带空默认（谓词
    // 不做 TX 构造的语义压缩——广播 / 置零是构造必然事实，匹配与否是调用点的业务自由度）。
    [[nodiscard]] static Filter matchRequest(const std::optional<MAC> &etherDst = {},
                                             const std::optional<MAC> &etherSrc = {},
                                             const std::optional<MAC> &senderMAC = {},
                                             const std::optional<IPv4> &senderIP = {},
                                             const std::optional<MAC> &targetMAC = {},
                                             const std::optional<IPv4> &targetIP = {})
    {
        return matchARP(Op::Request, etherDst, etherSrc, senderMAC, senderIP, targetMAC, targetIP);
    }
};

// ------------------------------------------------------------
// ARPReply —— ARP 应答（final）：以太单播回问方；Op::Reply 自盖。
//   · 普通构造：自报 sender 二元组 + 指名 target 二元组（以太目的 = target MAC）；
//   · 便捷构造：收一份请求 + 本机 MAC——应答是请求的镜像（target 二元组照抄请求的 sender
//     二元组），且本机 IP 就是请求所问的 targetIP（问到谁、谁作答），一并从请求字节现取，
//     故只需再报一个 MAC。
// ------------------------------------------------------------
class ARPReply final : public ARPPacket
{
public:
    ARPReply(const MAC &senderMAC, const IPv4 senderIP, const MAC &targetMAC, const IPv4 targetIP)
        : ARPPacket(targetMAC, senderMAC, Op::Reply, senderMAC, senderIP, targetMAC, targetIP)
    {
    }

    // 便捷构造：谁问答谁（委托普通构造——本机 IP = request.targetIP()，target = 请求的 sender）。
    ARPReply(const ARPRequest &request, const MAC &selfMAC)
        : ARPReply(selfMAC, request.targetIP(), request.senderMAC(), request.senderIP())
    {
    }

    // RX 收编口：kindOf 甄别为 ARPReply 后整帧入座（学习项 = sender 二元组，经读口现取）。
    explicit ARPReply(QByteArray frame) : ARPPacket(std::move(frame)) {}

    // 内核预滤谓词（叶口，公开）：Op::Reply 章自盖，其余全字段透传 any-able 带空默认。
    [[nodiscard]] static Filter matchReply(const std::optional<MAC> &etherDst = {},
                                           const std::optional<MAC> &etherSrc = {},
                                           const std::optional<MAC> &senderMAC = {},
                                           const std::optional<IPv4> &senderIP = {},
                                           const std::optional<MAC> &targetMAC = {},
                                           const std::optional<IPv4> &targetIP = {})
    {
        return matchARP(Op::Reply, etherDst, etherSrc, senderMAC, senderIP, targetMAC, targetIP);
    }
};

// ------------------------------------------------------------
// IPv4Packet —— IPv4 报文 = 链路层的另一个**继承分支**（非 final：传输层在其上收口——中间
// 层单独构造无意义，构造 protected）。fillNetwork 填本层头段 [EtherFrame::HeaderSize, +20)，
// totalLen / 校验和就地现算现盖（totalLen = 整帧 − 链路头：缓冲总长自明）——构造体空。
// 分用键的**声明**住本层（Proto 枚举 = IP 头 protocol 字段，规范范式同 EtherFrame::Type），
// 值由传输分支构造期自盖。
// RX 已落成：proto 读章供甄别；本层字段（TTL / 校验和等）无 RX 消费者不设读口（读口按消费
// 价值定），收编过境一行（公开收编口在 UDP 收口叶层）。
// ------------------------------------------------------------
class IPv4Packet : public EtherFrame
{
public:
    enum class Proto : quint8 // 底型 = IP 头 protocol 字段宽（1B）——写入按底型（EtherFrame::Type 同则）
    {
        UDP = 0x11, // 枚举只命名本工程认识的种类（TCP/ICMP 等居民进场再添）
    };

    static constexpr int HeaderSize = 20; // 无选项 IHL=5 恒 20B（有意遮蔽基类同名——各层报自己的头长）

    // RX 读章：IP 头 protocol 字段现取（甄别口 kindOf 专供，前提：长度已保覆盖本层头）。
    [[nodiscard]] static Proto protoOf(const QByteArray &frame)
    {
        return static_cast<Proto>(qFromBigEndian<std::underlying_type_t<Proto>>(frame.constData() + kProtoOffset));
    }

protected:
    // 构造体空：缓冲实参链过境，fillNetwork 填毕本层头段后传下；Type::IPv4 自盖。
    IPv4Packet(QByteArray &&frame, const MAC &etherDst, const MAC &etherSrc, const IPv4 srcIP,
               const IPv4 dstIP, const Proto proto)
        : EtherFrame(fillNetwork(std::move(frame), srcIP, dstIP, proto), etherDst, etherSrc, Type::IPv4)
    {
    }

    // RX 过境收编（中间层不公开；叶层收编口经此过境）。
    explicit IPv4Packet(QByteArray frame) : EtherFrame(std::move(frame)) {}

    // 内核预滤谓词（摊平范式：本层 ctor 字段集，章前置必填、业务字段 optional any-able 带空
    // 默认）：Type::IPv4 章自盖，proto 章由传输层收口者报入（TX 同则）；中间层谓词不公开，
    // 对齐 ctor 链域格局。
    [[nodiscard]] static Filter matchIPv4(const Proto proto, const std::optional<MAC> &etherDst = {},
                                          const std::optional<MAC> &etherSrc = {},
                                          const std::optional<IPv4> &srcIP = {},
                                          const std::optional<IPv4> &dstIP = {})
    {
        return matchEther(Type::IPv4, etherDst, etherSrc) & Filter::match(kProtoOffset, qToUnderlying(proto)) &
               Filter::match(kSrcIPOffset, srcIP) & Filter::match(kDstIPOffset, dstIP);
    }

private:
    // protocol 居版本/IHL、TOS、TTL 三个单字节与 totalLen/ID/flags 三个双字节之后（RFC 791
    // 固定偏移——选项在头 20B 之后，本偏移不受 IHL 影响；字宽导出，与 fillNetwork 顺序走笔同源）；
    // src / dst 地址居 protocol + 校验和之后（链式推进——谓词消费，与 fill 顺序走笔同源）。
    static constexpr int kProtoOffset = EtherFrame::HeaderSize + 3 * sizeof(quint8) + 3 * sizeof(quint16);
    static constexpr int kSrcIPOffset = kProtoOffset + sizeof(Proto) + sizeof(quint16);
    static constexpr int kDstIPOffset = kSrcIPOffset + IPv4::Size;

    // 填本层头段 [EtherFrame::HeaderSize, +HeaderSize)：固定值烤死 + totalLen/校验和现算现盖
    // （totalLen = 整帧 − 链路头：缓冲总长自明）——传入引用、填毕传出。
    [[nodiscard]] static QByteArray &&fillNetwork(QByteArray &&frame, const IPv4 srcIP, const IPv4 dstIP,
                                                  const Proto proto)
    {
        auto *p = reinterpret_cast<unsigned char *>(frame.data()) + EtherFrame::HeaderSize;
        const auto *const head = p;
        *p++ = 0x45; // 版本/IHL
        *p++ = 0x00; // TOS
        qToBigEndian(static_cast<quint16>(frame.size() - EtherFrame::HeaderSize), p); // totalLen = 整帧 − 链路头
        p += sizeof(quint16);
        qToBigEndian<quint16>(0x0001, p); // ID
        p += sizeof(quint16);
        qToBigEndian<quint16>(0x4000, p); // DF
        p += sizeof(quint16);
        *p++ = 0x40; // TTL = 64
        qToBigEndian(static_cast<std::underlying_type_t<Proto>>(proto), p); // protocol 按底型写入（1B 大端即本身）
        p += sizeof(proto);
        auto *const slot = p; // 校验和占位（参与求和时须为零——RFC 791 规程）
        *p++ = 0;
        *p++ = 0;
        p = std::ranges::copy(srcIP, p).out; // 地址即字节序列——写出 = 序列拷贝
        p = std::ranges::copy(dstIP, p).out;
        qToBigEndian(checksum(head), slot); // 字段全落位后盖章
        return std::move(frame);
    }

    // RFC 791 首部校验和：16 位反码和（求和时校验和字段为零）。字节求和是叶子活。
    [[nodiscard]] static quint16 checksum(const unsigned char *header)
    {
        quint32 sum = 0;
        for (int i = 0; i < HeaderSize; i += 2)
            sum += static_cast<quint16>(header[i]) << 8 | header[i + 1];
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }
};

// ------------------------------------------------------------
// UDPDatagram —— UDP 数据报 = IPv4 分支上的传输层**收口**（final）。RFC 768 的 PDU 本名是
// datagram（segment 是 TCP 的）——各层类名沿用各自 PDU 本名：帧 / 包 / 数据报。
// **总长在此算定并现场分配**（构造前已知：三层头 + 载荷——"UDP 构造前就知道总长度"）；
// fillTrans 填本层段 + 载荷后沿实参链下传（fill 链自尾向前），RFC 768 校验和就地现算
// （伪首部取实参，**载荷先落位再求和**）——构造体空。Proto::UDP 自盖。无形状工厂：
// UDP 是通用运输，构造公开。
// RX：收编口 + 载荷双读口 body / bodyView（拷贝版 / fromRawData 视图版，2026-07-12 用户令）
// ——裁切按 UDP 头长度字段，**不按帧长切**（以太帧短于 60B 物理层垫底，按帧长切会把垫底
// 字节当载荷——大包采集卡踩不到，小载荷设备必踩）；头部四元组 BPF 已验明正身、无消费价值
// 不设读口。
// ------------------------------------------------------------
class UDPDatagram final : public IPv4Packet
{
public:
    // 头长 = srcPort / dstPort / len / checksum 四字（8B）——从字段类型导出，不立字面量
    // （遮蔽基类同名——各层报自己的头长）。
    static constexpr int HeaderSize = 4 * sizeof(quint16);

    // 构造体空："UDP 构造前就知道总长度"的兑现处——缓冲在此分配（三层头 + 载荷），
    // fillTrans 填毕本层段 + 载荷后沿实参链下传，fill 链自尾向前，至基座 move 收编。
    UDPDatagram(const MAC &etherDst, const MAC &etherSrc, const IPv4 srcIP, const IPv4 dstIP,
                const quint16 srcPort, const quint16 dstPort, const QByteArray &payload)
        : IPv4Packet(fillTrans(QByteArray(EtherFrame::HeaderSize + IPv4Packet::HeaderSize + HeaderSize +
                                              payload.size(),
                                          Qt::Uninitialized),
                               srcPort, dstPort, payload, srcIP, dstIP),
                     etherDst, etherSrc, srcIP, dstIP, Proto::UDP)
    {
    }

    // RX 收编口：kindOf 甄别为 UDPDatagram 后整帧入座（case 标签即类型担保）。
    explicit UDPDatagram(QByteArray frame) : IPv4Packet(std::move(frame)) {}

    // 载荷双读口（get 前缀循读口成例省去——senderMAC() 判例）：
    //   · body：常规版，mid 即深拷贝语义——独立寿命，随处安全；
    //   · bodyView：视图版，fromRawData 零拷贝——寿命随源帧字节，仅同步消费场景（feed 递交
    //     链内收集器落账即深拷）；收藏原样字节者须自深拷。
    [[nodiscard]] QByteArray body() const { return mid(kBodyOffset, bodyLen()); }

    [[nodiscard]] QByteArray bodyView() const
    {
        return QByteArray::fromRawData(constData() + kBodyOffset, bodyLen());
    }

    // 内核预滤谓词（叶口，公开；摊平范式：本层 ctor 字段集去载荷，全字段 optional any-able
    // 带空默认——本层无章参数，Proto::UDP 章自盖报入网络层[TX 同则]）。"哪些字段关心"是
    // 调用点的业务知识——本口纯机制。
    [[nodiscard]] static Filter matchUDP(const std::optional<MAC> &etherDst = {},
                                         const std::optional<MAC> &etherSrc = {},
                                         const std::optional<IPv4> &srcIP = {},
                                         const std::optional<IPv4> &dstIP = {},
                                         const std::optional<quint16> &srcPort = {},
                                         const std::optional<quint16> &dstPort = {})
    {
        return matchIPv4(Proto::UDP, etherDst, etherSrc, srcIP, dstIP) &
               Filter::match(kSrcPortOffset, srcPort) & Filter::match(kDstPortOffset, dstPort);
    }

private:
    // 端口两字居三层头起点，len 紧随，载荷段居本层头之后（字宽导出、链式推进——与 fillTrans
    // 顺序走笔同源；谓词与读口共用）。
    static constexpr int kSrcPortOffset = EtherFrame::HeaderSize + IPv4Packet::HeaderSize;
    static constexpr int kDstPortOffset = kSrcPortOffset + sizeof(quint16);
    static constexpr int kLenOffset     = kDstPortOffset + sizeof(quint16);
    static constexpr int kBodyOffset    = kSrcPortOffset + HeaderSize;

    // 载荷长 = len 字段 − 本层头（RFC768：字段含头长）。qBound 夹紧 [0, 帧内实际可用]：下界防
    // 坏 len（<8），上界防 len 谎报超帧；垫底字节因按字段裁天然出局（"不按帧长切"的兑现处）。
    [[nodiscard]] int bodyLen() const
    {
        const int fieldLen = qFromBigEndian<quint16>(constData() + kLenOffset) - HeaderSize;
        return qBound(0, fieldLen, static_cast<int>(size()) - kBodyOffset);
    }

    // 填本层段 [链路头 + IP 头, end)：四字头 + 载荷落位 + RFC768 校验和（伪首部取实参，
    // **载荷先落位再求和**）——传入引用、填毕传出。
    [[nodiscard]] static QByteArray &&fillTrans(QByteArray &&frame, const quint16 srcPort, const quint16 dstPort,
                                                const QByteArray &payload, const IPv4 srcIP, const IPv4 dstIP)
    {
        auto *p = reinterpret_cast<unsigned char *>(frame.data()) + EtherFrame::HeaderSize + IPv4Packet::HeaderSize;
        const auto *const head = p;
        qToBigEndian(srcPort, p);
        p += sizeof(srcPort);
        qToBigEndian(dstPort, p);
        p += sizeof(dstPort);
        const auto len = static_cast<quint16>(HeaderSize + payload.size()); // len = 本层 + 载荷
        qToBigEndian(len, p);
        p += sizeof(len);
        auto *const slot = p; // 校验和占位（参与求和时须为零——RFC 768 规程）
        *p++ = 0;
        *p++ = 0;
        std::memcpy(p, payload.constData(), payload.size()); // 载荷先落位
        qToBigEndian(checksum(head, len, srcIP, dstIP), slot); // 全员落位后盖章
        return std::move(frame);
    }

    // RFC 768 校验和：伪首部 + 本层 + 载荷的 16 位反码和（求和时校验和字段为零）。
    // 伪首部 = srcIP / dstIP / Proto::UDP / len——取构造实参。字节求和是叶子活。
    [[nodiscard]] static quint16 checksum(const unsigned char *head, const quint16 len, const IPv4 srcIP,
                                          const IPv4 dstIP)
    {
        quint32 sum = 0;
        // 伪首部地址：IPv4 即字节序列，按 16 位字直读（经 uchar 视图——QByteArray 的 char 有符号，
        // 直接下标会符号扩展污染求和）。
        const auto *s = reinterpret_cast<const unsigned char *>(srcIP.constData());
        const auto *d = reinterpret_cast<const unsigned char *>(dstIP.constData());
        sum += quint32(s[0]) << 8 | s[1];
        sum += quint32(s[2]) << 8 | s[3];
        sum += quint32(d[0]) << 8 | d[1];
        sum += quint32(d[2]) << 8 | d[3];
        sum += static_cast<std::underlying_type_t<Proto>>(Proto::UDP); // 伪首部 protocol 字（零字节 + 协议号）
        sum += len;
        for (int i = 0; i < len - 1; i += 2)
            sum += static_cast<quint16>(head[i]) << 8 | head[i + 1];
        if (len & 1)
            sum += static_cast<quint16>(head[len - 1]) << 8; // 奇数长补零字节
        while (sum >> 16)
            sum = (sum & 0xFFFF) + (sum >> 16);
        return static_cast<quint16>(~sum);
    }
};

// ------------------------------------------------------------
// RX 甄别口 ——"类型帧别"（2026-07-12 用户令）：收完整以太帧，读出帧种，feed 据以 switch。
// 理想形"switch(类型本身)"语言到不了：返回类型是编译期属性、运行期字节选不了静态类型，
// switch 也只吃整型/枚举（最近似物 variant+visit 被弃——帧已"是"QByteArray，再套一层
// 非线上的 tagged 盒子多此一举）。而这枚举无需发明：**FrameKind 就是线上分用键
// （EtherFrame::Type → IPv4Packet::Proto / ARPPacket::Op）的复合读出**——TX"种类分支
// 自盖"的 RX 对偶：盖章的逆操作是读章。成员即现有 final 收口类；ARP 支比 RX 静态类型
// 天花板（ARPPacket）细一档不越界——op 是读出值不是类型，feed 的两条 ARP 业务（问到
// 本机→应答 / 答给本机→记表）恰按它分岔。无显式底型：底型 = 线上字段宽的唯一声明点，
// 本枚举不是线上字段（同一条则的反面印证）。**长度门在此收口**：各分支结构最短长不足
// 即 Unknown——读章与后续 case 体的字节读取自此安全（深校验如按 UDP 长度字段裁载荷
// 归各读口）；不认识的种类同归 Unknown → drop（枚举只命名本工程认识的种类）。
// ------------------------------------------------------------
enum class FrameKind
{
    Unknown, // 不认识的种类 / 结构长度不足——feed 的 drop 门
    ARPRequest,
    ARPReply,
    UDPDatagram,
};

[[nodiscard]] inline FrameKind kindOf(const QByteArray &frame)
{
    if (frame.size() < EtherFrame::HeaderSize)
        return FrameKind::Unknown;
    switch (EtherFrame::typeOf(frame))
    {
    case EtherFrame::Type::ARP:
        if (frame.size() < EtherFrame::HeaderSize + ARPPacket::BodySize)
            return FrameKind::Unknown; // 短于 ARP 定长本体（60B 物理垫底只会更长不会更短）
        switch (ARPPacket::opOf(frame))
        {
        case ARPPacket::Op::Request:
            return FrameKind::ARPRequest;
        case ARPPacket::Op::Reply:
            return FrameKind::ARPReply;
        default:
            return FrameKind::Unknown; // RARP 等不认识的 op
        }
    case EtherFrame::Type::IPv4:
        if (frame.size() < EtherFrame::HeaderSize + IPv4Packet::HeaderSize + UDPDatagram::HeaderSize ||
            IPv4Packet::protoOf(frame) != IPv4Packet::Proto::UDP)
            return FrameKind::Unknown; // 三层头结构最短长不足，或非 UDP 载荷
        return FrameKind::UDPDatagram;
    default:
        return FrameKind::Unknown; // 不在 Type 名单（VLAN/IPv6…）——枚举只命名认识的种类
    }
}

// ------------------------------------------------------------
// NetworkInterfaceInfo —— 网卡设备信息（pcapDeviceName 为身份键 + 描述作 tooltip）
// ------------------------------------------------------------
class NetworkInterfaceInfo
{
public:
    QString friendlyName;
    QString description;
    QString pcapDeviceName;
    MAC macAddress;

    bool operator==(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName == ifaceInfo.pcapDeviceName; }
    bool operator!=(const NetworkInterfaceInfo &ifaceInfo) const { return pcapDeviceName != ifaceInfo.pcapDeviceName; };
};

// ------------------------------------------------------------
// PcapParams —— 数采**原始参数**（应用语义的唯一事实源：UI 填 → connectToDevice → Handle
// 持有并派生消费；会话机器参数由 PcapHandle::buildSessionParams 现场衍生——参数拉模式下沉
// Handle–Session 边界，对齐 Device 的 meta → buildCommands，衍生物不落地）。
// deviceMAC 回归（2026-07-13 案 2 定案：**静态寻址 = 原始套接字模式**——send 组包直读参数
// 自带的 MAC；无 ARP 学习表 / 无探测 / 无补射：现役采集卡不答 ARP，学习机制对其恒为死代码，
// 全套设计封存 PcapProtocol.h 蓝本，UDP 云台到货按案 1 复活。同日前轮的 setDeviceMAC 旁门
// 随之撤销——参数整体上车；MAC 变更触发重连判据属正确语义：MAC 变了即设备换了）。
// ------------------------------------------------------------
class PcapParams
{
public:
    NetworkInterfaceInfo ifaceInfo;
    IPv4 hostIPv4;
    quint16 hostPort = 0;
    MAC deviceMAC; // 设备 MAC 静态寻址（不答 ARP 的采集卡必填真值；组包直读，学习机制封存）
    IPv4 deviceIPv4;
    quint16 devicePort = 0;

    bool operator==(const PcapParams &o) const
    {
        return ifaceInfo == o.ifaceInfo && hostIPv4 == o.hostIPv4 && hostPort == o.hostPort &&
               deviceMAC == o.deviceMAC && deviceIPv4 == o.deviceIPv4 && devicePort == o.devicePort;
    }
    bool operator!=(const PcapParams &o) const { return !operator==(o); }
};

// ------------------------------------------------------------
// PcapSessionParams —— 会话**机器参数**（衍生物：buildSessionParams 每次建连现场衍生，不落地
// 不回流不判等——重连判据用原始参数）。Session 消费面 = pcap_open_live（设备名）+ pcap_compile
// （过滤器）：对 IP / 端口 / MAC 零认知——纯 I/O 机器的参数形态，应用语义就此止步于 Handle。
// ------------------------------------------------------------
class PcapSessionParams
{
public:
    QString pcapDeviceName;
    Filter filter;
};

namespace PcapInfo
{
    // 设备枚举：GetAdaptersAddresses 列网卡，仅收以太网/Wi-Fi（Npcap managed mode 下两者帧格式
    // 统一为伪以太网帧）且 MAC 六字节者。
    [[nodiscard]] inline QList<NetworkInterfaceInfo> availableInterfaces()
    {
        QList<NetworkInterfaceInfo> infos;
        ULONG bufferSize = 0;
        if (GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, nullptr, &bufferSize) != ERROR_BUFFER_OVERFLOW)
            return infos;
        for (;;)
        {
            const std::unique_ptr<BYTE[]> buffer(new BYTE[bufferSize]);
            auto *allAdapters = reinterpret_cast<IP_ADAPTER_ADDRESSES *>(buffer.get());
            const ULONG result = GetAdaptersAddresses(AF_UNSPEC, 0, nullptr, allAdapters, &bufferSize);
            if (result == ERROR_NO_DATA)
                return infos;
            if (result == ERROR_BUFFER_OVERFLOW)
                continue;
            if (result != NO_ERROR)
                return infos;
            for (const auto *adapter = allAdapters; adapter != nullptr; adapter = adapter->Next)
            {
                if (adapter->IfType != IF_TYPE_ETHERNET_CSMACD && adapter->IfType != IF_TYPE_IEEE80211)
                    continue;
                if (adapter->PhysicalAddressLength != 6)
                    continue;
                NetworkInterfaceInfo info;
                info.friendlyName = QString::fromWCharArray(adapter->FriendlyName);
                info.description = QString::fromWCharArray(adapter->Description);
                info.pcapDeviceName = QStringLiteral("\\Device\\NPF_") + QString::fromLatin1(adapter->AdapterName);
                info.macAddress = MAC(QByteArray(reinterpret_cast<const char *>(adapter->PhysicalAddress),
                                                 MAC::Size)); // 六字节序列收编（长度==6 已过关）
                infos.append(info);
            }
            break;
        }
        return infos;
    }
}
