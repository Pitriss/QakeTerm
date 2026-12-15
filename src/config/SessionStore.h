#pragma once

#include <QByteArray>
#include <QList>
#include <QLockFile>
#include <QString>

struct SavedTerminalTab
{
    QString id;
    QString kind = QStringLiteral("qtermwidget");
    QString launchProfileId;
    QString profileId;
    QString shellProgram;
    QString cwd;
    QString manualTitle;
    QString font;
    int scrollback = -2; // -2: use profile default; -1: unlimited.
    bool locked = false;
    bool running = false;
};

struct SavedSession
{
    QList<SavedTerminalTab> tabs;
    QString activeTabId;
};

// One local session. An exclusive lifetime lock prevents two GUI instances
// from overwriting each other's session. Atomic writes never truncate the
// previous snapshot on failure. No process IDs or command history are stored.
class SessionStore final
{
public:
    enum class LoadResult { Missing, Loaded, Error };
    explicit SessionStore(QString filePath);

    bool acquire(QString *error = nullptr);
    void release();
    LoadResult load(SavedSession &state, QString *error = nullptr);
    bool save(const SavedSession &state, QString *error = nullptr);

private:
    QString path_;
    QLockFile lock_;
    QByteArray lastSaved_;
};
