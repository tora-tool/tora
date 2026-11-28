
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

#include "core/tometadatastore.h"

#include <QtCore/QUuid>
#include <QtCore/QVariant>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

toMetadataStore::toMetadataStore(const QString &file)
    : m_name("toMetadataStore-" + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", m_name);
    db.setDatabaseName(file);
    if (!db.open())
        return;
    QSqlQuery query(db);
    m_open = query.exec("create table if not exists entry ("
                        " connection text not null, key text not null,"
                        " owner text, object text, change_mark text, read_at integer, value blob,"
                        " primary key (connection, key))");
}

toMetadataStore::~toMetadataStore()
{
    {
        QSqlDatabase db = QSqlDatabase::database(m_name, false);
        if (db.isValid())
            db.close();
    }
    QSqlDatabase::removeDatabase(m_name);
}

bool toMetadataStore::isOpen() const
{
    return m_open;
}

toMetadataStore::Entry toMetadataStore::get(const QString &connection, const QString &key) const
{
    Entry entry;
    if (!m_open)
        return entry;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    query.prepare("select owner, object, change_mark, read_at, value from entry where connection = ? and key = ?");
    query.addBindValue(connection);
    query.addBindValue(key);
    if (!query.exec() || !query.next())
        return entry;
    entry.found = true;
    entry.owner = query.value(0).toString();
    entry.object = query.value(1).toString();
    entry.changeMark = query.value(2).toString();
    entry.readAt = QDateTime::fromSecsSinceEpoch(query.value(3).toLongLong());
    entry.value = query.value(4).toByteArray();
    return entry;
}

void toMetadataStore::put(const QString &connection, const QString &key, const Entry &entry)
{
    if (!m_open)
        return;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    query.prepare("insert or replace into entry (connection, key, owner, object, change_mark, read_at, value)"
                  " values (?, ?, ?, ?, ?, ?, ?)");
    query.addBindValue(connection);
    query.addBindValue(key);
    query.addBindValue(entry.owner);
    query.addBindValue(entry.object);
    query.addBindValue(entry.changeMark);
    query.addBindValue(entry.readAt.toSecsSinceEpoch());
    query.addBindValue(entry.value);
    query.exec();
}

void toMetadataStore::remove(const QString &connection, const QString &key)
{
    if (!m_open)
        return;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    query.prepare("delete from entry where connection = ? and key = ?");
    query.addBindValue(connection);
    query.addBindValue(key);
    query.exec();
}

void toMetadataStore::forget(const QString &connection)
{
    if (!m_open)
        return;
    QSqlQuery query(QSqlDatabase::database(m_name, false));
    query.prepare("delete from entry where connection = ?");
    query.addBindValue(connection);
    query.exec();
}
