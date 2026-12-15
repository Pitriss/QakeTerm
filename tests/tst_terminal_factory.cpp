#include "TerminalWidgetFactory.h"
#include "ColorSchemeCatalog.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QTemporaryDir>
#include <QSignalSpy>
#include <QtTest>
#include <qtermwidget.h>
#include <memory>

class TerminalFactoryTests final : public QObject
{
    Q_OBJECT

private slots:
    void startsFullProfileWithShellArgumentsDirectoryAndEnvironment()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString marker = temporary.filePath(QStringLiteral("started.txt"));
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.shellProgram = QStringLiteral("/bin/sh");
        profile.workingDirectory = temporary.path();
        profile.environment = {QStringLiteral("QAKETERM_FULL_PROFILE=verified")};
        profile.arguments = {QStringLiteral("-c"),
            QStringLiteral("printf '%s\\n%s\\n' \"$PWD\" \"$QAKETERM_FULL_PROFILE\" > \"$1\"; read -r line"),
            QStringLiteral("qaketerm-test"), marker};
        profile.colorScheme = QStringLiteral("Linux");
        profile.fontPointSize = 14;
        profile.historyLines = 456;
        QString error;
        std::unique_ptr<QTermWidget> terminal(
            TerminalWidgetFactory::createStarted(profile, nullptr, &error));
        QVERIFY2(terminal != nullptr, qPrintable(error));
        QVERIFY(terminal->getShellPID() > 0);
        QCOMPARE(terminal->historySize(), profile.historyLines);
        QCOMPARE(terminal->getTerminalFont().pointSize(), profile.fontPointSize);
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(marker).size() > 0, 5000);
        QFile result(marker);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(QString::fromUtf8(result.readAll()), temporary.path() + QStringLiteral("\nverified\n"));
    }

    void lockedBashExitAndLogoutPreserveTheSameShell()
    {
        if (!QFileInfo(QStringLiteral("/bin/bash")).isExecutable()) {
            QSKIP("Bash is not installed");
        }
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.shellProgram = QStringLiteral("/bin/bash");
        profile.arguments = {QStringLiteral("--noprofile"), QStringLiteral("--norc"), QStringLiteral("-i")};
        profile.workingDirectory = temporary.path();
        QString error;
        std::unique_ptr<QTermWidget> terminal(TerminalWidgetFactory::createStarted(profile, nullptr, &error));
        QVERIFY2(terminal, qPrintable(error));
        QVERIFY(TerminalWidgetFactory::closeGuardAvailable(terminal.get()));
        const int pid = terminal->getShellPID();
        QVERIFY(pid > 0);
        QSignalSpy finished(terminal.get(), &QTermWidget::finished);
        terminal->sendText(QStringLiteral("printf ready > .guard-ready\n"));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(temporary.filePath(QStringLiteral(".guard-ready"))).size() > 0, 5000);
        QVERIFY2(TerminalWidgetFactory::setCloseLocked(terminal.get(), true, &error), qPrintable(error));
        terminal->sendText(QStringLiteral("exit\nlogout\nprintf '%s' \"$BASHPID\" > .guard-pid\n"));
        QFile result(temporary.filePath(QStringLiteral(".guard-pid")));
        QTRY_VERIFY_WITH_TIMEOUT(QFileInfo(result.fileName()).size() > 0, 5000);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(result.readAll().trimmed(), QByteArray::number(pid));
        QCOMPARE(terminal->getShellPID(), pid);
        QCOMPARE(finished.count(), 0);
        QVERIFY2(TerminalWidgetFactory::setCloseLocked(terminal.get(), false, &error), qPrintable(error));
        terminal->sendText(QStringLiteral("exit\n"));
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
    }

    void refusesInvalidFullProfileLaunchWithoutFallbackShell()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.workingDirectory = temporary.path();
        profile.shellProgram = temporary.filePath(QStringLiteral("missing-shell"));
        QString error;
        std::unique_ptr<QTermWidget> terminal(
            TerminalWidgetFactory::createStarted(profile, nullptr, &error));
        QVERIFY(!terminal);
        QVERIFY(!error.isEmpty());
        profile.shellProgram = QStringLiteral("/bin/sh");
        profile.workingDirectory = temporary.filePath(QStringLiteral("missing-dir"));
        terminal.reset(TerminalWidgetFactory::createStarted(profile, nullptr, &error));
        QVERIFY(!terminal);
        QVERIFY(!error.isEmpty());
    }

    void appliesProfileBackgroundImage()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString imagePath = temporary.filePath(QStringLiteral("terminal.png"));
        QImage image(4, 4, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::blue);
        QVERIFY(image.save(imagePath));

        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.colorScheme = QStringLiteral("Linux");
        profile.backgroundImagePath = imagePath;
        profile.backgroundImageMode = TerminalProfile::BackgroundImageMode::Fit;

        QString error;
        QTermWidget *terminal = TerminalWidgetFactory::create(profile, nullptr, &error);
        QVERIFY2(terminal, qPrintable(error));
        QCOMPARE(terminal->property("qaketermBackgroundImagePath").toString(), imagePath);
        QVERIFY(terminal->property("qaketermBackgroundImageError").toString().isEmpty());
        delete terminal;
    }


    void appliesWallpaperFromSelectedColorSchemeAndHonorsProfileOverride()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString wallpaperDirectory = temporary.filePath(QStringLiteral("wallpapers"));
        QVERIFY(QDir().mkpath(wallpaperDirectory));
        const QString schemeWallpaper = QDir(wallpaperDirectory).filePath(
            QStringLiteral("scheme.png"));
        const QString profileWallpaper = temporary.filePath(QStringLiteral("profile.png"));
        QImage image(8, 8, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::darkBlue);
        QVERIFY(image.save(schemeWallpaper));
        image.fill(Qt::darkRed);
        QVERIFY(image.save(profileWallpaper));

        const QString schemePath = temporary.filePath(QStringLiteral("wallpaper.colorscheme"));
        QFile scheme(schemePath);
        QVERIFY(scheme.open(QIODevice::WriteOnly | QIODevice::Text));
        const QByteArray contents =
            "[General]\nDescription=Wallpaper test\nOpacity=1\n"
            "Wallpaper=wallpapers/scheme.png\n\n"
            "[Foreground]\nColor=#ffffff\n\n"
            "[Background]\nColor=#202020\n\n";
        QCOMPARE(scheme.write(contents), qint64(contents.size()));
        scheme.close();

        TerminalProfile initialProfile = TerminalProfile::defaultProfile();
        initialProfile.colorScheme = QStringLiteral("Linux");

        QString error;
        QTermWidget *terminal = TerminalWidgetFactory::create(initialProfile, nullptr, &error);
        QVERIFY2(terminal, qPrintable(error));

        TerminalProfile selectedProfile = initialProfile;
        selectedProfile.colorScheme = schemePath;
        QVERIFY2(TerminalWidgetFactory::applyRuntimeProfile(
                     terminal, selectedProfile, terminal->palette(), &error), qPrintable(error));
        QCOMPARE(terminal->property("qaketermBackgroundImagePath").toString(),
                 QFileInfo(schemeWallpaper).canonicalFilePath());
        QCOMPARE(terminal->property("qaketermBackgroundImageSource").toString(),
                 QStringLiteral("color-scheme"));
        QVERIFY(terminal->property("qaketermBackgroundImageError").toString().isEmpty());

        selectedProfile.backgroundImagePath = profileWallpaper;
        QVERIFY2(TerminalWidgetFactory::applyRuntimeProfile(
                     terminal, selectedProfile, terminal->palette(), &error), qPrintable(error));
        QCOMPARE(terminal->property("qaketermBackgroundImagePath").toString(),
                 profileWallpaper);
        QCOMPARE(terminal->property("qaketermBackgroundImageSource").toString(),
                 QStringLiteral("profile"));
        delete terminal;
    }

    void runtimeProfileUpdatesAppearanceWithoutChangingLaunchSettings()
    {
        QTemporaryDir temporary;
        QVERIFY(temporary.isValid());
        const QString imagePath = temporary.filePath(QStringLiteral("terminal.png"));
        QImage image(4, 4, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::blue);
        QVERIFY(image.save(imagePath));

        TerminalProfile initialProfile = TerminalProfile::defaultProfile();
        initialProfile.colorScheme = QStringLiteral("Linux");
        initialProfile.backgroundImagePath = imagePath;
        initialProfile.backgroundImageMode = TerminalProfile::BackgroundImageMode::Fit;
        initialProfile.workingDirectory = temporary.path();

        QString error;
        QTermWidget *terminal = TerminalWidgetFactory::create(initialProfile, nullptr, &error);
        QVERIFY2(terminal, qPrintable(error));
        QCOMPARE(terminal->property("qaketermBackgroundImagePath").toString(), imagePath);
        QCOMPARE(terminal->property("qaketermLaunchShellProgram").toString(),
                 initialProfile.shellProgram);
        const QString originalWorkingDirectory = terminal->workingDirectory();

        TerminalProfile selectedProfile = initialProfile;
        selectedProfile.id = QStringLiteral("alternate");
        selectedProfile.name = QStringLiteral("Alternate");
        selectedProfile.colorScheme = ColorSchemeCatalog::qtermWidgetDefaultReference();
        selectedProfile.backgroundImagePath.clear();
        selectedProfile.fontFamily = QStringLiteral("DejaVu Sans Mono");
        selectedProfile.fontPointSize = 13;
        selectedProfile.historyLines = 321;
        selectedProfile.shellProgram = QStringLiteral("/bin/sh");
        selectedProfile.arguments = {QStringLiteral("-l")};
        selectedProfile.workingDirectory = QStringLiteral("/var/tmp");
        selectedProfile.environment = {QStringLiteral("QAKETERM_PROFILE_SWITCH=1")};

        QVERIFY2(TerminalWidgetFactory::applyRuntimeProfile(
                     terminal, selectedProfile, terminal->palette(), &error),
                 qPrintable(error));
        QCOMPARE(terminal->getTerminalFont().family(), QFont(selectedProfile.fontFamily).family());
        QCOMPARE(terminal->getTerminalFont().pointSize(), selectedProfile.fontPointSize);
        QCOMPARE(terminal->historySize(), selectedProfile.historyLines);
        QCOMPARE(terminal->property("qaketermColorSchemeReference").toString(),
                 selectedProfile.colorScheme);
        QVERIFY(!terminal->property("qaketermSystemTheme").toBool());
        QVERIFY(terminal->property("qaketermBackgroundImagePath").toString().isEmpty());
        QVERIFY(terminal->property("qaketermBackgroundImageError").toString().isEmpty());
        QCOMPARE(terminal->workingDirectory(), originalWorkingDirectory);
        QCOMPARE(terminal->property("qaketermLaunchShellProgram").toString(),
                 initialProfile.shellProgram);
        QCOMPARE(terminal->property("qaketermLaunchWorkingDirectory").toString(),
                 initialProfile.workingDirectory);
        delete terminal;
    }

    void runtimeProfileCanSwitchToSystemTheme()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.colorScheme = QStringLiteral("Linux");

        QString error;
        QTermWidget *terminal = TerminalWidgetFactory::create(profile, nullptr, &error);
        QVERIFY2(terminal, qPrintable(error));
        QVERIFY(!terminal->property("qaketermSystemTheme").toBool());

        profile.colorScheme.clear();
        QVERIFY2(TerminalWidgetFactory::applyRuntimeProfile(
                     terminal, profile, terminal->palette(), &error),
                 qPrintable(error));
        QVERIFY(terminal->property("qaketermSystemTheme").toBool());
        QVERIFY(terminal->property("qaketermSystemThemePath").toString().endsWith(
            QStringLiteral(".colorscheme")));
        QVERIFY(terminal->property("qaketermThemeError").toString().isEmpty());
        delete terminal;
    }

    void missingBackgroundImageKeepsTerminalUsable()
    {
        TerminalProfile profile = TerminalProfile::defaultProfile();
        profile.colorScheme = QStringLiteral("Linux");
        profile.backgroundImagePath = QStringLiteral("/missing/qaketerm-image.png");

        QString error;
        QTermWidget *terminal = TerminalWidgetFactory::create(profile, nullptr, &error);
        QVERIFY2(terminal, qPrintable(error));
        QVERIFY(terminal->property("qaketermBackgroundImagePath").toString().isEmpty());
        QVERIFY(terminal->property("qaketermBackgroundImageError").toString()
                    .contains(QStringLiteral("unavailable"), Qt::CaseInsensitive));
        delete terminal;
    }
};

QTEST_MAIN(TerminalFactoryTests)

#include "tst_terminal_factory.moc"
