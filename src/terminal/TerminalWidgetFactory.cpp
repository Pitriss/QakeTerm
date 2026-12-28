#include "TerminalWidgetFactory.h"
#include "ShellIntegration.h"
#include "../config/ColorSchemeCatalog.h"

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QVariant>
#include <QImageReader>
#include <QFont>
#include <QPalette>
#include <QPointer>
#include <QProcessEnvironment>
#include <utility>
#include <qtermwidget.h>

namespace {
// QTemporaryDir creates an owner-only directory and removes it when the
// corresponding terminal is destroyed. No persistent PID or lock-file reuse.
class CloseGuardDirectory final : public QObject
{
public:
    explicit CloseGuardDirectory(QObject *parent)
        : QObject(parent), directory(QDir::temp().filePath(QStringLiteral("qaketerm-close-XXXXXX"))) {}
    QTemporaryDir directory;
};
} // namespace

QTermWidget *TerminalWidgetFactory::create(const TerminalProfile &profile,
                                           QWidget *parent,
                                           QString *error,
                                           const TerminalProfile *integrationProfile)
{
    const auto &integration = integrationProfile ? *integrationProfile : profile;
    QString validationError;
    if (!profile.isValid(&validationError)) {
        if (error) {
            *error = validationError;
        }
        return nullptr;
    }

    auto *terminal = new QTermWidget(0, parent);
    terminal->setShellProgram(profile.shellProgram);
    terminal->setProperty("qaketermLaunchShellProgram", integration.shellProgram);
    terminal->setArgs(profile.arguments);
    const QString launchWorkingDirectory = profile.workingDirectory.isEmpty()
        ? QDir::homePath() : profile.workingDirectory;
    terminal->setWorkingDirectory(launchWorkingDirectory);
    terminal->setProperty("qaketermLaunchWorkingDirectory", launchWorkingDirectory);

    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    for (const QString &entry : profile.environment) {
        const qsizetype separator = entry.indexOf(QLatin1Char('='));
        if (separator > 0) {
            environment.insert(entry.left(separator), entry.mid(separator + 1));
        }
    }
    environment = ShellIntegration::withAutomaticBashTitle(integration.shellProgram,
                                                             std::move(environment));
    if (ShellIntegration::supportsBashCloseGuard(integration.shellProgram, integration.arguments)) {
        auto *guard = new CloseGuardDirectory(terminal);
        if (guard->directory.isValid()) {
            const QString marker = guard->directory.filePath(QStringLiteral("locked"));
            terminal->setProperty("qaketermCloseGuardFile", marker);
            environment = ShellIntegration::withBashCloseGuard(std::move(environment), marker);
        } else {
            terminal->setProperty("qaketermCloseGuardError", guard->directory.errorString());
            delete guard;
        }
    }
    terminal->setEnvironment(environment.toStringList());

    QString profileError;
    if (!applyRuntimeProfile(terminal, profile,
                             parent ? parent->palette() : QApplication::palette(),
                             &profileError)) {
        if (error) {
            *error = profileError;
        }
        delete terminal;
        return nullptr;
    }
    return terminal;
}

QTermWidget *TerminalWidgetFactory::createStarted(const TerminalProfile &profile,
                                                    QWidget *parent,
                                                    QString *error,
                                                    const TerminalProfile *integrationProfile)
{
    if (error) {
        error->clear();
    }
    const QString directory = profile.workingDirectory.isEmpty()
        ? QDir::homePath() : profile.workingDirectory;
    const QFileInfo directoryInfo(directory);
    if (!directoryInfo.isDir() || !directoryInfo.isExecutable()) {
        if (error) {
            *error = QStringLiteral("Cannot enter working directory '%1'.").arg(directory);
        }
        return nullptr;
    }
    // QTermWidget silently falls back to another shell if the configured
    // absolute path is missing. Full profile switching must not do that.
    const QFileInfo programInfo(profile.shellProgram);
    if (QDir::isAbsolutePath(profile.shellProgram)
        && (!programInfo.isFile() || !programInfo.isExecutable())) {
        if (error) {
            *error = QStringLiteral("Shell '%1' is not executable.").arg(profile.shellProgram);
        }
        return nullptr;
    }
    QPointer<QTermWidget> terminal(create(profile, parent, error, integrationProfile));
    if (!terminal) {
        return nullptr;
    }
    bool finishedDuringStart = false;
    const auto finishedConnection = QObject::connect(terminal.data(), &QTermWidget::finished,
        terminal.data(), [&finishedDuringStart] { finishedDuringStart = true; });
    terminal->startShellProgram();
    QObject::disconnect(finishedConnection);
    if (!terminal || finishedDuringStart || terminal->getShellPID() <= 0) {
        if (error) {
            *error = QStringLiteral("Could not start shell '%1' in '%2'.")
                .arg(profile.shellProgram, directory);
        }
        delete terminal.data();
        return nullptr;
    }
    return terminal.data();
}

bool TerminalWidgetFactory::closeGuardAvailable(QTermWidget *terminal)
{
    return terminal && !terminal->property("qaketermCloseGuardFile").toString().isEmpty();
}

bool TerminalWidgetFactory::setCloseLocked(QTermWidget *terminal, bool locked, QString *error)
{
    if (error) {
        error->clear();
    }
    if (!terminal) {
        return true;
    }
    const auto fail = [error](const QString &message) {
        if (error) {
            *error = message;
        }
        return false;
    };
    const QString path = terminal->property("qaketermCloseGuardFile").toString();
    if (path.isEmpty()) {
        const QString setupError = terminal->property("qaketermCloseGuardError").toString();
        return !locked || setupError.isEmpty() || fail(setupError);
    }
    if (!locked) {
        if (QFileInfo::exists(path)) {
            QFile marker(path);
            if (!marker.remove()) {
                return fail(marker.errorString());
            }
        }
        return true;
    }
    const int pid = terminal->getShellPID();
    if (pid <= 0) {
        return fail(QStringLiteral("The shell is not running."));
    }
    QSaveFile marker(path);
    marker.setDirectWriteFallback(false);
    if (!marker.open(QIODevice::WriteOnly)) {
        return fail(marker.errorString());
    }
    const QByteArray contents = QByteArray::number(pid) + '\n';
    if (!marker.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner)
        || marker.write(contents) != contents.size() || !marker.commit()) {
        return fail(marker.errorString());
    }
    return true;
}

bool TerminalWidgetFactory::applyRuntimeProfile(QTermWidget *terminal,
                                                 const TerminalProfile &profile,
                                                 const QPalette &palette,
                                                 QString *error)
{
    if (error) {
        error->clear();
    }
    if (!terminal) {
        if (error) {
            *error = QStringLiteral("No terminal widget was provided.");
        }
        return false;
    }

    QString validationError;
    if (!profile.isValid(&validationError)) {
        if (error) {
            *error = validationError;
        }
        return false;
    }

    ColorSchemeCatalog::initialize();
    terminal->setProperty("qaketermThemeError", QString());
    terminal->setProperty("qaketermSystemTheme", false);
    terminal->setProperty("qaketermSystemThemePath", QString());
    terminal->setProperty("qaketermSystemThemeBackground", QString());

    if (profile.colorScheme.isEmpty()) {
        terminal->setProperty("qaketermSystemTheme", true);
        QString themeError;
        if (!applySystemTheme(terminal, palette, &themeError)) {
            terminal->setProperty("qaketermThemeError", themeError);
        }
    } else {
        // Passing the explicit QTermWidget-default reference asks QTermWidget
        // to restore its built-in default scheme after a previous custom one.
        terminal->setColorScheme(profile.colorScheme);
    }
    terminal->setProperty("qaketermColorSchemeReference", profile.colorScheme);

    QFont font(profile.fontFamily.isEmpty() ? QStringLiteral("Monospace")
                                            : profile.fontFamily);
    font.setPointSize(profile.fontPointSize);
    terminal->setTerminalFont(font);
    terminal->setHistorySize(profile.historyLines);

    terminal->setTerminalBackgroundMode(static_cast<int>(profile.backgroundImageMode));
    terminal->setTerminalBackgroundImage(QString());
    terminal->setProperty("qaketermBackgroundImagePath", QString());
    terminal->setProperty("qaketermBackgroundImageError", QString());
    terminal->setProperty("qaketermBackgroundImageSource", QString());

    // An explicit profile image always wins. Otherwise, honor the optional
    // Wallpaper= entry in a selected Konsole/QTermWidget .colorscheme file.
    QString backgroundImagePath = profile.backgroundImagePath.trimmed();
    QString backgroundImageError;
    QString backgroundImageSource;
    if (!backgroundImagePath.isEmpty()) {
        backgroundImageSource = QStringLiteral("profile");
    } else if (!profile.colorScheme.isEmpty()) {
        ColorSchemePreviewData schemePreview;
        if (ColorSchemeCatalog::previewForReference(profile.colorScheme,
                                                     &schemePreview, nullptr)) {
            backgroundImagePath = schemePreview.wallpaperPath;
            backgroundImageError = schemePreview.wallpaperError;
            if (!backgroundImagePath.isEmpty()) {
                backgroundImageSource = QStringLiteral("color-scheme");
            }
        }
    }

    if (!backgroundImagePath.isEmpty()) {
        QImageReader imageReader(backgroundImagePath);
        if (imageReader.canRead()) {
            terminal->setTerminalBackgroundImage(backgroundImagePath);
            terminal->setProperty("qaketermBackgroundImagePath", backgroundImagePath);
            terminal->setProperty("qaketermBackgroundImageSource", backgroundImageSource);
        } else {
            backgroundImageError = QStringLiteral("Background image '%1' is unavailable: %2")
                .arg(backgroundImagePath, imageReader.errorString());
        }
    }
    terminal->setProperty("qaketermBackgroundImageError", backgroundImageError);
    return true;
}

bool TerminalWidgetFactory::applySystemTheme(QTermWidget *terminal,
                                              const QPalette &palette,
                                              QString *error)
{
    if (!terminal) {
        if (error) {
            *error = QStringLiteral("No terminal widget was provided.");
        }
        return false;
    }

    const QString schemePath = ColorSchemeCatalog::systemThemeSchemePath(palette, error);
    if (schemePath.isEmpty()) {
        return false;
    }

    ColorSchemePreviewData preview;
    if (!ColorSchemeCatalog::readPreview(schemePath, &preview, error)) {
        return false;
    }

    // Keep the outer QTermWidget surface on the active application palette;
    // setColorScheme() applies the matching foreground/background table to
    // QTermWidget's internal terminal display.
    terminal->setPalette(palette);
    terminal->setColorScheme(schemePath);
    const QString schemeName = QFileInfo(schemePath).completeBaseName();
    if (!QTermWidget::availableColorSchemes().contains(schemeName)) {
        if (error) {
            *error = QStringLiteral("QTermWidget did not register the generated system color scheme.");
        }
        return false;
    }
    terminal->setProperty("qaketermSystemTheme", true);
    terminal->setProperty("qaketermSystemThemePath", schemePath);
    terminal->setProperty("qaketermSystemThemeBackground",
                           preview.background.name(QColor::HexRgb));
    return true;
}
