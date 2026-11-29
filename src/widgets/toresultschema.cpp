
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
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

#include <QtCore/QSettings>


toResultSchema::toResultSchema(QWidget *parent, const char *name)
    : toResultCombo(parent, name)
{
    if(name == NULL)
        setObjectName("toResultSchema");

    setToolTip(tr("Schema"));
    setSQL(toSQL::sql(toSQL::TOSQL_USERLIST));

    toConnection &conn = toConnection::currentConnection(parent);
    ConnectionKey =
        conn.provider() + "-" +
        conn.user() + "-" +
        conn.host() + "-" +
        conn.database();

	if (!handled())
		additionalItem("unsupported");

    QString sel = conn.defaultSchema();

    if (sel.isEmpty())
    {
        QSettings s;
        sel = s.value("schema/" + ConnectionKey).toString();
    }

    if (sel.isEmpty())
    {
        if (conn.providerIs("QMYSQL"))
        {
            sel = conn.database();
        }
        else if (conn.providerIs("QODBC"))
        {
            sel = "unsupported";
        } else {
            sel = conn.user();
        }
    }

    // Oracle usernames are always in upper case
    if (conn.providerIs("Oracle") || conn.providerIs("SapDB"))
        sel = sel.toUpper();

    setSelected(sel);
    setParams(toQueryParams()); // sets QueryReady = true;
    if (SelectedFound)
        conn.setDefaultSchema(sel);

    // What the user chooses is the schema of the connection from then on,
    // and is remembered. Only what the user chooses: while the list is
    // filled its first entry is the current one for a moment (ANONYMOUS, on
    // Oracle), and that was taken for a choice whenever the list came from
    // the database and not from the cache - on a slow line, as a rule. Every
    // tool opened after it then showed that schema.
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
    if (schema.isEmpty())
        return;
    // an entry a tool added to the list ("All", "Any") is that tool's, not a schema
    if (Additional.contains(schema))
        return;
    QSettings s;
    s.setValue("schema/" + ConnectionKey, schema);
    if (SelectedFound)
        connection().setDefaultSchema(schema);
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
    fallBackToOwn();
    toResultCombo::slotQueryDone(); // Combo list changed => do select the right field
}

void toResultSchema::fallBackToOwn()
{
    if (Selected.isEmpty() || findText(Selected) >= 0)
        return;
    const QString own = connection().providerIs("Oracle") || connection().providerIs("SapDB") ? connection().user().toUpper() : connection().user();
    const int at = findText(own);
    if (at < 0)
        return;
    const QString wrong = Selected;
    const bool blocked = blockSignals(true);
    setCurrentIndex(at);
    blockSignals(blocked);
    Selected = own;
    SelectedFound = true;
    // what was remembered, and what the connection was told at the start, are put right
    if (connection().defaultSchema() == wrong)
        connection().setDefaultSchema(own);
    QSettings s;
    if (s.value("schema/" + ConnectionKey).toString() == wrong)
        s.setValue("schema/" + ConnectionKey, own);
}

void toResultSchema::slotQueryDone(void)
{
    QAbstractItemModel const* m = model();
    QList<toCache::CacheEntry*> entries;
    bool isOracle = connection().providerIs("Oracle");

    for (int i = 0; i < m->rowCount(); i++)
    {
        QModelIndex idx = m->index(i, 0);
        QString s = m->data(idx).toString();
        if (Additional.contains(s))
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
    fallBackToOwn();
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
    else if (connection().providerIs("QMYSQL"))
        setSelected(connection().database());
    else if (connection().providerIs("Oracle") || connection().providerIs("SapDB"))
        setSelected(connection().user().toUpper());
    else
        setSelected(connection().user());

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
        TLOG(1,toDecorator,__HERE__) << "       Ignored exception." << std::endl;
    }
}
