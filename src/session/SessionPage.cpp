#include "SessionPage.h"

#include <QVariant>
#include <QVBoxLayout>

SessionPage::SessionPage(QWidget *content, const QString &providerId,
                         const QString &providerName, QWidget *parent)
    : QWidget(parent), content_(content), providerId_(providerId), providerName_(providerName)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    if (content_) {
        content_->setParent(this, Qt::Widget);
        content_->setAttribute(Qt::WA_DeleteOnClose, false);
        layout->addWidget(content_.data());
    }
}

QString SessionPage::providerId() const { return providerId_; }
QString SessionPage::providerName() const { return providerName_; }
QWidget *SessionPage::content() const { return content_.data(); }

QString SessionPage::automaticTitle() const
{
    const QString title = content_ ? content_->windowTitle().trimmed() : QString();
    return title.isEmpty() ? providerName_ : title;
}

bool SessionPage::requestClose()
{
    if (property("qaketermCloseLocked").toBool() || closing_) {
        return false;
    }
    if (closed_ || !content_) {
        return true;
    }
    // A close event, not hide(), is the provider's chance to detach or stop
    // owned sessions. Switching tabs and hiding Quake mode must not stop them.
    closing_ = true;
    const bool accepted = content_->close();
    closing_ = false;
    closed_ = accepted;
    return accepted;
}
