#pragma once

#include "SavedConnections.h"
#include "SessionGroupPaths.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QTreeWidget>
#include <QIcon>
#include <QHash>
#include <functional>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

namespace SavedSshPicker {

inline QString qualifiedName(const SavedConnection &entry)
{
    return entry.group.isEmpty() ? entry.name : entry.group + QLatin1Char('/') + entry.name;
}

inline QString select(const QList<SavedConnection> &connections, const QString &action,
                      QWidget *parent = nullptr)
{
    QList<SavedConnection> ssh;
    for (const auto &entry : connections)
        if (entry.providerId == QStringLiteral("ssh"))
            ssh.append(entry);
    if (ssh.isEmpty()) {
        QMessageBox::information(parent, QObject::tr("SSH connections"),
            QObject::tr("No saved SSH connections. Add one in Session Manager first."));
        return {};
    }
    std::sort(ssh.begin(), ssh.end(), [](const auto &a, const auto &b) {
        const int cmp = QString::localeAwareCompare(qualifiedName(a), qualifiedName(b));
        return cmp == 0 ? a.id < b.id : cmp < 0;
    });

    QDialog dialog(parent);
    dialog.setWindowTitle(QObject::tr("Choose SSH connection"));
    dialog.resize(460, 360);
    auto *layout = new QVBoxLayout(&dialog);
    auto *search = new QLineEdit(&dialog);
    search->setObjectName(QStringLiteral("savedSshSearch"));
    search->setPlaceholderText(QObject::tr("Search name, group, server or login"));
    layout->addWidget(search);
    auto *list = new QTreeWidget(&dialog);
    list->setObjectName(QStringLiteral("savedSshList"));
    list->setHeaderHidden(true);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(list, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    auto *accept = buttons->button(QDialogButtonBox::Ok);
    accept->setText(action);
    accept->setObjectName(QStringLiteral("savedSshAccept"));
    layout->addWidget(buttons);
    const auto selectedId = [&] {
        return list->currentItem() ? list->currentItem()->data(0, Qt::UserRole).toString() : QString();
    };
    const auto refresh = [&] {
        const auto previous = selectedId();
        list->clear();
        const auto needle = search->text().trimmed();
        QHash<QString, QTreeWidgetItem *> groups;
        std::function<QTreeWidgetItem *(const QString &)> ensureGroup = [&](const QString &path) {
            if (auto *item = groups.value(path, nullptr))
                return item;
            const auto parentPath = SessionGroupPaths::parent(path);
            auto *ancestor = parentPath.isEmpty() ? nullptr : ensureGroup(parentPath);
            const auto label = path.isEmpty() ? QObject::tr("Ungrouped") : SessionGroupPaths::leaf(path);
            auto *item = ancestor ? new QTreeWidgetItem(ancestor, {label}) : new QTreeWidgetItem(list, {label});
            item->setFlags(item->flags() & ~Qt::ItemIsSelectable);
            item->setIcon(0, QIcon::fromTheme(QStringLiteral("folder")));
            groups.insert(path, item);
            return item;
        };
        QTreeWidgetItem *first = nullptr;
        QTreeWidgetItem *selected = nullptr;
        for (const auto &entry : ssh) {
            const QString name = qualifiedName(entry);
            const auto host = entry.options.value(QStringLiteral("host"));
            const auto login = entry.options.value(QStringLiteral("user"));
            const auto target = login.isEmpty() ? host : login + QLatin1Char('@') + host;
            if (!(name + QLatin1Char(' ') + target).contains(needle, Qt::CaseInsensitive))
                continue;
            const auto caption = target.isEmpty() ? entry.name : entry.name + QStringLiteral("  —  ") + target;
            auto *item = new QTreeWidgetItem(ensureGroup(entry.group), {caption});
            item->setData(0, Qt::UserRole, entry.id);
            if (!first) first = item;
            if (entry.id == previous) selected = item;
        }
        for (auto *group : groups)
            group->setExpanded(!needle.isEmpty() || group->parent() == nullptr);
        if (!selected) selected = first;
        if (selected) {
            for (auto *parent = selected->parent(); parent; parent = parent->parent())
                parent->setExpanded(true);
            list->setCurrentItem(selected);
        }
        accept->setEnabled(!selectedId().isEmpty());
    };
    QObject::connect(search, &QLineEdit::textChanged, &dialog, refresh);
    QObject::connect(list, &QTreeWidget::currentItemChanged, &dialog,
        [accept](QTreeWidgetItem *item, QTreeWidgetItem *) {
            accept->setEnabled(item && !item->data(0, Qt::UserRole).toString().isEmpty());
        });
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        if (!selectedId().isEmpty())
            dialog.accept();
    });
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    QObject::connect(list, &QTreeWidget::itemDoubleClicked, &dialog, [&](QTreeWidgetItem *item, int) {
        if (item && !item->data(0, Qt::UserRole).toString().isEmpty())
            dialog.accept();
    });
    refresh();
    search->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return selectedId();
}

} // namespace SavedSshPicker
