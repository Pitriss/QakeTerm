#include "ScrcpyHostWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("qaketerm-scrcpy-host"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Standalone Qt/X11 scrcpy embedding proof of concept"));
    parser.addHelpOption();
    parser.addVersionOption();

    const QString defaultScrcpy = QDir::homePath()
        + QStringLiteral("/Stažené/scrcpy-linux-x86_64-v5.1/scrcpy");
    QCommandLineOption scrcpyOption(
        QStringList{QStringLiteral("s"), QStringLiteral("scrcpy")},
        QStringLiteral("Path to the scrcpy executable."),
        QStringLiteral("path"), defaultScrcpy);
    QCommandLineOption serialOption(
        QStringList{QStringLiteral("d"), QStringLiteral("serial")},
        QStringLiteral("ADB device serial."),
        QStringLiteral("serial"), QStringLiteral("ZT322K2PNF"));
    parser.addOption(scrcpyOption);
    parser.addOption(serialOption);
    parser.process(app);

    const QString scrcpyPath = parser.value(scrcpyOption);
    if (!QFileInfo::exists(scrcpyPath) || !QFileInfo(scrcpyPath).isExecutable()) {
        QMessageBox::critical(nullptr, QStringLiteral("scrcpy not found"),
            QStringLiteral("The scrcpy executable does not exist or is not executable:\n%1")
                .arg(scrcpyPath));
        return 2;
    }

    ScrcpyHostWindow window(scrcpyPath, parser.value(serialOption));
    window.show();
    return app.exec();
}
