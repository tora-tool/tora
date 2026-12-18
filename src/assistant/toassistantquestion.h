// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QDialog>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>

class QAbstractButton;
class QLineEdit;
class QPushButton;

// The agent's questions to the user (Claude Code's AskUserQuestion): each
// with its choices, one or several, and an answer of the user's own words.
// The user answers; the agent never can (assistantGate).
class toAssistantQuestionDialog : public QDialog
{
        Q_OBJECT

    public:
        /** @param questions each {question, header, options: [{label, description}], multiSelect} */
        toAssistantQuestionDialog(const QString &agent, const QJsonArray &questions, QWidget *parent = nullptr);

        /** Each question's text to its answer: the chosen labels, joined by
         *  ", " when several, or the user's own words. Empty until Answer. */
        QJsonObject answers() const;

    private:
        struct Asked
        {
            QString question;
            QList<QAbstractButton*> choices;
            QAbstractButton *other = nullptr;
            QLineEdit *own = nullptr;
        };
        QString answerOf(const Asked &asked) const;
        void allAnswered();

        QList<Asked> m_asked;
        QPushButton *m_answer = nullptr;
};
