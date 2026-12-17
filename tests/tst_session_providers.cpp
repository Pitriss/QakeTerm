#include "../src/session/SessionPage.h"
#include "../src/session/SessionProvider.h"
#include "../src/session/SessionProviderRegistry.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QPushButton>
#include <QTemporaryDir>
#include <QVariant>
#include <QtTest>

class SessionProvidersTest final : public QObject
{
    Q_OBJECT

private slots:
    void missingDirectory()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        SessionProviderRegistry registry;
        registry.loadDirectory(directory.filePath(QStringLiteral("absent")));
        QVERIFY(registry.providers().isEmpty());
    }

    void loadProviderAndCloseSession()
    {
        SessionProviderRegistry registry;
        const QString path = QCoreApplication::applicationDirPath()
            + QStringLiteral("/session-providers");
        registry.loadDirectory(path);
        QCOMPARE(registry.providers().size(), 1);
        registry.loadDirectory(path);
        QCOMPARE(registry.providers().size(), 1);
        SessionProvider *provider = registry.providers().constFirst();
        QCOMPARE(provider->id(), QStringLiteral("demo"));

        QString error;
        QWidget *widget = provider->createSession(nullptr, &error);
        QVERIFY2(widget, qPrintable(error));
        SessionPage page(widget, provider->id(), provider->displayName());
        QCOMPARE(page.content(), widget);
        QCOMPARE(widget->parentWidget(), static_cast<QWidget *>(&page));
        QVERIFY(!page.property("qaketermSpecialPage").toBool());
        QCOMPARE(page.automaticTitle(), QStringLiteral("Demo session"));
        auto *title = widget->findChild<QPushButton *>(QStringLiteral("demoChangeTitle"));
        QVERIFY(title);
        title->click();
        QCOMPARE(page.automaticTitle(), QStringLiteral("Demo session renamed"));
        widget->setWindowTitle(QString());
        QCOMPARE(page.automaticTitle(), provider->displayName());

        page.setProperty("qaketermCloseLocked", true);
        QVERIFY(!page.requestClose());
        page.setProperty("qaketermCloseLocked", false);
        auto *veto = widget->findChild<QCheckBox *>(QStringLiteral("demoRefuseClose"));
        QVERIFY(veto);
        veto->setChecked(true);
        QVERIFY(!page.requestClose());
        veto->setChecked(false);
        QVERIFY(page.requestClose());
        QVERIFY(page.requestClose());
    }
};

QTEST_MAIN(SessionProvidersTest)
#include "tst_session_providers.moc"
