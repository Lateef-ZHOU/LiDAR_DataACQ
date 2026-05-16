#include <QApplication>
#include <QIcon>
#include <QScreen>
#include "AppWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon("resources/icon/MainWidget.ico"));
    AppWindow w;
    w.show();
    const QRect screenGeometry = QGuiApplication::primaryScreen()->geometry();
    const int x = (screenGeometry.width() - w.width()) / 2;
    const int y = (screenGeometry.height() - w.height()) / 2 - 30;
    w.move(x, y);
    return QApplication::exec();
}
