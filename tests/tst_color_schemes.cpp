#include "ColorSchemeCatalog.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QByteArray>
#include <QTemporaryDir>
#include <QPalette>
#include <QWidget>
#include <qtermwidget.h>
#include <QtTest>

namespace
{
bool writeScheme(const QString &path, const QString &wallpaper = {})
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return false;
    }
    const QByteArray contents =
        "[General]\n"
        "Description=QakeTerm test scheme\n"
        "Opacity=1\n"
        "Wallpaper=" + wallpaper.toUtf8() + "\n"
        "\n"
        "[Foreground]\n"
        "Color=#e5e9f0\n"
        "\n"
        "[Background]\n"
        "Color=#2e3440\n"
        "\n"
        "[Color0]\n"
        "Color=0,0,0\n"
        "\n"
        "[Color1]\n"
        "Color=#ff0000\n"
        "\n"
        "[Color0Intense]\n"
        "Color=96,96,96\n";
    return file.write(contents) == contents.size();
}
} // namespace

class ColorSchemeCatalogTests final : public QObject
{
    Q_OBJECT

private slots:
    void readsKonsolePalette()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("test.colorscheme"));
        QVERIFY(writeScheme(path));

        ColorSchemePreviewData preview;
        QString error;
        QVERIFY2(ColorSchemeCatalog::readPreview(path, &preview, &error), qPrintable(error));
        QCOMPARE(preview.description, QStringLiteral("QakeTerm test scheme"));
        QCOMPARE(preview.foreground, QColor(QStringLiteral("#e5e9f0")));
        QCOMPARE(preview.background, QColor(QStringLiteral("#2e3440")));
        QCOMPARE(preview.colors.size(), 3);
        QCOMPARE(preview.colors.at(0), QColor(0, 0, 0));
        QCOMPARE(preview.colors.at(1), QColor(QStringLiteral("#ff0000")));
        QCOMPARE(preview.colors.at(2), QColor(96, 96, 96));
    }

    void resolvesRelativeWallpaperPath()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString wallpaperDirectory = directory.filePath(QStringLiteral("wallpapers"));
        QVERIFY(QDir().mkpath(wallpaperDirectory));
        const QString imagePath = QDir(wallpaperDirectory).filePath(QStringLiteral("terminal.png"));
        QImage image(8, 8, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::darkBlue);
        QVERIFY(image.save(imagePath));

        const QString schemePath = directory.filePath(QStringLiteral("test.colorscheme"));
        QVERIFY(writeScheme(schemePath, QStringLiteral("wallpapers/terminal.png")));

        ColorSchemePreviewData preview;
        QString error;
        QVERIFY2(ColorSchemeCatalog::readPreview(schemePath, &preview, &error), qPrintable(error));
        QCOMPARE(preview.wallpaperPath, QFileInfo(imagePath).canonicalFilePath());
        QVERIFY(preview.wallpaperError.isEmpty());
    }

    void unavailableWallpaperDoesNotInvalidateScheme()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString schemePath = directory.filePath(
            QStringLiteral("missing-wallpaper.colorscheme"));
        QVERIFY(writeScheme(schemePath, QStringLiteral("wallpapers/missing.png")));

        ColorSchemePreviewData preview;
        QString error;
        QVERIFY2(ColorSchemeCatalog::readPreview(schemePath, &preview, &error), qPrintable(error));
        QVERIFY(preview.wallpaperPath.isEmpty());
        QVERIFY(preview.wallpaperError.contains(QStringLiteral("Wallpaper"), Qt::CaseInsensitive));
        QCOMPARE(preview.foreground, QColor(QStringLiteral("#e5e9f0")));
        QCOMPARE(preview.background, QColor(QStringLiteral("#2e3440")));
    }

    void importsSchemeIntoUserDirectory()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString source = directory.filePath(QStringLiteral("source.colorscheme"));
        const QString destinationDirectory = directory.filePath(QStringLiteral("user-schemes"));
        QVERIFY(writeScheme(source));

        QString importedPath;
        QString error;
        QVERIFY2(ColorSchemeCatalog::importColorScheme(source, destinationDirectory,
                                                        &importedPath, &error),
                 qPrintable(error));
        QCOMPARE(importedPath, QDir(destinationDirectory).filePath(QStringLiteral("source.colorscheme")));
        QVERIFY(QFile::exists(importedPath));

        ColorSchemePreviewData preview;
        QVERIFY2(ColorSchemeCatalog::readPreview(importedPath, &preview, &error), qPrintable(error));
        QCOMPARE(preview.description, QStringLiteral("QakeTerm test scheme"));
    }

    void rejectsDuplicateDestination()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString source = directory.filePath(QStringLiteral("duplicate.colorscheme"));
        const QString destinationDirectory = directory.filePath(QStringLiteral("user-schemes"));
        QVERIFY(writeScheme(source));
        QVERIFY(QDir().mkpath(destinationDirectory));
        const QString existing = QDir(destinationDirectory).filePath(
            QStringLiteral("duplicate.colorscheme"));
        QVERIFY(writeScheme(existing));

        QString importedPath;
        QString error;
        QVERIFY(!ColorSchemeCatalog::importColorScheme(source, destinationDirectory,
                                                       &importedPath, &error));
        QVERIFY(!error.isEmpty());
        QVERIFY(importedPath.isEmpty());
    }

    void systemThemePreviewUsesApplicationPalette()
    {
        const QPalette original = QApplication::palette();
        QPalette palette = original;
        palette.setColor(QPalette::Active, QPalette::Text, QColor(QStringLiteral("#d8dee9")));
        palette.setColor(QPalette::Active, QPalette::Base, QColor(QStringLiteral("#2e3440")));
        QApplication::setPalette(palette);

        const ColorSchemePreviewData preview = ColorSchemeCatalog::systemThemePreview();
        QCOMPARE(preview.foreground, QColor(QStringLiteral("#d8dee9")));
        QCOMPARE(preview.background, QColor(QStringLiteral("#2e3440")));
        QCOMPARE(preview.description, QStringLiteral("Active Qt application palette"));

        QApplication::setPalette(original);
    }

    void writesSystemThemeScheme()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        QPalette palette;
        palette.setColor(QPalette::Active, QPalette::Text, QColor(QStringLiteral("#e5e9f0")));
        palette.setColor(QPalette::Active, QPalette::Base, QColor(QStringLiteral("#3b4252")));

        QString schemePath;
        QString error;
        QVERIFY2(ColorSchemeCatalog::writeSystemThemeScheme(palette, directory.path(),
                                                             &schemePath, &error),
                 qPrintable(error));
        QVERIFY(QFile::exists(schemePath));
        QVERIFY(QFileInfo(schemePath).fileName().startsWith(QStringLiteral("QakeTerm-System-")));

        ColorSchemePreviewData preview;
        QVERIFY2(ColorSchemeCatalog::readPreview(schemePath, &preview, &error), qPrintable(error));
        QCOMPARE(preview.foreground, QColor(QStringLiteral("#e5e9f0")));
        QCOMPARE(preview.background, QColor(QStringLiteral("#3b4252")));
        QCOMPARE(preview.colors.size(), 16);

        QPalette changedPalette = palette;
        changedPalette.setColor(QPalette::Active, QPalette::Base,
                                QColor(QStringLiteral("#242933")));
        QString changedSchemePath;
        QVERIFY2(ColorSchemeCatalog::writeSystemThemeScheme(changedPalette, directory.path(),
                                                             &changedSchemePath, &error),
                 qPrintable(error));
        QVERIFY(changedSchemePath != schemePath);
        QVERIFY2(ColorSchemeCatalog::readPreview(changedSchemePath, &preview, &error),
                 qPrintable(error));
        QCOMPARE(preview.background, QColor(QStringLiteral("#242933")));
    }

    void systemThemeSchemeLoadsIntoQTermWidgetDisplay()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        QPalette palette = QApplication::palette();
        const QColor foreground(QStringLiteral("#d8dee9"));
        const QColor background(QStringLiteral("#252a33"));
        palette.setColor(QPalette::Active, QPalette::Text, foreground);
        palette.setColor(QPalette::Active, QPalette::Base, background);

        QString schemePath;
        QString error;
        QVERIFY2(ColorSchemeCatalog::writeSystemThemeScheme(
                     palette, directory.path(), &schemePath, &error), qPrintable(error));

        QTermWidget terminal(0);
        terminal.setColorScheme(schemePath);

        QWidget *display = nullptr;
        for (QWidget *child : terminal.findChildren<QWidget *>()) {
            if (QByteArray(child->metaObject()->className()).contains("TerminalDisplay")) {
                display = child;
                break;
            }
        }
        QVERIFY2(display, "QTermWidget did not create its terminal display widget");
        QCOMPARE(display->palette().color(display->backgroundRole()), background);
        QVERIFY(QTermWidget::availableColorSchemes().contains(
            QFileInfo(schemePath).completeBaseName()));
    }

    void invalidCachedSystemSchemeIsRewritten()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());

        QPalette palette = QApplication::palette();
        palette.setColor(QPalette::Active, QPalette::Text, QColor(QStringLiteral("#eeeeee")));
        palette.setColor(QPalette::Active, QPalette::Base, QColor(QStringLiteral("#20242c")));

        QString schemePath;
        QString error;
        QVERIFY2(ColorSchemeCatalog::writeSystemThemeScheme(
                     palette, directory.path(), &schemePath, &error), qPrintable(error));

        QFile corrupt(schemePath);
        QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        corrupt.write("[General]\nDescription=broken\n");
        corrupt.close();

        QString rewrittenPath;
        QVERIFY2(ColorSchemeCatalog::writeSystemThemeScheme(
                     palette, directory.path(), &rewrittenPath, &error), qPrintable(error));
        QCOMPARE(rewrittenPath, schemePath);

        ColorSchemePreviewData preview;
        QVERIFY2(ColorSchemeCatalog::readPreview(rewrittenPath, &preview, &error), qPrintable(error));
        QCOMPARE(preview.background, QColor(QStringLiteral("#20242c")));
        QCOMPARE(preview.foreground, QColor(QStringLiteral("#eeeeee")));
    }

    void emptyReferenceMeansSystemThemeAndDefaultHasExplicitReference()
    {
        ColorSchemePreviewData preview;
        QString error;
        QVERIFY2(ColorSchemeCatalog::previewForReference({}, &preview, &error), qPrintable(error));
        QCOMPARE(preview.description, QStringLiteral("Active Qt application palette"));

        QVERIFY2(ColorSchemeCatalog::previewForReference(
                     ColorSchemeCatalog::qtermWidgetDefaultReference(), &preview, &error),
                 qPrintable(error));
        QCOMPARE(preview.description, QStringLiteral("QTermWidget default"));
    }

    void rejectsInvalidScheme()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("invalid.colorscheme"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Text));
        file.write("[General]\nDescription=Missing palette\n");
        file.close();

        ColorSchemePreviewData preview;
        QString error;
        QVERIFY(!ColorSchemeCatalog::readPreview(path, &preview, &error));
        QVERIFY(error.contains(QStringLiteral("Foreground")));
    }
};

QTEST_MAIN(ColorSchemeCatalogTests)

#include "tst_color_schemes.moc"
