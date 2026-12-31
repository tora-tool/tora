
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

#include "core/toquery.h"
#include "widgets/totoolwidget.h"
#include "core/toglobalevent.h"
#include "result/todatafilter.h"
#include "core/tometadata.h"
#include "result/toresulttabledata.h"
#include "core/toicons.h"
#include "core/utils.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "widgets/toresultmodeledit.h"
#include "core/toconnectiontraits.h"
#include "core/tosqlliteral.h"
#include "core/torowsmessage.h"
#include "widgets/toscintilla.h"
#include "ui_toresultcontentfilterui.h"

#include <QToolBar>
#include <QToolButton>
#include <QMenu>
#include <QCheckBox>
#include <QGridLayout>
#include <QSettings>
#include <QAction>
#include <QVBoxLayout>
#include <QMessageBox>
#include <QtCore/QSet>
#include <exception>
#include <mutex>
#include <QEventLoop>
#include <QPointer>
#include <QScopeGuard>
#include <QRegularExpression>
#include <thread>
#include <QtGui/QCloseEvent>
#include <QtGui/QGuiApplication>

#include "result/toresultdatasingle.h"
#include "result/toresultrecord.h"
#include <QProgressBar>
#include "core/toeventquery.h"

#include <QTimer>
#include <QApplication>
#include <QtCore/QCoreApplication>
#include <QSet>
#include "tools/toresulttableviewedit.h"

// A table the database gives no ROWID for (ORA-01445, ORA-01446: what the
// cache calls a table is a view over a join): the rows are read again
// without it, instead of an error and an empty tab. Without ROWID the rows
// can be looked at and not changed.
namespace
{
    QSet<toResultTableData*> &dataTabs()
    {
        static QSet<toResultTableData*> tabs;
        return tabs;
    }
}

// The hidden key of a posted added row is cleared until the rows are read
// again: it would otherwise be the key of the row a copy was made from.
bool toResultTableData::hasRowKey(const toQueryAbstr::Row &row) const
{
    for (int i = 1; i <= Model->getPriKeys().size() && i < row.size(); ++i)
        if (row[i].isNull())
            return false;
    return true;
}

// A row is changed and deleted by the values of its key as they were read. A
// key the driver gave rounded names another row, or none: thrown, so that
// the post goes back to its savepoint and keeps the change.
void toResultTableData::keyIsExact() const
{
    QStringList rounded, doubted;
    keyDoubts(doubted, rounded);
    if (!doubted.isEmpty())
        throw tr("The key of this table does not tell this row from every other as TOra reads it (%1). Nothing was posted, the change is "
                 "still there. Change or delete the row with a statement in the SQL Editor.").arg(doubted.join(QStringLiteral("; ")));
    if (!rounded.isEmpty())
        throw tr("The key of this table holds a time with more digits of a second than TOra is given (%1): a row cannot be told from one "
                 "that differs in those digits only. Nothing was posted, the change is still there. Change or delete the row with a "
                 "statement in the SQL Editor.").arg(rounded.join(QStringLiteral(", ")));
}

// The parts of the key that TOra does not read exactly: by their type, and as the driver gave them
void toResultTableData::keyDoubts(QStringList &doubted, QStringList &rounded) const
{
    if (!Model)
        return;
    const QList<QString> &keys = Model->getPriKeys();
    for (int i = 1; i <= keys.size(); ++i)
    {
        const QString name = Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
        // by its type, as the dictionary has it
        if (const QString why = KeyDoubt.value(keys.at(i - 1).toLower()); !why.isEmpty())
            doubted << name + QStringLiteral(": ") + why;
        else if (Model->headers().value(i).rounded)
            rounded << name;
    }
}

namespace
{
    struct PostAbandoned {};

    // Set for as long as a Post runs, whichever way it ends
    struct Flagged
    {
        bool &Flag;
        explicit Flagged(bool &flag) : Flag(flag) { Flag = true; }
        ~Flagged() { Flag = false; }
    };

    // A text as the statement names it. The Oracle connection takes every
    // carriage return out of a statement's text, so one that belongs to the
    // value is written as CHR(13).
    // MySQL writes a text by the mode of the session that reads it.
    QString textLiteral(toConnectionSubLoan &conn, QString const &text)
    {
        toConnection const &connection = conn.ParentConnection;
        if (text.contains(QLatin1Char('\r')) && connection.providerIs("Oracle"))
            return toSqlLiteral::text(toSqlLiteral::Oracle, text);
        if (connection.providerIs("QMYSQL"))
            return toSqlLiteral::text(toSqlLiteral::MySql, text, conn->textModes());
        return connection.getTraits().quoteVarchar(text);
    }

    // A value of a row as the statement names it. Bytes (the key of a
    // VARBINARY or bytea column, as the Qt drivers give it) are written as
    // bytes: read as a text they lose a byte-order mark and every byte that
    // is no text, and two different keys then name the same row.
    toSqlLiteral::Dialect literalDialect(toConnection const &connection)
    {
        return connection.providerIs("QMYSQL") ? toSqlLiteral::MySql
               : connection.providerIs("QPSQL") ? toSqlLiteral::PostgreSql
               : connection.providerIs("Oracle") ? toSqlLiteral::Oracle : toSqlLiteral::Other;
    }

    QString rowLiteral(toConnectionSubLoan &conn, toQValue const &value)
    {
        if (value.isBinary())
            return toSqlLiteral::binary(literalDialect(conn.ParentConnection), value.toByteArray());
        return textLiteral(conn, value.editData());
    }
}

// The declared type of a column of the table, as the dictionary has it. Read
// in the Post's own session, once for a Post, and only where a type reads a
// text as something else than it shows (toSqlLiteral::typed). Thrown: the
// types could not be read, and nothing is sent that might be stored as
// another value.
QString toResultTableData::declaredType(toConnectionSubLoan &conn, const QString &column)
{
    if (!toSqlLiteral::readsByType(literalDialect(conn.ParentConnection), false))
        return QString();
    if (!DeclaredRead)
    {
        const QString sql = QString("SELECT column_name, column_type FROM information_schema.columns WHERE table_schema = %1 AND table_name = %2")
                            .arg(textLiteral(conn, Owner), textLiteral(conn, Table));
        auto types = std::make_shared<QHash<QString, QString>>();
        postStep([sql, types](toConnectionSubLoan &loan)
        {
            toQuery own(loan, sql, toQueryParams());
            while (!own.eof())
            {
                const QString name = (QString)own.readValue();
                types->insert(name.toLower(), (QString)own.readValue());
            }
            return 0u;
        }, Step::Read);
        if (types->isEmpty())
            throw tr("The types of the columns of %1.%2 could not be read: nothing was posted").arg(Owner, Table);
        Declared = *types;
        DeclaredRead = true;
    }
    return Declared.value(column.toLower());
}

// A value of the row for the column at this place of the grid, as the
// statement names it
QString toResultTableData::typedLiteral(toConnectionSubLoan &conn, int column, toQValue const &value, toSqlLiteral::Use use)
{
    const QString literal = rowLiteral(conn, value);
    if (value.isBinary())
        return literal;
    return toSqlLiteral::typed(literalDialect(conn.ParentConnection), declaredType(conn, Model->headerData(column, Qt::Horizontal, Qt::DisplayRole).toString()),
                               literal, use, false, value.isNull() ? QString() : value.editData());
}

void toResultTableData::watchRowKeys(toResultTableData *tab)
{
    dataTabs() << tab;
    connect(tab, &QObject::destroyed, tab, [tab]() { dataTabs().remove(tab); });
    static bool watching = false;
    if (watching)
        return;
    watching = true;
    toEventQuery::setErrorFilter([](toEventQuery &query, const QString &message)
    {
        const bool address = message.contains("ORA-01445") || message.contains("ORA-01446")
                             || (message.contains("ORA-00904") && message.contains("\"ROWID\""));
        if (!address)
            return false;
        // A statement may report its error twice. What was taken care of is
        // kept per connection: another connection may run the same text.
        toConnection &conn = const_cast<toConnection&>(query.connection());
        QStringList taken = conn.property("toRowKeysTaken").toStringList();
        if (taken.contains(query.sql()))
            return true;
        for (toResultTableData *tab : std::as_const(dataTabs()))
        {
            if (tab->SQL.isEmpty() || tab->SQL != query.sql() || !tab->SQL.contains("ROWID") || &tab->connection() != &conn)
                continue;
            QVariantMap refused = conn.property("toRowKeysRefused").toMap();
            const QString name = tab->Owner + "." + tab->Table;
            if (refused.value(name).toBool())
                return false;   // asked without it already: the error is another one
            refused[name] = true;
            conn.setProperty("toRowKeysRefused", refused);
            taken << query.sql();
            conn.setProperty("toRowKeysTaken", taken);
            QTimer::singleShot(0, tab, [tab]()
            {
                tab->reload();
                Utils::toStatusMessage(tr("%1.%2 gives no ROWID: its rows can be looked at, not changed").arg(tab->Owner, tab->Table), false, false);
            });
            return true;
        }
        return false;
    });
}

static void fitBar(QWidget *tab);

toResultTableData::toResultTableData(QWidget *parent, const char *name, toWFlags f)
    : QWidget(parent, f)
    , Model(NULL)
    , Waiting(false)
    , Forced(false)
    , AllFilter(false)
{
    setupUi(this);
    Logging->setHidden(true);
    ProgressBar->setHidden(true);
    watchRowKeys(this);

    // The single record view (docs/RECORD-VIEW.md) takes the form's place
    RecordPane = new QWidget(this);
    {
        QVBoxLayout *lines = new QVBoxLayout(RecordPane);
        lines->setContentsMargins(0, 0, 0, 0);
        lines->setSpacing(0);
        Position = new QProgressBar(RecordPane);
        Position->setObjectName("singleRecordPosition");
        lines->addWidget(Position);
        Record = new toResultRecord(RecordPane);
        lines->addWidget(Record);
    }
    Record->attach(Edit);
    if (QBoxLayout *box = qobject_cast<QBoxLayout*>(layout()))
        box->insertWidget(box->indexOf(Form), RecordPane, 1);
    RecordPane->setVisible(false);
    connect(Record, &toResultRecord::rowGone, this, [this]()
    {
        if (singleAct->isChecked())
            showRecord();
    });
    connect(Record, &toResultRecord::moved, this, &toResultTableData::showPosition);
    // the Delete key there: the row shown, asked as the grid asks
    connect(Record, &toResultRecord::deleteAsked, this, [this]()
    {
        endEdit();
        selectShown();
        Edit->deleteAsked();
    });

    connect(Edit,
            &toResultTableViewEdit::firstResult,
            this,
            &toResultTableData::updateForm);
    connect(Edit, &toResultTableViewEdit::firstResult, this, &toResultTableData::applyReadOnly);
    // in the tab's session, and what is typed is asked about
    Edit->setOwnerRefresh([this]() { refreshWarn(); });

    connect(Edit, &toResultTableView::modelChanged, this, &toResultTableData::setModel);

    singleRecordForm(false);

    // The toolbar in the order of Toad's Data tab: filter, record view,
    // export, stop; moving; changing; then the switches.
    filterAct = new QAction(toIcons::icon("filter"), tr("Sort and filter..."), this);
    filterAct->setIconText(tr("Filter"));
    filterAct->setToolTip(tr("Sort and filter the rows of this table"));
    filterAct->setCheckable(true);
    connect(filterAct, &QAction::triggered, this, &toResultTableData::changeFilter);

    removeAct = new QAction(toIcons::icon("nofilter"), tr("Remove the filter"), this);
    connect(removeAct, &QAction::triggered, this, &toResultTableData::removeFilter);

    QToolButton *filterButton = new QToolButton(toolbar);
    filterButton->setDefaultAction(filterAct);
    filterButton->setPopupMode(QToolButton::MenuButtonPopup);
    QMenu *filterMenu = new QMenu(filterButton);
    filterMenu->addAction(filterAct);
    filterMenu->addAction(removeAct);
    filterButton->setMenu(filterMenu);
    // below them the filters kept under a name for this table
    connect(filterMenu, &QMenu::aboutToShow, this, [this, filterMenu]()
    {
        const QList<QAction*> all = filterMenu->actions();
        for (QAction *action : all)
            if (action != filterAct && action != removeAct)
            {
                filterMenu->removeAction(action);
                action->deleteLater();
            }
        const QString table = Owner + "." + Table;
        const QStringList names = toDataFilterDialog::savedNames(table);
        if (!names.isEmpty())
            filterMenu->addSeparator();
        for (const QString &name : names)
        {
            QAction *action = filterMenu->addAction(QString(name).replace('&', "&&"));
            connect(action, &QAction::triggered, this, [this, table, name]()
            {
                QString where, orderBy;
                if (!toDataFilterDialog::saved(table, name, where, orderBy) || !maybeSave())
                    return;
                AllFilter = false;
                FilterName = filterName();
                Criteria[FilterName] = where;
                Order[FilterName] = orderBy;
                filterAct->setChecked(true);
                reload();
            });
        }
    });
    toolbar->addWidget(filterButton);

    singleAct = toolbar->addAction(
                    toIcons::icon("single"),
                    tr("Single record view: one row as a form"));
    singleAct->setCheckable(true);
    connect(singleAct, &QAction::toggled, this, &toResultTableData::singleRecordForm);

    exportAct = toolbar->addAction(
                    toIcons::icon("filesave"),
                    tr("Export the rows to a file"));
    exportAct->setIconText(tr("Export"));
    connect(exportAct, &QAction::triggered, this, [this]() { Edit->editSave(false); });

    stopAct = toolbar->addAction(
                  toIcons::icon("stop"),
                  tr("Stop reading rows"));
    connect(stopAct, &QAction::triggered, Edit, &toResultTableView::slotStop);

    toolbar->addSeparator();

    firstAct = toolbar->addAction(
                   toIcons::icon("rewind"),
                   tr("Go to first row"));

    previousAct = toolbar->addAction(
                      toIcons::icon("previous"),
                      tr("Go to previous row"));

    nextAct = toolbar->addAction(
                  toIcons::icon("next"),
                  tr("Go to next row"));

    lastAct = toolbar->addAction(
                  toIcons::icon("forward"),
                  tr("Go to last row"));

    toolbar->addSeparator();

    addAct = toolbar->addAction(
                 toIcons::icon("addrecord"),
                 tr("Add a new record"));
    connect(addAct, &QAction::triggered, this, &toResultTableData::newRecord);

    deleteAct = toolbar->addAction(
                    toIcons::icon("minus"),
                    tr("Delete current record from table"));
    connect(deleteAct, &QAction::triggered, this, [this]()
    {
        endEdit();
        if (singleAct->isChecked())
            selectShown();
    });
    connect(deleteAct, &QAction::triggered, Edit, &toResultTableViewEdit::deleteRecord);
    // a deleted row is posted at once, as in Toad: it is gone from the grid, and a rollback brings it back
    connect(deleteAct, &QAction::triggered, this, &toResultTableData::save, Qt::QueuedConnection);

    duplicateAct = toolbar->addAction(
                       toIcons::icon("duplicaterecord"),
                       tr("Duplicate an existing record"));
    connect(duplicateAct, &QAction::triggered, this, &toResultTableData::duplicateRecord);

    // TOra writes the changes in a session of their own and commits them
    // there: there is no posting without a commit, so no Commit and
    // Rollback buttons as in Toad.
    // As in Toad: Post writes the edited rows in this tab's session, where
    // nobody else sees them; Commit makes them last, Rollback takes them
    // back. Leaving a row that was edited posts it.
    saveAct = toolbar->addAction(
                  toIcons::icon("saverecord"),
                  tr("Post: write the edited rows to the table. They are yours alone until you commit"));
    saveAct->setIconText(tr("Post"));
    saveAct->setProperty("barLabel", true);
    connect(saveAct, &QAction::triggered, this, &toResultTableData::save);
    saveAct->setDisabled(true);

    discardAct = toolbar->addAction(
                     toIcons::icon("canceledit"),
                     tr("Cancel edit: put back what is edited and not posted yet"));
    discardAct->setIconText(tr("Cancel edit"));
    discardAct->setProperty("barLabel", true);
    connect(discardAct, &QAction::triggered, this, [this] { cancelEdit(); });
    discardAct->setDisabled(true);

    commitAct = toolbar->addAction(
                    toIcons::icon("commit"),
                    tr("Commit the rows posted here"));
    commitAct->setIconText(tr("Commit"));
    commitAct->setProperty("barLabel", true);
    connect(commitAct, &QAction::triggered, this, &toResultTableData::commitPosted);
    commitAct->setDisabled(true);

    rollbackAct = toolbar->addAction(
                      toIcons::icon("rollback"),
                      tr("Roll back the rows posted here and read the table again"));
    rollbackAct->setIconText(tr("Rollback"));
    rollbackAct->setProperty("barLabel", true);
    connect(rollbackAct, &QAction::triggered, this, &toResultTableData::rollbackPosted);
    rollbackAct->setDisabled(true);

    refreshAct = toolbar->addAction(
                     toIcons::icon("refresh"),
                     tr("Refresh data"));
    connect(refreshAct, &QAction::triggered, this, &toResultTableData::refreshWarn);

    sumAct = toolbar->addAction(QString::fromUtf8("\xce\xa3"));
    sumAct->setToolTip(tr("Calculate the selected cells: count, sum, average, smallest, largest"));
    // a letter, not a picture: named, so that a look can set it as large as the pictures beside it
    if (QWidget *button = toolbar->widgetForAction(sumAct))
        button->setObjectName("dataSum");
    connect(sumAct, &QAction::triggered, Edit, &toResultTableView::calculateSelected);

    toolbar->addSeparator();

    // The switches, in one row. They are kept for the next table and the next start.
    QWidget *switches = new QWidget(toolbar);
    QGridLayout *grid = new QGridLayout(switches);
    grid->setContentsMargins(6, 0, 0, 0);
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(0);
    sortByKey = new QCheckBox(tr("Sort by PK"), switches);
    sortByKey->setToolTip(tr("Order the rows by the primary key, unless the filter says how to sort"));
    sortDescending = new QCheckBox(tr("Desc"), switches);
    sortDescending->setToolTip(tr("The primary key downwards: the newest rows first, as a rule"));
    readOnly = new QCheckBox(tr("Read Only"), switches);
    readOnly->setToolTip(tr("Look only: no cell can be changed, no row added or deleted"));
    autoRefresh = new QCheckBox(tr("Auto Refresh"), switches);
    autoRefresh->setToolTip(tr("Read the rows as soon as a table is chosen. Switched off, they are read on Refresh only"));
    // Before a row is changed or deleted it is compared with what the grid
    // read of it, so that an edit of a row someone else changed meanwhile is
    // refused. Switched off, the row is found by its key and not compared.
    changeMark = new QCheckBox(tr("Check Changes"), switches);
    changeMark->setObjectName("dataChangeMark");
    changeMark->setToolTip(tr("Refuse to change or delete a row that someone else changed since it was read: the row is compared with what the grid shows.\n"
                              "Switched off, a row is found by its key alone. Long values (LOBs) and bytes are never compared."));
    grid->addWidget(sortByKey, 0, 0);
    grid->addWidget(sortDescending, 0, 1);
    grid->addWidget(readOnly, 0, 2);
    grid->addWidget(autoRefresh, 0, 3);
    grid->addWidget(changeMark, 0, 4);
    toolbar->addWidget(switches);

    {
        QSettings settings;
        settings.beginGroup("DataTab");
        sortByKey->setChecked(settings.value("SortByKey", false).toBool());
        sortDescending->setChecked(settings.value("Descending", false).toBool());
        readOnly->setChecked(settings.value("ReadOnly", false).toBool());
        autoRefresh->setChecked(settings.value("AutoRefresh", true).toBool());
        changeMark->setChecked(settings.value("ChangeMark", true).toBool());
    }
    sortDescending->setEnabled(sortByKey->isChecked());
    EditTriggers = Edit->editTriggers();
    applyReadOnly();

    auto keep = [](const char *key, bool value)
    {
        QSettings settings;
        settings.beginGroup("DataTab");
        settings.setValue(key, value);
    };
    connect(sortByKey, &QCheckBox::toggled, this, [this, keep](bool on)
    {
        keep("SortByKey", on);
        sortDescending->setEnabled(on);
        if (maybeSave())
            reload();
    });
    connect(sortDescending, &QCheckBox::toggled, this, [this, keep](bool on)
    {
        keep("Descending", on);
        if (maybeSave())
            reload();
    });
    connect(readOnly, &QCheckBox::toggled, this, [this, keep](bool on)
    {
        // What was typed before the tick is posted now, as when the row is
        // left: under Read Only nothing waits. If that fails the box stays
        // as it was, with the row to be seen to.
        if (on && !maybeSave())
        {
            const QSignalBlocker quiet(readOnly);
            readOnly->setChecked(false);
            return;
        }
        keep("ReadOnly", on);
        applyReadOnly();
    });
    connect(changeMark, &QCheckBox::toggled, this, [keep](bool on) { keep("ChangeMark", on); });
    connect(autoRefresh, &QCheckBox::toggled, this, [this, keep](bool on)
    {
        keep("AutoRefresh", on);
        if (on && Waiting)
            reload();
    });

    connect(toolbar,
            &QToolBar::actionTriggered,
            this,
            &toResultTableData::navigate);
}


void toResultTableData::query(const QString &, toQueryParams const& params)
{
    if (PostRuns)
        return;
    if (!maybeSave())
        return;

    if (params.size() == 2)
    {
        toQueryParams::const_iterator par = params.begin();
        Owner = (QString)*par;
        par++;
        Table = (QString)*par;
    }

    /* Always check, if either is empty, query will fail */
    if (Owner.isEmpty() || Table.isEmpty())
    {
        Edit->clearData();
        return;
    }

    FilterName = filterName();
    bool filter = AllFilter || Criteria.contains(FilterName);
    filterAct->setChecked(filter);

    // The filter dialog wants the columns: ask now, so that they are there when it opens.
    {
        QStringList columns, types;
        toMetadata &metadata = toMetadata::of(connection());
        metadata.columns(Owner, Table, columns);
        metadata.columnTypes(Owner, Table, types);
    }

    // Without Auto Refresh the rows are read when asked for, not when a table is chosen.
    Waiting = !autoRefresh->isChecked() && !Forced;
    if (Waiting)
    {
        Edit->clearData();
        Utils::toStatusMessage(tr("Auto Refresh is off: Refresh reads the rows of %1.%2").arg(Owner, Table), false, false);
        return;
    }

    toConnection &conn = connection();
    QList<QString> priKeys;
    try
    {
        const toCache::ObjectRef named(Owner, Table, Owner);
        priKeys = conn.getTraits().primaryKeys(conn, named);
        KeyDoubt = priKeys.isEmpty() ? QMap<QString, QString>() : conn.getTraits().inexactKeys(conn, named);
    }
    catch (const QString &problem)
    {
        // (a session the server has closed: the next try gets another)
        Edit->clearData();
        Utils::toStatusMessage(problem);
        return;
    }
    SQL = "SELECT ";
    for (const QString &c : std::as_const(priKeys))
    {
        // quoted where it has to be: a key column named "order" broke the statement
        SQL += conn.getTraits().quoteExact(c) + ",";
    }
    SQL = SQL + " t.* FROM %1.%2 t ";
    SQL = SQL.arg(conn.getTraits().quoteExact(Owner), conn.getTraits().quoteExact(Table));

    bool where = false;
    if (filter && !Criteria[FilterName].isEmpty())
    {
        SQL += " WHERE ";
        SQL += Criteria[FilterName];
        SQL += " ";
        where = true;
    }

    if (filter && !Order[FilterName].isEmpty())
    {
        SQL += " ORDER BY ";
        SQL += Order[FilterName];
    }
    else if (sortByKey->isChecked() && !priKeys.isEmpty())
    {
        // The key columns are the first of the select list, under their own names.
        QStringList keys;
        for (const QString &c : std::as_const(priKeys))
            keys << (sortDescending->isChecked() ? conn.getTraits().quoteExact(c) + " DESC" : conn.getTraits().quoteExact(c));
        SQL += " ORDER BY " + keys.join(", ");
    }

    Edit->setPriKeys(priKeys);
    // with rows posted and not committed the table is read in their session, to show them
    if (Session)
        Edit->queryIn(Session, SQL, toQueryParams() << Owner << Table);
    else
        Edit->query(SQL, toQueryParams() << Owner << Table);
}

void toResultTableData::reload()
{
    if (PostRuns)
        return;
    // Asked for by the user: read the rows whatever Auto Refresh says.
    Forced = true;
    refresh();
    Forced = false;
}

// What changes rows is off under Read Only, and while the model is reading:
// there is nothing yet to add to, copy or delete. The buttons say what the
// model would do.
void toResultTableData::applyReadOnly()
{
    if (Model)
        Model->setLookOnly(readOnly->isChecked());
    const bool change = Model && Model->mayChange();
    Edit->setEditTriggers(change ? EditTriggers : QAbstractItemView::NoEditTriggers);
    Record->setEditTriggers(Edit->editTriggers());
    addAct->setEnabled(change);
    deleteAct->setEnabled(change);
    duplicateAct->setEnabled(change);
}

void toResultTableData::clearData()
{
    if (PostRuns)
        return;
    Edit->clearData();
    ProgressBar->setHidden(true);
    Logging->setHidden(true);
    Logging->clear();
}

void toResultTableData::closeEvent(QCloseEvent *event)
{
    if (mayClose())
        event->accept();
    else
        event->ignore();
}

void toResultTableData::setModel(toResultModel *model)
{
    Model = dynamic_cast<toResultModelEdit *>(model);
    Q_ASSERT_X(Model != NULL || model == NULL, qPrintable(__QHERE__), "Invalid subclass of toResultModel");
    // (the rows of the model before are not shown any more; these come with firstResult)
    Record->show(Model, -1);
    showPosition();
    applyReadOnly();
    Seeking = false;
    if (Model)
    {
        // the row looked for may come with later rows, or not at all
        connect(Model, &QAbstractItemModel::rowsInserted, this, [this]()
        {
            if (Seeking)
                seek();
        });
        connect(Model, &toResultModel::done, this, [this]()
        {
            if (Seeking)
                seek();
        });
    }
    if (!Model)
    {
        // the old model is gone, and with it its connections and its changes
        saveAct->setEnabled(false);
        discardAct->setEnabled(false);
        return;
    }
    connect(Model, qOverload<bool>(&toResultModelEdit::changed), saveAct, &QAction::setEnabled);
    connect(Model, qOverload<bool>(&toResultModelEdit::changed), discardAct, &QAction::setEnabled);
    // an edit not posted yet is something to commit or roll back too (as in Toad)
    connect(Model, qOverload<bool>(&toResultModelEdit::changed), this, [this](bool) { showUncommitted(); });
    // with the last row taken out the single record view has none to show
    connect(Model, &QAbstractItemModel::rowsRemoved, this, [this]()
    {
        if (singleAct->isChecked() && Model && Model->rowCount() < 1)
            singleAct->setChecked(false);
    });
    // the selection belongs to the model: with a new model there is a new one to listen to
    if (Model && Edit->selectionModel())
    {
        connect(Edit->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &toResultTableData::rowLeft, Qt::UniqueConnection);
        // the single record view shows the row the cursor is on, wherever the cursor is put
        connect(Edit->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &toResultTableData::recordFollows, Qt::UniqueConnection);
    }
}

// The cursor went to another row: what was edited in the row it left is
// posted. If the database refuses, the cursor goes back to that row, which
// keeps its edits.
void toResultTableData::rowLeft(const QModelIndex &current, const QModelIndex &previous)
{
    // only a row that was edited or added: moving into a row just added
    // left a row with nothing to post, and posted the new row empty
    if (Posting || !Model || Model->removing() || !previous.isValid() || current.row() == previous.row() || !Model->changed()
        || !Model->rowChanged(previous.row()))
        return;
    // a new row nobody typed into stays where it is, and is not sent
    if (Model->rowUntouched(previous.row()))
        return;
    postLeft(QPersistentModelIndex(previous));
}

void toResultTableData::postLeft(const QPersistentModelIndex &left)
{
    if (Posting || !somethingToPost())
        return;
    const Flagged posting(Posting);
    const bool posted = commitChanges();
    if (posted)
        emit changesSaved();
    else if (Model && left.isValid() && left.model() == Model)
        Edit->sendBack(Model->index(left.row(), qMax(1, left.column())));
}

// What is in edit is about to be posted on the way to something else (the
// row left, a Commit, another table). A new row nobody gave a value is no
// part of it.
bool toResultTableData::somethingToPost()
{
    return Model && Model->changed();
}

// Before a row is added or copied, what is in edit is posted, as leaving
// its row posts it: the cursor goes into the new row, and the post that
// follows would take the new row with it, before anything is typed into it.
// @return false when the database refuses: no row is added then.
bool toResultTableData::postBeforeNew()
{
    if (Posting || PostRuns || !Model)
        return false;
    endEdit();
    if (!somethingToPost())
        return true;
    bool posted = false;
    {
        const Flagged posting(Posting);
        posted = commitChanges();
    }
    if (posted)
        emit changesSaved();
    return posted;
}

// A new, empty row.
void toResultTableData::newRecord()
{
    if (!postBeforeNew())
        return;
    // (the single record view shows the new row: the grid's cursor goes there)
    Edit->addRecord();
}

// A copy of the row the cursor is in: of the row as the table holds it,
// where the table holds it.
void toResultTableData::duplicateRecord()
{
    if (Posting || PostRuns || !Model)
        return;
    endEdit();
    if (singleAct->isChecked())
        selectShown();
    // (with no row to copy the grid says so, and nothing is posted for it)
    if (Edit->rowToCopy() && !postBeforeNew())
        return;
    if (singleAct->isChecked())
        selectShown();
    Edit->duplicateRecord();
}

// The session is there from the first post to the commit or rollback: that
// it is there says that something waits. (Asking the database would have
// to wait for a query that reads in the session.)
bool toResultTableData::hasUncommitted() const
{
    return !Session.isNull();
}

bool toResultTableData::hasPending() const
{
    return hasUncommitted() || (Model && Model->changed());
}

void toResultTableData::showUncommitted()
{
    const bool uncommitted = hasUncommitted();
    // Commit posts what is still in edit, then commits; Rollback puts it back
    const bool edited = Model && Model->changed();
    commitAct->setEnabled(uncommitted || edited);
    rollbackAct->setEnabled(uncommitted || edited);
    emit uncommittedChanged(uncommitted);
    // the Commit and Rollback of the main window, and "Uncommitted changes" in its status bar
    toToolWidget *tool = nullptr;
    for (QObject *above = this; above && !tool; above = above->parent())
        tool = dynamic_cast<toToolWidget*>(above);
    if (tool)
        // a row still in edit counts: Commit posts it first, here as on the
        // tab's own button, so the main window's Commit is not grey over it
        toGlobalEventSingle::Instance().setNeedCommit(tool, tool->hasTransaction() || hasPending());
}

// The transaction is over: its session goes back to the others
void toResultTableData::keysBack()
{
    if (Last.row && Last.kind == Shown::Keyed)
        for (const Rekeyed &key : std::as_const(KeysPosted))
            if (key.now == Last.key && key.owner == Last.owner && key.table == Last.table)
            {
                Last.key = key.committed;
                break;
            }
    KeysPosted.clear();
    AddedOpen.clear();
}

QString toResultTableData::addedName(const QList<toQValue> &key) const
{
    QString name = Owner + QChar(0x1f) + Table;
    for (const toQValue &part : key)
        name += QChar(0x1f) + part.displayData();
    return name;
}

QString toResultTableData::postedTo() const
{
    return PostedTo.isEmpty() ? Owner + QLatin1Char('.') + Table : PostedTo.join(QStringLiteral(", "));
}

void toResultTableData::endSession()
{
    if (PostRuns)
        return;
    // (no transaction of the tab is open behind this: the keys are the committed ones)
    KeysPosted.clear();
    AddedOpen.clear();
    PostedTo.clear();
    // a query of the grid that still reads in the session is ended first;
    // one that reads in a session of its own goes on
    if (Edit->readsInSession())
        Edit->slotStop();
    Session.clear();
    showUncommitted();
}

// The bar measures its controls when it is laid out; what changed while
// the tab was not shown (a switch only Oracle has, the words of a look) is
// measured again, or controls stay behind the overflow mark with room free.
static void fitBar(QWidget *tab)
{
    QTimer::singleShot(0, tab, [tab]
    {
        for (QToolBar *bar : tab->findChildren<QToolBar*>(QString(), Qt::FindDirectChildrenOnly))
            if (bar->layout())
            {
                for (QWidget *held : bar->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly))
                    held->updateGeometry();
                bar->layout()->invalidate();
                bar->layout()->activate();
            }
    });
}

void toResultTableData::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    fitBar(this);
}

void toResultTableData::commitPosted()
{
    if (PostRuns)
        return;
    CommitRefused = false;
    endEdit();
    const bool edited = somethingToPost();
    if (!Session && !edited)
        return;
    try
    {
        // a row still in edit is posted first, as in Toad
        if (edited)
        {
            bool posted = false;
            {
                const Flagged posting(Posting);
                posted = commitChanges();
            }
            if (!posted)
            {
                // an edit the database refuses: nothing is committed around it,
                // and nobody may say that it was
                CommitRefused = true;
                return;
            }
            emit changesSaved();
        }
        if (!Session)
            return;
        try
        {
            if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_DATA_COMMIT_FAILS"))
                throw QString("the commit was made to fail by the test");
            (*Session)->commit();
        }
        catch (const QString &refused)
        {
            // The transaction is over, one way or the other: a database that
            // refuses a commit has rolled back, and of a commit whose answer
            // was lost nobody here knows. Nothing may go on waiting in this
            // session as if a second Commit could still save it. What the
            // table holds is read again.
            try
            {
                (*Session)->rollback();
            }
            catch (...)
            {
                (*Session)->setBroken();
            }
            CommitRefused = true;
            const QString to = postedTo();
            Edit->revertChanges();
            keysBack();
            endSession();
            reload();
            Utils::toStatusMessage(tr("The commit to %1 failed: %2\nNothing waits for a commit here any more. The rows were read "
                                      "again: the grid shows what the table holds now. Look at it before you make the changes again.")
                                   .arg(to, refused.trimmed()));
            return;
        }
        Utils::toStatusMessage(tr("Committed the rows posted to %1").arg(postedTo()), false, false);
        endSession();
    }
    TOCATCH
}

void toResultTableData::cancelEdit(const QString &because)
{
    if (PostRuns)
        return;
    // the unposted changes go, and the grid shows the rows as they are again
    // (in the tab's session: what was posted stays): clearing the list of
    // changes alone left the edited values on screen, matching nothing
    Edit->revertChanges();
    reload();
    // the reason stays in the line: it stands nowhere else once the edit is gone
    const QString put = tr("What was edited and not posted is put back");
    Utils::toStatusMessage(because.isEmpty() ? put : because.simplified() + QStringLiteral(" ") + put + QStringLiteral("."), false, false);
}

void toResultTableData::rollbackPosted()
{
    if (PostRuns)
        return;
    if (!Session)
    {
        // nothing posted: what is in edit is put back
        if (Model && Model->changed())
            cancelEdit();
        showUncommitted();
        return;
    }
    try
    {
        Edit->revertChanges();
        (*Session)->rollback();
        keysBack();
        Utils::toStatusMessage(tr("Rolled back the rows posted to %1").arg(postedTo()), false, false);
        endSession();
        // what shows now is what is in the table
        reload();
    }
    TOCATCH
}

bool toResultTableData::mayClose()
{
    if (PostRuns)
    {
        Utils::toStatusMessage(tr("A Post is waiting for the database: the table can be closed when it has answered."), false, false);
        return false;
    }
    if (!maybeSave())
        return false;
    if (!hasUncommitted())
    {
        if (Session)
            endSession();
        return true;
    }
    setFocus(Qt::OtherFocusReason);
    const QString text = tr("Rows posted to %1 are not committed.\n\n"
                            "Commit saves them, Rollback discards them, Cancel leaves the table open.").arg(postedTo());
    switch (Utils::toAskUser(this, QMessageBox::Warning, tr("Uncommitted changes"), text,
                             QStringList() << tr("&Commit") << tr("&Rollback") << tr("Cancel"), 2, 2, { 1 }))
    {
        case 0:
            commitPosted();
            // a commit that failed has said so in this tab: it stays to be read
            return !hasUncommitted() && !CommitRefused;
        case 1:
            // as the tab's own Rollback: the tab stays when something else
            // refuses after this, and then shows what is in the table
            rollbackPosted();
            if (Session)
            {
                // the rollback failed and has said so: the session is given
                // up, which ends its transaction
                keysBack();
                endSession();
                reload();
            }
            return true;
        default:
            return false;
    }
}

void toResultTableData::navigate(QAction *action)
{
    Edit->setFocus();
    if (!Edit->selectionModel())
        return;
    // (while the rows are read again there is no row to go to)
    if (!Edit->model() || Edit->model()->rowCount() < 1)
        return;

    endEdit();

    QModelIndex current = Edit->selectionModel()->currentIndex();
    int row = current.isValid() ? current.row() : 0;
    int col = current.isValid() ? current.column() : 0;

    if (col < 1)
        col = 1;                // can't select hidden first column

    if (action == firstAct)
        row = 0;
    else if (!current.isValid() && (action == previousAct || action == nextAct))
        row = 0;                // from no row: the first
    else if (action == previousAct)
        row = (std::max)(--row, 0);
    else if (action == nextAct)
        row = (std::min)(++row, Edit->model()->rowCount() - 1);
    else if (action == lastAct)
        row = Edit->model()->rowCount() - 1;
    else
        return;                 // not a nav action

    QModelIndex left = Edit->model()->createIndex(row, col);
    Edit->selectionModel()->select(QItemSelection(left, left),
                                   QItemSelectionModel::ClearAndSelect);
    Edit->setCurrentIndex(left);

    if (singleAct->isChecked())
        showRecord();
}


QString toResultTableData::filterName()
{
    QString nam;
    if (AllFilter)
        nam = "";
    else
    {
        nam = Owner;
        nam += ".";
        nam += Table;
    }

    return nam;
}


void toResultTableData::removeFilter(bool)
{
    if (!maybeSave())
        return;
    if (!AllFilter)
    {
        switch (Utils::toAskUser(this, QMessageBox::Information, tr("Remove filter"), tr("Remove the filter for this table only or for all tables?"), QStringList() << tr("&All") << tr("&This") << tr("Cancel"), 0))
        {
            case 0:
                Criteria.clear();
                Order.clear();
                // Intentionally no break
            case 1:
                Criteria.remove(FilterName);
                Order.remove(FilterName);
                filterAct->setChecked(false);
                break;
            case 2:
                return;
        }
    }
    else
    {
        QString nam = "";
        Criteria.remove(nam);
        Order.remove(nam);
        AllFilter = false;
        filterAct->setChecked(false);
    }

    reload();
}


void toResultTableData::changeFilter(bool checked)
{
    Q_UNUSED(checked);
    FilterName = filterName();
    if (!maybeSave())
    {
        filterAct->setChecked(!Criteria.value(FilterName).isEmpty() || !Order.value(FilterName).isEmpty());
        return;
    }

    // The columns of the table and their types: from what is known of the
    // table already, without waiting for the database; the names at least
    // are those of the grid.
    // The columns of the table and their types come from what is known of
    // the table (the local index, or the dictionary), not from the grid:
    // the dialog can be opened before any row is there. Asked for when the
    // table was chosen; if the answer is still on its way the dialog takes
    // the names of the grid, if it has any, and is filled when it arrives.
    toMetadata &metadata = toMetadata::of(connection());
    const QString owner = Owner, table = Table;
    auto known = [&metadata, owner, table](QStringList &columns, QStringList &types)
    {
        const bool names = metadata.columns(owner, table, columns) == toMetadata::Ready && !columns.isEmpty();
        const bool declared = metadata.columnTypes(owner, table, types) == toMetadata::Ready;
        if (!declared)
            types.clear();
        return names && declared;
    };

    QStringList columns, types;
    const bool complete = known(columns, types);
    if (columns.isEmpty())
        if (const QAbstractItemModel *model = Edit->model())
            for (int column = 1; column < model->columnCount(); ++column)
            {
                const QString name = model->headerData(column, Qt::Horizontal).toString();
                if (!name.isEmpty() && !columns.contains(name))
                    columns << name;
            }

    toDataFilterDialog filter(Owner + "." + Table, columns, types, this);
    if (!complete)
        connect(&metadata, &toMetadata::arrived, &filter, [&filter, known]()
        {
            QStringList columns, types;
            if (known(columns, types))
                filter.setColumns(columns, types);
        });
    filter.setAllTables(AllFilter);
    filter.setOrder(Order[FilterName]);
    filter.setCriteria(Criteria[FilterName]);

    if (filter.exec())
    {
        AllFilter = filter.allTables();

        FilterName = filterName();
        Criteria[FilterName] = filter.criteria();
        Order[FilterName] = filter.order();

        reload();
    }

    if (Criteria[FilterName].isEmpty() && Order[FilterName].isEmpty())
        filterAct->setChecked(false);
    else
        filterAct->setChecked(true);
}


bool toResultTableData::maybeSave(void)
{
    if (PostRuns)
        return false;
    endEdit();
    if (Edit->editModel() == NULL)
        return true;
    if (!Edit->editModel()->changed())
        return true;
    // As when the cursor leaves the row: what was edited is posted. Nothing
    // is lost by that, a rollback takes it back.
    if (Posting)
        return true;
    if (!somethingToPost())
        return true;
    const Flagged posting(Posting);
    const bool posted = commitChanges();
    if (posted)
        emit changesSaved();
    return posted;
}

bool toResultTableData::commitChanges()
{
    if (PostRuns)
        return false;
    QWidget *tool = this;
    for (auto *w = parentWidget(); w; w = w->parentWidget())
        if (dynamic_cast<toToolWidget *>(w))
        {
            tool = w;
            break;
        }
    const bool enabled = tool->isEnabled();
    QPointer<QWidget> focus = QApplication::focusWidget();
    // why the tool is grey is said where the mouse is: the status line is far away
    const QString tip = tool->toolTip();
    if (enabled)
    {
        tool->setEnabled(false);
        tool->setCursor(Qt::BusyCursor);
        tool->setToolTip(tr("Posting: waiting for the database"));
    }
    QPointer<QWidget> fallback = QApplication::focusWidget();
    auto restore = qScopeGuard([=]
    {
        if (enabled)
        {
            tool->setEnabled(true);
            tool->unsetCursor();
            tool->setToolTip(tip);
            // Keep keyboard navigation in the grid unless the user moved on.
            if (focus && tool->isAncestorOf(focus) && focus->isVisible() && QApplication::focusWidget() == fallback)
                focus->setFocus(Qt::OtherFocusReason);
        }
    });
    const bool earlier = !Session.isNull();
    try
    {
        return postChanges();
    }
    catch (const PostAbandoned &)
    {
        ProgressBar->setVisible(false);
        // Keys may refer to rows only the lost transaction could see.
        if (earlier)
        {
            Edit->revertChanges();
            reload();
        }
        showUncommitted();
        Utils::toStatusMessage(earlier
            ? tr("The database did not answer. The session was isolated for rollback and closure. Earlier uncommitted posts cannot be saved. The grid is being reloaded.")
            : tr("The database did not answer. The session was isolated for rollback and closure. Check the table before retrying."),
            false, !Quiet);
        return false;
    }
}

bool toResultTableData::postChanges()
{
    // Check to make sure some changes were actually made
    Q_ASSERT_X(Model, qPrintable(__QHERE__), "toResultModelEdit == NULL");
    if (!Model)
        return false;

    // a model that is reading holds no row, and no change of one
    if (Model->state() != toResultModelEdit::Ready)
    {
        Utils::toStatusMessage(tr("The rows are being read: there is nothing to post yet"), false, false);
        return false;
    }

    QList<struct toResultModelEdit::ChangeSet>& Changes = Model->changes();

    if (!Model->changed())
    {
        Utils::toStatusMessage(tr("No changes made"), false, false);
        return false;
    }
    // (the table may have been altered since the last Post)
    DeclaredRead = false;

    ProgressBar->setVisible(true);
    ProgressBar->setMaximum(Changes.size());

    bool error = false;
    bool undoFailed = false;
    QString refused;
    unsigned updated = 0, added = 0, deleted = 0;
    PostRemarks = toQueryRemarks();
    // a row with two cells changed is one row updated, by two statements
    QSet<int> updatedRows;


    // In the session of this tab, made with the first post. A savepoint
    // before the rows: if the database refuses one, what was posted before
    // stays and these rows stay edited.
    // a Post that is refused leaves nothing of its own in a session it opened
    const bool began = Session.isNull();
    // the session this Post opened goes back: the tab then holds no
    // transaction and does not read as having uncommitted work
    // (while that takes its time the line keeps the reason, which stands nowhere else)
    const auto giveBack = [this](const QString &reason)
    {
        if (!Session)
            return;
        try
        {
            postStep([](toConnectionSubLoan &loan)
            {
                toTestBarrier::at("post.giveback");
                loan->rollback();
                return 0u;
            }, Step::Write, reason.simplified());
        }
        catch (const PostAbandoned &) { throw; }
        catch (...)
        {
            (*Session)->setBroken();
        }
        endSession();
    };
    try
    {
        if (Session && Edit->readsInSession())
            Edit->slotStop();   // the grid still reads in this session; one statement at a time
        postBounded(QStringLiteral("SAVEPOINT tora_post"));
    }
    catch (const QString &str)
    {
        // no session to post in, or one that takes no savepoint: the edits stay
        if (began)
            giveBack(str);
        Utils::toStatusMessage(str);
        ProgressBar->setVisible(false);
        showUncommitted();
        return false;
    }
    toConnectionSubLoan &conn = *Session;
    // The rows are found by the hidden copy of their key. A row this Post
    // changes is read back by its key when its statement is in: a change
    // behind it finds the row by that, and the grid takes it once the whole
    // Post is in. A row that is not found again has no key until the rows are
    // read anew.
    QHash<int, std::shared_ptr<toQueryAbstr::Row>> readBack;
    QSet<int> lost;
    // rows whose UPDATE the database answered with no row changed
    QSet<int> untouched;
    // new rows of a table without a key, which nothing reads back
    int asTyped = 0;
    // the rows that copies were made from by the database, each by its key
    QStringList copiedFrom;
    for (int changeIndex = 0; changeIndex < Changes.size();)
    {
        ProgressBar->setValue(changeIndex);
        int behind = changeIndex + 1;

        try
        {
            struct toResultModelEdit::ChangeSet change = Changes[changeIndex];
            // a new row nobody typed into is not sent
            if (toResultModelEdit::untouched(change))
            {
                changeIndex = behind;
                continue;
            }
            const int number = change.row[0].getRowDesc().key;
            if (change.kind != toResultModelEdit::Add && lost.contains(number))
                throw tr("This row was posted and is not found again by its key: nothing was posted, the change is still there. "
                         "Refresh, then change it.");
            // (not copied: a long value has one holder)
            const std::shared_ptr<toQueryAbstr::Row> again = readBack.value(number);
            const toQueryAbstr::Row &asRead = again ? *again : std::as_const(change.row);
            // (a row read back holds its long values itself)
            const QSet<int> opaque = again ? QSet<int>() : change.opaque;

            switch (change.kind)
            {
                case toResultModelEdit::Delete:
                    deleted += commitDelete(conn, asRead, opaque);
                    readBack.remove(number);
                    break;
                case toResultModelEdit::Add:
                {
                    // the new row is read back by the key the database gave it
                    QList<toQValue> key;
                    // a row copied from one the table holds: that row's key as it is now
                    QList<toQValue> source;
                    if (change.duplicated && change.source >= 0)
                    {
                        const int keys = Model->getPriKeys().size();
                        // what the copy does not show as the source holds it: the cells
                        // typed into it, and a long value, which the database copies unseen
                        QSet<int> unseen = change.given;
                        if (const std::shared_ptr<toQueryAbstr::Row> from = readBack.value(change.source))
                        {
                            source = from->mid(0, 1 + keys);
                            unseen.unite(toResultModelEdit::opaqueOf(*from));
                        }
                        else if (const int at = lost.contains(change.source) ? -1 : Model->rowOfNumber(change.source); at >= 0)
                        {
                            if (const QList<toQValue> held = Model->rowKey(at); !held.isEmpty())
                                source = QList<toQValue>() << toQValue() << held;
                            unseen.unite(toResultModelEdit::opaqueOf(std::as_const(Model->Rows).at(at)));
                        }
                        if (source.size() != 1 + keys)
                            throw tr("The row this one was copied from is not in the grid with its key any more: nothing was posted, "
                                     "the row is still in edit. Refresh, and duplicate the row again.");
                        QStringList named;
                        for (int at = 1; at <= keys; ++at)
                            named << Model->headerData(at, Qt::Horizontal, Qt::DisplayRole).toString() + QLatin1Char(' ') + source.at(at).displayData();
                        // The source is found the way a row to be changed is: by a key
                        // that tells it from every other, and alone under it.
                        QStringList doubted, rounded;
                        keyDoubts(doubted, rounded);
                        for (const QString &time : std::as_const(rounded))
                            doubted << time + QStringLiteral(": ") + tr("a time with more digits of a second than TOra is given");
                        if (!doubted.isEmpty())
                            throw tr("The copy of the row with %1 was not made: the key of this table does not tell that row from every "
                                     "other as TOra reads it (%2). Nothing was posted, the copy is still in edit. Take it out, and copy the "
                                     "row with an INSERT ... SELECT in the SQL Editor.")
                                  .arg(named.join(QStringLiteral(", ")), doubted.join(QStringLiteral("; ")));
                        // With Check Changes the source is compared with what the copy
                        // shows of it, as a row is before it is changed.
                        toQueryAbstr::Row shown = source;
                        for (int at = 1 + keys; at < change.row.size(); ++at)
                            shown << change.row.at(at);
                        try
                        {
                            lockedAsRead(conn, shown, unseen, Touch::Copy);
                        }
                        catch (const QString &why)
                        {
                            throw tr("The copy of the row with %1 was not made, and is still in edit. %2").arg(named.join(QStringLiteral(", ")), why);
                        }
                        copiedFrom << named.join(QStringLiteral(", "));
                    }
                    added += commitAdd(conn, change, key, source);
                    const std::shared_ptr<toQueryAbstr::Row> now = key.isEmpty() ? nullptr : readByKey(conn, byKey(conn, key));
                    if (now)
                        readBack[number] = now;
                    else if (!Model->getPriKeys().isEmpty())
                        lost << number;
                    else
                        ++asTyped;
                    break;
                }
                case toResultModelEdit::Update:
                {
                    // the cells of one row that were changed one after the other are one statement
                    QList<toResultModelEdit::ChangeSet> cells;
                    cells << change;
                    for (; behind < Changes.size() && Changes[behind].kind == toResultModelEdit::Update
                            && Changes[behind].row[0].getRowDesc().key == number; ++behind)
                        cells << Changes[behind];
                    // the key the row has after it: a cell of it may be changed
                    QList<toQValue> key;
                    key << toQValue();
                    bool moved = false;
                    for (int at = 1; at <= Model->getPriKeys().size(); ++at)
                    {
                        const QString name = Model->headerData(at, Qt::Horizontal, Qt::DisplayRole).toString();
                        const toQValue *value = &asRead.at(at);
                        for (const toResultModelEdit::ChangeSet &cell : std::as_const(cells))
                            if (cell.columnName == name)
                            {
                                value = &cell.newValue;
                                moved = true;
                            }
                        key << toQValue(*value);
                    }
                    // (a row that has the new key already is not this one afterwards: a trigger gave this one another)
                    const bool held = moved && keyHeld(conn, key, asRead.mid(0, key.size()));
                    // the key as the database returns it, where it does: nothing is guessed then
                    QList<toQValue> after;
                    if (commitUpdate(conn, asRead, opaque, cells, after) == 0)
                        untouched << number;
                    else if (!updatedRows.contains(number))
                    {
                        updatedRows << number;
                        ++updated;
                    }
                    const std::shared_ptr<toQueryAbstr::Row> now = !after.isEmpty() ? readByKey(conn, byKey(conn, after))
                                                                   : held ? nullptr : readByKey(conn, byKey(conn, key));
                    if (now)
                        readBack[number] = now;
                    else
                    {
                        readBack.remove(number);
                        lost << number;
                    }
                    break;
                }
                default:
                    Utils::toStatusMessage(tr("Internal error."));
                    break;
            }
            changeIndex = behind;
        }
        catch (const QString &str)
        {
            try
            {
                if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet("TORA_TEST_POST_UNDO_FAILS"))
                    throw QString("the undo of the Post was made to fail by the test");
                postBounded(QStringLiteral("ROLLBACK TO SAVEPOINT tora_post"));
            }
            catch (const PostAbandoned &) { throw; }
            catch (...)
            {
                undoFailed = true;
            }
            // an edit the assistant made is answered to it: its user gets the line, not a window to close
            Utils::toStatusMessage(str, false, !Quiet);
            refused = str;
            error = true;
            break;
        }
    }

    ProgressBar->setVisible(false);
    if (undoFailed)
    {
        // part of the Post may remain in the transaction: discard the whole
        // transaction, or the session if even that fails
        try
        {
            postStep([](toConnectionSubLoan &loan) { loan->rollback(); return 0u; });
        }
        catch (const PostAbandoned &) { throw; }
        catch (...)
        {
            conn->setBroken();
        }
        Edit->revertChanges();
        keysBack();
        endSession();
        reload();
        Utils::toStatusMessage(tr("The Post was refused (%1) and could not be undone by itself. Everything posted here and not yet "
                                  "committed was rolled back with it, and the edits were put back: the grid shows what is in the table.")
                               .arg(refused.simplified()));
        return false;
    }
    if (!error)
    {
        if (const QString to = Owner + QLatin1Char('.') + Table; !PostedTo.contains(to))
            PostedTo << to;
        // (each key as it was before this post, then all of them as they are now)
        QList<QPair<int, QList<toQValue>>> were;
        for (auto row = readBack.constBegin(); row != readBack.constEnd(); ++row)
            were << qMakePair(row.key(), Model->rowKey(Model->rowOfNumber(row.key())));
        Model->dropPosted();
        Model->clearStatus();
        // the grid holds and shows what the table holds, each row where it stands
        for (auto row = readBack.constBegin(); row != readBack.constEnd(); ++row)
            Model->rowReadBack(row.key(), **row);
        for (const int number : std::as_const(lost))
            Model->keyUnknown(number);
        const int known = KeysPosted.size();
        for (const auto &was : std::as_const(were))
        {
            const QList<toQValue> now = Model->rowKey(Model->rowOfNumber(was.first));
            if (was.second.isEmpty() && !now.isEmpty())
                AddedOpen << addedName(now);
            if (was.second.isEmpty() || now.isEmpty() || now == was.second)
                continue;
            int held = -1;
            for (int i = 0; i < known && held < 0; ++i)
                if (KeysPosted.at(i).now == was.second && KeysPosted.at(i).owner == Owner && KeysPosted.at(i).table == Table)
                    held = i;
            if (held >= 0)
                KeysPosted[held].now = now;
            else
                KeysPosted << Rekeyed { Owner, Table, now, was.second };
        }
        // (its key may be another now; a new row that was not read back has none)
        if (singleAct->isChecked())
        {
            const bool fresh = Last.row && Last.kind == Shown::New;
            noteShown();
            if (fresh && Last.key.isEmpty())
                Last.kind = Shown::New;
        }
    }
    // nothing was posted before this
    if (error && began)
        giveBack(refused);
    showUncommitted();
    if (error)
        return false;

    // what the server remarked, on the same line: it changed a value to store it
    QString posted = tr("Posted, not committed: %1 updated, %2 added, %3 deleted").arg(updated, 0, 10).arg(added, 0, 10).arg(deleted, 0, 10);
    if (!lost.isEmpty())
        posted += QLatin1String(". ") + tr("%n row(s) posted here are not found again by their key and show what was typed: Refresh shows the table as it is",
                                           nullptr, lost.size());
    if (copiedFrom.size() == 1)
        posted += QLatin1String(". ") + tr("Duplicated the row with %1 as the table holds it").arg(copiedFrom.first());
    else if (!copiedFrom.isEmpty())
        posted += QLatin1String(". ") + tr("Duplicated %n row(s) as the table holds them", nullptr, copiedFrom.size());
    if (asTyped)
        posted += QLatin1String(". ") + tr("%n new row(s) show what was typed, the table has no key to read them back by: Refresh shows the table as it is",
                                           nullptr, asTyped);
    untouched.subtract(updatedRows);
    if (!untouched.isEmpty())
        posted += QLatin1String(". ") + tr("The database changed nothing in %n row(s): they held what was typed, or a trigger or a rule of the table kept them",
                                           nullptr, untouched.size());
    Utils::toStatusMessage(PostRemarks.isEmpty() ? posted : posted + QLatin1String(". ") + toRemarksLine(PostRemarks), false, false);

    return !error;
}

void toResultTableData::singleRecordForm(bool display)
{
    // (what is being typed in the one that is left goes into its row first)
    endEdit();
    const QWidget *focus = QApplication::focusWidget();
    const bool mine = focus && isAncestorOf(focus);
    if (!display)
    {
        Last = Shown();
        Seeking = false;
        Record->setNote(QString());
    }
    if (display)
        showRecord();
    else if (Model && Edit->selectionModel() && Record->row() >= 0 && Record->row() < Model->rowCount())
    {
        // the grid's cursor is on the cell that was shown
        const QModelIndex cell = Model->index(Record->row(), Record->column());
        Edit->selectionModel()->setCurrentIndex(cell, QItemSelectionModel::ClearAndSelect);
        Edit->scrollTo(cell);
    }

    Form->setVisible(false);
    // The one that takes over is shown and gets the keys before the other is
    // hidden: a table hidden while it holds the keys hands them on as a Tab
    // key would, and that may move its cursor to the next cell first.
    QWidget *shown = display ? static_cast<QWidget*>(RecordPane) : Edit;
    QWidget *hidden = display ? static_cast<QWidget*>(Edit) : RecordPane;
    shown->setVisible(true);
    // the keys go on where the mouse left them
    if (mine)
    {
        if (display)
            Record->setFocus();
        else
            Edit->setFocus();
    }
    hidden->setVisible(false);
}

// The single record view shows the row the grid's cursor is on. Rows read
// again have no cursor yet: the row shown before is looked for by its key
// (seek). A table whose rows the view has not shown yet opens on its first.
void toResultTableData::showRecord()
{
    if (!Model || Model->state() != toResultModelEdit::Ready || !Edit->selectionModel())
    {
        // the rows are being read: the view gets them when they come (updateForm)
        Record->setNote(QString());
        Record->clear();
        showPosition();
        return;
    }
    QModelIndex current = Edit->selectionModel()->currentIndex();
    const bool placed = current.isValid() && current.model() == Model;
    if (!placed && Last.row && Last.owner == Owner && Last.table == Table)
    {
        seek();
        return;
    }
    if (Model->rowCount() < 1)
    {
        Record->setNote(QString());
        Record->clear();
        showPosition();
        return;
    }
    if (!placed || current.column() < 1 || Model->keyColumn(current.column()))
    {
        current = Model->index(placed ? current.row() : 0, Model->ownColumns().value(0, 1));
        Edit->selectionModel()->setCurrentIndex(current, QItemSelectionModel::ClearAndSelect);
        // (the cursor may have gone back to a row the database would not take as it is)
        current = Edit->selectionModel()->currentIndex();
        if (!current.isValid())
            return;
    }
    Seeking = false;
    if (!Record->show(Model, current.row()))
    {
        // the row shown is being typed into: the grid's cursor goes back to it
        selectShown();
        return;
    }
    Record->setNote(QString());
    noteShown();
    showPosition();
}

void toResultTableData::noteShown()
{
    if (!Model || Record->row() < 0)
        return;
    const int row = Record->row();
    const QList<toQValue> key = Model->rowKey(row);
    Shown::Kind kind = Shown::Keyed;
    if (key.isEmpty())
    {
        kind = Model->rowAdded(row) ? Shown::New : !Model->getPriKeys().isEmpty() ? Shown::NullKey : Shown::NoKey;
    }
    Last = Shown { true, Owner, Table, key, Model->rowCount(), kind, row };
}

// The row the view showed before the rows were read again, by its key. More
// rows are asked for only as far as they had been read then. If it is not
// among them the view stands on no row and says so: the row at the same
// place is another row.
void toResultTableData::seek()
{
    Seeking = false;
    if (!Model || Model->state() != toResultModelEdit::Ready || !singleAct->isChecked() || !Edit->selectionModel())
        return;
    const auto none = [this](const QString &said)
    {
        Record->setNote(said);
        Record->clear();
        showPosition();
        Utils::toStatusMessage(said, false, false);
    };
    // No key to find a row by, and nothing that could be changed by mistake:
    // the view stays at the row's place and says that it is the place.
    if (Last.kind == Shown::NoKey)
    {
        if (Last.place >= 0 && Last.place < Model->rowCount())
        {
            const int place = Last.place;
            Edit->selectionModel()->setCurrentIndex(Model->index(place, Model->ownColumns().value(0, 1)), QItemSelectionModel::ClearAndSelect);
            Utils::toStatusMessage(tr("This table has no key to find a row by: the view stays at row %1. Another row may stand there now.")
                                   .arg(place + 1), false, false);
            return;
        }
        if (Model->canFetchMore(QModelIndex()))
        {
            Seeking = true;
            Model->fetchMore(QModelIndex());
            return;
        }
        none(tr("This table has no key to find a row by, and it has fewer rows now than the place the view stood at. First, Next and "
                "Last show a row."));
        return;
    }
    // A key TOra does not read exactly matches the row's neighbor as well as
    // the row: no match is taken for it.
    QStringList doubted, rounded;
    keyDoubts(doubted, rounded);
    if (!Last.key.isEmpty() && (!doubted.isEmpty() || !rounded.isEmpty()))
    {
        none(tr("The key of this table does not tell the row that was shown from every other as TOra reads it (%1), so it is not looked "
                "for among the rows read again. First, Next and Last show a row.")
             .arg((doubted + rounded).join(QStringLiteral("; "))));
        return;
    }
    const int row = Model->rowOfKey(Last.key);
    if (row >= 0)
    {
        // (the view follows the cursor: showRecord)
        Edit->selectionModel()->setCurrentIndex(Model->index(row, Model->ownColumns().value(0, 1)), QItemSelectionModel::ClearAndSelect);
        return;
    }
    if (!Last.key.isEmpty() && Model->rowCount() < Last.among && Model->canFetchMore(QModelIndex()))
    {
        Seeking = true;
        Model->fetchMore(QModelIndex());
        return;
    }
    none(Last.kind == Shown::New
         ? tr("The row that was shown was a new one. A new row gets its key from the database, so it is not found among the "
              "rows read again. First, Next and Last show a row.")
         : Last.kind == Shown::NullKey
         ? tr("The row that was shown has no value in a part of its key, so it is not found among the rows read again. First, Next "
              "and Last show a row.")
         : tr("The row that was shown is not among the %1 rows read again. First, Next and Last show a row.").arg(Model->rowCount()));
}

void toResultTableData::recordFollows()
{
    if (singleAct->isChecked())
        showRecord();
}

// Delete and Duplicate go by what is selected in the grid: with the view open
// that is the row shown, whatever was selected before
void toResultTableData::selectShown()
{
    if (!Model || !Edit->selectionModel() || Record->row() < 0 || Record->row() >= Model->rowCount())
        return;
    Edit->selectionModel()->setCurrentIndex(Model->index(Record->row(), Record->column()), QItemSelectionModel::ClearAndSelect);
}

void toResultTableData::showPosition()
{
    const int rows = Model ? Model->rowCount() : 0;
    Position->setRange(0, qMax(rows, 1));
    Position->setValue(qBound(0, Record->row() + 1, rows));
    Position->setFormat(Record->row() < 0 ? QString("- / %1").arg(rows) : QString("%1 / %2").arg(Record->row() + 1).arg(rows));
}

bool toResultTableData::beingEdited() const
{
    return !RecordPane->isHidden() ? Record->editing() : Edit->editing();
}

void toResultTableData::endEdit()
{
    // (hidden with the tab it is still the one of the two that is in use)
    if (!RecordPane->isHidden())
        Record->endEdit();
    else
        Edit->endEdit();
}

void toResultTableData::updateForm()
{
    if (singleAct->isChecked())
        showRecord();
}


void toResultTableData::save()
{
    endEdit();
    if (commitChanges())
        emit changesSaved();
}

void toResultTableData::refreshWarn()
{
    endEdit();

    if (Edit->editModel() && Edit->editModel()->changed())
    {
        switch (TOMessageBox(
                    QMessageBox::Warning,
                    tr("Warning"),
                    tr("Refreshing from the database will lose current changes."),
                    QMessageBox::Ok | QMessageBox::Cancel,
                    this).exec())
        {
            case QMessageBox::Ok:
                break;
            case QMessageBox::Cancel:
                return;
            default:
                return;
        }
    }

    clearData();
    reload();
}

namespace
{
    // Both the statement and the request to stop it can block in a driver.
    // Neither may borrow stack storage or touch widgets. Only the last
    // worker can return an abandoned loan, always as a broken session.
    struct PostJob
    {
        std::mutex mutex;
        QEventLoop *waiter = nullptr; // protected by mutex until detached
        QSharedPointer<toConnectionSubLoan> loan;
        int running = 1;
        unsigned rows = 0;
        std::exception_ptr failure;

        void finish()
        {
            QSharedPointer<toConnectionSubLoan> discard;
            {
                std::lock_guard lock(mutex);
                if (--running)
                    return;
                if (waiter)
                    QMetaObject::invokeMethod(waiter, &QEventLoop::quit, Qt::QueuedConnection);
                else
                    discard.swap(loan);
            }
            if (discard)
            {
                (*discard)->setBroken();
                discard.clear();
                toTestBarrier::at("post.discarded");
            }
        }

        void stop()
        {
            try
            {
                QSharedPointer<toConnectionSubLoan> current;
                {
                    std::lock_guard lock(mutex);
                    current = loan;
                }
                if (current)
                {
                    quint64 number;
                    bool over;
                    (*current)->statement(number, over);
                    if (!over && (*current)->beginCancel(number))
                    {
                        auto done = qScopeGuard([&] { (*current)->endCancel(); });
                        toTestBarrier::at("post.cancel");
                        (*current)->cancel();
                    }
                }
            }
            catch (...) {} // the deadline also covers a failed cancel
            finish();
        }
    };
}

// Row navigation, close and Commit need a synchronous yes/no. Dispatch all
// events while waiting, with just the posting tool disabled. A late cancel
// cannot hit the savepoint rollback or a later borrower's statement.
int toResultTableData::postWait(Step kind)
{
    const char *test = kind == Step::Read ? "TORA_TEST_POST_READ_WAIT" : "TORA_TEST_POST_WAIT";
    int seconds = kind == Step::Read ? PostReadSeconds : PostWaitSeconds;
    if (QCoreApplication::arguments().contains(QStringLiteral("--smoke-test")) && qEnvironmentVariableIsSet(test))
        seconds = qBound(1, qEnvironmentVariableIntValue(test), 60);
    // (the server, told to wait as long as a write may, answers first)
    return kind == Step::Look ? seconds + 2 : seconds;
}

unsigned toResultTableData::postStep(std::function<unsigned(toConnectionSubLoan &)> work, Step kind, const QString &doing)
{
    const int seconds = postWait(kind);

    const Flagged active(PostRuns);
    QEventLoop loop;
    auto job = std::make_shared<PostJob>();
    job->waiter = &loop;
    job->loan = Session;
    bool expired = false;
    QTimer::singleShot(700, &loop, [doing]
    {
        Utils::toStatusMessage(doing.isEmpty() ? tr("Posting: waiting for the database") : doing, false, false);
    });
    QTimer::singleShot(seconds * 1000, Qt::PreciseTimer, &loop, [&]
    {
        std::lock_guard lock(job->mutex);
        if (!job->running)
            return;
        expired = true;
        ++job->running;
        try
        {
            std::thread([job] { job->stop(); }).detach();
        }
        catch (const std::system_error &)
        {
            --job->running;
        }
    });
    QTimer::singleShot((seconds + PostStopSeconds) * 1000, Qt::PreciseTimer, &loop, &QEventLoop::quit);

    auto &parent = connection();
    try
    {
        std::thread([job, work = std::move(work), &parent, use = toConnectionUse(parent)]
        {
            try
            {
                if (!job->loan)
                {
                    auto opened = QSharedPointer<toConnectionSubLoan>::create(parent);
                    {
                        std::lock_guard lock(job->mutex);
                        job->loan = opened;
                    }
                    // The tab's transaction begins in this session: what it
                    // reads back, checks and refreshes is what is committed
                    // then, on every database.
                    (*opened)->readCommittedNext();
                }
                bool proceed;
                {
                    std::lock_guard lock(job->mutex);
                    proceed = job->waiter != nullptr;
                }
                if (proceed)
                    job->rows = work(*job->loan);
            }
            catch (...)
            {
                job->failure = std::current_exception();
            }
            job->finish();
        }).detach();
    }
    catch (const std::system_error &)
    {
        throw tr("Could not start a worker for the Post.");
    }

    loop.exec();
    {
        std::lock_guard lock(job->mutex);
        job->waiter = nullptr;
        if (job->running)
        {
            Session.clear();
            throw PostAbandoned{};
        }
        Session = job->loan;
    }
    if (expired && kind == Step::Read)
        throw tr("The database did not answer within %1 s and the Post was canceled. Nothing was posted. "
                 "Check the connection before posting again.").arg(seconds);
    if (expired && kind == Step::Look)
        throw tr("Another session holds this row or has its table locked, or the database is slow. The change waited %1 s and "
                 "was canceled. Check for other open transactions before posting again.").arg(seconds);
    if (expired)
        throw tr("Another session holds this row, or the database is slow. The change waited %1 s and was canceled. "
                 "Check for other open transactions before posting again.").arg(seconds);
    if (job->failure)
    {
        try { std::rethrow_exception(job->failure); }
        catch (const QString &) { throw; }
        catch (...) { throw tr("The statement failed."); }
    }
    return job->rows;
}

unsigned toResultTableData::postBounded(const QString &sql, QList<toQValue> *answer, const char *point, Step kind)
{
    auto remarked = std::make_shared<toQueryRemarks>();
    // (the step may be given up while it still runs: what it reads is its own)
    auto values = std::make_shared<QList<toQValue>>();
    const unsigned rows = postStep([sql, remarked, values, point, wanted = answer != nullptr](toConnectionSubLoan &loan) -> unsigned
    {
        if (point)
            toTestBarrier::at(point);
        toQuery query(loan, sql, toQueryParams());
        if (wanted)
            while (!query.eof())
                values->append(query.readValue());
        else
            query.eof();
        const unsigned rows = query.rowsProcessed();
        *remarked = query.remarks();
        // The session is the Data tab's own: the warnings are read here,
        // while they are the statement's.
        toQuery::readRemarks(loan, *remarked);
        return rows;
    }, kind);
    PostRemarks.add(*remarked);
    if (answer)
        *answer = std::move(*values);
    return rows;
}

// Before a row is changed or deleted it is locked by its key, and the rows
// under the key are counted: the write that follows meets that one row, and
// nobody changes it in between. A lock somebody holds is met here: the
// server is told how long to wait for it, and says when it gave up. With
// "Check Changes" the row is then read and compared column by column with
// what the grid read; long values (LOBs) and bytes are not compared.
// The row a copy is made from is looked at the same way, without a lock:
// it is not written.
// Returns the condition by the key. Thrown: the row is gone, the key has
// more than one row, or the row differs.
QString toResultTableData::lockedAsRead(toConnectionSubLoan &conn, const toQueryAbstr::Row &row, const QSet<int> &opaque, Touch touch,
                                        const QSet<int> &written)
{
    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    const QString condition = byKey(conn, row);
    // what was read, by column: whether it was NULL, and as it shows
    struct Read { QString name; bool null; QString shown; };
    QList<Read> read;
    QStringList columns;
    // Columns that cannot be compared and whose value this write takes away:
    // all of them with the row, or the ones a change writes. Where the
    // database marks a row's last change, that mark stands in for them.
    QStringList unseen;
    const QString mark = connTraits.rowMark();
    if (changeMark->isChecked())
        for (int i = 1 + Model->getPriKeys().size(); i < row.size() && i < Model->headers().size(); ++i)
        {
            const toQValue &was = row.at(i);
            if (opaque.contains(i) || was.isComplexType() || was.isBinary() || Model->headers().value(i).unread
                    || Model->headers().value(i).datatype.toUpper().contains("LOB"))
            {
                if (!mark.isEmpty() && (touch == Touch::Delete || (touch == Touch::Change && written.contains(i))))
                    unseen << Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
                continue;
            }
            const QString name = Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
            read << Read { name, was.isNull(), was.displayData() };
            columns << connTraits.quoteExact(name);
        }
    // (PostgreSQL has a lock of its own for a change that leaves the key as it is: the one an UPDATE takes)
    const QString lock = touch == Touch::Copy ? QString()
                         : touch == Touch::Change && conn.ParentConnection.providerIs("QPSQL") ? QStringLiteral("FOR NO KEY UPDATE")
                         : QStringLiteral("FOR UPDATE");
    // Two statements. The first takes the locks and brings nothing back. It
    // may wait for another session: the server is told how long where it
    // limits that wait, and where it does not (a locked table) the statement
    // is stopped soon after. The second brings the row for the comparison.
    // It waits for nobody, the locks being had, and takes as long as its
    // values take: it is not stopped for a slow line.
    // (A step may be given up while it still runs: what it finds is its
    // own, not this call's.)
    const toConnectionTraits::LockWait wait = lock.isEmpty() ? toConnectionTraits::LockWait()
                                              : connTraits.lockWait(conn.ParentConnection, postWait(Step::Write));
    const QString from = QStringLiteral(" FROM %1.%2 WHERE 1=1 %3 ").arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), condition) + lock;
    // (a row this tab added and has not committed is seen by nobody else)
    const bool marked = !unseen.isEmpty() && !lock.isEmpty() && !AddedOpen.contains(addedName(row.mid(1, Model->getPriKeys().size())));
    const QString names = unseen.join(QStringLiteral(", "));
    // The mark is read by the statement that takes the lock: that is the
    // row's last change as the lock found it. Read afterwards, the lock
    // itself can show as a change.
    const QString take = QStringLiteral("SELECT ") + (marked ? mark : QStringLiteral("1")) + from + QLatin1Char(' ') + wait.clause;
    struct Found { unsigned rows = 0; QStringList differ; QString mark; };
    auto found = std::make_shared<Found>();
    try
    {
        postStep([found, take, wait](toConnectionSubLoan &loan) -> unsigned
        {
            const auto session = [&loan](const QString &sql)
            {
                if (sql.isEmpty())
                    return;
                toQuery set(loan, sql, toQueryParams());
                while (!set.eof())
                    set.readValue();
            };
            session(wait.before);
            // (after a refused read too; where the refusal ended the statements of
            // the transaction, the Post's way back to its savepoint puts it back)
            const auto back = qScopeGuard([&]
            {
                try { session(wait.after); }
                catch (...) {}
            });
            toQuery query(loan, take, toQueryParams());
            while (!query.eof())
            {
                ++found->rows;
                found->mark = query.readValue().displayData();
            }
            return 0u;
        }, Step::Look);
    }
    catch (const toConnection::exception &refused)
    {
        // (a view gives its rows' address and not their mark)
        if (marked && refused.contains(mark))
            throw tr("This row holds long values, bytes or objects (%1), which TOra cannot compare with what it read, and the database gives "
                     "no mark of the last change for %2.%3. Nothing was posted, the change is still there. With \"Check Changes\" "
                     "off the row is written without this check.").arg(names, Owner, Table);
        // Only here: this read asks for the locks of this row and nothing
        // else. The same code from a write may be a trigger's own refusal.
        if (!refused.lockWaitEnded())
            throw;
        // (the server's line tells the row from the table where it knows)
        throw tr("Another session holds this row or has its table locked: the database gave up waiting for it (%1). Nothing was "
                 "posted, the change is still there. Check for other open transactions before posting again.")
              .arg(refused.section(QLatin1Char('\n'), 0, 0).simplified());
    }
    const QString rowMarked = found->mark;
    if (found->rows == 1 && !read.isEmpty())
    {
        // (with the lock's words again: that reads the row as it is stored
        // now, whatever the transaction saw before)
        const QString compare = QStringLiteral("SELECT ") + columns.join(QStringLiteral(", ")) + from;
        const auto seen = std::make_shared<Found>();
        postStep([seen, compare, read](toConnectionSubLoan &loan) -> unsigned
        {
            toTestBarrier::at("post.compare");
            toQuery query(loan, compare, toQueryParams());
            while (!query.eof())
            {
                ++seen->rows;
                for (const Read &was : read)
                {
                    const toQValue now = query.readValue();
                    if (seen->rows == 1 && (now.isNull() != was.null || now.displayData() != was.shown))
                        seen->differ << was.name;
                }
            }
            return 0u;
        }, Step::Read, tr("Posting: reading the row to compare it"));
        found = seen;
    }
    if (found->rows == 0)
        throw tr("The row is no longer in the table: somebody deleted it or gave it another key. Nothing was posted. Refresh to see the table as it is.");
    if (found->rows > 1)
        throw tr("The row is not told apart by its key: %1 rows have it. Nothing was posted.").arg(found->rows);
    if (found->differ.isEmpty() && marked)
    {
        bool had = false, has = false;
        const qulonglong then = Edit->readMark().toULongLong(&had);
        if (!had)
            throw tr("This row holds long values, bytes or objects (%1), which TOra cannot compare with what it read, and the database gave "
                     "no mark of the moment the rows were read. Nothing was posted, the change is still there. Refresh and post "
                     "again; with \"Check Changes\" off the row is written without this check.").arg(names);
        const qulonglong now = rowMarked.toULongLong(&has);
        if (!has || now > then)
            throw tr("This row holds long values, bytes or objects (%1), which TOra cannot compare with what it read, and the database says "
                     "that the row, or one stored close to it, was changed since this tab read its rows; a Commit of this tab "
                     "counts as such a change too. Nothing was posted, the change is still there. Refresh, look at the row, and "
                     "do it again.").arg(names);
    }
    if (!found->differ.isEmpty() && touch == Touch::Copy)
        throw tr("The row is not as the copy shows it: it was changed since it was duplicated (%1). Nothing was posted. "
                 "Refresh, and duplicate the row again.").arg(found->differ.join(QStringLiteral(", ")));
    if (!found->differ.isEmpty())
        throw tr("The row is not as it was read: somebody changed it since (%1). Nothing was posted, the change is still there. "
                 "Refresh, and edit it again.").arg(found->differ.join(QStringLiteral(", ")));
    return condition;
}

QString toResultTableData::byKey(toConnectionSubLoan &conn, const QList<toQValue> &key)
{
    static const QString CONJUNCTION = QString(" AND %1 = %2");
    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    QString condition;
    for (int i = 1; i < Model->getPriKeys().size() + 1 && i < key.size(); i++)
        condition += CONJUNCTION.arg(connTraits.quoteExact(Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString()),
                                     typedLiteral(conn, i, key.at(i), toSqlLiteral::Find));
    return condition;
}

std::shared_ptr<toQueryAbstr::Row> toResultTableData::readByKey(toConnectionSubLoan &conn, const QString &byKey)
{
    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    // The copy of the key, then each column by the name of its heading: a
    // value is put under the heading it was read for, also when the table's
    // columns are in another order or under other names than when the grid
    // read them. A column that is gone is the server's to refuse: each is
    // asked for as a column of the table (a bare name that is no column
    // may be read as something else, on PostgreSQL as the whole row of a
    // table of that name).
    const int cells = Model->headers().size();
    QStringList names;
    for (const QString &key : Model->getPriKeys())
        names << QStringLiteral("t.") + connTraits.quoteExact(key);
    for (int i = 1 + Model->getPriKeys().size(); i < cells; ++i)
        names << QStringLiteral("t.") + connTraits.quoteExact(Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString());
    const QString sql = QStringLiteral("SELECT %1 FROM %2.%3 t WHERE 1=1 %4")
                        .arg(names.join(QStringLiteral(", ")), connTraits.quoteExact(Owner), connTraits.quoteExact(Table), byKey);
    // (the step may be given up while it still runs: what it reads is its own)
    const auto row = std::make_shared<toQueryAbstr::Row>();
    const auto found = std::make_shared<int>(0);
    postStep([sql, row, found, cells](toConnectionSubLoan &loan) -> unsigned
    {
        toTestBarrier::at("post.readback");
        toQuery query(loan, sql, toQueryParams());
        if (query.eof() || query.columns() != cells - 1)
            return 0u;
        row->append(toQValue());
        for (int i = 1; i < cells; ++i)
            row->append(query.readValue());
        *found = query.eof() ? 1 : 2;
        return 0u;
    }, Step::Read, tr("Posting: reading the row back"));
    if (*found != 1)
        return nullptr;
    return row;
}

unsigned toResultTableData::commitUpdate(toConnectionSubLoan &conn, const toQueryAbstr::Row &asRead, const QSet<int> &opaque,
                                         const QList<toResultModelEdit::ChangeSet> &cells, QList<toQValue> &after)
{
    static const QString UPDATE = QString("UPDATE %1.%2 SET %3 WHERE 1=1 %4");
    static const QString ASSIGNMENT = QString("%1 = %2");

    // thrown: post() goes back to its savepoint and keeps the change; a 0
    // here let it clear the change and say it was posted
    if (!hasRowKey(asRead))
        throw tr("This row has not been read back since it was posted: nothing was posted. Refresh, then change it.");
    if (Model->getPriKeys().empty())
        throw tr("This table has no key to find its rows by (a view, or a table TOra does not know): nothing was posted, "
                 "the change is still there. Change it with an UPDATE in the SQL Editor.");
    keyIsExact();

    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    QStringList sqlValuePlaceHolders;
    for (const toResultModelEdit::ChangeSet &cell : cells)
    {
        // set new value in update statement
        if (cell.newValue.isNull())
            sqlValuePlaceHolders << ASSIGNMENT.arg(connTraits.quoteExact(cell.columnName), QString("NULL"));
        else
            // as a text in quotes, like the values of the key below and of a new
            // row: the database turns it into the type of the column. It stood
            // there bare, which only a number survived.
            sqlValuePlaceHolders << ASSIGNMENT.arg(connTraits.quoteExact(cell.columnName),
                                                   typedLiteral(conn, cell.column, toQValue(cell.newValue.editData()), toSqlLiteral::Store));
    }
    // the one row under the key, locked and as it was read
    QSet<int> written;
    for (const toResultModelEdit::ChangeSet &cell : cells)
        written << cell.column;
    const QString sqlCondPlaceHolders = lockedAsRead(conn, asRead, opaque, Touch::Change, written);

    // every place filled in one step: filled one after the other, a "%4" in
    // the new value took the key's condition into the text
    QString sql = UPDATE.arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), sqlValuePlaceHolders.join(QStringLiteral(", ")), sqlCondPlaceHolders);
    Logging->appendPlainText(sql);
    after.clear();
    // One change is one row. The row was locked and counted, but a second
    // one may have its key by the time the database writes (a row of a child
    // table on PostgreSQL, a key somebody dropped): thrown, so that the post
    // goes back to its savepoint and neither row is changed.
    const auto one = [](unsigned changed)
    {
        if (changed > 1)
            throw tr("The change was not made: by the time the database wrote it, %1 rows had the row's key, and each would have "
                     "been changed. Nothing was posted, the change is still there. Refresh to see the table as it is.").arg(changed);
        return changed;
    };
    // PostgreSQL returns the key the row has after the change, which a
    // trigger may have made another than the one typed or kept. A table
    // with a rule in place of its UPDATE takes no RETURNING: it is sent the
    // plain statement, which is found out behind a savepoint.
    if (conn.ParentConnection.providerIs("QPSQL"))
    {
        const QList<QString> &keys = Model->getPriKeys();
        QStringList names;
        for (const QString &name : keys)
            names << connTraits.quoteExact(name);
        QList<toQValue> answer;
        postBounded(QStringLiteral("SAVEPOINT tora_change"));
        try
        {
            postBounded(sql + QStringLiteral(" RETURNING ") + names.join(QStringLiteral(", ")), &answer, "post.change");
        }
        catch (const toConnection::exception &refused)
        {
            // (the server's code for it, not its words: they may quote anything)
            if (refused.sqlState() != QLatin1String("0A000"))
                throw;
            postBounded(QStringLiteral("ROLLBACK TO SAVEPOINT tora_change"));
            const unsigned rows = postBounded(sql, nullptr, "post.change");
            postBounded(QStringLiteral("RELEASE SAVEPOINT tora_change"));
            // The server counts what the rule wrote in the statement's place,
            // in whichever table, with the rows of this one: several are not
            // told apart, and the change is not made.
            if (rows > 1)
                throw tr("The change was not made: the database reports %1 rows for it. Either %1 rows had the row's key by then, or a "
                         "rule of the table writes several. Nothing was posted, the change is still there. Refresh to see the table "
                         "as it is.").arg(rows);
            return rows;
        }
        postBounded(QStringLiteral("RELEASE SAVEPOINT tora_change"));
        const unsigned rows = one(answer.size() / keys.size());
        if (rows == 1)
        {
            after << toQValue();
            for (int i = 0; i < keys.size(); ++i)
                after << toQValue(answer.at(i));
        }
        return rows;
    }
    // (none: the database had nothing to change in the row, or a trigger or a rule of the table kept it)
    return one(postBounded(sql, nullptr, "post.change"));
}

unsigned toResultTableData::commitAdd(toConnectionSubLoan &conn, toResultModelEdit::ChangeSet &change, QList<toQValue> &key,
                                      const QList<toQValue> &source)
{
    static const QString INSERT = QString("INSERT INTO %1.%2 ( %3 ) VALUES( %4 ) ");

    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    const toResultModel::HeaderList & Headers = Model->headers();
    // A cell nobody gave a value is left out, on every database: the column's
    // default, its identity or its expression gives the value. (An empty text
    // there is an error for a number on MySQL and PostgreSQL, and a NULL that
    // takes the default's place on Oracle.)
    const bool mysql = conn.ParentConnection.providerIs("QMYSQL");
    const bool postgres = conn.ParentConnection.providerIs("QPSQL");
    const bool oracle = conn.ParentConnection.providerIs("Oracle");

    // the columns the statement names, with the values it gives them
    QHash<QString, toQValue> sent;

    // A copied row: what the source held is the row, its NULLs too. The
    // columns the database fills itself are the exception: a computed one
    // takes no value at all, and a NULL is no number for an identity.
    QSet<QString> computed, numbered;
    // (all of them, in the table's order: an INVISIBLE one is among them)
    QStringList ordered;
    bool known = false;
    if ((mysql || postgres || oracle) && change.duplicated)
        try
        {
            // (Oracle marks an XMLTYPE column virtual as well, its content
            // lying in a hidden column beside it; a computed column is never
            // of a type that has an owner)
            const QString sql = oracle
                ? QString("SELECT column_name, CASE WHEN virtual_column = 'YES' AND data_type_owner IS NULL THEN 'computed' "
                          "WHEN identity_column = 'YES' THEN 'numbered' ELSE 'plain' END "
                          "FROM sys.all_tab_cols WHERE owner = %1 AND table_name = %2 AND user_generated = 'YES' "
                          "ORDER BY internal_column_id")
                        .arg(textLiteral(conn, Owner), textLiteral(conn, Table))
                : QString("SELECT column_name, %1 FROM information_schema.columns WHERE table_schema = %2 AND table_name = %3 "
                          "ORDER BY ordinal_position")
                        .arg(mysql ? "CASE WHEN COALESCE(generation_expression, '') <> '' THEN 'computed' "
                                     "WHEN extra LIKE '%auto_increment%' THEN 'numbered' ELSE '' END"
                                   : "CASE WHEN is_generated = 'ALWAYS' THEN 'computed' "
                                     "WHEN is_identity = 'YES' OR column_default LIKE 'nextval(%' THEN 'numbered' ELSE '' END",
                             textLiteral(conn, Owner), textLiteral(conn, Table));
            auto columns = std::make_shared<QList<QPair<QString, QString>>>();
            postStep([sql, columns](toConnectionSubLoan &loan)
            {
                toQuery own(loan, sql, toQueryParams());
                while (!own.eof())
                {
                    const QString name = (QString)own.readValue();
                    columns->append(qMakePair(name, (QString)own.readValue()));
                }
                return 0u;
            }, Step::Read);
            for (const auto &column : std::as_const(*columns))
            {
                ordered << column.first;
                if (column.second == "computed")
                    computed << column.first;
                else if (column.second == "numbered")
                    numbered << column.first;
                known = true;
            }
        }
        catch (const PostAbandoned &) { throw; }
        catch (...)
        {
            known = false;     // as a row typed by hand: NULLs are left to the defaults
        }

    // A cell of the new row as the statement writes it
    const auto written = [&](int i) -> QString
    {
        toQValue const &val = change.row[i].editData();
        // thrown, not 0: post() keeps the row and goes back to its savepoint
        if (val.isComplexType()) // If it's a complex type then it's not NULL
            throw tr("This table contains complex/user defined columns and can not be edited: nothing was posted");

        // a NULL somebody gave: as the literal, where '' would be an empty text
        if (change.row[i].isNull())
        {
            return QLatin1String("NULL");
        }
        // bytes (a row duplicated with its BLOB) as a hexadecimal literal,
        // X'00FF'. The cell itself: val above is its text.
        if (mysql && change.row[i].isBinary())
        {
            return QString::fromLatin1("X'%1'").arg(QString::fromLatin1(change.row[i].toByteArray().toHex()));
        }
        // PostgreSQL: bytea in its hexadecimal form, '\x00ff'
        if (postgres && change.row[i].isBinary())
        {
            return QString::fromLatin1("'\\x%1'").arg(QString::fromLatin1(change.row[i].toByteArray().toHex()));
        }
        // Oracle: the bytes of a duplicated row's BLOB or RAW, as hextoraw()
        if (!mysql && !postgres && change.row[i].isBinary() && !change.row[i].toByteArray().isEmpty())
        {
            return rowLiteral(conn, change.row[i]);
        }
        if (val.isBinary())
        {
            if (Headers[i].datatype.toUpper().contains("LOB"))
            {
                return ("empty_blob()");
            }

            throw tr("Unsupported datatype (%1): nothing was posted").arg(Headers[i].datatype);
        }

        // Everything else --> varchar. The header of this column is i, as
        // its name above; an empty CLOB is an empty one, a typed text is kept
        {
            // Oracle: a LOB that is NULL stays NULL; one of no length is an
            // empty LOB of the column's own kind
            if (!mysql && !postgres && Headers[i].datatype.toUpper().contains("LOB") && val.editData().isEmpty())
            {
                return change.row[i].isNull() ? QLatin1String("NULL")
                                        : Headers[i].datatype.toUpper().contains("BLOB") ? QLatin1String("empty_blob()")
                                        : QLatin1String("empty_clob()");
            }
            // a text longer than Oracle takes as one literal, for its CLOB
            if (conn.ParentConnection.providerIs("Oracle") && Headers[i].datatype.toUpper().contains("LOB")
                    && val.editData().toUtf8().size() > 4000)
            {
                return toSqlLiteral::longText(toSqlLiteral::Oracle, val.editData());
            }
            return typedLiteral(conn, i, val, toSqlLiteral::Store);
        }
    };
    // A row copied from one the table holds under a key is copied by the
    // database: only what was typed into the copy is written as a value.
    const bool copied = change.duplicated && !source.isEmpty();
    QStringList names, values;
    for (int i = 1 + Model->PriKeys.size(); i < change.row.size(); i++)
    {
        const QString name = Model->headerData(i, Qt::Horizontal, Qt::DisplayRole).toString();
        if (!change.given.contains(i))
        {
            if (copied)
                continue;
            if (known && computed.contains(name))
                continue;
            if (change.row[i].isNull() && (!known || numbered.contains(name)))
                continue;
        }
        names << name;
        // (a NULL the statement names is a value sent, not a column left out)
        if (change.row[i].isNull())
            sent.insert(name, toQValue());
        else if (!change.row[i].isBinary() && !change.row[i].isComplexType())
            sent.insert(name, toQValue(change.row[i].editData()));
        values << written(i);
    }

    QStringList quoted;
    for (const QString &name : std::as_const(names))
        quoted << connTraits.quoteExact(name);
    QString sql = INSERT.arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), quoted.join(QStringLiteral(", ")), values.join(QLatin1Char(',')));
    // The copy: every column the table has, also one the grid does not show,
    // from the row as it is stored now; not what the database computes or
    // numbers itself, unless a number was typed. (Oracle's INSERT ... SELECT
    // returns no address, so a block reads the row and inserts it.)
    QString copyBlock;
    if (copied)
    {
        if (!known)
            throw tr("The columns of %1.%2 could not be read from the dictionary: the row was not copied, nothing was posted.").arg(Owner, Table);
        QStringList into, from, fetched, given;
        // the typed cells that are not among the table's columns now
        QStringList gone = names;
        for (const QString &column : std::as_const(ordered))
        {
            int typed = -1;
            for (int at = 0; at < names.size() && typed < 0; ++at)
                if (names.at(at).compare(column, mysql ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0)
                    typed = at;
            if (typed >= 0)
                gone.removeAll(names.at(typed));
            if (typed < 0 && (computed.contains(column) || numbered.contains(column)))
                continue;
            into << connTraits.quoteExact(column);
            from << (typed >= 0 ? values.at(typed) : connTraits.quoteExact(column));
            given << (typed >= 0 ? values.at(typed) : QStringLiteral("tora_r.") + connTraits.quoteExact(column));
            if (typed < 0)
                fetched << connTraits.quoteExact(column);
        }
        if (!gone.isEmpty())
            throw tr("%1.%2 has no column %3 any more, and a value was typed into it: the row was not copied, nothing was posted. "
                     "Refresh to see the table as it is.").arg(Owner, Table, gone.join(QStringLiteral(", ")));
        const QString where = byKey(conn, source);
        sql = QStringLiteral("INSERT INTO %1.%2 ( %3 ) SELECT %4 FROM %1.%2 WHERE 1=1 %5")
              .arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), into.join(QStringLiteral(", ")), from.join(QStringLiteral(", ")), where);
        if (oracle)
            copyBlock = QStringLiteral("DECLARE CURSOR tora_c IS SELECT %3 FROM %1.%2 WHERE 1=1 %4; tora_r tora_c%ROWTYPE; "
                                       "tora_a VARCHAR2(4000); tora_n PLS_INTEGER := 0; "
                                       "BEGIN OPEN tora_c; FETCH tora_c INTO tora_r; "
                                       "IF tora_c%FOUND THEN INSERT INTO %1.%2 ( %5 ) VALUES ( %6 ) RETURNING ROWID INTO tora_a; "
                                       "tora_n := SQL%ROWCOUNT; END IF; CLOSE tora_c; "
                                       ":tora_address<char[4000],out> := tora_a; :tora_rows<int,out> := tora_n; END;")
                        .arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table),
                             fetched.isEmpty() ? QStringLiteral("1 tora_one") : fetched.join(QStringLiteral(", ")), where,
                             into.join(QStringLiteral(", ")), given.join(QStringLiteral(", ")));
    }
    Logging->appendPlainText(sql);

    // The key of the new row, by which it is read back, is what the database
    // returns for it: Oracle its address, PostgreSQL and MariaDB the columns
    // of the key. Where the statement returns nothing (MySQL) the key is the
    // one that was given, or the number the database counted for it.
    const QList<QString> &keys = Model->getPriKeys();
    unsigned rows = 0;
    key.clear();
    const auto none = [&]()
    {
        // thrown, so that the post goes back to its savepoint and the row stays in edit
        if (copied)
            throw tr("The row this one was copied from is no longer in the table, or the table stored no copy of it: nothing was "
                     "posted, the row is still in edit. Refresh to see the table as it is.");
        throw tr("The database took the new row and stored none: a trigger or a rule of the table left it out. Nothing was "
                 "posted, the row is still in edit. Add it with an INSERT in the SQL Editor to see what the table does with it.");
    };
    // One Duplicate is one row. A second row that has the source's key by
    // the time the database copies is thrown too: the post goes back to its
    // savepoint and neither copy stays.
    const auto one = [&](unsigned stored)
    {
        if (stored == 0)
            none();
        if (copied && stored > 1)
            throw tr("The copy was not made: by the time the database copied the row, %1 rows had its key, and each would have "
                     "been stored. Nothing was posted, the row is still in edit. Refresh to see the table as it is.").arg(stored);
    };
    const char *copying = copied ? "post.copy" : nullptr;
    if (oracle && keys.contains(QStringLiteral("ROWID")))
    {
        QList<toQValue> answer;
        try
        {
            postBounded(copied ? copyBlock : QStringLiteral("BEGIN %1 RETURNING ROWID INTO :tora_address<char[4000],out>; "
                                                            ":tora_rows<int,out> := SQL%ROWCOUNT; END;").arg(sql), &answer, copying);
        }
        catch (const QString &refused)
        {
            // a view whose rows a trigger stores returns no address: as before, and not read back
            if (refused.contains(QLatin1String("ORA-22816")))
            {
                rows = postBounded(sql, nullptr, copying);
                one(rows);
                return rows;
            }
            // (the block is TOra's: its line, the outermost of the stack and so the
            // last, is no part of what the database said about the row)
            static const QRegularExpression ownLine(QStringLiteral("\\s*ORA-06512: at line 1\\b(?!.*ORA-06512: at line 1\\b)"),
                                                    QRegularExpression::DotMatchesEverythingOption);
            QString said = refused;
            said.remove(ownLine);
            throw said;
        }
        rows = answer.size() == 2 ? answer.at(1).toInt() : 0;
        if (rows == 0)
            none();
        key << toQValue();
        for (const QString &name : keys)
            key << (name == QLatin1String("ROWID") ? toQValue(answer.at(0).editData()) : toQValue());
        return rows;
    }
    static const QRegularExpression mariaVersion(QStringLiteral("(\\d+)\\.(\\d+)(?:\\.\\d+)?-MariaDB"), QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch maria = mysql ? mariaVersion.match(conn.ParentConnection.version()) : QRegularExpressionMatch();
    const bool returns = !keys.isEmpty()
                         && (postgres || (maria.hasMatch() && (maria.captured(1).toInt() > 10 || (maria.captured(1).toInt() == 10 && maria.captured(2).toInt() >= 5))));
    if (returns)
    {
        QStringList names;
        for (const QString &name : keys)
            names << connTraits.quoteExact(name);
        QList<toQValue> answer;
        // A table with a rule in place of its INSERT takes no RETURNING: it is
        // sent the plain INSERT, and the row is not read back. PostgreSQL
        // gives up the transaction's work at an error, so that is found out
        // behind a savepoint.
        if (postgres)
            postBounded(QStringLiteral("SAVEPOINT tora_add"));
        try
        {
            postBounded(sql + QStringLiteral(" RETURNING ") + names.join(QStringLiteral(", ")), &answer, copying);
        }
        catch (const toConnection::exception &refused)
        {
            if (!postgres || refused.sqlState() != QLatin1String("0A000"))
                throw;
            postBounded(QStringLiteral("ROLLBACK TO SAVEPOINT tora_add"));
            rows = postBounded(sql, nullptr, copying);
            postBounded(QStringLiteral("RELEASE SAVEPOINT tora_add"));
            one(rows);
            return rows;
        }
        if (postgres)
            postBounded(QStringLiteral("RELEASE SAVEPOINT tora_add"));
        rows = answer.size() / keys.size();
        one(rows);
        if (rows == 1)
        {
            key << toQValue();
            for (int i = 0; i < keys.size(); ++i)
                key << toQValue(answer.at(i));
        }
        return rows;
    }
    // MySQL returns nothing of the row. The key as it was typed is the new
    // row's only when no row had it before: a trigger may give the row
    // another one. The number the server counts is asked of the server, and
    // set to none first: it would else still be an earlier statement's.
    const bool keyed = mysql && !keys.isEmpty();
    QList<toQValue> given;
    given << toQValue();
    QSet<int> typed;
    bool held = false;
    if (keyed)
    {
        for (int i = 0; i < keys.size(); ++i)
        {
            const QString part = Model->headerData(i + 1, Qt::Horizontal, Qt::DisplayRole).toString();
            const auto found = sent.constFind(part);
            // a part of the key nobody typed into a copied row is the source's, unless the server numbers it
            const bool fromSource = copied && found == sent.constEnd()
                                    && std::none_of(numbered.constBegin(), numbered.constEnd(), [&part](const QString &name)
            {
                return name.compare(part, Qt::CaseInsensitive) == 0;
            });
            given << (found != sent.constEnd() ? toQValue(found.value()) : fromSource ? source.value(i + 1) : toQValue());
            if (fromSource ? !source.value(i + 1).isNull() : found != sent.constEnd() && !found.value().isNull())
                typed << i + 1;
        }
        if (typed.size() == keys.size())
            held = keyHeld(conn, given);
        QList<toQValue> answered;
        postBounded(QStringLiteral("SELECT LAST_INSERT_ID(0)"), &answered, nullptr, Step::Read);
    }
    rows = postBounded(sql, nullptr, copying);
    one(rows);
    if (!keyed)
        return rows;
    QList<toQValue> counted;
    postBounded(QString("SELECT column_name, LAST_INSERT_ID() FROM information_schema.columns "
                        "WHERE table_schema = %1 AND table_name = %2 AND extra LIKE '%auto_increment%'")
                .arg(textLiteral(conn, Owner), textLiteral(conn, Table)), &counted, nullptr, Step::Read);
    if (counted.size() == 2 && !counted.at(1).isNull() && counted.at(1).editData() != QLatin1String("0"))
        for (int i = 0; i < keys.size(); ++i)
            if (keys.at(i).compare(counted.at(0).editData(), Qt::CaseInsensitive) == 0)
            {
                // a number counted for this row is no other row's
                given[i + 1] = toQValue(counted.at(1).editData());
                typed << i + 1;
                held = false;
            }
    if (typed.size() == keys.size() && !held)
        key = given;
    return rows;
}

// Whether a row has this key now. Asked before a statement that gives a row
// the key: a row found under it afterwards is the statement's only when
// there was none. The row that is given it (self, its key so far) is not
// counted: a text in another case may be the key it has.
bool toResultTableData::keyHeld(toConnectionSubLoan &conn, const QList<toQValue> &key, const QList<toQValue> &self)
{
    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    QList<toQValue> answer;
    postBounded(QStringLiteral("SELECT COUNT(*) FROM %1.%2 WHERE 1=1 %3%4").arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), byKey(conn, key),
                self.isEmpty() ? QString() : QStringLiteral(" AND NOT (1=1 %1)").arg(byKey(conn, self))), &answer, nullptr, Step::Look);
    return answer.size() != 1 || answer.at(0).editData() != QLatin1String("0");
}

unsigned toResultTableData::commitDelete(toConnectionSubLoan &conn, const toQueryAbstr::Row &asRead, const QSet<int> &opaque)
{
    static const QString DELETESTAT = QString::fromLatin1("DELETE FROM %1.%2 WHERE 1=1 %3");
    // thrown: post() goes back to its savepoint and keeps the change; a 0
    // here let it clear the change and say it was posted
    if (!hasRowKey(asRead))
        throw tr("This row has not been read back since it was posted: nothing was posted. Refresh, then change it.");
    if (Model->getPriKeys().empty())
        throw tr("This table has no key to find its rows by (a view, or a table TOra does not know): nothing was posted, "
                 "the change is still there. Change it with an UPDATE in the SQL Editor.");
    keyIsExact();

    toConnectionTraits const& connTraits = conn.ParentConnection.getTraits();
    // the one row under the key, locked and as it was read
    QString sql = DELETESTAT.arg(connTraits.quoteExact(Owner), connTraits.quoteExact(Table), lockedAsRead(conn, asRead, opaque, Touch::Delete));
    Logging->appendPlainText(sql);
    // Thrown, so that the post goes back to its savepoint.
    const unsigned deleted = postBounded(sql, nullptr, "post.delete");
    // (PostgreSQL counts what a rule in place of the DELETE wrote, in whichever table)
    if (deleted > 1 && conn.ParentConnection.providerIs("QPSQL"))
        throw tr("The row was not deleted: the database reports %1 rows for it. Either %1 rows had its key by then, or a rule "
                 "of the table writes several. Nothing was posted. Refresh to see the table as it is.").arg(deleted);
    if (deleted > 1)
        throw tr("The row was not deleted: by the time the database deleted it, %1 rows had its key, and each would have "
                 "been deleted. Nothing was posted. Refresh to see the table as it is.").arg(deleted);
    if (deleted != 1)
        throw tr("The database deleted no row: a trigger or a rule of the table kept it. Nothing was posted.");
    return 1;
}
