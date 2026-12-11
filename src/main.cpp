#include "app/MainWindow.h"
#include "config/ColorSchemeCatalog.h"

#include <QApplication>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QCoreApplication::setOrganizationName(QStringLiteral("Pitriss"));
    QCoreApplication::setApplicationName(QStringLiteral("QakeTerm"));
    QCoreApplication::setApplicationVersion(QStringLiteral(QAKETERM_VERSION));

    ColorSchemeCatalog::initialize();

    MainWindow window;
    window.show();

    return app.exec();
}
