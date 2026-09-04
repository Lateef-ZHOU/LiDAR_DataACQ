#pragma once
#include <thread>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTextStream>
#include <QVector>
#include <cmath>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "Algorithm/WindProfile.h" // WindProfile::Result（一轮反演的产物，落盘形制族级通用）
#include "Device/Pcap/AcqMeta.h"   // AcqMeta（路径辅助 sessionDir/fileStem/timeStem 在它身上）

// ============================================================
// AcqSaver.h — 数采族的**族级落盘**：三类与型号无关的产物各一条例程。
//
// 抽取判据同 AcqMeta（"数数族里第二个成员用不用它"），但这次证据强得多——不是预判第二张卡
// 将来要用，而是**这三条例程本来就一个型号字节都没碰**：
//   · saveRawFrame    —— 帧是 QByteArray 裸值，路径全从 meta 现算；
//   · saveSpec        —— 谱是 vtk 数组 + 调用点给的 tag，元素类型是**显示口径**（VTK3DController
//                        硬绑 vtkUnsignedLongLongArray），故任何卡的谱进图之前都已加宽到它；
//   · saveWindProfile —— 收 WindProfile::Result + sessionDir + tag，反演产物是族级算法的产物。
// 留在型号夹的只有 HfnlSaver::saveRadialWind：那条把 HOM/CDL 四列硬编进 JSON 键名，是国实卡
// 双通道的形制，换张卡就不是这几个键。
//
// **不与 HfnlSaver 建继承关系**：两者都是"静态函数的容器"，没有状态、没有可变点、没有
// is-a——绑成基类只会为了共享一个 mkpath 而制造类型通路。调用面遂自带分层读感：
// `AcqSaver::saveRawFrame(...)` 是族级落盘、`HfnlSaver::saveRadialWind(...)` 是本卡落盘。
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

    static void saveRawFrame(const QByteArray frame, AcqMeta meta);
    static void saveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);

private:
    static void doSaveRawFrame(const QByteArray frame, AcqMeta meta);
    static void doSaveSpec(AcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void doSaveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);
};

// ============================================================
// AcqSaver — inline 实现
// ============================================================

inline void AcqSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// ── 入口：判 save 标志 + 起线程；doSave* 自算路径 ──────

inline void AcqSaver::saveRawFrame(const QByteArray frame, AcqMeta meta)
{
    if (!meta.save || frame.isEmpty())
        return;
    std::thread(&AcqSaver::doSaveRawFrame, frame, std::move(meta)).detach(); // 帧 COW 份额拷入线程存储（const 形参 move 无益，径直拷）
}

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

// [独立线程] 原始帧 → Rawdata/<sessionDir>/<fileStem>.bin
inline void AcqSaver::doSaveRawFrame(const QByteArray frame, AcqMeta meta)
{
    const QString dir = "Rawdata/" + meta.sessionDir();
    ensureDir(dir);
    QFile f(dir + "/" + meta.fileStem() + ".bin");
    if (f.open(QIODevice::WriteOnly))
        f.write(frame.constData(), frame.size());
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
