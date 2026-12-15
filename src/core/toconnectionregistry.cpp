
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

#include "core/toconnectionregistry.h"
#include "core/tosingletonimpl.h"
#include "core/toconnection.h"
#include "core/utils.h"
#include "ts_log/ts_log_utils.h"

#include <QAction>

toConnectionRegistry::~toConnectionRegistry()
{
    Utils::toBusy::m_enabled = false;
    int size = m_ConnectionsList.size();
    Q_UNUSED(size);
}

bool toConnectionRegistry::isEmpty() const
{
    return m_ConnectionsList.empty();
}

void toConnectionRegistry::changeConnection(toConnection const&conn)
{
    Q_ASSERT_X(m_ConnectionsMap.contains(conn.connectionOptions())
               , qPrintable(__QHERE__)
               , qPrintable(QString("Unregistered connection(change): %1").arg(conn.connectionOptions().toString())));

    int oldIdx = m_currentConnection.row();
    m_currentConnection = index(m_ConnectionsList.indexOf(const_cast<toConnection*>(&conn)));
    if (oldIdx != m_currentConnection.row())
    {
        emit activeConnectionChanged(m_currentConnection);
        emit activeConnectionChanged(m_currentConnection.row());
    }
}

int toConnectionRegistry::rowCount(const QModelIndex &) const
{
    return m_ConnectionsList.size();
}

void toConnectionRegistry::addConnection(toConnection *conn)
{
    conn->setParent(this);

    if (m_refuseNew)
    {
        conn->setParent(nullptr);
        conn->retire();
        throw tr("TOra is closing.");
    }
    if (m_ConnectionsMap.contains(conn->connectionOptions()))
    {
        const toConnectionOptions &options = conn->connectionOptions();
        const QString which = options.port > 0 ? QString("%1@%2:%3").arg(options.username, options.database).arg(options.port)
                                               : QString("%1@%2").arg(options.username, options.database);
        conn->setParent(nullptr);
        conn->retire();
        throw tr("This connection is already open: %1. Use its tab, or connect as another user or to another schema.").arg(which);
    }

    //	if(m_ConnectionsList.empty())
    //		m_currentConnection = conn->connectionOptions();

    beginInsertRows(QModelIndex(), m_ConnectionsList.size(), m_ConnectionsList.size());
    m_ConnectionsMap.insert(conn->connectionOptions(), conn);
    m_ConnectionsList.append(conn);
    m_currentConnection = index(m_ConnectionsList.size()-1);
    endInsertRows();
    conn->activate();
    emit activeConnectionChanged(m_currentConnection);
    emit activeConnectionChanged(m_currentConnection.row());
}

void toConnectionRegistry::discard(toConnection *conn)
{
    conn->setParent(nullptr);
    conn->retire();
}

QList<QPointer<toConnection>> toConnectionRegistry::closedInUse()
{
    m_closed.removeAll(QPointer<toConnection>());
    return m_closed;
}

void toConnectionRegistry::removeConnection(toConnection *conn)
{
//	QString const& description = conn->description();

    QList<toConnectionOptions> conns = m_ConnectionsMap.keys(conn);
    if (conns.size() != 1 || !m_ConnectionsList.contains(conn))
    {
        conn->setParent(this);
        throw QString("Unregistered connection for removal: %1").arg(conn->description());
    }

    int pos = m_ConnectionsList.indexOf(conn);

    // TODO if TCP connection is lost this can hang "forever" - preventing application exit
    // There must be some ugly way of doing this asynchronously in bg thread:
    // conn->setParent(NULL); conn->setThread(<something>);
    // emit something and then wait for threads response

    // The object is deleted when its last use is gone; until then it belongs
    // to nobody's children, so that the registry's end does not delete it.
    const QPointer<toConnection> closed(conn);
    if (!conn->retire())
        return;
    if (closed)
    {
        closed->setParent(nullptr);
        m_closed.removeAll(QPointer<toConnection>());
        m_closed.append(closed);
    }

    beginRemoveRows(QModelIndex(), pos, pos);
    int mRemoved = m_ConnectionsMap.remove(conns.at(0));
    Q_UNUSED(mRemoved);
    m_ConnectionsList.removeAt(pos);
    m_currentConnection = index((std::min<qsizetype>)(pos, m_ConnectionsList.size()-1));
    endRemoveRows();
    emit activeConnectionChanged(m_currentConnection);
    emit activeConnectionChanged(m_currentConnection.row());
}

QVariant toConnectionRegistry::data(const QModelIndex &idx, int role) const
{
    static QVariant nothing;

    Q_ASSERT_X(idx.row() < m_ConnectionsList.size(), qPrintable(__QHERE__), "index out of range");

    switch (role)
    {
        case Qt::DisplayRole:
            return QVariant(m_ConnectionsList.at(idx.row())->description());
        case Qt::DecorationRole:
            {
                QString const& color = m_ConnectionsList.at(idx.row())->color();
                return QVariant(Utils::connectionColorPixmap(color));
            }
        case Qt::UserRole:
            return QVariant::fromValue(m_ConnectionsList.at(idx.row())->connectionOptions());
        default:
            return nothing;
    }
}

toConnection& toConnectionRegistry::currentConnection()
{
    if (m_ConnectionsList.empty() || m_currentConnection.row() == -1)
        throw tr("Can't find active connection");
    return *m_ConnectionsList.at(m_currentConnection.row());
}

toConnection& toConnectionRegistry::connection(const toConnectionOptions &opt)
{
    if ( m_ConnectionsMap.contains(opt))
        return *m_ConnectionsMap.value(opt);
    throw tr("Couldn't find specified connectionts (%1)").arg(opt.toString());
}

void toConnectionRegistry::slotViewIndexChanged(int idx)
{
    Q_ASSERT_X(idx < m_ConnectionsList.size(), qPrintable(__QHERE__), qPrintable(QString("Connection index out of range: %1").arg(idx)));

    int oldIdx = m_currentConnection.row();
    if (idx == -1)
    {
        m_currentConnection = QModelIndex();
        Q_ASSERT_X(m_ConnectionsMap.empty() && m_ConnectionsList.empty()
                   , qPrintable(__QHERE__)
                   , "Dangling connection found");
    }
    else
    {
        m_currentConnection = index(idx);
        Q_ASSERT_X(m_ConnectionsMap.contains(data(m_currentConnection, Qt::UserRole).value<toConnectionOptions>())
                   , qPrintable(__QHERE__)
                   , "Can't find active connection");
    }

    if (oldIdx != idx)
    {
        emit activeConnectionChanged(m_currentConnection);
        emit activeConnectionChanged(m_currentConnection.row());
    }
}

QList<toConnection*> const& toConnectionRegistry::connections(void) const
{
    return m_ConnectionsList;
}


// The only instance, see core/tosingleton.h
template class toSingleton<toConnectionRegistry>;
