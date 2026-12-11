#include "ColorSchemeCatalog.h"

#include <QApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QMetaType>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSet>
#include <QVariant>
#include <QUrl>
#include <QWidget>
#include <qtermwidget.h>

namespace
{
constexpr qint64 MaximumSchemeSize = 1024 * 1024;
const QString SystemThemeSchemePrefix = QStringLiteral("QakeTerm-System-");
const QString SystemThemeSchemeVersionPrefix = QStringLiteral("QakeTerm-System-v2-");
const QString QTermWidgetDefaultReference = QStringLiteral("@qaketerm:qtermwidget-default");

QPalette currentThemePalette()
{
    if (QWidget *activeWindow = QApplication::activeWindow()) {
        return activeWindow->palette();
    }
    return QApplication::palette();
}

QString systemThemeSchemeDirectory()
{
    QString baseDirectory = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (baseDirectory.isEmpty()) {
        baseDirectory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    }
    if (baseDirectory.isEmpty()) {
        return {};
    }
    return QDir(baseDirectory).filePath(QStringLiteral("qaketerm/color-schemes"));
}

QStringList &registeredDirectories()
{
    static QStringList directories;
    return directories;
}

bool &initialized()
{
    static bool value = false;
    return value;
}

bool parseRgbList(const QStringList &parts, QColor *color)
{
    if (parts.size() != 3) {
        return false;
    }

    bool redOk = false;
    bool greenOk = false;
    bool blueOk = false;
    const int red = parts.at(0).trimmed().toInt(&redOk);
    const int green = parts.at(1).trimmed().toInt(&greenOk);
    const int blue = parts.at(2).trimmed().toInt(&blueOk);
    if (!redOk || !greenOk || !blueOk
        || red < 0 || red > 255
        || green < 0 || green > 255
        || blue < 0 || blue > 255) {
        return false;
    }

    *color = QColor(red, green, blue);
    return true;
}

bool readColor(QSettings &settings, const QString &group, QColor *color)
{
    settings.beginGroup(group);
    const QVariant value = settings.value(QStringLiteral("Color"));
    settings.endGroup();
    if (!value.isValid()) {
        return false;
    }

    if (value.metaType().id() == QMetaType::QStringList) {
        return parseRgbList(value.toStringList(), color);
    }

    const QString text = value.toString().trimmed();
    static const QRegularExpression hexColor(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    if (hexColor.match(text).hasMatch()) {
        *color = QColor(text);
        return color->isValid();
    }

    return parseRgbList(text.split(QLatin1Char(',')), color);
}

QString firstExistingSchemePath(const QString &name, const QStringList &directories)
{
    const QString fileName = name + QStringLiteral(".colorscheme");
    for (const QString &directory : directories) {
        const QString candidate = QDir(directory).filePath(fileName);
        const QFileInfo info(candidate);
        if (info.isFile() && info.isReadable()) {
            return info.absoluteFilePath();
        }
    }
    return {};
}

bool isInsideDirectory(const QString &filePath, const QString &directory)
{
    if (filePath.isEmpty() || directory.isEmpty()) {
        return false;
    }
    const QString absoluteFile = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
    const QString absoluteDirectory = QDir::cleanPath(QFileInfo(directory).absoluteFilePath());
    return absoluteFile.startsWith(absoluteDirectory + QLatin1Char('/'));
}

void setError(QString *error, const QString &message)
{
    if (error) {
        *error = message;
    }
}

QString resolveWallpaperPath(const QString &value,
                             const QFileInfo &schemeInfo,
                             QString *error)
{
    if (error) {
        error->clear();
    }

    QString path = value.trimmed();
    if (path.isEmpty()) {
        return {};
    }

    const QUrl url(path);
    if (url.isLocalFile()) {
        path = url.toLocalFile();
    } else if (!url.scheme().isEmpty()) {
        setError(error, QStringLiteral("Wallpaper uses an unsupported URL scheme: %1")
                             .arg(url.scheme()));
        return {};
    }

    if (path == QStringLiteral("~")) {
        path = QDir::homePath();
    } else if (path.startsWith(QStringLiteral("~/"))) {
        path = QDir(QDir::homePath()).filePath(path.mid(2));
    }

    QFileInfo wallpaperInfo(path);
    if (!wallpaperInfo.isAbsolute()) {
        path = QDir(schemeInfo.absolutePath()).absoluteFilePath(path);
        wallpaperInfo.setFile(path);
    }

    if (!wallpaperInfo.isFile() || !wallpaperInfo.isReadable()) {
        setError(error, QStringLiteral("Wallpaper image '%1' is missing or unreadable.")
                             .arg(wallpaperInfo.absoluteFilePath()));
        return {};
    }

    QImageReader reader(wallpaperInfo.absoluteFilePath());
    if (!reader.canRead()) {
        setError(error, QStringLiteral("Wallpaper image '%1' cannot be decoded: %2")
                             .arg(wallpaperInfo.absoluteFilePath(), reader.errorString()));
        return {};
    }

    const QString canonicalPath = wallpaperInfo.canonicalFilePath();
    return canonicalPath.isEmpty() ? wallpaperInfo.absoluteFilePath() : canonicalPath;
}
} // namespace

void ColorSchemeCatalog::initialize()
{
    if (initialized()) {
        return;
    }

    const QString systemDirectory = systemThemeSchemeDirectory();
    if (!systemDirectory.isEmpty()) {
        registerCustomDirectory(systemDirectory);
    }

    const QString dataHome = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    if (!dataHome.isEmpty()) {
        registerCustomDirectory(QDir(dataHome).filePath(
            QStringLiteral("qtermwidget6/color-schemes")));
    }
    registerCustomDirectory(userColorSchemeDirectory());

    const QStringList dataLocations = QStandardPaths::standardLocations(
        QStandardPaths::GenericDataLocation);
    for (const QString &location : dataLocations) {
        registerCustomDirectory(QDir(location).filePath(QStringLiteral("konsole")));
    }

    initialized() = true;
}

QString ColorSchemeCatalog::userColorSchemeDirectory()
{
    QString dataDirectory = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (dataDirectory.isEmpty()) {
        dataDirectory = QDir::home().filePath(QStringLiteral(".local/share"));
    }
    return QDir(dataDirectory).filePath(QStringLiteral("qaketerm/color-schemes"));
}

QList<ColorSchemeInfo> ColorSchemeCatalog::availableSchemes()
{
    initialize();

    const QStringList directories = schemeDirectories();
    QHash<QString, QString> pathsByName;
    for (const QString &directory : directories) {
        const QDir dir(directory);
        const QStringList files = dir.entryList({QStringLiteral("*.colorscheme")},
                                                QDir::Files | QDir::Readable,
                                                QDir::Name);
        for (const QString &fileName : files) {
            const QString name = QFileInfo(fileName).completeBaseName();
            if (!pathsByName.contains(name)) {
                pathsByName.insert(name, dir.absoluteFilePath(fileName));
            }
        }
    }

    QList<ColorSchemeInfo> result;
    QSet<QString> seen;
    const QStringList widgetSchemes = QTermWidget::availableColorSchemes();
    for (const QString &name : widgetSchemes) {
        if (name.isEmpty() || seen.contains(name) || name.startsWith(SystemThemeSchemePrefix)) {
            continue;
        }

        const QString path = pathsByName.value(name);
        ColorSchemePreviewData preview;
        if (!path.isEmpty() && !readPreview(path, &preview)) {
            continue;
        }

        ColorSchemeInfo info;
        info.name = name;
        info.path = path;
        info.description = preview.description;
        info.reference = isInsideDirectory(path, userColorSchemeDirectory()) ? path : name;
        result.append(info);
        seen.insert(name);
    }

    // QTermWidget caches its scheme list after the first lookup. Include files
    // imported later in this process so the profile editor can select them too.
    QStringList remainingNames = pathsByName.keys();
    remainingNames.sort(Qt::CaseInsensitive);
    for (const QString &name : remainingNames) {
        if (seen.contains(name) || name.startsWith(SystemThemeSchemePrefix)) {
            continue;
        }
        const QString path = pathsByName.value(name);
        ColorSchemePreviewData preview;
        if (!readPreview(path, &preview)) {
            continue;
        }

        ColorSchemeInfo info;
        info.name = name;
        info.reference = path;
        info.path = path;
        info.description = preview.description;
        result.append(info);
        seen.insert(name);
    }

    return result;
}

ColorSchemePreviewData ColorSchemeCatalog::defaultPreview()
{
    ColorSchemePreviewData preview;
    preview.description = QStringLiteral("QTermWidget default");
    preview.foreground = QColor(Qt::white);
    preview.background = QColor(Qt::black);
    preview.colors = {
        QColor(0x00, 0x00, 0x00), QColor(0xb2, 0x18, 0x18),
        QColor(0x18, 0xb2, 0x18), QColor(0xb2, 0x68, 0x18),
        QColor(0x18, 0x18, 0xb2), QColor(0xb2, 0x18, 0xb2),
        QColor(0x18, 0xb2, 0xb2), QColor(0xb2, 0xb2, 0xb2),
        QColor(0x68, 0x68, 0x68), QColor(0xff, 0x54, 0x54),
        QColor(0x54, 0xff, 0x54), QColor(0xff, 0xff, 0x54),
        QColor(0x54, 0x54, 0xff), QColor(0xff, 0x54, 0xff),
        QColor(0x54, 0xff, 0xff), QColor(0xff, 0xff, 0xff),
    };
    return preview;
}

ColorSchemePreviewData ColorSchemeCatalog::systemThemePreview()
{
    ColorSchemePreviewData preview = defaultPreview();
    const QPalette palette = currentThemePalette();
    preview.description = QStringLiteral("Active Qt application palette");
    preview.foreground = palette.color(QPalette::Active, QPalette::Text);
    preview.background = palette.color(QPalette::Active, QPalette::Base);
    if (!preview.foreground.isValid()) {
        preview.foreground = palette.color(QPalette::Active, QPalette::WindowText);
    }
    if (!preview.background.isValid()) {
        preview.background = palette.color(QPalette::Active, QPalette::Window);
    }
    return preview;
}

QString ColorSchemeCatalog::qtermWidgetDefaultReference()
{
    return QTermWidgetDefaultReference;
}

QString ColorSchemeCatalog::systemThemeSchemePath(const QPalette &palette, QString *error)
{
    initialize();
    const QString directory = systemThemeSchemeDirectory();
    QString path;
    if (!writeSystemThemeScheme(palette, directory, &path, error)) {
        return {};
    }
    return path;
}

bool ColorSchemeCatalog::writeSystemThemeScheme(const QPalette &palette,
                                                const QString &directory,
                                                QString *schemePath,
                                                QString *error)
{
    if (error) {
        error->clear();
    }
    if (schemePath) {
        schemePath->clear();
    }
    if (directory.trimmed().isEmpty()) {
        setError(error, QStringLiteral(
            "No runtime directory is available for the system color scheme."));
        return false;
    }

    QColor foreground = palette.color(QPalette::Active, QPalette::Text);
    QColor background = palette.color(QPalette::Active, QPalette::Base);
    if (!foreground.isValid()) {
        foreground = palette.color(QPalette::Active, QPalette::WindowText);
    }
    if (!background.isValid()) {
        background = palette.color(QPalette::Active, QPalette::Window);
    }
    if (!foreground.isValid() || !background.isValid()) {
        setError(error, QStringLiteral(
            "The active Qt palette has no usable terminal foreground/background colors."));
        return false;
    }

    const QString foregroundName = foreground.name(QColor::HexRgb);
    const QString backgroundName = background.name(QColor::HexRgb);
    const QByteArray paletteKey = (foregroundName + QLatin1Char('\n') + backgroundName).toUtf8();
    const QString digest = QString::fromLatin1(
        QCryptographicHash::hash(paletteKey, QCryptographicHash::Sha256).toHex().left(12));
    const QString fileName = SystemThemeSchemeVersionPrefix + digest
        + QStringLiteral(".colorscheme");

    if (!QDir().mkpath(directory)) {
        setError(error, QStringLiteral(
            "Could not create the QakeTerm runtime color scheme directory."));
        return false;
    }

    const QString path = QDir(directory).absoluteFilePath(fileName);
    const QFileInfo existing(path);
    if (existing.isFile() && existing.isReadable()) {
        ColorSchemePreviewData existingPreview;
        if (readPreview(path, &existingPreview, nullptr)
            && existingPreview.foreground == foreground
            && existingPreview.background == background
            && existingPreview.colors.size() == 16) {
            if (schemePath) {
                *schemePath = path;
            }
            return true;
        }
    }

    QStringList lines = {
        QStringLiteral("[General]"),
        QStringLiteral("Description=QakeTerm system theme"),
        QStringLiteral("Opacity=1.0"),
        QString(),
        QStringLiteral("[Foreground]"),
        QStringLiteral("Color=") + foregroundName,
        QString(),
        QStringLiteral("[Background]"),
        QStringLiteral("Color=") + backgroundName,
        QString(),
        QStringLiteral("[ForegroundIntense]"),
        QStringLiteral("Color=") + foregroundName,
        QString(),
        QStringLiteral("[BackgroundIntense]"),
        QStringLiteral("Color=") + backgroundName,
        QString(),
        QStringLiteral("[ForegroundFaint]"),
        QStringLiteral("Color=") + foregroundName,
        QString(),
        QStringLiteral("[BackgroundFaint]"),
        QStringLiteral("Color=") + backgroundName,
    };
    const QList<QColor> ansiColors = defaultPreview().colors;
    for (int index = 0; index < 8; ++index) {
        lines << QString() << QStringLiteral("[Color%1]").arg(index)
              << QStringLiteral("Color=") + ansiColors.at(index).name(QColor::HexRgb);
    }
    for (int index = 0; index < 8; ++index) {
        lines << QString() << QStringLiteral("[Color%1Intense]").arg(index)
              << QStringLiteral("Color=") + ansiColors.at(index + 8).name(QColor::HexRgb);
    }
    for (int index = 0; index < 8; ++index) {
        lines << QString() << QStringLiteral("[Color%1Faint]").arg(index)
              << QStringLiteral("Color=") + ansiColors.at(index).name(QColor::HexRgb);
    }
    const QByteArray contents = (lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8();

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(contents) != contents.size()
        || !file.commit()) {
        setError(error, QStringLiteral("Could not write the QakeTerm system color scheme."));
        return false;
    }

    if (schemePath) {
        *schemePath = path;
    }
    return true;
}

bool ColorSchemeCatalog::readPreview(const QString &filePath,
                                     ColorSchemePreviewData *preview,
                                     QString *error)
{
    if (error) {
        error->clear();
    }
    if (!preview) {
        setError(error, QStringLiteral("No color scheme preview destination was provided."));
        return false;
    }

    const QFileInfo info(filePath);
    if (!info.isFile() || !info.isReadable() || info.size() > MaximumSchemeSize) {
        setError(error, QStringLiteral("Color scheme is missing, unreadable or larger than 1 MiB."));
        return false;
    }
    if (info.suffix() != QStringLiteral("colorscheme")) {
        setError(error, QStringLiteral("Expected a .colorscheme file."));
        return false;
    }

    QSettings settings(info.absoluteFilePath(), QSettings::IniFormat);
    if (settings.status() != QSettings::NoError) {
        setError(error, QStringLiteral("Color scheme is not a valid INI file."));
        return false;
    }

    ColorSchemePreviewData parsed;
    // In QSettings' INI format, [General] is the default/root group. Reading
    // it with beginGroup("General") looks for the separate [%General] group
    // and therefore loses the standard Konsole scheme description.
    parsed.description = settings.value(QStringLiteral("Description")).toString();
    if (parsed.description.isEmpty()) {
        // Accept files that explicitly encode a literal General subgroup too.
        parsed.description = settings.value(QStringLiteral("General/Description")).toString();
    }

    QString wallpaper = settings.value(QStringLiteral("Wallpaper")).toString().trimmed();
    if (wallpaper.isEmpty()) {
        wallpaper = settings.value(QStringLiteral("General/Wallpaper")).toString().trimmed();
    }
    if (!wallpaper.isEmpty()) {
        parsed.wallpaperPath = resolveWallpaperPath(wallpaper, info, &parsed.wallpaperError);
    }

    if (!readColor(settings, QStringLiteral("Foreground"), &parsed.foreground)
        || !readColor(settings, QStringLiteral("Background"), &parsed.background)) {
        setError(error, QStringLiteral("Color scheme must define valid Foreground and Background colors."));
        return false;
    }

    for (int i = 0; i < 8; ++i) {
        QColor color;
        if (readColor(settings, QStringLiteral("Color%1").arg(i), &color)) {
            parsed.colors.append(color);
        }
    }
    for (int i = 0; i < 8; ++i) {
        QColor color;
        if (readColor(settings, QStringLiteral("Color%1Intense").arg(i), &color)) {
            parsed.colors.append(color);
        }
    }
    if (settings.status() != QSettings::NoError) {
        setError(error, QStringLiteral("Color scheme contains invalid INI data."));
        return false;
    }

    *preview = parsed;
    return true;
}

bool ColorSchemeCatalog::previewForReference(const QString &reference,
                                             ColorSchemePreviewData *preview,
                                             QString *error)
{
    if (reference.isEmpty() || reference == QTermWidgetDefaultReference) {
        if (preview) {
            *preview = reference.isEmpty() ? systemThemePreview() : defaultPreview();
        }
        if (error) {
            error->clear();
        }
        return preview != nullptr;
    }

    const QFileInfo referenceInfo(reference);
    const QString path = referenceInfo.isFile()
        ? referenceInfo.absoluteFilePath()
        : findSchemeFile(reference);
    if (path.isEmpty()) {
        setError(error, QStringLiteral("The selected color scheme could not be found."));
        return false;
    }
    return readPreview(path, preview, error);
}

bool ColorSchemeCatalog::importColorScheme(const QString &sourcePath,
                                           const QString &destinationDirectory,
                                           QString *importedPath,
                                           QString *error)
{
    if (error) {
        error->clear();
    }
    if (importedPath) {
        importedPath->clear();
    }

    ColorSchemePreviewData preview;
    if (!readPreview(sourcePath, &preview, error)) {
        return false;
    }

    const QFileInfo sourceInfo(sourcePath);
    const QString destination = QDir(destinationDirectory).absoluteFilePath(sourceInfo.fileName());
    if (QFileInfo(sourceInfo.absoluteFilePath()).absoluteFilePath() == destination) {
        if (importedPath) {
            *importedPath = destination;
        }
        registerCustomDirectory(destinationDirectory);
        return true;
    }

    const QString existingScheme = findSchemeFile(sourceInfo.completeBaseName());
    if (!existingScheme.isEmpty()) {
        setError(error, QStringLiteral("A color scheme named '%1' is already available.")
                             .arg(sourceInfo.completeBaseName()));
        return false;
    }

    if (!QDir().mkpath(destinationDirectory)) {
        setError(error, QStringLiteral("Could not create the user color scheme directory."));
        return false;
    }
    if (QFileInfo::exists(destination)) {
        setError(error, QStringLiteral("A file with this color scheme name already exists."));
        return false;
    }

    QFile source(sourceInfo.absoluteFilePath());
    if (!source.open(QIODevice::ReadOnly)) {
        setError(error, QStringLiteral("Could not read the selected color scheme."));
        return false;
    }
    const QByteArray contents = source.readAll();
    if (contents.size() > MaximumSchemeSize) {
        setError(error, QStringLiteral("Color scheme is larger than 1 MiB."));
        return false;
    }

    QSaveFile destinationFile(destination);
    if (!destinationFile.open(QIODevice::WriteOnly)
        || destinationFile.write(contents) != contents.size()
        || !destinationFile.commit()) {
        setError(error, QStringLiteral("Could not install the color scheme in the user data directory."));
        return false;
    }

    registerCustomDirectory(destinationDirectory);
    if (importedPath) {
        *importedPath = destination;
    }
    return true;
}

void ColorSchemeCatalog::registerCustomDirectory(const QString &directory)
{
    if (directory.isEmpty()) {
        return;
    }
    const QString absoluteDirectory = QDir::cleanPath(QFileInfo(directory).absoluteFilePath());
    if (registeredDirectories().contains(absoluteDirectory)) {
        return;
    }

    registeredDirectories().append(absoluteDirectory);
    QTermWidget::addCustomColorSchemeDir(absoluteDirectory);
}

QStringList ColorSchemeCatalog::schemeDirectories()
{
    QStringList directories;
    const QStringList dataLocations = QStandardPaths::standardLocations(
        QStandardPaths::GenericDataLocation);

    const QString systemDirectory = systemThemeSchemeDirectory();
    if (!systemDirectory.isEmpty()) {
        registerCustomDirectory(systemDirectory);
    }

    const QString dataHome = QStandardPaths::writableLocation(
        QStandardPaths::GenericDataLocation);
    for (const QString &location : dataLocations) {
        if (!dataHome.isEmpty() && location == dataHome) {
            continue;
        }
        const QString directory = QDir(location).filePath(
            QStringLiteral("qtermwidget6/color-schemes"));
        if (!directories.contains(directory)) {
            directories.append(directory);
        }
    }

    for (const QString &directory : registeredDirectories()) {
        if (!directories.contains(directory)) {
            directories.append(directory);
        }
    }
    return directories;
}

QString ColorSchemeCatalog::findSchemeFile(const QString &name)
{
    initialize();
    return firstExistingSchemePath(name, schemeDirectories());
}
