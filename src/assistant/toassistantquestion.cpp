// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantquestion.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

toAssistantQuestionDialog::toAssistantQuestionDialog(const QString &agent, const QJsonArray &questions, QWidget *parent)
    : QDialog(parent)
{
    setObjectName("assistantQuestion");
    setWindowTitle(tr("%1 asks you").arg(agent));
    setProperty("assistantGate", true);   // the user's to answer, never the agent's
    QVBoxLayout *layout = new QVBoxLayout(this);
    for (const QJsonValue &value : questions)
    {
        const QJsonObject question = value.toObject();
        Asked asked;
        asked.question = question.value("question").toString();
        const bool several = question.value("multiSelect").toBool();
        QGroupBox *box = new QGroupBox(question.value("header").toString(), this);
        QVBoxLayout *inner = new QVBoxLayout(box);
        QLabel *text = new QLabel(asked.question, box);
        text->setWordWrap(true);
        inner->addWidget(text);
        QButtonGroup *group = several ? nullptr : new QButtonGroup(box);
        const auto choice = [&](const QString &label) -> QAbstractButton *
        {
            QAbstractButton *button = several ? static_cast<QAbstractButton*>(new QCheckBox(label, box))
                                      : static_cast<QAbstractButton*>(new QRadioButton(label, box));
            if (group)
                group->addButton(button);
            connect(button, &QAbstractButton::toggled, this, &toAssistantQuestionDialog::allAnswered);
            inner->addWidget(button);
            return button;
        };
        for (const QJsonValue &each : question.value("options").toArray())
        {
            const QJsonObject option = each.toObject();
            QAbstractButton *button = choice(option.value("label").toString());
            const QString description = option.value("description").toString();
            if (!description.isEmpty())
            {
                button->setToolTip(description);
                QLabel *about = new QLabel(description, box);
                about->setWordWrap(true);
                about->setEnabled(false);   // drawn muted, as a note to the choice above it
                about->setContentsMargins(24, 0, 0, 4);
                inner->addWidget(about);
            }
            asked.choices << button;
        }
        asked.other = choice(tr("Other:"));
        asked.own = new QLineEdit(box);
        asked.own->setPlaceholderText(tr("Your own answer"));
        inner->addWidget(asked.own);
        QAbstractButton *other = asked.other;
        connect(asked.own, &QLineEdit::textEdited, this, [this, other](const QString &text)
        {
            if (!text.isEmpty())
                other->setChecked(true);
            allAnswered();
        });
        layout->addWidget(box);
        m_asked << asked;
    }
    QDialogButtonBox *buttons = new QDialogButtonBox(this);
    m_answer = buttons->addButton(tr("Answer"), QDialogButtonBox::AcceptRole);
    m_answer->setObjectName("assistantQuestionAnswer");
    QPushButton *none = buttons->addButton(tr("Don't Answer"), QDialogButtonBox::RejectRole);
    none->setObjectName("assistantQuestionNone");
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    allAnswered();
}

QString toAssistantQuestionDialog::answerOf(const Asked &asked) const
{
    QStringList chosen;
    for (QAbstractButton *button : asked.choices)
        if (button->isChecked())
            chosen << button->text();
    if (asked.other->isChecked() && !asked.own->text().trimmed().isEmpty())
        chosen << asked.own->text().trimmed();
    return chosen.join(", ");
}

void toAssistantQuestionDialog::allAnswered()
{
    bool all = !m_asked.isEmpty();
    for (const Asked &asked : std::as_const(m_asked))
        all = all && !answerOf(asked).isEmpty();
    if (m_answer)
        m_answer->setEnabled(all);
}

QJsonObject toAssistantQuestionDialog::answers() const
{
    QJsonObject answers;
    if (result() != QDialog::Accepted)
        return answers;
    for (const Asked &asked : m_asked)
        answers.insert(asked.question, answerOf(asked));
    return answers;
}
