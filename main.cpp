#include "MainWindow.h"
#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);
    a.setApplicationName("Everthing");
    a.setOrganizationName("Everthing");
    MainWindow w;
    w.show();
    return a.exec();
}
