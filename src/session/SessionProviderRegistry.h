#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

class SessionProvider;

class SessionProviderRegistry final : public QObject
{
public:
    explicit SessionProviderRegistry(QObject *parent = nullptr);
    void loadDirectory(const QString &path);
    QList<SessionProvider *> providers() const;

private:
    QList<SessionProvider *> providers_;
    QSet<QString> ids_;
    QSet<QString> loadedPaths_;
};
