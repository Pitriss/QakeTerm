#pragma once

#include <QPointer>
#include <QString>
#include <QWidget>

// A normal movable tab, not a terminal and not the pinned Settings page.
class SessionPage final : public QWidget
{
public:
    SessionPage(QWidget *content, const QString &providerId,
                const QString &providerName, QWidget *parent = nullptr);
    QString providerId() const;
    QString providerName() const;
    QString automaticTitle() const;
    QWidget *content() const;
    bool requestClose();

private:
    QPointer<QWidget> content_;
    QString providerId_;
    QString providerName_;
    bool closing_ = false;
    bool closed_ = false;
};
