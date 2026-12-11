#pragma once

#include <QColor>
#include <QList>
#include <QPalette>
#include <QString>
#include <QStringList>

struct ColorSchemePreviewData
{
    QString description;
    QColor foreground;
    QColor background;
    QList<QColor> colors;
    QString wallpaperPath;
    QString wallpaperError;
};

struct ColorSchemeInfo
{
    QString name;
    QString reference;
    QString path;
    QString description;
};

class ColorSchemeCatalog final
{
public:
    static void initialize();
    static QString userColorSchemeDirectory();
    static QList<ColorSchemeInfo> availableSchemes();
    static ColorSchemePreviewData defaultPreview();
    static ColorSchemePreviewData systemThemePreview();
    static QString qtermWidgetDefaultReference();
    static QString systemThemeSchemePath(const QPalette &palette,
                                         QString *error = nullptr);
    static bool writeSystemThemeScheme(const QPalette &palette,
                                       const QString &directory,
                                       QString *schemePath,
                                       QString *error = nullptr);
    static bool readPreview(const QString &filePath,
                            ColorSchemePreviewData *preview,
                            QString *error = nullptr);
    static bool previewForReference(const QString &reference,
                                    ColorSchemePreviewData *preview,
                                    QString *error = nullptr);
    static bool importColorScheme(const QString &sourcePath,
                                  const QString &destinationDirectory,
                                  QString *importedPath,
                                  QString *error = nullptr);

private:
    static void registerCustomDirectory(const QString &directory);
    static QStringList schemeDirectories();
    static QString findSchemeFile(const QString &name);
};
