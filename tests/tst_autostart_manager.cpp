#include "AutostartManager.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class AutostartManagerTests final : public QObject
{
    Q_OBJECT

private slots:
    void writesAndRemovesManagedEntry()
    {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        const QString executable = QCoreApplication::applicationFilePath();
        QVERIFY(QFileInfo(executable).isExecutable());

        QString error;
        QVERIFY2(AutostartManager::setEnabled(true, executable, config.path(), &error),
                 qPrintable(error));
        const QString path = AutostartManager::entryPath(config.path());
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(AutostartManager::isEnabled(config.path()));

        QFile entry(path);
        QVERIFY(entry.open(QIODevice::ReadOnly));
        const QByteArray contents = entry.readAll();
        QVERIFY(contents.contains("[Desktop Entry]"));
        QVERIFY(contents.contains("X-QakeTerm-Managed=true"));
        QVERIFY(contents.contains("Exec=\""));
        QVERIFY(contents.contains("Terminal=false"));

        QVERIFY2(AutostartManager::setEnabled(false, {}, config.path(), &error),
                 qPrintable(error));
        QVERIFY(!QFileInfo::exists(path));
        QVERIFY(!AutostartManager::isEnabled(config.path()));
    }

    void refusesToReplaceOrRemoveUnmanagedEntry()
    {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        const QString path = AutostartManager::entryPath(config.path());
        QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
        QFile entry(path);
        QVERIFY(entry.open(QIODevice::WriteOnly));
        const QByteArray original = "[Desktop Entry]\nName=User custom entry\n";
        QCOMPARE(entry.write(original), original.size());
        entry.close();

        QString error;
        QVERIFY(!AutostartManager::setEnabled(true, QCoreApplication::applicationFilePath(),
                                              config.path(), &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(!AutostartManager::setEnabled(false, {}, config.path(), &error));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        QCOMPARE(entry.readAll(), original);
    }

    void quotesExecutablePathsAndEscapesFieldCodes()
    {
        QTemporaryDir config;
        QVERIFY(config.isValid());
        const QString binDirectory = config.filePath(QStringLiteral("bin with % sign"));
        QVERIFY(QDir().mkpath(binDirectory));
        const QString executable = QDir(binDirectory).filePath(QStringLiteral("qake term"));
        QFile binary(executable);
        QVERIFY(binary.open(QIODevice::WriteOnly));
        const QByteArray script = "#!/bin/sh\nexit 0\n";
        QCOMPARE(binary.write(script), script.size());
        binary.close();
        QVERIFY(binary.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner));

        QString error;
        QVERIFY2(AutostartManager::setEnabled(true, executable, config.path(), &error),
                 qPrintable(error));
        QFile entry(AutostartManager::entryPath(config.path()));
        QVERIFY(entry.open(QIODevice::ReadOnly));
        const QByteArray contents = entry.readAll();
        QVERIFY(contents.contains("Exec=\""));
        QVERIFY(contents.contains("bin with %% sign/qake term\""));
    }
};

QTEST_GUILESS_MAIN(AutostartManagerTests)
#include "tst_autostart_manager.moc"
