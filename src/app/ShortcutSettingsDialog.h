#pragma once

#include "../config/ShortcutSettings.h"

#include <QDialog>
#include <QHash>

class QLabel;
class QKeySequenceEdit;

class ShortcutSettingsDialog final : public QDialog
{
public:
    explicit ShortcutSettingsDialog(const QHash<QString, QKeySequence> &sequences,
                                    QWidget *parent = nullptr);

    QHash<QString, QKeySequence> shortcuts() const;
    void accept() override;

private:
    void restoreDefaults();
    void updateValidation();

    QHash<QString, QKeySequenceEdit *> editors_;
    QLabel *validationLabel_ = nullptr;
};
