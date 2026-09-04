#pragma once
#include <cmath>
#include <thread>
#include <QFile>
#include <QIODevice>
#include <QString>
#include <QTextStream>
#include <QVector>
#include "Device/Pcap/AcqSaver.h" // 族级落盘（原始帧 / 功率谱 / 风廓线）+ ensureDir

// ============================================================
// HfnlSaver — 国实卡**本卡专属**的落盘：只剩径向风一条。
// 族级三条（saveRawFrame / saveSpec / saveWindProfile）已于 2026-09-04 上迁 AcqSaver——
// 它们一个型号字节都没碰。留下这条的理由是实打实的型号知识：**HOM/CDL 四列硬编进 JSON
// 键名**（"Vrhom"/"CNRhom"/"Vrcdl"/"CNRcdl"），那是国实卡双通道的形制，换张卡就不是这几个键。
// 与 AcqSaver 无继承关系（两者都只是静态函数的容器，没有 is-a）：本类需要 mkpath 时直接
// 调 AcqSaver::ensureDir。调用面遂自带分层读感——族级落盘写 AcqSaver::，本卡落盘写 HfnlSaver::。
// 形制承自族级基准（public save* 判开关 + 起 detached 线程；private doSave* 是 IO 体；
// 数据按值进线程，与来源解耦）。
// ============================================================
class HfnlSaver
{
public:
    // 处理产物词汇：风速/CNR 列 = const QVector<double> 按值流通；出处 = AcqMeta。
    static void saveRadialWind(AcqMeta meta,
                               const QVector<double> homWS, const QVector<double> homCNR,
                               const QVector<double> cdlWS, const QVector<double> cdlCNR);

private:
    static void doSaveRadialWind(AcqMeta meta,
                                 const QVector<double> homWS, const QVector<double> homCNR,
                                 const QVector<double> cdlWS, const QVector<double> cdlCNR);
};

// ============================================================
// HfnlSaver — inline 实现
// ============================================================

inline void HfnlSaver::saveRadialWind(AcqMeta meta,
                                      const QVector<double> homWS, const QVector<double> homCNR,
                                      const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    if (!meta.save)
        return;
    std::thread(&HfnlSaver::doSaveRadialWind, std::move(meta), homWS, homCNR, cdlWS, cdlCNR).detach(); // 四列 COW 份额拷入线程存储
}

// [独立线程] 径向风速 / CNR → Radialwind/<sessionDir>/<fileStem>.txt
inline void HfnlSaver::doSaveRadialWind(AcqMeta meta,
                                        const QVector<double> homWS, const QVector<double> homCNR,
                                        const QVector<double> cdlWS, const QVector<double> cdlCNR)
{
    // 四列不判空：值必在（computeWindCNR 构造性产出）。
    const QString dir = "Radialwind/" + meta.sessionDir();
    AcqSaver::ensureDir(dir);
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
