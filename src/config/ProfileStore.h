#pragma once

#include "TerminalProfile.h"

#include <QList>
#include <QString>

class ProfileStore
{
public:
    explicit ProfileStore(QString filePath = {});

    QList<TerminalProfile> load(QString *error = nullptr) const;
    bool save(const QList<TerminalProfile> &profiles, QString *error = nullptr) const;

    QString filePath() const;
    static QString defaultConfigDirectory();
    static QString defaultFilePath();
    static QString uiSettingsFilePath();
    static TabTitleSettings loadGlobalTabTitleSettings(const QString &filePath = {},
                                                       QString *error = nullptr);
    static bool saveGlobalTabTitleSettings(const TabTitleSettings &settings,
                                           const QString &filePath = {},
                                           QString *error = nullptr);

private:
    QString filePath_;
};
