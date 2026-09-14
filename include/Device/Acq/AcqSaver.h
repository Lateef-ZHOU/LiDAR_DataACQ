#pragma once
#include <thread>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTextStream>
#include <QVector>
#include <cmath>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "Algorithm/RadialWind.h"  // RadialWind::Result（一帧的 ws/cnr 两列——落盘直接收它，不另立平行类型）
#include "Algorithm/WindProfile.h" // WindProfile::Result（一轮反演的产物，落盘形制族级通用）

// ============================================================
// AcqSaver.h — **采集卡共同语言**里的落盘：三类与型号无关的产物各一条例程 + 路径格式化。
// 住 Device/Acq/ 而不进任一型号夹：它是**采集卡族**的共同语言，两张卡都用它。目录这一层现按
// **活跃度**分（2026-09-06 重排：成型的机制封仓进 DeviceBase/，在改的型号夹直属 Device/，
// 族名由 xxxDAQ / xxxGMB 后缀自带），本文件属"已成型的族级词汇"，故独占一格。
//
// 抽取判据是"数数族里第二个成员用不用它"：
//   · saveSpec        —— 谱是 vtk 数组 + 调用点给的 tag，元素类型是**显示口径**（VTK3DBase
//                        硬绑 vtkUnsignedLongLongArray），故任何卡的谱进图之前都已加宽到它；
//   · saveWindProfile —— 收 WindProfile::Result + sessionDir + tag，反演产物是族级算法的产物；
//   · saveRadialWind  —— 收**通道名单**（每路一份 tag + ws/cnr），JSON 键由 tag 现拼。
//
// **saveRadialWind 是 2026-09-04 后补上来的一笔更正**：它原住 HfnlSaver，理由是"HOM/CDL 四列
// 硬编进 JSON 键名，是国实卡双通道的形制"。那个判断错在**把参考工程的缺失当成了国耀卡的
// 属性**——参考工程是早期版本，还没写风速/CNR/风廓线的图，不代表那张卡没有这些量（用户
// 更正）。真正的型号知识只有**通道名**，而通道名本就是调用点给的参数。改成收名单后，两卡
// 各按自己的通道数传：国实卡两路（CDL/HOM），国耀卡一路（CDL）。
// 副产品：HfnlSaver 就此空掉，整个文件删除——型号夹不再有落盘。
//
// **原始帧落盘（saveRawFrame → Rawdata/）已于 2026-09-04 处决**：现场用户反映该数据用途不大，
// 而它与 rawSpec 是同一份信息的两个阶段——rawData 要解包 + 运算一次才成 rawSpec，留后者即可。
// 代价是**不能再从原始字节重算谱**（抽谱若有 bug 无从回溯），这是用户权衡后的取舍，非疏漏。
//
// 形制：public save* 是入口（起 detached 线程，立即返回）；private doSave* 是真正在线程里跑
// 的 IO 体。数据全部按值进线程（COW 浅拷 / vtkSmartPointer 转 refcount），与来源完全解耦
// ——来源可在入口返回后即亡。低帧率 LiDAR 下起线程开销可忽略，换来 worker 永不卡在磁盘 IO
// 上；代价是 detached 线程不 join，进程退出时若仍在写可能截断。
//
// **2026-09-05 两处改形**（随 AcqMeta 处决）：
//   ① **收算好的路径串，不再收一个 meta**。路径的两半本来就来自两个不同的东西——sessionDir
//      来自 run 的参数（Spec 的 sessionTime + tag）、fileStem/timeStem 来自这一帧的产物
//      （Collector 的 frameTime）。从前 AcqMeta 把两半焊在一起，本层遂看似只收一件；两半
//      分家后路径分两处算，本层只管 IO——如今 sessionDir 由编排层算好经 consume 递下，fileStem /
//      timeStem 由 worker 从斗的 frameTime 现算。
//      格式串仍只有一份——搬进本类的三个静态口 sessionDir/fileStem/timeStem。
//   ② **save 开关判断上移到调用方**。从前 saveWindProfile 由 worker 判、另两条由本层判，
//      本就不一致；统一由 worker 判，本层遂"被调用即落盘"，签名也各少一个参数。
// ============================================================
class AcqSaver
{
public:
    // 目录保障：公开——它无状态、无不变量可护，挡起来只会逼出一条纯为借实现的继承。
    static void ensureDir(const QString &path);

    // ── 路径格式化（三个格式串的唯一住处；原 AcqMeta 的三个成员辅助搬来）────────────
    // 分成两组不是随意切的：sessionDir 只吃 **run 级**参数（一轮采集共用一个目录），
    // 另两个只吃 **帧级**产物（一帧一个文件名）。sessionDir 由编排层算好经 consume 递下，
    // 另两个由 worker 从斗的 frameTime 现算，本层不必认识会话或斗。
    [[nodiscard]] static QString sessionDir(const QDateTime &sessionTime, const QString &tag);
    [[nodiscard]] static QString fileStem(const QDateTime &frameTime);
    [[nodiscard]] static QString timeStem(const QDateTime &frameTime);

    // 一路通道的径向风产物：通道名 + 该路的 ws/cnr 两列。data 直接复用 RadialWind::Result
    // ——它恰是这两列，另立一个平行结构只会多一个要同步的类型。
    struct RadialChannel
    {
        QString tag;             // 通道名（"HOM" / "CDL"）——JSON 键由它现拼，见 doSaveRadialWind
        RadialWind::Result data; // 该路径向风速 + CNR
    };

    // 三条落盘：**被调用即落盘**（save 开关归调用方判，见类注②）。路径串由调用方用上面
    // 三个格式化口算好——sessionDir 是目录名（不含前缀），fileStem/timeStem 是帧级串。
    // root = 落盘根目录（2026-09-14 起由调用方给，设备页可选；三类产物各在 root 下的 Rawspec / Radialwind / Windprofile）。
    static void saveSpec(QString root, QString sessionDir, QString fileStem,
                         vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void saveWindProfile(const WindProfile::Result result, QString root, QString sessionDir, QString tag);
    static void saveRadialWind(QString root, QString sessionDir, QString fileStem, QString timeStem,
                               const QVector<RadialChannel> channels);

private:
    static void doSaveSpec(QString root, QString sessionDir, QString fileStem,
                           vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void doSaveWindProfile(const WindProfile::Result result, QString root, QString sessionDir, QString tag);
    static void doSaveRadialWind(QString root, QString sessionDir, QString fileStem, QString timeStem,
                                 const QVector<RadialChannel> channels);
};

// ============================================================
// AcqSaver — inline 实现
// ============================================================

inline void AcqSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// ── 路径格式化：三个格式串的唯一住处 ──────
inline QString AcqSaver::sessionDir(const QDateTime &sessionTime, const QString &tag)
{
    return sessionTime.toString("yyyyMMdd_HHmmss") + "_" + tag;
}
inline QString AcqSaver::fileStem(const QDateTime &frameTime)
{
    return frameTime.toString("yyyyMMdd_HHmmss_zzz");
}
inline QString AcqSaver::timeStem(const QDateTime &frameTime)
{
    return frameTime.toString("yyyy-MM-dd HH:mm:ss.zzz");
}

// ── 入口：起线程即返回（save 开关归调用方判）──────

inline void AcqSaver::saveSpec(QString root, QString sessionDir, QString fileStem,
                               vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    std::thread(&AcqSaver::doSaveSpec, std::move(root), std::move(sessionDir), std::move(fileStem), spec,
                std::move(tag))
        .detach();
}

// 一轮一份风廓线：Result 值份额拷进线程（"有无"归 Calc 的 optional、主人判过才进得来）。
// tag 分通道存（同 saveSpec 形态）。
inline void AcqSaver::saveWindProfile(const WindProfile::Result result, QString root, QString sessionDir, QString tag)
{
    if (result.hSpeed.isEmpty())
        return;
    std::thread(&AcqSaver::doSaveWindProfile, result, std::move(root), std::move(sessionDir), std::move(tag)).detach();
}

// [独立线程] 功率谱 → <root>/Rawspec/<sessionDir>/<tag>_<fileStem>.bin
inline void AcqSaver::doSaveSpec(QString root, QString sessionDir, QString fileStem,
                                 vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    if (!spec)
        return;
    const QString dir = QDir(root).filePath("Rawspec/" + sessionDir);
    ensureDir(dir);
    QFile f(dir + "/" + tag + "_" + fileStem + ".bin");
    if (f.open(QIODevice::WriteOnly))
        f.write(reinterpret_cast<const char *>(spec->GetPointer(0)),
                static_cast<qint64>(spec->GetNumberOfTuples()) * sizeof(quint64));
}

// 一帧一份径向风：各路通道按值拷进线程（QVector 与其中的 QVector<double> 皆 COW，递计数）。
inline void AcqSaver::saveRadialWind(QString root, QString sessionDir, QString fileStem, QString timeStem,
                                     const QVector<RadialChannel> channels)
{
    if (channels.isEmpty())
        return; // 无通道即无内容可写（这条不是开关，是"没东西可存"）
    std::thread(&AcqSaver::doSaveRadialWind, std::move(root), std::move(sessionDir), std::move(fileStem),
                std::move(timeStem), channels)
        .detach();
}

// [独立线程] 径向风速 / CNR → <root>/Radialwind/<sessionDir>/<fileStem>.txt
// **一帧一个文件，各路并列在同一份 JSON 里**。键名由通道名现拼：`Vr<小写tag>` / `CNR<小写tag>`
// ——国实卡两路遂得 Vrcdl/CNRcdl/Vrhom/CNRhom（**与改造前逐字节一致**，含顺序与 6 位小数），
// 国耀卡一路得 Vrcdl/CNRcdl。下游解析脚本不必改。
inline void AcqSaver::doSaveRadialWind(QString root, QString sessionDir, QString fileStem, QString timeStem,
                                      const QVector<RadialChannel> channels)
{
    const QString dir = QDir(root).filePath("Radialwind/" + sessionDir);
    ensureDir(dir);
    QFile f(dir + "/" + fileStem + ".txt");
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream ts(&f);
    const auto writeArray = [&](const QVector<double> &vec) {
        ts << "[";
        for (int i = 0; i < vec.size(); ++i)
        {
            if (i > 0)
                ts << ",";
            ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 6));
        }
        ts << "]";
    };
    ts << "{\n";
    for (const RadialChannel &ch : channels)
    {
        const QString key = ch.tag.toLower();
        ts << "  \"Vr"  << key << "\":"; writeArray(ch.data.ws);  ts << ",\n";
        ts << "  \"CNR" << key << "\":"; writeArray(ch.data.cnr); ts << ",\n";
    }
    ts << "  \"date\":\"" << timeStem << "\"\n";
    ts << "}\n";
}

// [独立线程] 风廓线快照 → <root>/Windprofile/<tag>_<sessionDir>.txt（一轮一份，分通道）。
inline void AcqSaver::doSaveWindProfile(const WindProfile::Result result, QString root, QString sessionDir, QString tag)
{
    const QString dir = QDir(root).filePath(QStringLiteral("Windprofile"));
    ensureDir(dir);
    QFile file(dir + "/" + tag + "_" + sessionDir + ".txt");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
        return;
    QTextStream ts(&file);
    auto writeArray = [&](const QVector<double> &vec)
    {
        ts << "[";
        for (int i = 0; i < vec.size(); ++i)
        {
            if (i > 0)
                ts << ",";
            ts << (std::isnan(vec[i]) ? "NaN" : QString::number(vec[i], 'f', 4));
        }
        ts << "]";
    };
    ts << "{\"HSpeed\":";
    writeArray(result.hSpeed);
    ts << ",\n";
    ts << "\"HDir\":";
    writeArray(result.hDir);
    ts << ",\n";
    ts << "\"VSpeed\":";
    writeArray(result.vSpeed);
    ts << ",\n";
    ts << "\"High\":";
    writeArray(result.high);
    ts << ",\n";
    ts << "\"Date\":\"" << QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss") << "\"\n}\n";
}
