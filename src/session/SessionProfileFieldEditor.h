#pragma once

#include "SessionProfileProvider.h"
#include "SessionProfileUiProvider.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QObject>
#include <QRadioButton>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QWidget>
#include <functional>

struct SessionProfileFieldEditor
{
    QWidget *widget = nullptr;
    std::function<QString()> value;
};

inline SessionProfileFieldEditor makeSessionProfileFieldEditor(
    const SessionProfileField &field, const SessionProfileFieldHint &hint,
    const QString &value, QWidget *parent)
{
    using Kind = SessionProfileFieldHint::Kind;
    SessionProfileFieldEditor editor;
    switch (hint.kind) {
    case Kind::CheckBox: {
        auto *check = new QCheckBox(QObject::tr("Enabled"), parent);
        check->setChecked(value.trimmed().compare(QStringLiteral("on"), Qt::CaseInsensitive) == 0);
        editor = {check, [check] {
            return check->isChecked() ? QStringLiteral("on") : QStringLiteral("off");
        }};
        break;
    }
    case Kind::Radio: {
        auto *panel = new QWidget(parent);
        auto *layout = new QVBoxLayout(panel);
        layout->setContentsMargins(0, 0, 0, 0);
        auto *group = new QButtonGroup(panel);
        group->setExclusive(true);
        const auto choices = hint.choices;
        for (int i = 0; i < choices.size(); ++i) {
            auto *radio = new QRadioButton(choices.at(i).label, panel);
            group->addButton(radio, i);
            layout->addWidget(radio);
            if (value.trimmed().compare(choices.at(i).value, Qt::CaseInsensitive) == 0)
                radio->setChecked(true);
        }
        editor = {panel, [group, choices] {
            const int id = group->checkedId();
            return id >= 0 && id < choices.size() ? choices.at(id).value : QString();
        }};
        break;
    }
    case Kind::Integer: {
        auto *spin = new QSpinBox(parent);
        spin->setRange(hint.minimum, hint.maximum);
        bool ok = false;
        const int number = value.toInt(&ok);
        spin->setValue(ok ? number : field.defaultValue.toInt());
        editor = {spin, [spin] { return QString::number(spin->value()); }};
        break;
    }
    case Kind::EditableChoice: {
        auto *combo = new QComboBox(parent);
        combo->setEditable(true);
        combo->setInsertPolicy(QComboBox::NoInsert);
        combo->lineEdit()->setMaxLength(4096);
        combo->lineEdit()->setPlaceholderText(field.placeholder);
        int selected = -1;
        for (const auto &choice : hint.choices) {
            combo->addItem(choice.label, choice.value);
            if (choice.value.compare(value, Qt::CaseInsensitive) == 0)
                selected = combo->count() - 1;
        }
        combo->setCurrentIndex(selected);
        if (selected < 0)
            combo->setEditText(value);
        editor = {combo, [combo] {
            const QString text = combo->currentText().trimmed();
            const int index = combo->findText(text, Qt::MatchExactly);
            return index < 0 ? text : combo->itemData(index).toString();
        }};
        break;
    }
    case Kind::Text: {
        auto *edit = new QLineEdit(value, parent);
        edit->setMaxLength(4096);
        edit->setPlaceholderText(field.placeholder);
        editor = {edit, [edit] { return edit->text().trimmed(); }};
        break;
    }
    }
    editor.widget->setAccessibleName(field.label);
    editor.widget->setToolTip(field.placeholder);
    return editor;
}

inline SessionProfileFieldEditor addSessionProfileFieldEditor(
    QFormLayout *form, const SessionProfileField &field, const SessionProfileFieldHint &hint,
    const QString &value, QWidget *parent, bool markRequired = false)
{
    const auto editor = makeSessionProfileFieldEditor(field, hint, value, parent);
    form->addRow(field.label + (markRequired && field.required
        ? QStringLiteral(" *:") : QStringLiteral(":")), editor.widget);
    if (!hint.helpText.isEmpty()) {
        auto *help = new QLabel(hint.helpText, parent);
        help->setTextFormat(Qt::PlainText);
        help->setWordWrap(true);
        form->addRow(help);
    }
    return editor;
}
