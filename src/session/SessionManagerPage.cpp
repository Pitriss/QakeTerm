#include "SessionManagerPage.h"
#include "SessionProvider.h"
#include "SessionProfileProvider.h"
#include "SessionProfileFieldEditor.h"
#include "SessionProfileCredentialsProvider.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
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
#include <QUuid>
#include <QVBoxLayout>
#include <utility>

namespace {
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
                     QWidget *parent, bool duplicate = false)
        : QDialog(parent), providers_(providers)
    {
        setWindowTitle(existing ? (duplicate ? tr("Duplicate saved connection")
                                             : tr("Edit saved connection"))
                                : tr("New saved connection"));
        resize(620, 280);
        if (existing)
            record_ = *existing;
        else
            record_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        name_ = new QLineEdit(record_.name, this);
        name_->setMaxLength(256);
        group_ = new QLineEdit(record_.group, this);
        group_->setMaxLength(256);
        group_->setPlaceholderText(tr("Optional group"));
        provider_ = new QComboBox(this);
        for (auto *provider : providers_) {
            if (profileExtension(provider))
                provider_->addItem(provider->displayName(), provider->id());
        }
        form->addRow(tr("Name:"), name_);
        form->addRow(tr("Group:"), group_);
        form->addRow(tr("Provider:"), provider_);
        layout->addLayout(form);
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
        rebuildFields();
        connect(provider_, &QComboBox::currentIndexChanged, this, [this] { rebuildFields(); });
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
        while (fields_->rowCount())
            fields_->removeRow(0);
        auto *extension = selectedExtension();
        if (!extension)
            return;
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
        candidate.group = group_->text().trimmed();
        candidate.providerId = provider_->currentData().toString();
        candidate.options.clear();
        for (auto it = edits_.cbegin(); it != edits_.cend(); ++it)
            candidate.options.insert(it.key(), it.value().value());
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
    QLineEdit *group_ = nullptr;
    QComboBox *provider_ = nullptr;
    QFormLayout *fields_ = nullptr;
    QLabel *error_ = nullptr;
    QHash<QString, SessionProfileFieldEditor> edits_;
    QWidget *credentials_ = nullptr;
};
}

SessionManagerPage::SessionManagerPage(const QString &path, const QList<SessionProvider *> &providers,
                                       QWidget *sessionParent, OpenHandler onOpen, QWidget *parent)
    : QWidget(parent), store_(path), providers_(providers), sessionParent_(sessionParent), onOpen_(std::move(onOpen))
{
    setObjectName(QStringLiteral("sessionManagerPage"));
    auto *layout = new QVBoxLayout(this);
    auto *buttons = new QHBoxLayout;
    new_ = new QPushButton(tr("New..."), this);
    edit_ = new QPushButton(tr("Edit..."), this);
    duplicate_ = new QPushButton(tr("Duplicate..."), this);
    remove_ = new QPushButton(tr("Remove"), this);
    open_ = new QPushButton(tr("Open"), this);
    auto *refresh = new QPushButton(tr("Reload"), this);
    for (auto *button : {new_, edit_, duplicate_, remove_, open_, refresh})
        buttons->addWidget(button);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    tree_ = new QTreeWidget(this);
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
    connect(edit_, &QPushButton::clicked, this, [this] { edit(true); });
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

void SessionManagerPage::rebuild(const QString &selectId)
{
    tree_->clear();
    QHash<QString, QTreeWidgetItem *> groups;
    for (const auto &connection : connections_) {
        const QString group = connection.group;
        auto *groupItem = groups.value(group, nullptr);
        if (!groupItem) {
            groupItem = new QTreeWidgetItem(tree_, {group.isEmpty() ? tr("Ungrouped") : group});
            groupItem->setFlags(groupItem->flags() & ~Qt::ItemIsSelectable);
            groups.insert(group, groupItem);
        }
        auto *provider = providerFor(connection.providerId);
        const bool available = profileExtension(provider) != nullptr;
        auto *item = new QTreeWidgetItem(groupItem, {connection.name,
            provider ? provider->displayName() : connection.providerId,
            available ? tr("Provider installed") : tr("Provider unavailable")});
        item->setData(0, Qt::UserRole, connection.id);
        if (connection.id == selectId)
            tree_->setCurrentItem(item);
    }
    tree_->expandAll();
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
    new_->setEnabled(writable_ && canCreate);
    edit_->setEnabled(writable_ && usable);
    duplicate_->setEnabled(writable_ && usable);
    remove_->setEnabled(writable_ && selected);
    open_->setEnabled(writable_ && usable);
}

void SessionManagerPage::reload(const QString &selectId)
{
    QString error;
    QList<SavedConnection> loaded;
    writable_ = store_.load(loaded, &error);
    if (writable_)
        connections_ = loaded;
    else
        connections_.clear();
    rebuild(selectId);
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
    reload(selectId);
    if (writable_)
        status_->setText(tr("Saved connections changed on disk and were reloaded."));
}

bool SessionManagerPage::commit(const QList<SavedConnection> &next, const QString &selectId)
{
    QString error;
    if (!store_.save(next, &error)) {
        writable_ = false;
        updateButtons();
        status_->setText(error);
        QMessageBox::warning(this, tr("Cannot save connections"), error);
        return false;
    }
    connections_ = next;
    rebuild(selectId);
    status_->setText(tr("Saved %1 connections.").arg(connections_.size()));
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
    ConnectionDialog dialog(providers_, source, this, duplicate);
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
            onOpen_(provider, content);
            return;
        }
    }
    if (!error.isEmpty()) {
        status_->setText(error);
        QMessageBox::warning(this, tr("Cannot open saved connection"), error);
    }
}
