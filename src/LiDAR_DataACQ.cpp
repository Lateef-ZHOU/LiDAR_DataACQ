#include <QApplication>
#include "AppWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    AppWindow w;
    w.show();
    return QApplication::exec();
}
