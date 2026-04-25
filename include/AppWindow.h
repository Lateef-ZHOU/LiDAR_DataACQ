#pragma once
#include <QMainWindow>
#include "AppParamStore.h"
#include "AppUIStore.h"

// ============================================================
// AppWindow — 主窗口
//
// 以值方式持有 AppParamStore（含 AppStatusBar）。
// 持有四个 DetachableTabWidget 成员，并在构造时调用 build*Tab()
// 把内容注入对应的 tab widget。
// 所有非绘图面板直接在本类内构建，不再拆分子文件。
// 四个绘图 Tab（VTK 3D / QCP 2D）暂用空 QWidget 占位。
// 按钮成员保留，待对应 Manager 移植后统一在此连接信号。
// ============================================================
class AppWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit AppWindow(QWidget *parent = nullptr);

    ~AppWindow() override = default;

private:
    // ── UI控件集合 ──────────────────────────────────────────
    AppUIStore uiStore;
    // ── 参数与状态栏聚合 ──────────────────────────────────────
    AppParamStore params_;
};
