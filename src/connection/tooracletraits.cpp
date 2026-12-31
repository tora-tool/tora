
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

#include <QSettings>
#include <QCoreApplication>
#include "connection/tooracletraits.h"
#include "connection/tooracleconfiguration.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toconnection.h"
#include "editor/toworksheettext.h"

/** Return a string representation to address an object.
*
* mrj: todo copied from tooracleconnection
*
*
* Checks if identifier has illegal characters, starts with digit, is a reserved
* word etc. - if so - returns it enclosed with quotes (otherwise returns the same string).
* Note that when identifier name returned from oracle data dictionary is in lowercase
* - it MUST be enclosed with quotes (case insensitive "normal" identifiers are always
* returned in uppercase).
* @param name The name to be quoted.
* @param quoteLowercase Enclose in quotes when identifier has lowercase letters.
*   When processing data returned by dada dictionary quoteLowercase should be true
*   When processing data entered by user quoteLowercase should be false
* @return String addressing table.
*/
QString toOracleTraits::quote(QString const &name) const
{
    using namespace ToConfiguration;

    bool mustBeQuoted = false;

    // no name: nothing to quote (the Security Manager asks for the schema
    // of an entry that has none). name.at(0) read past the end
    if (name.isEmpty())
        return name;

    // Do not quote already quoted string
    if (name.at(0).toLatin1() == '\"' && name.at(name.length() - 1).toLatin1() == '\"')
        return name;

    // Identifiers starting with digit should be quoted
    if (name.at(0).isDigit())
        mustBeQuoted = true;
    else
    {
        for (int i = 0; i < name.length(); i++)
        {
            if ((name.at(i).toUpper() != name.at(i)) || !Utils::toIsIdent(name.at(i)))
                mustBeQuoted = true;
        }
    }

    // Check if given identified is a reserved word
    //int i = 0;
    // TODO add DefaultKeywords into connection provider traits
    //while (ok && (DefaultKeywords[i] != NULL))
    //{
    //  if (name.compare(DefaultKeywords[i], Qt::CaseInsensitive) == 0)
    //      ok = false;
    //  i++;
    //}
    if (mustBeQuoted)
        return QString::fromLatin1("\"") + name + QString::fromLatin1("\"");

    if (toConfigurationNewSingle::Instance().option(Editor::ObjectNamesUpperBool).toBool())
        return name.toUpper();
    else
        return name.toLower();
}

QString toOracleTraits::quoteExact(QString const &name) const
{
    if (name.isEmpty())
        return name;
    return QLatin1Char('"') + name + QLatin1Char('"');
}

QString toOracleTraits::unQuote(QString const &name) const
{
    if (name.isEmpty())
        return name;
    if (name.at(0).toLatin1() == '\"' && name.at(name.length() - 1).toLatin1() == '\"')
        return name.left(name.length() - 1).right(name.length() - 2);
    if (name.toLower() != name && name.toUpper() != name) // if name is mixed case
        return name;
    if (name.contains(' '))
        return name;
    return name.toUpper();
}

QString toOracleTraits::storedName(QString const &typed) const
{
    if (typed.size() > 1 && typed.startsWith(QLatin1Char('"')) && typed.endsWith(QLatin1Char('"')))
        return typed.mid(1, typed.size() - 2);
    return typed.toUpper();
}

QString toOracleTraits::quoteVarchar(const QString &name) const
{
    QString retval(name);
    retval.replace('\'', QString::fromLatin1("\'\'"), Qt::CaseSensitive);
    return QChar('\'') + retval + ('\'');
}

QString toOracleTraits::formatDate(const QVariant &value) const
{
    QString dateFormat = toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::ConfDateFormat).toString();
    return QString("TO_DATE('%1', '%2')").arg(value.toString()).arg(dateFormat);
}

// as toOracleConnectionImpl sets them when a session opens
QString toOracleTraits::sessionFormat(SessionFormat which) const
{
    using namespace ToConfiguration;
    switch (which)
    {
        case DateFormat:
            return toConfigurationNewSingle::Instance().option(Oracle::ConfDateFormat).toString();
        case TimestampFormat:
            return toConfigurationNewSingle::Instance().option(Oracle::ConfTimestampFormat).toString();
        case TimestampTzFormat:
            return toConfigurationNewSingle::Instance().option(Oracle::ConfTimestampFormat).toString() + QLatin1String(" TZH:TZM");
    }
    return QString();
}

QString toOracleTraits::schemaSwitchSQL(QString const & schema) const
{
    static const QString ALTER_SESSION("ALTER SESSION SET CURRENT_SCHEMA = \"%1\"");
    return ALTER_SESSION.arg(schema);
}

QString toOracleTraits::schemaResetSQL(toConnection const &) const
{
    // the schema of the login itself, whoever that is (a proxy login's is
    // the user it stands for): asked of the session, not worked out here
    return QString::fromLatin1("begin execute immediate 'alter session set current_schema = \"' "
                               "|| sys_context('userenv', 'session_user') || '\"'; end;");
}

QList<QString> toOracleTraits::primaryKeys(toConnection &conn, toCache::ObjectRef const&obj) const
{
    static const QString ROWID(QString::fromLatin1("ROWID"));

    toCache::CacheEntry const* e = conn.getCache().findEntry(obj);
    if (e && e->type == toCache::TABLE)
    {
        // (kept per table by the Data tab: what the cache calls a table gave no ROWID)
        if (conn.property("toRowKeysRefused").toMap().value(obj.first + "." + obj.second).toBool())
            return QList<QString>();
        return QList<QString>() << ROWID;
    }
    else
        return QList<QString>(); // no primary keys for views
}
