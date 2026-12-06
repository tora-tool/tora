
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

#include "connection/toqmysqlprovider.h"
#include "connection/toqmysqlsetting.h"
#include "connection/toqmysqltraits.h"
#include "connection/toqsqlconnection.h"
#include "connection/toqsqlprovider.h"
#include "connection/toqmysqlconnection.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>

#define QT_DRIVER_NAME "QMYSQL"

QString toQMySqlProvider::m_name = QT_DRIVER_NAME;
QString toQMySqlProvider::m_displayName = MYSQL_PROVIDER;

toQMySqlProvider::toQMySqlProvider(toConnectionProviderFinder::ConnectionProvirerParams const& p)
    : toQSqlProvider(p)
{}

bool toQMySqlProvider::initialize()
{
    // A package that carries Qt's MySQL driver (Windows, macOS) carries the
    // plugins of MariaDB Connector/C beside the providers: the ways to log
    // in other than the old native password, caching_sha2_password among
    // them, which MySQL 8 uses for every account. The library looks for
    // them where it was built; it is told where they are here, unless the
    // user's environment says so already.
#ifdef PROVIDERS_RELATIVE_PATH
    if (qEnvironmentVariableIsEmpty("MARIADB_PLUGIN_DIR"))
    {
        const QString folder = QDir::cleanPath(QCoreApplication::applicationDirPath()
                                               + QLatin1String("/" PROVIDERS_RELATIVE_PATH "/mariadb"));
        if (QDir(folder).exists())
            qputenv("MARIADB_PLUGIN_DIR", QDir::toNativeSeparators(folder).toLocal8Bit());
    }
#endif
    return true;
}

QMap<QString,QString> toQMySqlProvider::defaultConnection() const
{
	QMap<QString,QString> retval;
	retval.insert("HOST", "localhost");
	retval.insert("PORT", "3306");
	retval.insert("DB", "mysql");
	retval.insert("USER", "root");
	return retval;
    //return QMap<QString,QString>{{"HOST", "localhost"}, {"PORT", "3306"}, {"DB", "mysql"}, {"USER", "root"}}; Qt >= 5.2 only
}

QList<QString> toQMySqlProvider::options() const
{
    QList<QString> ret = QList<QString>()
                         << "*SSL"
                         << "*Compress"
                         << "-"
                         << "Ignore Space"
                         << "No Schema";

    return ret;
}

QWidget* toQMySqlProvider::configurationTab(QWidget *parent)
{
    return new toQMySqlSetting(parent);
}

toConnection::connectionImpl* toQMySqlProvider::createConnectionImpl(toConnection &conn)
{
    return new toQMySqlConnectionImpl(conn);
}

toConnectionTraits* toQMySqlProvider::createConnectionTrait(void)
{
    static toQMySqlTraits *t = new toQMySqlTraits();
    return t;
}
