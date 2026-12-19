#pragma once

#include "SavedConnections.h"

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

protected:
    void showEvent(QShowEvent *event) override;

private:
    SessionProvider *providerFor(const QString &id) const;
    int selectedIndex() const;
    void rebuild(const QString &selectId = {});
    void updateButtons();
    void reload(const QString &selectId = {});
    void reloadIfChanged();
    void edit(bool existing, bool duplicate = false);
    void removeSelected();
    void openSelected();
    bool commit(const QList<SavedConnection> &next, const QString &selectId = {});

    SavedConnections store_;
    QList<SavedConnection> connections_;
    QList<SessionProvider *> providers_;
    QWidget *sessionParent_;
    OpenHandler onOpen_;
    QTreeWidget *tree_ = nullptr;
    QLabel *status_ = nullptr;
    QPushButton *new_ = nullptr;
    QPushButton *edit_ = nullptr;
    QPushButton *duplicate_ = nullptr;
    QPushButton *remove_ = nullptr;
    QPushButton *open_ = nullptr;
    bool writable_ = false;
};
