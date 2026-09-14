#include <QApplication>
#include <QIcon>
#include <QScreen>
#include "Workbench/WorkbenchWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon("resources/icon/MainWidget.ico"));
    WorkbenchWindow w;
    w.resize(1440, 900);
    w.show();
    const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
    w.move(screen.center() - w.rect().center());
    return QApplication::exec();
}
