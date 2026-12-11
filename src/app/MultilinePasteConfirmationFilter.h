#pragma once

#include <QObject>

#include <functional>

class QEvent;
class QMessageBox;

class MultilinePasteConfirmationFilter final : public QObject
{
public:
    using DisableCallback = std::function<void()>;

    explicit MultilinePasteConfirmationFilter(DisableCallback disableCallback,
                                              QObject *parent = nullptr);

    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    static bool isTerminalPasteConfirmation(const QMessageBox *messageBox);

    DisableCallback disableCallback_;
};
