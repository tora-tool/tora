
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

#include "widgets/toresultschema.h"
#include "core/utils.h"
#include "core/toconnection.h"

#include <QtGui/QWheelEvent>


toResultSchema::toResultSchema(QWidget *parent, const char *name)
    : toResultCombo(parent, name)
{
    if(name == NULL)
        setObjectName("toResultSchema");

    setToolTip(tr("Schema"));
    // with no schema chosen none is shown: the first of the list is not taken for it
    setPlaceholderText(tr("(no schema)"));
    LogName = QString::fromLatin1("Schema list");
    setSQL(toSQL::sql(toSQL::TOSQL_USERLIST));

    toConnection &conn = toConnection::currentConnection(parent);

	if (!handled())
		additionalItem("unsupported");

    // The schema the connection was given, or chosen in another tool, else the own
    QString sel = conn.defaultSchema();

    if (sel.isEmpty())
    {
        if (conn.providerIs("QODBC"))
            sel = "unsupported";
        else
            sel = conn.ownSchema();
    }

    // Oracle usernames are always in upper case
    if (conn.providerIs("Oracle") || conn.providerIs("SapDB"))
        sel = sel.toUpper();

    setSelected(sel);
    setParams(toQueryParams()); // sets QueryReady = true;
    if (SelectedFound)
        conn.setDefaultSchema(sel);

    // Only explicit user selection changes the connection schema. Populating the
    // list can temporarily select its first entry.
    connect(this, &QComboBox::textActivated,
            this, &toResultSchema::updateLastSchema);

    connect(&(connection().getCache()), &toCache::userListRefreshed,
            this, &toResultSchema::slotUsersFromCache);
    setFocusPolicy(Qt::NoFocus);
}

void toResultSchema::query(const QString &sql, toQueryParams const& param)
{
    // do not call setSqlAndParams twice in a row. (also called from toResultCombo::query)
    //if (!setSqlAndParams(sql, param))
    //	return ;

    // MySQL way
    if (connection().getCache().userListExists(toCache::DATABASES))
    {
        slotUsersFromCache();
    }
    // Oracle way
    else if (connection().getCache().userListExists(toCache::USERS))
    {
    	slotUsersFromCache();
    }
    else
    {
        toResultCombo::query(sql, param);
    }
}

void toResultSchema::updateLastSchema(const QString &schema)
{
    // Keep schema selection local to this tool. New worksheets resolve
    // unqualified names using the connection's configured schema.
    Q_UNUSED(schema);
}

void toResultSchema::slotUsersFromCache(void)
{
    SelectedFound = false;
    blockSignals(true); // Do not emit currentIndexChanged when 1st field is inserted
    clear();
    addItems(Additional);
    for (int i = 0; i < Additional.count(); i++)
        if (Additional[i] == Selected)
            setCurrentIndex(i);
    holdChosen();

    QStringList users;

    if (connection().providerIs("Oracle"))
    	users = connection().getCache().userList(toCache::USERS);
    else
    	users = connection().getCache().userList(toCache::DATABASES);

    for (QStringList::iterator i = users.begin(); i != users.end(); i++)
    {
        QString t = (*i);
        addItem(t);
        if (t == Selected)
        {
            setCurrentIndex(count() - 1);
            SelectedFound = true;
        }
    }
    logRead(QString::fromLatin1("filled from the names TOra holds, %1 entries").arg(count()));
    settleChosen();
    toResultCombo::slotQueryDone(); // Combo list changed => do select the right field
}

void toResultSchema::listEmptied()
{
    holdChosen();
    // what is shown stays the same while the rows arrive, so a choice made meanwhile is heard
    blockSignals(false);
}

void toResultSchema::holdChosen()
{
    Held = -1;
    if (Selected.isEmpty())
    {
        setCurrentIndex(Additional.isEmpty() ? -1 : 0);
        return;
    }
    if (Additional.contains(Selected))
        return;
    addItem(Selected);
    Held = count() - 1;
    setCurrentIndex(Held);
}

void toResultSchema::settleChosen()
{
    if (Held < 0 || Held >= count())
        return;
    const QString held = itemText(Held);
    int listed = -1;
    for (int i = 0; i < count() && listed < 0; ++i)
        if (i != Held && itemText(i) == held)
            listed = i;
    // a schema the list does not have stays, as long as it is the one chosen
    if (listed < 0 && held == Selected)
        return;
    if (currentIndex() == Held)
        setCurrentIndex(listed >= 0 ? listed : findText(Selected, Qt::MatchExactly | Qt::MatchCaseSensitive));
    const int at = Held;
    Held = -1;
    removeItem(at);
}

void toResultSchema::wheelEvent(QWheelEvent *e)
{
    e->ignore();
}

void toResultSchema::slotQueryDone(void)
{
    settleChosen();
    QAbstractItemModel const* m = model();
    QList<toCache::CacheEntry*> entries;
    bool isOracle = connection().providerIs("Oracle");

    for (int i = 0; i < m->rowCount(); i++)
    {
        QModelIndex idx = m->index(i, 0);
        QString s = m->data(idx).toString();
        if (Additional.contains(s) || i == Held)
            continue;
        if (isOracle)
        	entries << new toCacheEntryUser(s);
        else
        	entries << new toCacheEntryDatabase(s);
    }

    if (isOracle)
    	connection().getCache().upsertUserList(entries);
    else
    	connection().getCache().upsertUserList(entries, toCache::DATABASES);
    toResultCombo::slotQueryDone();
}

void toResultSchema::connectionChanged(void)
{
    if ( !connection().defaultSchema().isEmpty())
    {
        // No need to upperize the string. Oracle has it uppercased already,
        // mysql nad pgsql require it as lowercase.
        setSelected(connection().defaultSchema());//.toUpper());
    }
    else
        setSelected(connection().ownSchema());

    toResultCombo::connectionChanged();
}

void toResultSchema::refresh(void)
{
    try
    {
        toResultCombo::refresh();
    }
    catch (...)
    {
        logRead(QString::fromLatin1("read ended with an exception"));
        TLOG(1,toDecorator,__HERE__) << "       Ignored exception." << std::endl;
    }
}
