#pragma once
#include <cmath>
#include <thread>
#include <QByteArray>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTextStream>
#include <QVector>
#include <vtkSmartPointer.h>
#include <vtkUnsignedLongLongArray.h>
#include "Device/Pcap/hfnlDAQ/HfnlRunSide.h" // HfnlAcqMeta（本卡采集参数——路径辅助在 meta 身上）
#include "Algorithm/WindProfile.h"

// ============================================================
// HfnlSaver — 落盘服务（全静态 + 异步，无状态）：不需要实例、不继承 QObject。
// 两层命名规范：public save* 是入口（判开关 + 起 detached 线程，立即返回）；private
// doSave* 是真正在线程里跑的 IO 体。一帧的三类产物（原始帧 / 功率谱 / 径向风）各起一条
// 线程并行落盘——三类互相独立，并行最省墙钟。
// 数据交付：全部按值传给各 doSave*（值语义 COW 浅拷；vtkSmartPointer 转 refcount），与
// 来源完全解耦——来源可在入口返回后即亡，每条线程各自持有自己那份数据到 IO 结束；
// 不取裸指针、不靠 const& 延寿。
// 低帧率 LiDAR：起线程开销可忽略；异步换来 worker 永不卡在磁盘 IO 上。代价：detached
// 线程不 join，进程退出时若仍在写，文件可能截断——可接受。
// ============================================================
class HfnlSaver
{
public:
    // 处理产物词汇：帧 = QByteArray 裸值、风速/CNR 列 = const QVector<double> 按值流通、
    // 谱 = vtkSmartPointer（侵入式引用计数句柄，拼写就地不藏别名）；出处 = HfnlAcqMeta。

    static void saveRawFrame(const QByteArray frame, HfnlAcqMeta meta);
    static void saveSpec(HfnlAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void saveRadialWind(HfnlAcqMeta meta,
                               const QVector<double> homWS, const QVector<double> homCNR,
                               const QVector<double> cdlWS, const QVector<double> cdlCNR);
    static void saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);

private:
    // 各 doSave* 收 meta（自算路径）+ 数据；各自独立线程执行。
    static void doSaveRawFrame(const QByteArray frame, HfnlAcqMeta meta);
    static void doSaveSpec(HfnlAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void doSaveRadialWind(HfnlAcqMeta meta,
                                 const QVector<double> homWS, const QVector<double> homCNR,
                                 const QVector<double> cdlWS, const QVector<double> cdlCNR);
    static void doSaveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);
    static void ensureDir(const QString &path);
};

// ============================================================
// HfnlSaver — inline 实现
// ============================================================

inline void HfnlSaver::ensureDir(const QString &path) { QDir().mkpath(path); }

// ── 入口：判 save 标志 + 起线程；doSave* 自算路径 ──────

inline void HfnlSaver::saveRawFrame(const QByteArray frame, HfnlAcqMeta meta)
{
    if (!meta.save || frame.isEmpty())
        return;
    std::thread(&HfnlSaver::doSaveRawFrame, frame, std::move(meta)).detach(); // 帧 COW 份额拷入线程存储（const 形参 move 无益，径直拷）
}

inline void HfnlSaver::saveSpec(HfnlAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    if (!meta.save)
        return;
    std::thread(&HfnlSaver::doSaveSpec, std::move(meta), spec, std::move(tag)).detach();
}

inline void HfnlSaver::saveRadialWind(HfnlAcqMeta meta,
                                       const QVector<double> homWS, const QVector<double> homCNR,
                                       const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    if (!meta.save)
        return;
    std::thread(&HfnlSaver::doSaveRadialWind, std::move(meta), homWS, homCNR, cdlWS, cdlCNR).detach(); // 四列 COW 份额拷入线程存储
}

// 一轮一份风廓线：Result 值份额拷进线程（"有无"归 Calc 的 optional、主人判过才进得来）。
// tag（HOM/CDL）分通道存（同 saveSpec 形态）。
inline void HfnlSaver::saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag)
{
    if (result.hSpeed.isEmpty())
        return;
    std::thread(&HfnlSaver::doSaveWindProfile, result, std::move(sessionDir), std::move(tag)).detach();
}

// [独立线程] 原始帧 → Rawdata/<sessionDir>/<fileStem>.bin
inline void HfnlSaver::doSaveRawFrame(const QByteArray frame, HfnlAcqMeta meta)
{
    const QString dir = "Rawdata/" + meta.sessionDir();
    ensureDir(dir);
    QFile f(dir + "/" + meta.fileStem() + ".bin");
    if (f.open(QIODevice::WriteOnly))
        f.write(frame.constData(), frame.size());
}

// [独立线程] 功率谱 → Rawspec/<sessionDir>/<tag>_<fileStem>.bin
inline void HfnlSaver::doSaveSpec(HfnlAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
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

// [独立线程] 径向风速 / CNR → Radialwind/<sessionDir>/<fileStem>.txt
inline void HfnlSaver::doSaveRadialWind(HfnlAcqMeta meta,
                                         const QVector<double> homWS, const QVector<double> homCNR,
                                         const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    // 四列不判空：值必在（computeWindCNR 构造性产出）。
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
    ts << "  \"Vrcdl\":";  writeArray(cdlWS);  ts << ",\n";
    ts << "  \"CNRcdl\":"; writeArray(cdlCNR); ts << ",\n";
    ts << "  \"Vrhom\":";  writeArray(homWS);  ts << ",\n";
    ts << "  \"CNRhom\":"; writeArray(homCNR); ts << ",\n";
    ts << "  \"date\":\"" << meta.timeStem() << "\"\n";
    ts << "}\n";
}

// [独立线程] 风廓线快照 → Windprofile/<tag>_<sessionDir>.txt（一轮一份，分通道）。
inline void HfnlSaver::doSaveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag)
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
