#pragma once
#include <QDockWidget>
#include <QPointer>
#include <functional>
#include "AppConfig.h"
#include "Params/ListForComboBox.h"
#include "Params/RangeForLineEdit.h"
#include "QCP2DBase.h"
#include "VTK3DBase.h"
#include "Widgets/AppStatusBar.h"

// ============================================================
// PLTDock — 绘图设置面板（QDockWidget 子类，自包含）
//
// 原 AppParamUIStore::PLTModule 的成员直接并入本 Dock：4 个 sub-struct（Hom3D /
// Cdl3D / Hom2D / Cdl2D），各持 range / colorMap 参数 + 一张图表 widget。
//   · 图表 widget 由本 Dock 持有（QPointer 非拥有），但摆进 AppWindow 中央区（reparent
//     给中央 TabWidget，由中央区拥有）；本 Dock 自己的 tab 只放 range / colorMap 设置。
//   · 无"按钮→设备"连接：图表在自身 ctor 里消费 range 参数自连，故本 Dock 无槽、
//     不依赖 RUNManager，无需 Q_OBJECT。
// chart 须声明在其消费的 range 参数之后（成员初始化按声明序）。
// ============================================================
class PLTDock : public QDockWidget {
    // status_ / showMsg_ 必须声明在分组成员之前（成员初始化按声明序：showMsg_ 先于各 sub-struct）。
    AppStatusBar &status_;
    const std::function<void(const QString &)> showMsg_ =
        [&s = status_](const QString &msg) { s.showMessage(msg); };

public:
    explicit PLTDock(AppStatusBar &status, QWidget *parent = nullptr);

    // ── 3D HOM 功率谱 ─────────────────────────────────────────
    struct Hom3D {
        explicit Hom3D(const std::function<void(const QString &)> &m)
            : row("距离门范围", AppConfig::PLT3DHOM::rowMin, AppConfig::PLT3DHOM::rowMax, AppConfig::PLT3DHOM::rowMin,
                  AppConfig::PLT3DHOM::rowMax, m),
              col("频率值范围", AppConfig::PLT3DHOM::colMin, AppConfig::PLT3DHOM::colMax, AppConfig::PLT3DHOM::colMin,
                  AppConfig::PLT3DHOM::colMax, m),
              val("功率谱范围", AppConfig::PLT3DHOM::valMin, AppConfig::PLT3DHOM::valMax, m),
              colorMap("颜色图", m) {}
        IntRangeForLineEdit row;
        IntRangeForLineEdit col;
        Int64RangeForLineEdit val;
        ColorMapListForComboBox colorMap;
        QPointer<VTK3DBase> chart = new VTK3DBase(
            {AppConfig::DataProcessConfig::homSpecFreq, AppConfig::DataProcessConfig::homSpecDbin},
            row, col, val, colorMap);
    } hom3D{showMsg_};

    // ── 3D CDL 功率谱 ─────────────────────────────────────────
    struct Cdl3D {
        explicit Cdl3D(const std::function<void(const QString &)> &m)
            : row("距离门范围", AppConfig::PLT3DCDL::rowMin, AppConfig::PLT3DCDL::rowMax, AppConfig::PLT3DCDL::rowMin,
                  AppConfig::PLT3DCDL::rowMax, m),
              col("频率值范围", AppConfig::PLT3DCDL::colMin, AppConfig::PLT3DCDL::colMax, AppConfig::PLT3DCDL::colMin,
                  AppConfig::PLT3DCDL::colMax, m),
              val("功率谱范围", AppConfig::PLT3DCDL::valMin, AppConfig::PLT3DCDL::valMax, m),
              colorMap("颜色图", m) {}
        IntRangeForLineEdit row;
        IntRangeForLineEdit col;
        Int64RangeForLineEdit val;
        ColorMapListForComboBox colorMap;
        QPointer<VTK3DBase> chart = new VTK3DBase(
            {AppConfig::DataProcessConfig::cdlSpecFreq, AppConfig::DataProcessConfig::cdlSpecDbin},
            row, col, val, colorMap);
    } cdl3D{showMsg_};

    // ── 2D HOM 风速 | CNR ─────────────────────────────────────
    struct Hom2D {
        explicit Hom2D(const std::function<void(const QString &)> &m)
            : dist("距离范围", AppConfig::PLT2DHOM::distMin, AppConfig::PLT2DHOM::distMax, m),
              ws("风速范围", AppConfig::PLT2DHOM::wsMin, AppConfig::PLT2DHOM::wsMax, AppConfig::PLT2DHOM::wsMin,
                 AppConfig::PLT2DHOM::wsMax, m),
              cnr("CNR 范围", AppConfig::PLT2DHOM::cnrMin, AppConfig::PLT2DHOM::cnrMax, AppConfig::PLT2DHOM::cnrMin,
                  AppConfig::PLT2DHOM::cnrMax, m) {}
        IntRangeForLineEdit dist;
        IntRangeForLineEdit ws;
        IntRangeForLineEdit cnr;
        QPointer<QCP2DBase> chart = new QCP2DBase(
            {AppConfig::DataProcessConfig::homSpecDbin, AppConfig::DataProcessConfig::homDBinDist},
            dist, ws, cnr);
    } hom2D{showMsg_};

    // ── 2D CDL 风速 | CNR ─────────────────────────────────────
    struct Cdl2D {
        explicit Cdl2D(const std::function<void(const QString &)> &m)
            : dist("距离范围", AppConfig::PLT2DCDL::distMin, AppConfig::PLT2DCDL::distMax, m),
              ws("风速范围", AppConfig::PLT2DCDL::wsMin, AppConfig::PLT2DCDL::wsMax, AppConfig::PLT2DCDL::wsMin,
                 AppConfig::PLT2DCDL::wsMax, m),
              cnr("CNR 范围", AppConfig::PLT2DCDL::cnrMin, AppConfig::PLT2DCDL::cnrMax, AppConfig::PLT2DCDL::cnrMin,
                  AppConfig::PLT2DCDL::cnrMax, m) {}
        IntRangeForLineEdit dist;
        IntRangeForLineEdit ws;
        IntRangeForLineEdit cnr;
        QPointer<QCP2DBase> chart = new QCP2DBase(
            {AppConfig::DataProcessConfig::cdlSpecDbin, AppConfig::DataProcessConfig::cdlDBinDist},
            dist, ws, cnr);
    } cdl2D{showMsg_};

private:
    // ── 各图表的 range / colorMap 设置 tab（图表 widget 本身在中央区）──
    [[nodiscard]] QWidget *buildHom3DTab();
    [[nodiscard]] QWidget *buildCdl3DTab();
    [[nodiscard]] QWidget *buildHom2DTab();
    [[nodiscard]] QWidget *buildCdl2DTab();
};
