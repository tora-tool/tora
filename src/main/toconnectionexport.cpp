// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "main/toconnectionexport.h"

#include "core/topasswordstore.h"
#include "core/tosavedpasswords.h"
#include "core/utils.h"

#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QSaveFile>
#include <QtCore/QTimer>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

#include <memory>

toConnectionExport::toConnectionExport(const QList<toConnectionOptions> &saved, QWidget *parent)
    : QDialog(parent)
    , Saved(saved)
{
    setObjectName("toConnectionExport");
    setWindowTitle(tr("Export Connections"));
    QVBoxLayout *all = new QVBoxLayout(this);

    QLabel *what = new QLabel(tr("The %n saved connection(s) are written to a file that TOra on another computer can import "
                                 "(Import Connections, \"TOra connections file\").", nullptr, int(saved.size())), this);
    what->setWordWrap(true);
    all->addWidget(what);

    Include = new QCheckBox(tr("Include the &passwords, protected by a primary password"), this);
    Include->setObjectName("includePasswords");
    all->addWidget(Include);

    QFormLayout *form = new QFormLayout;
    First = new QLineEdit(this);
    First->setObjectName("primaryPassword");
    First->setEchoMode(QLineEdit::Password);
    Second = new QLineEdit(this);
    Second->setObjectName("primaryPasswordAgain");
    Second->setEchoMode(QLineEdit::Password);
    form->addRow(tr("P&rimary password:"), First);
    form->addRow(tr("&Again:"), Second);
    all->addLayout(form);

    Note = new QLabel(this);
    Note->setObjectName("note");
    Note->setWordWrap(true);
    all->addWidget(Note);

    Buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    Buttons->button(QDialogButtonBox::Ok)->setText(tr("&Export..."));
    all->addWidget(Buttons);
    connect(Buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(Buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    QString why;
    if (!toSavedPasswords::possible(&why))
    {
        Include->setEnabled(false);
        Include->setToolTip(why);
    }
    connect(Include, &QCheckBox::toggled, this, &toConnectionExport::changed);
    connect(First, &QLineEdit::textChanged, this, &toConnectionExport::changed);
    connect(Second, &QLineEdit::textChanged, this, &toConnectionExport::changed);
    changed();
    resize(480, sizeHint().height());
}

void toConnectionExport::changed()
{
    const bool with = Include->isChecked();
    First->setEnabled(with);
    Second->setEnabled(with);
    bool ready = !Saved.isEmpty();
    if (!Include->isEnabled())
        Note->setText(tr("The file will hold no passwords: %1").arg(Include->toolTip()));
    else if (!with)
        Note->setText(tr("The file will hold no passwords. They have to be typed once on the other computer."));
    else if (First->text().isEmpty())
    {
        Note->setText(tr("The passwords are encrypted with the primary password. TOra does not keep it: "
                         "without it the passwords in the file cannot be read by anyone, you included."));
        ready = false;
    }
    else if (First->text() != Second->text())
    {
        Note->setText(tr("The two do not match yet."));
        ready = false;
    }
    else
        Note->setText(tr("The passwords are read from the keychain now; the system may ask you to allow it."));
    Buttons->button(QDialogButtonBox::Ok)->setEnabled(ready);
}

bool toConnectionExport::run()
{
    if (exec() != QDialog::Accepted)
        return false;
    const QString fileName = TOFileDialog::getSaveFileName(parentWidget(), tr("Export Connections"), "tora-connections.json",
                             tr("TOra connections file (*.json)"));
    if (fileName.isEmpty())
        return false;
    QString said;
    const QString problem = write(fileName, Saved, Include->isChecked() ? First->text() : QString(), &said);
    First->clear();
    Second->clear();
    if (!problem.isEmpty())
    {
        QMessageBox::warning(parentWidget(), tr("Export Connections"), problem);
        return false;
    }
    QMessageBox::information(parentWidget(), tr("Export Connections"), said);
    return true;
}

QList<toConnectionFile::Entry> toConnectionExport::entries(const QList<toConnectionOptions> &saved)
{
    QList<toConnectionFile::Entry> list;
    for (const toConnectionOptions &each : saved)
    {
        toConnectionFile::Entry entry;
        entry.provider = each.provider;
        entry.host = each.host;
        entry.port = each.port;
        entry.database = each.database;
        entry.username = each.username;
        entry.schema = each.schema;
        entry.color = each.color;
        entry.name = each.name;
        entry.options = QStringList(each.options.begin(), each.options.end());
        list << entry;
    }
    return list;
}

QList<toConnectionOptions> toConnectionExport::connections(const QList<toConnectionFile::Entry> &entries)
{
    QList<toConnectionOptions> list;
    for (const toConnectionFile::Entry &entry : entries)
    {
        list << toConnectionOptions(entry.provider, entry.host, entry.database, entry.username, entry.password, entry.schema, entry.color,
                                    entry.port, QSet<QString>(entry.options.begin(), entry.options.end()));
        list.last().name = entry.name;
    }
    return list;
}

void toConnectionExport::withPasswords(const QList<toConnectionFile::Entry> &entries,
                                       const std::function<void(const QList<toConnectionFile::Entry> &, int, const QString &)> &done)
{
    struct State
    {
        QList<toConnectionFile::Entry> entries;
        int next = 0, missing = 0;
        QString problem;
        std::function<void(const QList<toConnectionFile::Entry> &, int, const QString &)> done;
        std::function<void()> step;
    };
    const std::shared_ptr<State> state = std::make_shared<State>();
    state->entries = entries;
    state->done = done;
    // one after the other: a keychain that asks the user asks once at a time
    state->step = [state]()
    {
        if (state->next >= state->entries.size())
        {
            const auto finished = state->done;
            const QList<toConnectionFile::Entry> all = state->entries;
            const int missing = state->missing;
            const QString problem = state->problem;
            state->step = nullptr;   // the state held itself through it
            finished(all, missing, problem);
            return;
        }
        const toConnectionFile::Entry &entry = state->entries.at(state->next);
        toPasswordStore::instance().read(toSavedPasswords::key(entry.provider, entry.username, entry.host, entry.port, entry.database),
                                         [state](const toPasswordStore::Outcome &outcome)
        {
            if (outcome.ok)
                state->entries[state->next].password = outcome.password;
            else
            {
                ++state->missing;
                if (!outcome.missing && state->problem.isEmpty())
                    state->problem = outcome.error;
            }
            ++state->next;
            // the step may be gone only after its own end: a copy runs
            const std::function<void()> step = state->step;
            if (step)
                step();
        });
    };
    const std::function<void()> first = state->step;
    first();
}

QString toConnectionExport::write(const QString &fileName, const QList<toConnectionOptions> &saved, const QString &primaryPassword, QString *said)
{
    QList<toConnectionFile::Entry> list = entries(saved);
    int missing = 0;
    QString problem;
    const bool with = !primaryPassword.isEmpty() && toSavedPasswords::possible();
    if (with)
    {
        // the keychain answers from the event loop, and may ask the user
        struct Wait
        {
            QEventLoop loop;
            bool answered = false;
        };
        const std::shared_ptr<Wait> wait = std::make_shared<Wait>();
        withPasswords(list, [wait, &list, &missing, &problem](const QList<toConnectionFile::Entry> &all, int none, const QString &error)
        {
            if (wait->answered)
                return;   // too late: nobody waits any more
            wait->answered = true;
            list = all;
            missing = none;
            problem = error;
            wait->loop.quit();
        });
        if (!wait->answered)
        {
            QTimer::singleShot(300 * 1000, &wait->loop, &QEventLoop::quit);
            wait->loop.exec();
        }
        if (!wait->answered)
        {
            wait->answered = true;
            return tr("The keychain did not answer. Nothing was written.");
        }
    }
    QString error;
    const QByteArray text = toConnectionFile::write(list, with ? primaryPassword : QString(), &error);
    for (toConnectionFile::Entry &entry : list)
        entry.password.fill(QChar(0));
    if (text.isEmpty())
        return error;
    QSaveFile file(fileName);
    if (!file.open(QIODevice::WriteOnly) || file.write(text) != text.size() || !file.commit())
        return tr("%1 could not be written: %2").arg(fileName, file.errorString());
    if (with)
        QFile::setPermissions(fileName, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (said)
    {
        const int count = int(list.size());
        if (!with)
            *said = tr("%n connection(s) written to %1, without passwords.", nullptr, count).arg(fileName);
        else if (missing == 0)
            *said = tr("%n connection(s) written to %1, with their passwords, encrypted with the primary password.", nullptr, count).arg(fileName);
        else
            *said = tr("%n connection(s) written to %1. %2 of them have no password in the keychain; the others are in the file, "
                       "encrypted with the primary password.", nullptr, count).arg(fileName).arg(missing)
                    + (problem.isEmpty() ? QString() : QString(" ") + tr("The keychain said: %1").arg(problem));
    }
    return QString();
}

QString toConnectionExport::read(const QString &fileName, const std::function<QString(bool)> &ask,
                                 QList<toConnectionOptions> *connectionsRead, QString *said)
{
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly))
        return tr("%1 could not be read: %2").arg(fileName, file.errorString());
    const QByteArray text = file.read(64 * 1024 * 1024);
    QList<toConnectionFile::Entry> list;
    bool has = false;
    const auto refused = [&](toConnectionFile::Read result)
    {
        switch (result)
        {
            case toConnectionFile::Read::NotThisFormat:
                return tr("%1 is not a TOra connections file.").arg(fileName);
            case toConnectionFile::Read::NewerVersion:
                return tr("%1 was written by a later version of TOra than this one.").arg(fileName);
            case toConnectionFile::Read::Changed:
                return tr("%1 was changed or damaged after it was written: its passwords cannot be trusted and nothing was imported.").arg(fileName);
            default:
                return QString();
        }
    };
    toConnectionFile::Read result = toConnectionFile::read(text, &list, &has);
    if (result != toConnectionFile::Read::Ok)
        return refused(result);
    const int count = int(list.size());
    QString why;
    if (!has)
    {
        if (said)
            *said = tr("%n connection(s) in the file; it holds no passwords.", nullptr, count);
    }
    else if (!toSavedPasswords::possible(&why))
    {
        if (said)
            *said = tr("%n connection(s) in the file. Its passwords are not taken: %1", nullptr, count).arg(why);
    }
    else
    {
        bool again = false, opened = false;
        for (;;)
        {
            QString primary = ask ? ask(again) : QString();
            if (primary.isEmpty())
                break;
            result = toConnectionFile::open(text, primary, &list);
            primary.fill(QChar(0));
            if (result == toConnectionFile::Read::Ok)
            {
                opened = true;
                break;
            }
            if (result != toConnectionFile::Read::WrongPassword)
                return refused(result);
            again = true;
        }
        if (said)
            *said = opened ? tr("%n connection(s) in the file, with their passwords.", nullptr, count)
                    : tr("%n connection(s) in the file. Its passwords are left out: no primary password was given.", nullptr, count);
    }
    *connectionsRead = connections(list);
    return QString();
}
