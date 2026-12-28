#include "SessionManagerPage.h"
#include "SessionGroupPaths.h"
#include "SessionProvider.h"
#include "SessionProfileProvider.h"
#include "SessionProfileFieldEditor.h"
#include "SessionProfileFormProvider.h"
#include "SessionProfileCredentialsProvider.h"
#include "SessionTerminalLaunch.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QPointer>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSet>
#include <QShowEvent>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QIcon>
#include <QUuid>
#include <QVBoxLayout>
#include <utility>

namespace {
constexpr int groupRole = Qt::UserRole + 1;

class SessionGroupTree final : public QTreeWidget
{
public:
    using MoveHandler = std::function<bool(const QString &, const QString &, const QString &)>;
    explicit SessionGroupTree(QWidget *parent, MoveHandler handler)
        : QTreeWidget(parent), move_(std::move(handler))
    {
        setDragEnabled(true);
        setAcceptDrops(true);
        setDragDropMode(QAbstractItemView::InternalMove);
        setDefaultDropAction(Qt::MoveAction);
        setDropIndicatorShown(true);
    }

protected:
    void startDrag(Qt::DropActions) override
    {
        auto *item = currentItem();
        if (!item) return;
        id_ = item->data(0, Qt::UserRole).toString();
        sourceGroup_ = item->data(0, groupRole).toString();
        if (id_.isEmpty() && sourceGroup_.isEmpty()) return;
        // Don't let QAbstractItemView remove the source after a custom move:
        // the entire tree is rebuilt only after the atomic store write.
        auto *drag = new QDrag(this);
        QPointer<QDrag> guard(drag);
        QPointer<SessionGroupTree> self(this);
        auto *data = mimeData({item});
        if (!data) {
            delete drag;
            return;
        }
        data->setData(QStringLiteral("application/x-qaketerm-session-move"), QByteArray("1"));
        drag->setMimeData(data);
        drag->exec(Qt::MoveAction);
        if (guard) guard->deleteLater();
        if (!self) return;
        id_.clear();
        sourceGroup_.clear();
    }

    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (internal(event)) {
            event->setDropAction(Qt::MoveAction);
            event->accept();
        } else event->ignore();
    }

    void dragMoveEvent(QDragMoveEvent *event) override
    {
        if (!internal(event) || invalidDestination(destination(event->position().toPoint()))) {
            event->ignore();
            return;
        }
        QTreeWidget::dragMoveEvent(event);
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }

    void dropEvent(QDropEvent *event) override
    {
        const auto target = destination(event->position().toPoint());
        if (!internal(event) || invalidDestination(target) || !move_(id_, sourceGroup_, target)) {
            event->ignore();
            return;
        }
        event->setDropAction(Qt::MoveAction);
        event->accept();
    }

private:
    bool internal(const QDropEvent *event) const
    {
        return event->source() == this && event->mimeData()->hasFormat(QStringLiteral("application/x-qaketerm-session-move"))
            && (!id_.isEmpty() || !sourceGroup_.isEmpty());
    }

    QString destination(const QPoint &point) const
    {
        auto *item = itemAt(point);
        if (!item) return {}; // blank area = top level / ungrouped
        if (!item->data(0, groupRole).isValid())
            item = item->parent();
        return item ? item->data(0, groupRole).toString() : QString();
    }

    bool invalidDestination(const QString &target) const
    {
        return !sourceGroup_.isEmpty() && SessionGroupPaths::inSubtree(target, sourceGroup_);
    }

    MoveHandler move_;
    QString id_;
    QString sourceGroup_;
};

SessionProfileProvider *profileExtension(SessionProvider *provider)
{
    return qobject_cast<SessionProfileProvider *>(dynamic_cast<QObject *>(provider));
}

QString checkOptions(SessionProfileProvider *extension, const SessionProfileOptions &options)
{
    if (!extension)
        return QStringLiteral("This provider does not support saved connections.");
    QSet<QString> keys;
    for (const auto &field : extension->profileFields()) {
        if (field.key.isEmpty() || keys.contains(field.key))
            return QStringLiteral("The provider returned an invalid settings schema.");
        keys.insert(field.key);
        if (field.required && options.value(field.key).trimmed().isEmpty())
            return QStringLiteral("Required field: %1").arg(field.label);
    }
    for (auto it = options.cbegin(); it != options.cend(); ++it) {
        if (!keys.contains(it.key()))
            return QStringLiteral("The saved settings contain an unknown provider field. Update the provider first.");
    }
    return extension->validateProfile(options);
}

class ConnectionDialog final : public QDialog
{
public:
    ConnectionDialog(const QList<SessionProvider *> &providers, const SavedConnection *existing,
                     QWidget *parent, bool duplicate = false, const QString &importNotice = {},
                     const QStringList &groups = {}, const QString &defaultGroup = {})
        : QDialog(parent), providers_(providers)
    {
        setWindowTitle(!importNotice.isEmpty() ? tr("Import running SSH connection") : existing ? (duplicate ? tr("Duplicate saved connection")
                                             : tr("Edit saved connection"))
                                : tr("New saved connection"));
        resize(620, 280);
        if (existing)
            record_ = *existing;
        else {
            record_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            record_.group = defaultGroup;
        }
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        name_ = new QLineEdit(record_.name, this);
        name_->setMaxLength(256);
        group_ = new QComboBox(this);
        group_->setEditable(true);
        group_->setInsertPolicy(QComboBox::NoInsert);
        group_->lineEdit()->setMaxLength(256);
        group_->lineEdit()->setPlaceholderText(tr("Ungrouped or group/subgroup"));
        group_->addItem(QString());
        group_->addItems(groups);
        group_->setEditText(record_.group);
        provider_ = new QComboBox(this);
        for (auto *provider : providers_) {
            if (profileExtension(provider))
                provider_->addItem(provider->displayName(), provider->id());
        }
        form->addRow(tr("Name:"), name_);
        form->addRow(tr("Group:"), group_);
        form->addRow(tr("Provider:"), provider_);
        layout->addLayout(form);
        if (!importNotice.isEmpty()) {
            // Import details (including omitted options) remain available
            // when hovering the name/provider instead of taking up a row.
            name_->setToolTip(importNotice);
            provider_->setToolTip(importNotice);
            if (auto *label = form->labelForField(name_))
                label->setToolTip(importNotice);
            if (auto *label = form->labelForField(provider_))
                label->setToolTip(importNotice);
        }
        fields_ = new QFormLayout;
        layout->addLayout(fields_);
        auto *note = new QLabel(tr("Secrets are stored separately from connections.json."), this);
        note->setToolTip(tr("Use dedicated password fields for credentials. Do not put passwords, private keys or temporary VMware URLs in ordinary profile fields."));
        note->setTextFormat(Qt::PlainText);
        layout->addWidget(note);
        error_ = new QLabel(this);
        error_->setWordWrap(true);
        error_->setTextFormat(Qt::PlainText);
        layout->addWidget(error_);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::accepted, this, [this] { saveRecord(); });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        if (existing) {
            provider_->setCurrentIndex(provider_->findData(record_.providerId));
            provider_->setEnabled(false);
        }
        const auto updateNotes = [this, note] {
            const bool ssh = provider_->currentData().toString() == QStringLiteral("ssh");
            note->setVisible(!ssh);
            group_->lineEdit()->setPlaceholderText(ssh ? tr("Ungrouped") : tr("Ungrouped or group/subgroup"));
            group_->setToolTip(tr("Choose a group or enter a nested group path, for example Servers/Production."));
            group_->lineEdit()->setToolTip(group_->toolTip());
        };
        updateNotes();
        rebuildFields();
        connect(provider_, &QComboBox::currentIndexChanged, this, [this, updateNotes] {
            updateNotes();
            rebuildFields();
        });
    }

    SavedConnection record() const { return record_; }
    QString saveCredentials(QWidget *dialogParent)
    {
        if (!credentials_)
            return {};
        auto *extension = credentialExtension();
        return extension ? extension->saveCredentialEditor(credentials_, record_.options, dialogParent)
                         : tr("Credential editor unavailable.");
    }

private:
    SessionProfileCredentialsProvider *credentialExtension() const
    {
        return qobject_cast<SessionProfileCredentialsProvider *>(dynamic_cast<QObject *>(selectedExtension()));
    }

    SessionProfileProvider *selectedExtension() const
    {
        for (auto *provider : providers_) {
            if (provider->id() == provider_->currentData().toString())
                return profileExtension(provider);
        }
        return nullptr;
    }

    void rebuildFields()
    {
        edits_.clear();
        credentials_ = nullptr;
        customForm_ = nullptr;
        while (fields_->rowCount())
            fields_->removeRow(0);
        auto *extension = selectedExtension();
        if (!extension)
            return;
        if (auto *custom = qobject_cast<SessionProfileFormProvider *>(dynamic_cast<QObject *>(extension))) {
            const auto options = record_.providerId == provider_->currentData().toString()
                ? record_.options : SessionProfileOptions{};
            customForm_ = custom->createProfileForm(options, this);
            if (customForm_) {
                fields_->addRow(customForm_);
                if (credentialExtension())
                    credentials_ = customForm_;
                adjustSize();
                return;
            }
        }
        auto *ui = qobject_cast<SessionProfileUiProvider *>(dynamic_cast<QObject *>(extension));
        const auto hints = ui ? ui->profileFieldHints() : SessionProfileFieldHints{};
        for (const auto &field : extension->profileFields()) {
            const QString value = record_.providerId == provider_->currentData().toString()
                ? record_.options.value(field.key, field.defaultValue) : field.defaultValue;
            const auto editor = addSessionProfileFieldEditor(fields_, field, hints.value(field.key), value, this, true);
            edits_.insert(field.key, editor);
        }
        if (auto *credentialProvider = credentialExtension()) {
            credentials_ = credentialProvider->createCredentialEditor(this);
            if (credentials_)
                fields_->addRow(credentials_);
        }
    }

    void saveRecord()
    {
        SavedConnection candidate = record_;
        candidate.name = name_->text().trimmed();
        const auto groupText = group_->currentText();
        candidate.group = groupText == record_.group ? record_.group : groupText.trimmed();
        if (!candidate.group.isEmpty() && candidate.group != record_.group
            && !SessionGroupPaths::valid(candidate.group)) {
            error_->setText(tr("Use a valid group path, for example Servers/Production."));
            return;
        }
        candidate.providerId = provider_->currentData().toString();
        candidate.options.clear();
        if (customForm_) {
            auto *custom = qobject_cast<SessionProfileFormProvider *>(dynamic_cast<QObject *>(selectedExtension()));
            if (!custom) {
                error_->setText(tr("Connection form unavailable."));
                return;
            }
            candidate.options = custom->profileFormOptions(customForm_);
        } else {
            for (auto it = edits_.cbegin(); it != edits_.cend(); ++it)
                candidate.options.insert(it.key(), it.value().value());
        }
        QString problem = SavedConnections::validate({candidate});
        if (problem.isEmpty())
            problem = checkOptions(selectedExtension(), candidate.options);
        if (problem.isEmpty() && credentials_) {
            auto *extension = credentialExtension();
            problem = extension ? extension->validateCredentialEditor(credentials_)
                                : tr("Credential editor unavailable.");
        }
        if (!problem.isEmpty()) {
            error_->setText(problem);
            return;
        }
        record_ = candidate;
        accept();
    }

    QList<SessionProvider *> providers_;
    SavedConnection record_;
    QLineEdit *name_ = nullptr;
    QComboBox *group_ = nullptr;
    QComboBox *provider_ = nullptr;
    QFormLayout *fields_ = nullptr;
    QLabel *error_ = nullptr;
    QHash<QString, SessionProfileFieldEditor> edits_;
    QWidget *credentials_ = nullptr;
    QWidget *customForm_ = nullptr;
};
class GroupDialog final : public QDialog
{
public:
    GroupDialog(const QStringList &groups, const QString &source,
                const QString &defaultParent, QWidget *parent) : QDialog(parent)
    {
        setWindowTitle(source.isEmpty() ? tr("New group") : tr("Edit group"));
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        auto *name = new QLineEdit(SessionGroupPaths::leaf(source), this);
        name->setObjectName(QStringLiteral("sessionGroupName"));
        name->setMaxLength(256);
        auto *parents = new QComboBox(this);
        parents->setObjectName(QStringLiteral("sessionGroupParent"));
        parents->addItem(tr("Top level"), QString());
        for (const auto &path : groups)
            if (SessionGroupPaths::valid(path) && !SessionGroupPaths::inSubtree(path, source))
                parents->addItem(path, path);
        const auto preferred = source.isEmpty() ? defaultParent : SessionGroupPaths::parent(source);
        parents->setCurrentIndex(qMax(0, parents->findData(preferred)));
        form->addRow(tr("Name:"), name);
        form->addRow(tr("Parent group:"), parents);
        layout->addLayout(form);
        auto *error = new QLabel(this);
        error->setWordWrap(true);
        error->setTextFormat(Qt::PlainText);
        layout->addWidget(error);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(buttons, &QDialogButtonBox::accepted, this, [this, name, parents, error, groups, source] {
            const auto part = name->text().trimmed();
            const auto path = SessionGroupPaths::joined(parents->currentData().toString(), part);
            if (part.contains(QLatin1Char('/')) || !SessionGroupPaths::valid(part)
                || !SessionGroupPaths::valid(path)) {
                error->setText(tr("Enter a nonempty group name without a slash."));
                return;
            }
            if (path != source && groups.contains(path)) {
                error->setText(tr("This group already exists at the selected location."));
                return;
            }
            destination = path;
            accept();
        });
        name->setFocus();
        name->selectAll();
        resize(440, 150);
    }
    QString destination;
};

}

SessionManagerPage::SessionManagerPage(const QString &path, const QList<SessionProvider *> &providers,
                                       QWidget *sessionParent, OpenHandler onOpen, QWidget *parent)
    : QWidget(parent), store_(path), providers_(providers), sessionParent_(sessionParent), onOpen_(std::move(onOpen))
{
    setObjectName(QStringLiteral("sessionManagerPage"));
    auto *layout = new QVBoxLayout(this);
    auto *buttons = new QHBoxLayout;
    new_ = new QPushButton(tr("New connection..."), this);
    newGroup_ = new QPushButton(tr("New group..."), this);
    edit_ = new QPushButton(tr("Edit..."), this);
    duplicate_ = new QPushButton(tr("Duplicate..."), this);
    remove_ = new QPushButton(tr("Remove"), this);
    open_ = new QPushButton(tr("Open"), this);
    auto *refresh = new QPushButton(tr("Reload"), this);
    for (auto *button : {new_, newGroup_, edit_, duplicate_, remove_, open_, refresh})
        buttons->addWidget(button);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    tree_ = new SessionGroupTree(this, [this](const QString &id, const QString &source, const QString &target) {
        return moveEntry(id, source, target);
    });
    tree_->setObjectName(QStringLiteral("savedConnectionsTree"));
    tree_->setHeaderLabels({tr("Connection"), tr("Provider"), tr("Availability")});
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    tree_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    tree_->setSortingEnabled(true);
    tree_->sortItems(0, Qt::AscendingOrder);
    layout->addWidget(tree_, 1);
    status_ = new QLabel(this);
    status_->setTextFormat(Qt::PlainText);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    connect(new_, &QPushButton::clicked, this, [this] { edit(false); });
    connect(newGroup_, &QPushButton::clicked, this, [this] { editGroup(true); });
    connect(edit_, &QPushButton::clicked, this, [this] {
        if (groupSelected()) editGroup(false);
        else edit(true);
    });
    connect(duplicate_, &QPushButton::clicked, this, [this] { edit(true, true); });
    connect(remove_, &QPushButton::clicked, this, [this] { removeSelected(); });
    connect(open_, &QPushButton::clicked, this, [this] { openSelected(); });
    connect(refresh, &QPushButton::clicked, this, [this] { reload(); });
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] { updateButtons(); });
    connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *, int) { openSelected(); });
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && isVisible() && !QApplication::activeModalWidget())
            reloadIfChanged();
    });
    reload();
}

void SessionManagerPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (!QApplication::activeModalWidget())
        reloadIfChanged();
}

SessionProvider *SessionManagerPage::providerFor(const QString &id) const
{
    for (auto *provider : providers_) {
        if (provider->id() == id)
            return provider;
    }
    return nullptr;
}

int SessionManagerPage::selectedIndex() const
{
    auto *item = tree_->currentItem();
    const QString id = item ? item->data(0, Qt::UserRole).toString() : QString();
    for (qsizetype index = 0; index < connections_.size(); ++index) {
        if (connections_.at(index).id == id)
            return int(index);
    }
    return -1;
}

bool SessionManagerPage::groupSelected() const
{
    const auto *item = tree_->currentItem();
    return item && item->data(0, groupRole).isValid();
}

QString SessionManagerPage::selectedGroup() const
{
    if (groupSelected())
        return tree_->currentItem()->data(0, groupRole).toString();
    const int index = selectedIndex();
    return index >= 0 ? connections_.at(index).group : QString();
}

void SessionManagerPage::rebuild(const QString &selectId, const QString &selectGroup)
{
    QHash<QString, bool> expanded;
    for (QTreeWidgetItemIterator it(tree_); *it; ++it) {
        const auto tag = (*it)->data(0, groupRole);
        if (tag.isValid())
            expanded.insert(tag.toString(), (*it)->isExpanded());
    }
    tree_->setSortingEnabled(false);
    tree_->clear();
    QHash<QString, QTreeWidgetItem *> groups;
    std::function<QTreeWidgetItem *(const QString &)> groupItem = [&](const QString &path) {
        if (auto *existing = groups.value(path, nullptr))
            return existing;
        const auto parentPath = SessionGroupPaths::parent(path);
        auto *ancestor = parentPath.isEmpty() ? nullptr : groupItem(parentPath);
        const QString label = path.isEmpty() ? tr("Ungrouped") : SessionGroupPaths::leaf(path);
        auto *item = ancestor ? new QTreeWidgetItem(ancestor, {label}) : new QTreeWidgetItem(tree_, {label});
        item->setData(0, groupRole, path.isEmpty() ? QStringLiteral("") : path);
        item->setIcon(0, QIcon::fromTheme(QStringLiteral("folder")));
        groups.insert(path, item);
        return item;
    };
    for (const auto &path : store_.groups())
        groupItem(path);
    QTreeWidgetItem *selectedItem = nullptr;
    for (const auto &connection : connections_) {
        auto *provider = providerFor(connection.providerId);
        const bool available = profileExtension(provider) != nullptr;
        auto *item = new QTreeWidgetItem(groupItem(connection.group), {connection.name,
            provider ? provider->displayName() : connection.providerId,
            available ? tr("Provider installed") : tr("Provider unavailable")});
        item->setData(0, Qt::UserRole, connection.id);
        if (connection.id == selectId)
            selectedItem = item;
    }
    tree_->setSortingEnabled(true);
    tree_->sortItems(0, Qt::AscendingOrder);
    for (auto it = groups.cbegin(); it != groups.cend(); ++it)
        it.value()->setExpanded(expanded.value(it.key(), it.value()->parent() == nullptr));
    if (!selectedItem && !selectGroup.isNull())
        selectedItem = groups.value(selectGroup, nullptr);
    if (selectedItem) {
        for (auto *parent = selectedItem->parent(); parent; parent = parent->parent())
            parent->setExpanded(true);
        tree_->setCurrentItem(selectedItem);
        tree_->scrollToItem(selectedItem);
    }
    updateButtons();
}

void SessionManagerPage::updateButtons()
{
    bool canCreate = false;
    for (auto *provider : providers_)
        canCreate = canCreate || profileExtension(provider);
    const int index = selectedIndex();
    const bool selected = index >= 0;
    const bool usable = selected && profileExtension(providerFor(connections_.at(index).providerId));
    const bool realGroup = groupSelected() && !selectedGroup().isEmpty();
    new_->setEnabled(writable_ && canCreate);
    newGroup_->setEnabled(writable_);
    edit_->setText(groupSelected() ? tr("Edit group...") : tr("Edit..."));
    edit_->setEnabled(writable_ && (usable || realGroup));
    duplicate_->setEnabled(writable_ && usable);
    remove_->setText(groupSelected() ? tr("Remove group") : tr("Remove"));
    remove_->setEnabled(writable_ && (selected || (realGroup
        && SessionGroupPaths::empty(selectedGroup(), store_.groups(), connections_))));
    remove_->setToolTip(realGroup ? tr("Only empty groups can be removed.") : QString());
    open_->setEnabled(writable_ && usable);
}

void SessionManagerPage::reload(const QString &selectId, const QString &selectGroup)
{
    QString error;
    QList<SavedConnection> loaded;
    writable_ = store_.load(loaded, &error);
    if (writable_)
        connections_ = loaded;
    else
        connections_.clear();
    rebuild(selectId, selectGroup);
    status_->setText(writable_ ? tr("%1 saved connections. Double-click one to open it. No connections are started on application startup.").arg(connections_.size())
                               : error);
}

void SessionManagerPage::reloadIfChanged()
{
    if (!writable_) {
        reload();
        return;
    }
    bool changed = false;
    QString error;
    if (!store_.changedOnDisk(changed, &error)) {
        writable_ = false;
        updateButtons();
        status_->setText(error);
        return;
    }
    if (!changed)
        return;
    QString selectId;
    const int index = selectedIndex();
    if (index >= 0)
        selectId = connections_.at(index).id;
    reload(selectId, groupSelected() ? selectedGroup() : QString());
    if (writable_)
        status_->setText(tr("Saved connections changed on disk and were reloaded."));
}

bool SessionManagerPage::commit(const QList<SavedConnection> &next, const QString &selectId)
{
    return commitGroups(next, store_.groups(), selectId);
}

bool SessionManagerPage::commitGroups(const QList<SavedConnection> &next, const QStringList &groups,
                                      const QString &selectId, const QString &selectGroup)
{
    QString error;
    if (!store_.save(next, groups, &error)) {
        writable_ = false;
        updateButtons();
        status_->setText(error);
        QMessageBox::warning(this, tr("Cannot save connections"), error);
        return false;
    }
    connections_ = next;
    rebuild(selectId, selectGroup);
    status_->setText(tr("Saved %1 connections in %2 groups.").arg(connections_.size()).arg(store_.groups().size()));
    return true;
}

bool SessionManagerPage::moveEntry(const QString &id, const QString &sourceGroup, const QString &destination)
{
    if (!writable_ || (!destination.isEmpty() && !store_.groups().contains(destination)))
        return false;
    auto next = connections_;
    auto groups = store_.groups();
    if (!id.isEmpty()) {
        for (auto &entry : next) {
            if (entry.id != id) continue;
            if (entry.group == destination) return true;
            for (const auto &other : next) {
                if (other.id != id && other.group == destination && other.name == entry.name) {
                    QMessageBox::information(this, tr("Move connection"), tr("A connection with this name already exists in the destination group."));
                    return false;
                }
            }
            entry.group = destination;
            return commitGroups(next, groups, id);
        }
        return false;
    }
    const auto newPath = SessionGroupPaths::joined(destination, SessionGroupPaths::leaf(sourceGroup));
    if (newPath == sourceGroup) return true;
    const auto problem = SessionGroupPaths::rename(groups, next, sourceGroup, newPath);
    if (!problem.isEmpty()) {
        QMessageBox::warning(this, tr("Move group"), problem);
        return false;
    }
    return commitGroups(next, groups, QString(), newPath);
}

void SessionManagerPage::editGroup(bool create)
{
    if (!writable_ || (!create && (!groupSelected() || selectedGroup().isEmpty())))
        return;
    const auto source = create ? QString() : selectedGroup();
    const auto defaultParent = selectedGroup();
    auto groups = store_.groups();
    GroupDialog dialog(groups, source, defaultParent, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const auto destination = dialog.destination;
    auto next = connections_;
    if (create) {
        if (groups.contains(destination))
            return;
        groups.append(destination);
    } else {
        if (source == destination)
            return;
        const auto error = SessionGroupPaths::rename(groups, next, source, destination);
        if (!error.isEmpty()) {
            QMessageBox::warning(this, tr("Cannot edit group"), error);
            return;
        }
    }
    commitGroups(next, groups, QString(), destination);
}

void SessionManagerPage::setTerminalProfileChoicesProvider(std::function<QList<SessionProfileChoice>()> provider)
{
    terminalProfileChoices_ = std::move(provider);
}

bool SessionManagerPage::importConnection(SavedConnection seed, const QString &notice)
{
    reloadIfChanged();
    if (!writable_ || !profileExtension(providerFor(seed.providerId))) {
        QMessageBox::warning(this, tr("Import connection"), tr("Saved connections are not writable or the provider is unavailable."));
        return false;
    }
    seed.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    // Suggest a distinct name if a connection to this endpoint is already saved.
    const QString base = seed.name.left(240);
    auto used = [&](const QString &name) {
        for (const auto &entry : connections_)
            if (entry.group == seed.group && entry.name == name)
                return true;
        return false;
    };
    seed.name = base;
    for (int suffix = 2; used(seed.name); ++suffix)
        seed.name = tr("%1 (%2)").arg(base).arg(suffix);
    const auto choices = terminalProfileChoices_ ? terminalProfileChoices_() : QList<SessionProfileChoice>{};
    for (auto *provider : providers_)
        if (auto *form = qobject_cast<SessionProfileFormProvider *>(dynamic_cast<QObject *>(provider)))
            form->setTerminalProfileChoices(choices);
    ConnectionDialog dialog(providers_, &seed, window(), false, notice, store_.groups());
    if (dialog.exec() != QDialog::Accepted)
        return false;
    auto next = connections_;
    const auto record = dialog.record();
    next.append(record);
    if (!commit(next, record.id))
        return false;
    const auto credentialError = dialog.saveCredentials(this);
    if (!credentialError.isEmpty()) {
        const auto message = tr("Connection saved, but the password-store operation was not confirmed.")
            + QStringLiteral("\n\n") + credentialError;
        status_->setText(message);
        QMessageBox::warning(this, tr("Password storage"), message);
    }
    return true;
}

void SessionManagerPage::edit(bool existing, bool duplicate)
{
    if (!writable_)
        return;
    const int index = existing ? selectedIndex() : -1;
    if (existing && index < 0)
        return;
    SavedConnection duplicateRecord;
    if (existing) {
        const auto &current = connections_.at(index);
        auto *extension = profileExtension(providerFor(current.providerId));
        if (!extension)
            return;
        if (duplicate) {
            duplicateRecord = current;
            duplicateRecord.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
            const QString originalName = current.name;
            QString candidate = tr("%1 (copy)").arg(originalName);
            int suffix = 2;
            for (;;) {
                bool used = false;
                for (const auto &connection : connections_)
                    used = used || (connection.group == current.group && connection.name == candidate);
                if (!used)
                    break;
                candidate = tr("%1 (copy %2)").arg(originalName).arg(suffix++);
            }
            duplicateRecord.name = candidate;
        }
        // Do not discard fields from a newer provider when editing with an old one.
        QSet<QString> keys;
        for (const auto &field : extension->profileFields())
            keys.insert(field.key);
        for (auto it = current.options.cbegin(); it != current.options.cend(); ++it) {
            if (!keys.contains(it.key())) {
                QMessageBox::warning(this, duplicate ? tr("Cannot duplicate connection")
                                                     : tr("Cannot edit connection"),
                                     tr("Unknown saved option. Update the provider first."));
                return;
            }
        }
    }
    const SavedConnection *source = duplicate ? &duplicateRecord : (existing ? &connections_.at(index) : nullptr);
    const auto choices = terminalProfileChoices_ ? terminalProfileChoices_() : QList<SessionProfileChoice>{};
    for (auto *provider : providers_)
        if (auto *form = qobject_cast<SessionProfileFormProvider *>(dynamic_cast<QObject *>(provider)))
            form->setTerminalProfileChoices(choices);
    ConnectionDialog dialog(providers_, source, this, duplicate, QString(), store_.groups(), selectedGroup());
    if (dialog.exec() != QDialog::Accepted)
        return;
    auto next = connections_;
    const SavedConnection record = dialog.record();
    if (existing && !duplicate)
        next[index] = record;
    else
        next.append(record);
    if (commit(next, record.id)) {
        const QString credentialError = dialog.saveCredentials(this);
        if (!credentialError.isEmpty()) {
            const QString message = tr("Connection settings were saved, but the password-store operation was not confirmed. Edit the connection to retry.")
                + QStringLiteral("\n\n") + credentialError;
            status_->setText(message);
            QMessageBox::warning(this, tr("Password storage"), message);
        }
    }
}

void SessionManagerPage::removeSelected()
{
    if (groupSelected()) {
        const auto path = selectedGroup();
        auto groups = store_.groups();
        if (!writable_ || !SessionGroupPaths::empty(path, groups, connections_))
            return;
        if (QMessageBox::question(this, tr("Remove group"), tr("Remove the empty group?")) != QMessageBox::Yes)
            return;
        groups.removeAll(path);
        commitGroups(connections_, groups, QString(), SessionGroupPaths::parent(path));
        return;
    }
    const int index = selectedIndex();
    if (!writable_ || index < 0)
        return;
    if (QMessageBox::question(this, tr("Remove saved connection"),
        tr("Remove the selected saved connection? Open sessions will not be closed.")) != QMessageBox::Yes)
        return;
    auto next = connections_;
    next.removeAt(index);
    commit(next);
}

void SessionManagerPage::openSelected()
{
    const int index = selectedIndex();
    if (!writable_ || index < 0)
        return;
    const SavedConnection record = connections_.at(index);
    auto *provider = providerFor(record.providerId);
    auto *extension = profileExtension(provider);
    QString error = checkOptions(extension, record.options);
    if (error.isEmpty()) {
        if (auto *content = extension->createSessionFromProfile(record.options, sessionParent_, &error)) {
            if (SessionTerminalLaunch::isRequest(content))
                content->setWindowTitle(record.name);
            onOpen_(provider, content);
            return;
        }
    }
    if (!error.isEmpty()) {
        status_->setText(error);
        QMessageBox::warning(this, tr("Cannot open saved connection"), error);
    }
}
