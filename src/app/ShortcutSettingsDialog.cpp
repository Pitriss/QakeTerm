#include "ShortcutSettingsDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

ShortcutSettingsDialog::ShortcutSettingsDialog(
    const QHash<QString, QKeySequence> &sequences, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(tr("Keyboard shortcuts"));
    resize(560, 480);

    auto *layout = new QVBoxLayout(this);
    auto *description = new QLabel(
        tr("Application shortcuts take precedence over terminal input "
           "while this window is active."), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto *form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    for (const ShortcutDefinition &definition : ShortcutSettings::definitions()) {
        auto *row = new QWidget(this);
        auto *rowLayout = new QHBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 0);

        auto *editor = new QKeySequenceEdit(row);
        editor->setObjectName(QStringLiteral("shortcutEditor_%1").arg(definition.id));
        editor->setKeySequence(sequences.value(definition.id, definition.defaultSequence));
        auto *clearButton = new QPushButton(tr("Clear"), row);
        clearButton->setObjectName(QStringLiteral("shortcutClear_%1").arg(definition.id));
        clearButton->setToolTip(tr("Remove this shortcut"));
        rowLayout->addWidget(editor, 1);
        rowLayout->addWidget(clearButton);
        form->addRow(definition.label, row);
        editors_.insert(definition.id, editor);

        connect(editor, &QKeySequenceEdit::keySequenceChanged,
                this, [this] { updateValidation(); });
        connect(clearButton, &QPushButton::clicked, this, [this, editor] {
            editor->setKeySequence(QKeySequence());
        });
    }

    layout->addLayout(form);

    validationLabel_ = new QLabel(this);
    validationLabel_->setObjectName(QStringLiteral("shortcutValidationMessage"));
    validationLabel_->setWordWrap(true);
    layout->addWidget(validationLabel_);

    auto *bottomLayout = new QHBoxLayout;
    auto *restoreButton = new QPushButton(tr("Restore defaults"), this);
    restoreButton->setObjectName(QStringLiteral("restoreDefaultShortcutsButton"));
    bottomLayout->addWidget(restoreButton);
    bottomLayout->addStretch(1);
    layout->addLayout(bottomLayout);
    connect(restoreButton, &QPushButton::clicked,
            this, &ShortcutSettingsDialog::restoreDefaults);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel,
                                         Qt::Horizontal, this);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &ShortcutSettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ShortcutSettingsDialog::reject);

    updateValidation();
}

QHash<QString, QKeySequence> ShortcutSettingsDialog::shortcuts() const
{
    QHash<QString, QKeySequence> result;
    for (auto it = editors_.cbegin(); it != editors_.cend(); ++it) {
        result.insert(it.key(), it.value()->keySequence());
    }
    return result;
}

void ShortcutSettingsDialog::accept()
{
    QString error;
    if (!ShortcutSettings::validate(shortcuts(), &error)) {
        validationLabel_->setText(error);
        return;
    }
    QDialog::accept();
}

void ShortcutSettingsDialog::restoreDefaults()
{
    const QHash<QString, QKeySequence> defaults = ShortcutSettings::defaults();
    for (auto it = editors_.begin(); it != editors_.end(); ++it) {
        it.value()->setKeySequence(defaults.value(it.key()));
    }
    updateValidation();
}

void ShortcutSettingsDialog::updateValidation()
{
    QString error;
    const bool valid = ShortcutSettings::validate(shortcuts(), &error);
    validationLabel_->setText(error);
    if (auto *buttons = findChild<QDialogButtonBox *>()) {
        if (QPushButton *okButton = buttons->button(QDialogButtonBox::Ok)) {
            okButton->setEnabled(valid);
        }
    }
}
