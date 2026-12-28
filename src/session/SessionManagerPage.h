#pragma once

#include "SavedConnections.h"
#include "SessionProfileUiProvider.h"

#include <QWidget>
#include <functional>

class SessionProvider;
class QTreeWidget;
class QPushButton;
class QLabel;
class QShowEvent;

// This management page is independent of terminal session restoration and
// does not start connections unless the user explicitly selects Open.
class SessionManagerPage final : public QWidget
{
public:
    using OpenHandler = std::function<void(SessionProvider *, QWidget *)>;
    explicit SessionManagerPage(const QString &path, const QList<SessionProvider *> &providers,
                                QWidget *sessionParent, OpenHandler onOpen, QWidget *parent = nullptr);

    void setTerminalProfileChoicesProvider(std::function<QList<SessionProfileChoice>()> provider);
    bool importConnection(SavedConnection seed, const QString &notice);

protected:
    void showEvent(QShowEvent *event) override;

private:
    SessionProvider *providerFor(const QString &id) const;
    int selectedIndex() const;
    bool groupSelected() const;
    QString selectedGroup() const;
    void editGroup(bool create);
    bool moveEntry(const QString &id, const QString &sourceGroup, const QString &destination);
    void rebuild(const QString &selectId = {}, const QString &selectGroup = {});
    void updateButtons();
    void reload(const QString &selectId = {}, const QString &selectGroup = {});
    void reloadIfChanged();
    void edit(bool existing, bool duplicate = false);
    void removeSelected();
    void openSelected();
    bool commit(const QList<SavedConnection> &next, const QString &selectId = {});
    bool commitGroups(const QList<SavedConnection> &next, const QStringList &groups,
                      const QString &selectId = {}, const QString &selectGroup = {});

    SavedConnections store_;
    QList<SavedConnection> connections_;
    QList<SessionProvider *> providers_;
    QWidget *sessionParent_;
    OpenHandler onOpen_;
    std::function<QList<SessionProfileChoice>()> terminalProfileChoices_;
    QTreeWidget *tree_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *new_ = nullptr;
    QPushButton *newGroup_ = nullptr;
    QPushButton *edit_ = nullptr;
    QPushButton *duplicate_ = nullptr;
    QPushButton *remove_ = nullptr;
    QPushButton *open_ = nullptr;
    bool writable_ = false;
};
