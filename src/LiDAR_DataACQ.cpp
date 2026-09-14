#include <QApplication>
#include <QIcon>
#include <QMainWindow>

// 旧 UI（AppWindow + 三个 Dock + 全局状态栏）已删除（2026-09-14）；新工作台接上之前暂挂空窗口。
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon("resources/icon/MainWidget.ico"));
    QMainWindow w;
    w.resize(1280, 800);
    w.show();
    return QApplication::exec();
}
