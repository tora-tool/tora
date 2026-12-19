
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

#include "docklets/toviewconnections.h"
#include "core/toicons.h"
#include "core/toconnectionmodel.h"
#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/tooracleconst.h"
#include "core/utils.h"
#include "core/toglobalevent.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/tosavedpasswords.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QPointer>

#include <QHeaderView>
#include <QTableView>
#include <QSortFilterProxyModel>
#include "main/tonewconnection.h"

REGISTER_VIEW("Connection", toViewConnections);

toViewConnections::toViewConnections(QWidget *parent,
                                     toWFlags flags)
    : toDocklet(tr("Connections"), parent, flags)
{
    setObjectName("Connections Docklet");

    TableView = new QTableView(this);
    setFocusProxy(TableView);

    Model = toNewConnection::proxyModel();
    toNewConnection::connectionModel()->readConfig();
    TableView->setModel(Model);

    TableView->horizontalHeader()->setStretchLastSection(true);
    TableView->horizontalHeader()->setHighlightSections(false);
    TableView->verticalHeader()->setVisible(false);
    TableView->hideColumn(0);
    TableView->hideColumn(5);
    // which kind of database a row is, after the columns it is found by
    TableView->horizontalHeader()->moveSection(1, 4);

    TableView->setSelectionBehavior(QAbstractItemView::SelectRows);
    TableView->setSelectionMode(QAbstractItemView::ContiguousSelection);
    TableView->setAlternatingRowColors(true);
    toNewConnection::styleHistory(TableView);

    connect(TableView,
            &QAbstractItemView::activated,
            this,
            &toViewConnections::handleActivated);

    setWidget(TableView);
}


QIcon toViewConnections::icon() const
{
    return toIcons::icon("connections");
}


QString toViewConnections::name() const
{
    return tr("Connections");
}


void toViewConnections::handleActivated(const QModelIndex &index)
{
    if (!index.isValid())
        return;

    QModelIndex baseIndex = toNewConnection::proxyModel()->index(index.row(), 0);
    int ind = toNewConnection::proxyModel()->data(baseIndex, Qt::DisplayRole).toInt();
    toConnectionOptions opt = toNewConnection::connectionModel()->availableConnection(ind);

    QString database = opt.database;
    QString host     = opt.host;
    QString provider = opt.provider;

    if (opt.port)
        host += ":" + QString::number(opt.port);

    if (provider == ORACLE_INSTANTCLIENT)
    {
        // create the rest of the connect string. this will work
        // without an ORACLE_HOME.

        database = "//" + host + "/" + database;
        host = "";
    }

    if (opt.provider.startsWith("Oracle"))
        provider = "Oracle";

    // checks for existing connection
    QList<toConnection*> const& connections = toConnectionRegistrySing::Instance().connections();
    for (toConnection *conn : std::as_const(connections))
    {
        try
        {
            if (conn->user() == opt.username &&
                    conn->provider() == provider &&
                    conn->host() == host &&
                    conn->database() == database &&
                    (opt.schema.isEmpty() || (conn->defaultSchema() == opt.schema)))
            {
                toGlobalEventSingle::Instance().createDefaultTool();
                emit activated();
                return;
            }
        }
        catch (...) {}
    }

    // with the password the keychain holds for it, which answers later (it
    // may ask the user first); without one saved, as before, with none
    QPointer<toViewConnections> self(this);
    const auto connectWith = [self, provider, opt, host, database](const QString &password)
    {
        try
        {
            toConnection *retCon = new toConnection(
                provider,
                opt.username,
                password,
                host,
                database,
                opt.schema,
                opt.color,
                opt.options);

            if (retCon)
                toGlobalEventSingle::Instance().addConnection(retCon, true);
            if (self)
                emit self->activated();
        }
        TOCATCH;
    };
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::SavePasswordBool).toBool() && toSavedPasswords::possible())
        toPasswordStore::instance().read(toSavedPasswords::key(opt.provider, opt.username, opt.host, opt.port, opt.database),
                                         [connectWith](const toPasswordStore::Outcome &read)
        {
            if (!read.ok && !read.missing)
                Utils::toStatusMessage(QCoreApplication::translate("toViewConnections", "The saved password could not be read from the keychain: %1").arg(read.error));
            connectWith(read.ok ? read.password : QString());
        });
    else
        connectWith(QString());
}
