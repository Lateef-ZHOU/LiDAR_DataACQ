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
#include "Device/Acq/AcqMeta.h"   // AcqMeta（路径辅助 sessionDir/fileStem/timeStem 在它身上）

// ============================================================
// AcqSaver.h — **采集卡共同语言**里的落盘：三类与型号无关的产物各一条例程。
// 住 Device/Acq/ 的理由同邻居 AcqMeta.h（目录按连接机制分、词汇按用途分——见该文件头注）。
//
// 抽取判据同 AcqMeta（"数数族里第二个成员用不用它"）：
//   · saveSpec        —— 谱是 vtk 数组 + 调用点给的 tag，元素类型是**显示口径**（VTK3DController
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
// 形制（承自 HfnlSaver，未改）：public save* 是入口（判开关 + 起 detached 线程，立即返回）；
// private doSave* 是真正在线程里跑的 IO 体。数据全部按值进线程（COW 浅拷 / vtkSmartPointer
// 转 refcount），与来源完全解耦——来源可在入口返回后即亡。低帧率 LiDAR 下起线程开销可忽略，
// 换来 worker 永不卡在磁盘 IO 上；代价是 detached 线程不 join，进程退出时若仍在写可能截断。
// ============================================================
class AcqSaver
{
public:
    // 目录保障：公开而非 protected——它无状态、无不变量可护，型号侧 Saver 直接借用即可
    // （见 HfnlSaver::doSaveRadialWind）。挡起来只会逼出一条纯为借实现的继承。
    static void ensureDir(const QString &path);

    // 一路通道的径向风产物：通道名 + 该路的 ws/cnr 两列。data 直接复用 RadialWind::Result
    // ——它恰是这两列，另立一个平行结构只会多一个要同步的类型。
    struct RadialChannel
    {
        QString tag;             // 通道名（"HOM" / "CDL"）——JSON 键由它现拼，见 doSaveRadialWind
        RadialWind::Result data; // 该路径向风速 + CNR
    };

    static void saveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);
    static void saveRadialWind(AcqMeta meta, const QVector<RadialChannel> channels);

private:
    static void doSaveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void doSaveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);
    static void doSaveRadialWind(AcqMeta meta, const QVector<RadialChannel> channels);
};

// ============================================================
// AcqSaver — inline 实现
// ============================================================

inline void AcqSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// ── 入口：判 save 标志 + 起线程；doSave* 自算路径 ──────

inline void AcqSaver::saveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    if (!meta.save)
        return;
    std::thread(&AcqSaver::doSaveSpec, std::move(meta), spec, std::move(tag)).detach();
}

// 一轮一份风廓线：Result 值份额拷进线程（"有无"归 Calc 的 optional、主人判过才进得来）。
// tag 分通道存（同 saveSpec 形态）。
inline void AcqSaver::saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag)
{
    if (result.hSpeed.isEmpty())
        return;
    std::thread(&AcqSaver::doSaveWindProfile, result, std::move(sessionDir), std::move(tag)).detach();
}

// [独立线程] 功率谱 → Rawspec/<sessionDir>/<tag>_<fileStem>.bin
inline void AcqSaver::doSaveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    if (!spec)
        return;
    const QString dir = "Rawspec/" + meta.sessionDir();
    ensureDir(dir);
    QFile f(dir + "/" + tag + "_" + meta.fileStem() + ".bin");
    if (f.open(QIODevice::WriteOnly))
        f.write(reinterpret_cast<const char *>(spec->GetPointer(0)),
                static_cast<qint64>(spec->GetNumberOfTuples()) * sizeof(quint64));
}

// 一帧一份径向风：各路通道按值拷进线程（QVector 与其中的 QVector<double> 皆 COW，递计数）。
inline void AcqSaver::saveRadialWind(AcqMeta meta, const QVector<RadialChannel> channels)
{
    if (!meta.save || channels.isEmpty())
        return;
    std::thread(&AcqSaver::doSaveRadialWind, std::move(meta), channels).detach();
}

// [独立线程] 径向风速 / CNR → Radialwind/<sessionDir>/<fileStem>.txt
// **一帧一个文件，各路并列在同一份 JSON 里**。键名由通道名现拼：`Vr<小写tag>` / `CNR<小写tag>`
// ——国实卡两路遂得 Vrcdl/CNRcdl/Vrhom/CNRhom（**与改造前逐字节一致**，含顺序与 6 位小数），
// 国耀卡一路得 Vrcdl/CNRcdl。下游解析脚本不必改。
inline void AcqSaver::doSaveRadialWind(AcqMeta meta, const QVector<RadialChannel> channels)
{
    const QString dir = "Radialwind/" + meta.sessionDir();
    ensureDir(dir);
    QFile f(dir + "/" + meta.fileStem() + ".txt");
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
    ts << "  \"date\":\"" << meta.timeStem() << "\"\n";
    ts << "}\n";
}

// [独立线程] 风廓线快照 → Windprofile/<tag>_<sessionDir>.txt（一轮一份，分通道）。
inline void AcqSaver::doSaveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag)
{
    ensureDir("Windprofile");
    QFile file("Windprofile/" + tag + "_" + sessionDir + ".txt");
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
