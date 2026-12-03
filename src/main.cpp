#include "ui/MainWindow.h"

#include <QApplication>
#include <QIcon>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("TraverseCalculator");
    app.setOrganizationName("TraverseCalculator");
    app.setApplicationVersion("3.0.0");
    app.setWindowIcon(QIcon(":/icons/app_icon.png"));

    traverse::MainWindow win;
    win.show();
    return app.exec();
}
