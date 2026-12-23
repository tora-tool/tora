
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include <QtWidgets/QMessageBox>
#include "tools/toresultparam.h"
#include "core/toicons.h"

#include "core/utils.h"
#include "core/tosql.h"
#include "editor/tomemoeditor.h"
#include "core/toconnection.h"
#include "core/toraversion.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "tools/toworksheet.h"
#include "widgets/toworkspace.h"

#include <QLabel>
#include <QLineEdit>
#include <QtCore/QRegularExpression>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>
#include <QtGui/QPixmap>
#include <QVBoxLayout>

#include "toresultlong.h"
#include "toresultview.h"

static toSQL SQLParamsMySQL("toResultParam:ListParam",
                            "show variables",
                            "List parameters available in the session",
                            "0400",
                            "QMYSQL");

static toSQL SQLParamsGlobal("toResultParam:ListGlobal",
                             "show global variables",
                             "List parameters available in the database",
                             "0400",
                             "QMYSQL");

// Show session values with units and when changes take effect. Keep change
// markers in columns 2 and 6 because toResultView hides only trailing columns.
static toSQL SQLParamsPg("toResultParam:ListParam",
                         "SELECT s.name AS \"Parameter\",\n"
                         "       current_setting(s.name) AS \"Value\",\n"
                         "       ' ' AS \"Changed\",\n"
                         "       CASE s.context\n"
                         "            WHEN 'user' THEN 'session'\n"
                         "            WHEN 'superuser' THEN 'session (superuser)'\n"
                         "            WHEN 'sighup' THEN 'server reload'\n"
                         "            WHEN 'postmaster' THEN 'server restart'\n"
                         "            WHEN 'backend' THEN 'new sessions'\n"
                         "            WHEN 'superuser-backend' THEN 'new sessions (superuser)'\n"
                         "            WHEN 'internal' THEN 'cannot be changed'\n"
                         "            ELSE s.context END AS \"Takes effect\",\n"
                         "       s.source AS \"Source\",\n"
                         "       CASE WHEN s.pending_restart THEN 'yes' ELSE '' END AS \"Restart pending\",\n"
                         "       s.category AS \"Category\",\n"
                         "       s.short_desc AS \"Description\",\n"
                         "       CASE WHEN s.source = 'default' THEN 'TRUE' ELSE 'FALSE' END AS \" Default\",\n"
                         "       s.context AS \" Context\"\n"
                         "  FROM pg_settings s\n"
                         " ORDER BY s.name",
                         "List parameters available in the session",
                         "1000",
                         "QPSQL");

static toSQL SQLParams("toResultParam:ListParam",
                       "select name \"Parameter\",value \"Value\",' ' \"Changed\",\n"
                       "       description \"Description\", num \" Number\",\n"
                       "       type \" Type\",isdefault \" Default\",\n"
                       "       isses_modifiable \" Sesmod\",issys_modifiable \" Sysmod\"\n"
                       "  from v$parameter order by name",
                       "");

static toSQL SQLHiddenParams("toResultParam:ListHidden",
                             "SELECT KSPPINM \"Parameter\",\n"
                             "       KSPFTCTXVL \"Value\",\n"
                             "       ' ' \"Changed\",\n"
                             "       KSPPDESC \"Description\",\n"
                             "       KSPFTCTXPN \" Num\",\n"
                             "       ksppity \" Type\",\n"
                             "       KSPFTCTXDF \" Default\",\n"
                             "       DECODE(MOD(TRUNC(KSPPIFLG/256),2),0,'FALSE','TRUE') \" Sesmod\",\n"
                             "       DECODE(MOD(TRUNC(KSPPIFLG/65536),8),0,'FALSE','TRUE') \" Sysmod\"\n"
                             "  FROM X$KSPPI x,\n"
                             "       X$KSPPCV2 y\n"
                             " WHERE x.INDX+1=y.KSPFTCTXPN ORDER BY KSPPINM",
                             "List parameters available in the database including hidden parameters");

int toResultParam::defaultColumn()
{
    return connection().providerIs("QPSQL") ? PgDefault : 6;
}

bool toResultParam::canHandle(const toConnection &conn)
{
    return conn.providerIs("Oracle") || conn.providerIs("QMYSQL") || conn.providerIs("QPSQL");
}

toResultParam::toResultParam(QWidget *parent, const char *name)
    : QWidget(parent)
{

    if (name)
        setObjectName(name);

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);
    setLayout(vbox);

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Parameter editor"));
    vbox->addWidget(toolbar);

    Toggle = new QToolButton(toolbar);
    Toggle->setCheckable(true);

    const bool pg = connection().providerIs("QPSQL");
    if (connection().providerIs("Oracle"))
    {
        Toggle->setIcon(toIcons::icon("scansource"));
        connect(Toggle, &QAbstractButton::toggled, this, &toResultParam::showHidden);
        Toggle->setToolTip(
            tr("Display hidden parameters. This will only work if you are "
               "logged in as the sys user."));
    }
    else
    {
        // Two states: the session's parameters, and the database's when switched on
        // one picture at a time, each by its name: a look that draws its own knows which it is
        Toggle->setIcon(toIcons::icon("tocurrent"));
        connect(Toggle, &QAbstractButton::toggled, this, [this](bool global)
        {
            Toggle->setIcon(toIcons::icon(global ? "database" : "tocurrent"));
        });
        connect(Toggle, &QAbstractButton::toggled, this, &toResultParam::showGlobal);
        Toggle->setToolTip(
            tr("Switch between global and session variables to show."));
    }
    // PostgreSQL has one list: the session's values, and when a change takes effect
    if (!pg)
    {
        toolbar->addWidget(Toggle);
        toolbar->addSeparator();
    }
    else
        Toggle->hide(); // a child of the bar that is not in it would lie over its first button

    // the words on the buttons: the icons' own labels ("Save", "Database")
    // said nothing of what these do
    toolbar->addAction(toIcons::icon("filesave"),
                       tr("Generate configuration file"),
                       this,
                       &toResultParam::generateFile)->setIconText(tr("Config file"));

    toolbar->addSeparator();

    if (connection().providerIs("Oracle") || pg)
    {
        toolbar->addAction(toIcons::icon("database"),
                           pg ? tr("Apply changes to the server (ALTER SYSTEM, then a reload)") : tr("Apply changes to system"),
                           this,
                           &toResultParam::applySystem)->setIconText(pg ? tr("To server") : tr("To system"));

        toolbar->addAction(toIcons::icon("tocurrent"),
                           tr("Apply changes to session"),
                           this,
                           &toResultParam::applySession)->setIconText(tr("To session"));
    }
    else
    {
        toolbar->addAction(toIcons::icon("commit"),
                           tr("Apply changes"),
                           this,
                           &toResultParam::applyChanges)->setIconText(tr("Apply"));
    }

    if (connection().providerIs("Oracle") || pg)
    {
        toolbar->addSeparator();

        toolbar->addAction(toIcons::icon("trash"),
                           tr("Drop current changes"),
                           this,
                           &toResultParam::dropChanges)->setIconText(tr("Drop changes"));
    }

    toolbar->addWidget(new Utils::toSpacer());

    Params = new toResultLong(false, false, this);
    vbox->addWidget(Params);
    Params->setSQL(SQLParams);
    Params->setReadAll(true);
    Params->setSelectionMode(toTreeWidget::Single);
    connect(Params, qOverload<>(&toResultView::selectionChanged), this, &toResultParam::changeItem);
    // after each reading: the changes not applied yet are marked again, and
    // the columns fit what they hold (the names were cut to a few letters)
    connect(static_cast<toResultLong*>(Params), &toResultLong::done, this, [this]
    {
        done();
        Params->resizeColumnsToContents();
    });

    Value = new QLineEdit(this);
    Value->setEnabled(false);
    vbox->addWidget(Value);

    refresh();
}

void toResultParam::showHidden(bool hid)
{
    if (hid)
        Params->setSQL(SQLHiddenParams);
    else
        Params->setSQL(SQLParams);
    refresh();
}

void toResultParam::showGlobal(bool glb)
{
    if (glb)
        Params->setSQL(SQLParamsGlobal);
    else
        Params->setSQL(SQLParams);
    refresh();
}

void toResultParam::query(const QString &sql, const toQueryParams &param)
{
    saveChange();
    LastItem = QString();

    Params->refresh();
}

void toResultParam::dropChanges(void)
{
    NewValues.clear();
    // the field held a value that is dropped with the rest
    LastItem = QString();
    LastValue = QString();
    Value->clear();
    Value->setEnabled(false);
    refresh();
}

void toResultParam::done()
{
    for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
    {
        std::map<QString, QString>::iterator i = NewValues.find(item->text(0));
        if (i != NewValues.end())
        {
            item->setText(1, (*i).second);
            item->setText(defaultColumn(), QString::fromLatin1("FALSE"));
            item->setText(2, tr("Changed"));
        }
    }
}

void toResultParam::saveChange()
{
    if (!LastItem.isEmpty() && LastValue != Value->text())
    {
        NewValues[LastItem] = Value->text();
        LastValue = Value->text();
        for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
        {
            if (item->text(0) == LastItem)
            {
                item->setText(1, LastValue);
                item->setText(defaultColumn(), QString::fromLatin1("FALSE"));
                item->setText(2, tr("Changed"));
                break;
            }
        }
    }
}

void toResultParam::generateFile(void)
{
    saveChange();
    QString str = tr("# Generated by TOra version %1\n\n").arg(QString::fromLatin1(TORAVERSION));
    QRegularExpression comma(QString::fromLatin1("\\s*,\\s+"));
    for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
    {
        if (connection().providerIs("QPSQL"))
        {
            // postgresql.conf: what is not the default and may be set there
            if (item->text(PgDefault) == QString::fromLatin1("FALSE") && item->text(PgContext) != QString::fromLatin1("internal"))
                str += item->text(0) + " = '" + QString(item->text(1)).replace("'", "''") + "'\n";
        }
        else if (connection().providerIs("Oracle"))
        {
            if (item->text(6) == QString::fromLatin1("FALSE"))
            {
                str += item->text(0);
                str += QString::fromLatin1(" = ");
                if (item->text(5) == QString::fromLatin1("2"))
                {
                    QStringList lst = item->text(1).split(comma);
                    if (lst.count() > 1)
                        str += QString::fromLatin1("( ");
                    for (int i = 0; i < lst.count(); i++)
                    {
                        if (i > 0)
                            str += QString::fromLatin1(", ");
                        str += QString::fromLatin1("\"") + lst[i] + QString::fromLatin1("\"");
                    }
                    if (lst.count() > 1)
                        str += QString::fromLatin1(" )");
                }
                else
                    str += item->text(1);
                str += QString::fromLatin1("\n");
            }
        }
        else
        {
            if (item == Params->firstChild())
                str += QString::fromLatin1("[mysqld]\n");
            str += item->text(0) + " = '" + item->text(1) + "'\n";
        }
    }
    connect(new toMemoEditor(this, str, 0, 0), &toMemoEditor::changeData,
            this, &toResultParam::changedData);
}

namespace
{
    // A PostgreSQL setting's name as SET takes it: letters, digits, "_" and
    // the "." of a module's own settings. Anything else is not sent.
    bool pgName(const QString &name)
    {
        static const QRegularExpression re(QString::fromLatin1("^[A-Za-z_][A-Za-z0-9_.]*$"));
        return re.match(name).hasMatch();
    }

    // A value as a string: PostgreSQL reads numbers, units and lists from one
    QString pgValue(QString value)
    {
        return QString::fromLatin1("'") + value.replace("'", "''") + QString::fromLatin1("'");
    }
}

void toResultParam::applySession(void)
{
    try
    {
        saveChange();
        QList<QPair<QString, QString>> statements; // parameter, statement
        if (connection().providerIs("QPSQL"))
        {
            // only a setting of context user or superuser changes in a running session
            QStringList notHere;
            for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
            {
                if (item->text(2) != tr("Changed") || !pgName(item->text(0)))
                    continue;
                if (item->text(PgContext) == QString::fromLatin1("user") || item->text(PgContext) == QString::fromLatin1("superuser"))
                    statements << qMakePair(item->text(0), QString::fromLatin1("SET %1 = %2").arg(item->text(0), pgValue(item->text(1))));
                else
                    notHere << item->text(0) + " (" + item->text(3) + ")";
            }
            if (!notHere.isEmpty())
                Utils::toStatusMessage(tr("Not for a running session, so not applied to one: %1. Apply them to the server instead.")
                                       .arg(notHere.join(", ")));
        }
        else
        for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
            if (item->text(2) == tr("Changed") && item->text(7) != QString::fromLatin1("FALSE"))
            {
                QString str = QString::fromLatin1("ALTER SESSION SET ") + item->text(0) + QString::fromLatin1(" = ");
                if (item->text(5) == QString::fromLatin1("2"))
                    str += QString::fromLatin1("'") + item->text(1) + QString::fromLatin1("'");
                else
                    str += item->text(1);
                statements << qMakePair(item->text(0), str);
            }
        for (const QString &done : applyToEditors(statements))
        {
            std::map<QString, QString>::iterator i = NewValues.find(done);
            if (i != NewValues.end())
                NewValues.erase(i);
        }
    }
    TOCATCH
    refresh();
}

QStringList toResultParam::applyToEditors(const QList<QPair<QString, QString>> &statements)
{
    QStringList set;
    if (statements.isEmpty())
        return set;
    QList<toWorksheet*> sheets;
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(tool); sheet && &sheet->connection() == &connection())
            sheets << sheet;
    if (sheets.isEmpty())
    {
        Utils::toStatusMessage(tr("No SQL Editor is open on this connection: open one, then apply the change to its session."));
        return set;
    }
    int applied = 0, busy = 0, inTransaction = 0;
    QStringList failed;
    for (toWorksheet *sheet : std::as_const(sheets))
    {
        // the tab keeps this session from now on (as with Lock connection)
        QSharedPointer<toConnectionSubLoan> loan = sheet->assistantLoan();
        if (!loan || (*loan)->query())
        {
            ++busy;
            continue;
        }
        // PostgreSQL undoes a SET with the transaction it ran in
        if (connection().providerIs("QPSQL") && (*loan)->transactionOpen())
            ++inTransaction;
        bool all = true;
        for (const auto &each : statements)
            try
            {
                loan->execute(each.second);
                if (!set.contains(each.first))
                    set << each.first;
            }
            catch (const QString &error)
            {
                all = false;
                failed << each.second + ": " + error.section('\n', 0, 0);
            }
        if (all)
            ++applied;
    }
    QString said = tr("Applied to the session of %n SQL Editor tab(s) on this connection", nullptr, applied);
    if (busy)
        said += tr("; %n tab(s) running a statement were left out", nullptr, busy);
    if (inTransaction)
        said += tr("; in %n tab(s) a transaction is open: a rollback there undoes the change", nullptr, inTransaction);
    Utils::toStatusMessage(said + ".", false, false);
    if (!failed.isEmpty())
        Utils::toStatusMessage(failed.join("\n"));
    return set;
}

void toResultParam::applySystem(void)
{
    if (connection().providerIs("QPSQL"))
    {
        applyServerPg();
        return;
    }
    try
    {
        saveChange();
        // the statements first: they change the instance for every session,
        // so the user sees them and says yes before any runs
        QList<QPair<QString, QString>> statements; // parameter, statement
        for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
            if (item->text(2) == tr("Changed") && item->text(8) != QString::fromLatin1("FALSE"))
            {
                QString str = QString::fromLatin1("ALTER SYSTEM SET ") + item->text(0) + QString::fromLatin1(" = ");
                if (item->text(5) == QString::fromLatin1("2"))
                    str += QString::fromLatin1("'") + item->text(1) + QString::fromLatin1("'");
                else
                    str += item->text(1);
                statements << qMakePair(item->text(0), str);
            }
        if (statements.isEmpty())
            return;
        QStringList shown;
        for (const auto &each : std::as_const(statements))
            shown << each.second;
        if (QMessageBox::warning(this, tr("Apply changes to system"),
                                 tr("This changes the instance, for every session:\n\n%1\n\nRun it?").arg(shown.join("\n")),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        toConnectionSubLoan conn(connection());
        for (const auto &each : std::as_const(statements))
        {
            try
            {
                conn.execute(each.second);
                std::map<QString, QString>::iterator i = NewValues.find(each.first);
                if (i != NewValues.end())
                    NewValues.erase(i);
            }
            TOCATCH
        }
    }
    TOCATCH
    refresh();
}

// PostgreSQL: ALTER SYSTEM writes postgresql.auto.conf, pg_reload_conf()
// makes the server read it. A setting of context postmaster waits for a
// restart, which TOra does not do: the question says which.
void toResultParam::applyServerPg()
{
    try
    {
        saveChange();
        QList<QPair<QString, QString>> statements; // parameter, statement
        QStringList restart, fixed;
        for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
        {
            if (item->text(2) != tr("Changed") || !pgName(item->text(0)))
                continue;
            if (item->text(PgContext) == QString::fromLatin1("internal"))
            {
                fixed << item->text(0);
                continue;
            }
            statements << qMakePair(item->text(0), QString::fromLatin1("ALTER SYSTEM SET %1 = %2").arg(item->text(0), pgValue(item->text(1))));
            if (item->text(PgContext) == QString::fromLatin1("postmaster"))
                restart << item->text(0);
        }
        if (!fixed.isEmpty())
            Utils::toStatusMessage(tr("Fixed when the server was built or created, so not changed: %1").arg(fixed.join(", ")));
        if (statements.isEmpty())
            return;
        QStringList shown;
        for (const auto &each : std::as_const(statements))
            shown << each.second;
        shown << QString::fromLatin1("SELECT pg_reload_conf()");
        QString question = tr("This changes the server's configuration (postgresql.auto.conf) for every session:\n\n%1")
                           .arg(shown.join("\n"));
        if (!restart.isEmpty())
            question += tr("\n\nThese take effect only when the server restarts: %1").arg(restart.join(", "));
        if (QMessageBox::warning(this, tr("Apply changes to the server"), question + tr("\n\nRun it?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return;
        toConnectionSubLoan conn(connection());
        bool any = false;
        for (const auto &each : std::as_const(statements))
        {
            try
            {
                conn.execute(each.second);
                any = true;
                std::map<QString, QString>::iterator i = NewValues.find(each.first);
                if (i != NewValues.end())
                    NewValues.erase(i);
            }
            TOCATCH
        }
        if (any)
        {
            conn.execute(QString::fromLatin1("SELECT pg_reload_conf()"));
            Utils::toStatusMessage(restart.isEmpty() ? tr("The server read its configuration again.")
                                   : tr("The server read its configuration again; a restart is needed for: %1").arg(restart.join(", ")),
                                   false, false);
        }
    }
    TOCATCH
    refresh();
}

// MySQL SET SESSION targets this connection's editor sessions (applyToEditors).
// Confirm SET GLOBAL before changing server settings.
void toResultParam::applyChanges(void)
{
    try
    {
        saveChange();
        const bool global = Toggle->isChecked();
        QList<QPair<QString, QString>> statements; // variable, statement
        static const QRegularExpression numeric(QString::fromLatin1("^-?[0-9]+(\\.[0-9]+)?$"));
        static const QRegularExpression name(QString::fromLatin1("^[A-Za-z0-9_.]+$"));
        for (toTreeWidgetItem *item = Params->firstChild(); item; item = item->nextSibling())
        {
            if (item->text(2) != tr("Changed") || !name.match(item->text(0)).hasMatch())
                continue;
            // a number as a number: MySQL refuses '200' for an integer variable
            QString value = item->text(1);
            if (!numeric.match(value).hasMatch())
                value = QString::fromLatin1("'") + value.replace("\\", "\\\\").replace("'", "''") + QString::fromLatin1("'");
            statements << qMakePair(item->text(0), QString::fromLatin1(global ? "SET GLOBAL %1 = %2" : "SET SESSION %1 = %2")
                                                   .arg(item->text(0), value));
        }
        if (statements.isEmpty())
            return;
        if (global)
        {
            QStringList shown;
            for (const auto &each : std::as_const(statements))
                shown << each.second;
            if (QMessageBox::warning(this, tr("Apply changes to the server"),
                                     tr("This changes the server, for every session that starts from now on, "
                                        "until it restarts:\n\n%1\n\nRun it?").arg(shown.join("\n")),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                return;
        }
        toConnection &conn = connection();
        QStringList set;
        if (global)
            for (const auto &each : std::as_const(statements))
                try
                {
                    toConnectionSubLoan loan(conn);
                    loan.execute(each.second);
                    set << each.first;
                }
                TOCATCH
        else
            set = applyToEditors(statements);
        for (const QString &done : std::as_const(set))
        {
            std::map<QString, QString>::iterator i = NewValues.find(done);
            if (i != NewValues.end())
                NewValues.erase(i);
        }
    }
    TOCATCH
    refresh();
}

void toResultParam::changeItem(void)
{
    saveChange();

    toTreeWidgetItem *item = Params->selectedItem();
    if (item)
    {
        LastItem = item->text(0);
        LastValue = item->text(1);
        Value->setText(LastValue);
        Value->setEnabled(true);
    }
    else
    {
        LastItem = QString();
        Value->setEnabled(false);
    }
}

void toResultParam::changedData(int, int, const QString &data)
{
    QString file = Utils::toSaveFilename(QString(), connection().providerIs("Oracle") ? "*.pfile" : "*.conf", this);
    if (!file.isEmpty())
        Utils::toWriteFile(file, data);
}
