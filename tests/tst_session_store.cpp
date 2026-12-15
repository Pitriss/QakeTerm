#include "SessionStore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

class SessionStoreTests final : public QObject
{
    Q_OBJECT

    static SavedTerminalTab tab()
    {
        SavedTerminalTab result;
        result.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        result.launchProfileId = QStringLiteral("default");
        result.profileId = QStringLiteral("tux");
        result.shellProgram = QStringLiteral("/bin/bash");
        result.cwd = QStringLiteral("/tmp/example");
        result.manualTitle = QStringLiteral("Work");
        result.font = QStringLiteral("Monospace,12,-1,5,50,0,0,0,0,0");
        result.scrollback = -1;
        result.locked = true;
        result.running = true;
        return result;
    }

private slots:
    void roundTripAndOrder()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("session.json"));
        SavedSession expected;
        expected.tabs = {tab(), tab()};
        expected.tabs[1].running = false;
        expected.activeTabId = expected.tabs[1].id;
        QString error;
        {
            SessionStore store(path);
            QVERIFY2(store.acquire(&error), qPrintable(error));
            SavedSession missing;
            QCOMPARE(store.load(missing, &error), SessionStore::LoadResult::Missing);
            QVERIFY2(store.save(expected, &error), qPrintable(error));
            QVERIFY2(store.save(expected, &error), qPrintable(error));
        }
        SessionStore store(path);
        QVERIFY(store.acquire(&error));
        SavedSession actual;
        QCOMPARE(store.load(actual, &error), SessionStore::LoadResult::Loaded);
        QCOMPARE(actual.activeTabId, expected.activeTabId);
        QCOMPARE(actual.tabs.size(), 2);
        for (int i = 0; i < actual.tabs.size(); ++i) {
            const auto &a = actual.tabs[i];
            const auto &e = expected.tabs[i];
            QCOMPARE(a.id, e.id);
            QCOMPARE(a.kind, e.kind);
            QCOMPARE(a.launchProfileId, e.launchProfileId);
            QCOMPARE(a.profileId, e.profileId);
            QCOMPARE(a.shellProgram, e.shellProgram);
            QCOMPARE(a.cwd, e.cwd);
            QCOMPARE(a.manualTitle, e.manualTitle);
            QCOMPARE(a.font, e.font);
            QCOMPARE(a.scrollback, e.scrollback);
            QCOMPARE(a.locked, e.locked);
            QCOMPARE(a.running, e.running);
        }
        const auto permissions = QFile::permissions(path);
        QVERIFY(!permissions.testFlag(QFileDevice::ReadOther));
        QVERIFY(!permissions.testFlag(QFileDevice::ReadGroup));
    }

    void exclusiveLockAndInvalidSave()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("session.json"));
        SessionStore owner(path), other(path);
        QString error;
        QVERIFY(owner.acquire(&error));
        QVERIFY(!other.acquire(&error));
        SavedSession state;
        state.tabs = {tab()};
        state.activeTabId = state.tabs.first().id;
        QVERIFY(owner.save(state, &error));
        QVERIFY(!other.save({}, &error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray original = file.readAll();
        file.close();
        state.tabs.append(state.tabs.first());
        QVERIFY(!owner.save(state, &error));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
    }

    void disablingPersistenceReleasesTheLifetimeLock()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("session.json"));
        SessionStore owner(path), other(path);
        QString error;
        QVERIFY(owner.acquire(&error));
        SavedSession state;
        state.tabs = {tab()};
        state.activeTabId = state.tabs.first().id;
        QVERIFY(owner.save(state, &error));
        owner.release();
        QVERIFY(!owner.save({}, &error));
        QVERIFY(other.acquire(&error));
        SavedSession actual;
        QCOMPARE(other.load(actual, &error), SessionStore::LoadResult::Loaded);
        QCOMPARE(actual.activeTabId, state.activeTabId);
    }

    void invalidDocumentDoesNotModifyOutput()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath(QStringLiteral("session.json"));
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        const QByteArray broken = "{\"version\":999,\"tabs\":[]}";
        QCOMPARE(file.write(broken), broken.size());
        file.close();
        SessionStore store(path);
        QVERIFY(store.acquire());
        SavedSession state;
        state.tabs = {tab()};
        QString error;
        QCOMPARE(store.load(state, &error), SessionStore::LoadResult::Error);
        QVERIFY(!error.isEmpty());
        QCOMPARE(state.tabs.size(), 1);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), broken);
    }
};

QTEST_GUILESS_MAIN(SessionStoreTests)
#include "tst_session_store.moc"
