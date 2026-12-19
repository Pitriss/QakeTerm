#pragma once

#include "SessionProfileProvider.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>
#include <QWidget>
#include <algorithm>

struct SessionQuickSaveContext
{
    bool available = false;
    QString error;
    QStringList groups;
};

struct SessionQuickSaveRequest
{
    bool requested = false;
    QString group;
    QString name;
    SessionProfileOptions options;
};

namespace SessionQuickSave {

inline constexpr auto contextAvailableProperty = "qaketermQuickSaveAvailable";
inline constexpr auto contextErrorProperty = "qaketermQuickSaveError";
inline constexpr auto contextGroupsProperty = "qaketermQuickSaveGroups";
inline constexpr auto requestProperty = "qaketermQuickSaveRequested";
inline constexpr auto requestGroupProperty = "qaketermQuickSaveGroup";
inline constexpr auto requestNameProperty = "qaketermQuickSaveName";
inline constexpr auto requestOptionsProperty = "qaketermQuickSaveOptions";

inline void setContext(QObject *provider, const SessionQuickSaveContext &context)
{
    if (!provider)
        return;
    provider->setProperty(contextAvailableProperty, context.available);
    provider->setProperty(contextErrorProperty, context.error);
    provider->setProperty(contextGroupsProperty, context.groups);
}

inline SessionQuickSaveContext context(const QObject *provider)
{
    if (!provider)
        return {};
    return {provider->property(contextAvailableProperty).toBool(),
            provider->property(contextErrorProperty).toString(),
            provider->property(contextGroupsProperty).toStringList()};
}

inline void setRequest(QWidget *session, const QString &group, const QString &name,
                       const SessionProfileOptions &options)
{
    if (!session)
        return;
    QVariantMap map;
    for (auto it = options.cbegin(); it != options.cend(); ++it)
        map.insert(it.key(), it.value());
    session->setProperty(requestProperty, true);
    session->setProperty(requestGroupProperty, group);
    session->setProperty(requestNameProperty, name);
    session->setProperty(requestOptionsProperty, map);
}

inline SessionQuickSaveRequest takeRequest(QWidget *session)
{
    SessionQuickSaveRequest result;
    if (!session || !session->property(requestProperty).toBool())
        return result;
    result.requested = true;
    result.group = session->property(requestGroupProperty).toString();
    result.name = session->property(requestNameProperty).toString();
    const auto map = session->property(requestOptionsProperty).toMap();
    for (auto it = map.cbegin(); it != map.cend(); ++it)
        result.options.insert(it.key(), it.value().toString());
    session->setProperty(requestProperty, QVariant());
    session->setProperty(requestGroupProperty, QVariant());
    session->setProperty(requestNameProperty, QVariant());
    session->setProperty(requestOptionsProperty, QVariant());
    return result;
}

} // namespace SessionQuickSave

class SessionQuickSaveControls final : public QWidget
{
public:
    explicit SessionQuickSaveControls(const SessionQuickSaveContext &context,
                                      QWidget *parent = nullptr)
        : QWidget(parent)
    {
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(0, 0, 0, 0);
        check_ = new QCheckBox(tr("Save session to"), this);
        check_->setObjectName(QStringLiteral("saveSessionCheckBox"));
        groups_ = new QComboBox(this);
        groups_->setObjectName(QStringLiteral("saveSessionGroupComboBox"));
        groups_->addItem(tr("Ungrouped"), QString());

        QStringList groups;
        QSet<QString> seen;
        for (QString group : context.groups) {
            group = group.trimmed();
            if (!group.isEmpty() && !seen.contains(group)) {
                seen.insert(group);
                groups.append(group);
            }
        }
        std::sort(groups.begin(), groups.end(), [](const QString &left, const QString &right) {
            return QString::localeAwareCompare(left, right) < 0;
        });
        for (const QString &group : groups)
            groups_->addItem(group, group);

        groups_->setEnabled(false);
        connect(check_, &QCheckBox::toggled, groups_, &QWidget::setEnabled);
        if (!context.available) {
            check_->setEnabled(false);
            const QString reason = context.error.isEmpty()
                ? tr("Saved connections are unavailable.") : context.error;
            check_->setToolTip(reason);
            groups_->setToolTip(reason);
        }
        row->addWidget(check_);
        row->addWidget(groups_, 1);
    }

    bool requested() const { return check_->isChecked(); }
    QString group() const { return groups_->currentData().toString(); }

private:
    QCheckBox *check_ = nullptr;
    QComboBox *groups_ = nullptr;
};
