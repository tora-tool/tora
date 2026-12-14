// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/toquestion.h"
#include "tools/tosubstitutionask.h"

#include <QtCore/QCoreApplication>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QVBoxLayout>

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("toSubstitutionAsk", text);
    }
}

bool toSubstitutionAsk::values(QWidget *parent, const QList<toSubstitution::Wanted> &wanted, toSubstitution::State &state, QMap<QString, QString> &values)
{
    QDialog dialog(parent);
    dialog.setObjectName("substitutionDialog");
    dialog.setWindowTitle(tr("Substitution Variables"));
    QVBoxLayout *box = new QVBoxLayout(&dialog);

    // a label without a field of its own shows "&" as it is written
    QLabel *intro = new QLabel(tr("The statement holds substitution variables (%1name). What you type replaces "
                                  "the variable in the statement as it is, before the statement is sent.").arg(state.Prefix), &dialog);
    intro->setObjectName("substitutionIntro");
    intro->setTextFormat(Qt::PlainText);
    intro->setWordWrap(true);
    box->addWidget(intro);

    QFormLayout *form = new QFormLayout;
    box->addLayout(form);
    QList<QLineEdit *> edits;
    for (const toSubstitution::Wanted &each : wanted)
    {
        QLineEdit *edit = new QLineEdit(state.Answered.value(each.Name), &dialog);
        edit->setObjectName("substitution_" + each.Name);
        edit->setMinimumWidth(320);
        edit->selectAll();
        if (each.Keep)
            edit->setToolTip(tr("Written %1%1%2: the value stays for this tab until UNDEFINE %2").arg(state.Prefix).arg(each.Name));
        QLabel *label = new QLabel(each.Keep ? tr("%1 (kept)").arg(each.Name) : each.Name, &dialog);
        label->setTextFormat(Qt::PlainText);
        label->setToolTip(edit->toolTip());
        form->addRow(label, edit);
        edits << edit;
    }

    QLabel *hint = new QLabel(tr("Is the %1 part of the text (XML, HTML, a web address)? \"Turn Off Substitution\" runs the statement as it "
                                 "is written and asks no more in this tab, as SET DEFINE OFF does (SET DEFINE ON turns it on again). "
                                 "Preferences, SQL Editor, switches the variables off for every tab.").arg(state.Prefix), &dialog);
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setEnabled(false);
    box->addWidget(hint);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QPushButton *off = buttons->addButton(tr("Turn Off Substitution"), QDialogButtonBox::ActionRole);
    off->setObjectName("substitutionOff");
    off->setAutoDefault(false);
    off->setToolTip(tr("Run the statement as it is written and ask no more in this tab (SET DEFINE OFF)"));
    box->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    const int TurnedOff = QDialog::Accepted + 1;
    QObject::connect(off, &QPushButton::clicked, &dialog, [&dialog, TurnedOff]() { dialog.done(TurnedOff); });
    if (!edits.isEmpty())
        edits.first()->setFocus();

    const int answer = toQuestion::exec(&dialog);
    if (answer == TurnedOff)
    {
        // as SET DEFINE OFF: the text is the statement, here and in what this tab runs next
        state.On = false;
        return true;
    }
    if (answer != QDialog::Accepted)
        return false;
    for (int i = 0; i < wanted.size(); ++i)
    {
        values.insert(wanted.at(i).Name, edits.at(i)->text());
        state.Answered.insert(wanted.at(i).Name, edits.at(i)->text());
    }
    return true;
}

bool toSubstitutionAsk::accept(QWidget *parent, const toSubstitution::Command &command, QString &value)
{
    QDialog dialog(parent);
    dialog.setObjectName("substitutionDialog");
    dialog.setWindowTitle(tr("ACCEPT %1").arg(command.Name));
    QVBoxLayout *box = new QVBoxLayout(&dialog);
    QLabel *prompt = new QLabel(command.Prompt, &dialog);
    prompt->setObjectName("substitutionIntro");
    prompt->setTextFormat(Qt::PlainText);
    prompt->setWordWrap(true);
    box->addWidget(prompt);
    QLineEdit *edit = new QLineEdit(command.Default, &dialog);
    edit->setObjectName("substitution_" + command.Name);
    edit->setMinimumWidth(320);
    if (command.Hide)
        edit->setEchoMode(QLineEdit::Password);
    box->addWidget(edit);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    box->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    edit->setFocus();
    if (toQuestion::exec(&dialog) != QDialog::Accepted)
        return false;
    value = edit->text();
    return true;
}
