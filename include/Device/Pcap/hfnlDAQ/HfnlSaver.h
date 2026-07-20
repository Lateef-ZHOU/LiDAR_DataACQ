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
#include "Device/Pcap/PcapDevice.h" // PcapAcqMeta（采集参数词汇——路径辅助在 meta 身上；二十三裁并入数采族根文件）
#include "Algorithm/WindProfile.h"

// ============================================================
// HfnlSaver — 落盘服务（全静态 + 异步，无状态）
//
// 没有任何状态可言 → 不需要实例、不继承 QObject，所有接口都是静态函数。
// 两层命名规范：public `save* ` 是入口（算路径标识 + 起 detached 线程，立即返回）；
// private `doSave*` 是真正在线程里跑的 IO 体。save() 把一帧的三类产物（原始帧 / 功率谱 /
// 径向风）各起一条线程并行落盘——三类互相独立、无依赖，并行最省墙钟。
//
// 数据交付方式：帧/meta/风廓线 Result 都**按值传给各 doSave***（值语义 COW 浅拷 [三十五裁
// 裸值化，·再补收编 Result——"QVector 同是 COW"[用户]]；vtkSmartPointer 转 refcount），与来源完全解耦——
// 来源可在入口函数返回后即亡，每条线程各自持有自己那份数据到 IO 结束。不取裸指针、不靠
// const& 延寿。
//
// 低帧率 LiDAR：起线程开销可忽略；异步换来 worker 永不卡在磁盘 IO 上。
// 代价：detached 线程不 join，进程退出时若仍在写，文件可能截断——可接受。
// ============================================================
class HfnlSaver
{
public:
    // 处理产物词汇（谱/风速列是 HOM/CDL 管线自己的词汇，随本类走；帧词汇即 QByteArray 裸值
    // [三十五裁]、出处与路径辅助 PcapAcqMeta 住数采族根 PcapDevice.h——直接消费二元组。
    // 原 WindVecPtr = shared_ptr<const QVector<double>> 已随·三补裸值化处决——风速/CNR 列
    // 直接 const QVector<double> 按值流通；原 SpecPtr = vtkSmartPointer<…> 别名随三十七裁
    // 指针别名清零处决——vtk 侵入式引用计数句柄照旧 vtkSmartPointer 流通 [实体类恰一层]，
    // 只是拼写就地、包装层数不藏别名）

    static void saveRawFrame(const QByteArray frame, PcapAcqMeta meta);
    static void saveSpec(PcapAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void saveRadialWind(PcapAcqMeta meta,
                               const QVector<double> homWS, const QVector<double> homCNR,
                               const QVector<double> cdlWS, const QVector<double> cdlCNR);
    static void saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag);

private:
    // 各 doSave* 收 meta（自算路径）+ 数据智能指针；各自独立线程执行。
    static void doSaveRawFrame(const QByteArray frame, PcapAcqMeta meta);
    static void doSaveSpec(PcapAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag);
    static void doSaveRadialWind(PcapAcqMeta meta,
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

inline void HfnlSaver::saveRawFrame(const QByteArray frame, PcapAcqMeta meta)
{
    if (!meta.save || frame.isEmpty())
        return;
    std::thread(&HfnlSaver::doSaveRawFrame, frame, std::move(meta)).detach(); // 帧 COW 份额拷入线程存储（const 形参 move 无益，径直拷）
}

inline void HfnlSaver::saveSpec(PcapAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
{
    if (!meta.save)
        return;
    std::thread(&HfnlSaver::doSaveSpec, std::move(meta), spec, std::move(tag)).detach();
}

inline void HfnlSaver::saveRadialWind(PcapAcqMeta meta,
                                       const QVector<double> homWS, const QVector<double> homCNR,
                                       const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    if (!meta.save)
        return;
    std::thread(&HfnlSaver::doSaveRadialWind, std::move(meta), homWS, homCNR, cdlWS, cdlCNR).detach(); // 四列 COW 份额拷入线程存储
}

// 一轮一份风廓线：Result 值份额拷进线程（三十五裁·再补裸值化——unique_ptr 壳删，四列 QVector
// COW 浅拷；"有无"归 Calc 的 optional、主人判过才进得来）。tag（HOM/CDL）分通道存（同 saveSpec 形态）。
inline void HfnlSaver::saveWindProfile(const WindProfile::Result result, QString sessionDir, QString tag)
{
    if (result.hSpeed.isEmpty())
        return;
    std::thread(&HfnlSaver::doSaveWindProfile, result, std::move(sessionDir), std::move(tag)).detach();
}

// [独立线程] 原始帧 → Rawdata/<sessionDir>/<fileStem>.bin
inline void HfnlSaver::doSaveRawFrame(const QByteArray frame, PcapAcqMeta meta)
{
    const QString dir = "Rawdata/" + meta.sessionDir();
    ensureDir(dir);
    QFile f(dir + "/" + meta.fileStem() + ".bin");
    if (f.open(QIODevice::WriteOnly))
        f.write(frame.constData(), frame.size());
}

// [独立线程] 功率谱 → Rawspec/<sessionDir>/<tag>_<fileStem>.bin
inline void HfnlSaver::doSaveSpec(PcapAcqMeta meta, vtkSmartPointer<vtkUnsignedLongLongArray> spec, QString tag)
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
inline void HfnlSaver::doSaveRadialWind(PcapAcqMeta meta,
                                         const QVector<double> homWS, const QVector<double> homCNR,
                                         const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    // （原四联判空随裸值化死——值必在，四列由 computeWindCNR 构造性产出 [·三补]。）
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
