#include "SessionProviderRegistry.h"
#include "SessionProvider.h"

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>
#include <QRegularExpression>

SessionProviderRegistry::SessionProviderRegistry(QObject *parent)
    : QObject(parent)
{
}

void SessionProviderRegistry::loadDirectory(const QString &path)
{
    if (path.isEmpty()) {
        return;
    }
    const QDir directory(path);
    const auto files = directory.entryInfoList({QStringLiteral("*.so")},
                                               QDir::Files, QDir::Name);
    static const QRegularExpression validId(QStringLiteral("^[a-z][a-z0-9._-]*$"));
    for (const QFileInfo &file : files) {
        const QString canonical = file.canonicalFilePath();
        if (canonical.isEmpty() || loadedPaths_.contains(canonical)) {
            continue;
        }
        auto *loader = new QPluginLoader(canonical, this);
        if (loader->metaData().value(QStringLiteral("IID")).toString()
            != QStringLiteral(QAKETERM_SESSION_PROVIDER_IID)) {
            delete loader;
            continue;
        }
        // Never unload a provider while a QWidget or a queued callback may
        // still reference its code. The registry is owned by QApplication.
        loader->setLoadHints(QLibrary::PreventUnloadHint);
        QObject *instance = loader->instance();
        auto *provider = qobject_cast<SessionProvider *>(instance);
        if (!provider) {
            qWarning().noquote() << "Cannot load session provider" << canonical
                                 << loader->errorString();
            delete loader;
            continue;
        }
        const QString id = provider->id();
        if (!validId.match(id).hasMatch() || ids_.contains(id)
            || id == QStringLiteral("terminal") || id == QStringLiteral("qtermwidget")
            || provider->displayName().trimmed().isEmpty()) {
            qWarning().noquote() << "Ignoring invalid or duplicate session provider:" << id;
            delete loader;
            continue;
        }
        ids_.insert(id);
        loadedPaths_.insert(canonical);
        providers_.append(provider);
    }
}

QList<SessionProvider *> SessionProviderRegistry::providers() const
{
    return providers_;
}
