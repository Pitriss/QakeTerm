#pragma once

#include "../config/ShortcutSettings.h"

#include <QDialog>
#include <QHash>

class QLabel;
class QKeySequenceEdit;

class ShortcutSettingsEditor final : public QWidget
{
    Q_OBJECT

public:
    explicit ShortcutSettingsEditor(const QHash<QString, QKeySequence> &sequences,
                                    QWidget *parent = nullptr);
    QHash<QString, QKeySequence> shortcuts() const;
    void setShortcuts(const QHash<QString, QKeySequence> &sequences);
    bool isValid(QString *error = nullptr) const;

signals:
    void validityChanged(bool valid);

private:
    void restoreDefaults();
    void updateValidation();

    QHash<QString, QKeySequenceEdit *> editors_;
    QLabel *validationLabel_ = nullptr;
};

// Retain the standalone dialog API for existing callers and component tests.
class ShortcutSettingsDialog final : public QDialog
{
public:
    explicit ShortcutSettingsDialog(const QHash<QString, QKeySequence> &sequences,
                                    QWidget *parent = nullptr);
    QHash<QString, QKeySequence> shortcuts() const;
    void accept() override;

private:
    ShortcutSettingsEditor *editor_ = nullptr;
};
