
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
#include "core/toconnectionlife.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectiontraits.h"
#include "core/tosql.h"

#include <QApplication>

toQueryAbstr::toQueryAbstr(toConnectionSubLoan &conn, const toSQL &sql, toQueryParams const& params)
    : m_ConnectionSubLoan(conn)
    , m_Params(params)
    , m_SQL(sql(conn.ParentConnection).toLatin1())
    , m_SQLName(sql.name())
    , m_eof(false)
    , m_rowsProcessed(0)
    , m_Query(NULL)
{
	m_Statement = conn->started(sql.name());
	m_SQLName.remove('\'');
}

toQueryAbstr::toQueryAbstr(toConnectionSubLoan &conn, QString const& sql, toQueryParams const& params)
    : m_ConnectionSubLoan(conn)
    , m_Params(params)
    , m_SQL(sql)
    , m_SQLName(sql.left(20))
    , m_eof(false)
    , m_rowsProcessed(0)
    , m_Query(NULL)
{
	// the start of the statement on one line, for the Session menu
	m_Statement = conn->started(sql.left(200).simplified().left(60));
    m_SQLName.remove('\'');
}

toQueryRemarks toQueryAbstr::remarks()
{
    return m_Query ? m_Query->remarks() : m_remarks;
}

void toQueryAbstr::release()
{
    if (!m_Query)
        return;
    try
    {
        m_rowsProcessed = m_Query->rowsProcessed();
        m_remarks = m_Query->remarks();
    }
    catch (...)
    {
    }
    queryImpl *query = m_Query;
    m_Query = NULL;
    delete query;
}

toQueryAbstr::~toQueryAbstr()
{
    if (m_Query)
        delete m_Query;

//    try {
//		QString sql = toSQL::string("Global:CurrentSchema", connection());
//		if (!sql.isEmpty())
//		{
//			m_Query = m_ConnectionSubLoan->createQuery(this);
//			m_ConnectionSubLoan->setQuery(this);
//			m_Query->execute(sql);
//			QString schema = m_Query->readValue();
//			m_ConnectionSubLoan->setSchema(schema);
//			delete m_Query;
//		}
//    } catch (...) {
//    }

    m_ConnectionSubLoan->clearQuery(this);
    m_ConnectionSubLoan->ended(m_Statement);
}

bool toQueryAbstr::eof(void)
{
    bool retval = m_Query ? m_Query->eof() : true;

    // eof value was flip over (do not call this each time)
    if (retval && !m_eof) //
    {
        m_eof = retval;
        if (m_Query)
        {
            m_remarks = m_Query->remarks();
            m_rowsProcessed = m_Query->rowsProcessed();
            delete m_Query;
        }
        m_Query = NULL;
        // (after that: a PostgreSQL session with a result still open is busy and says nothing)
        try
        {
            // the server's own word where the provider has it
            const QString told = m_ConnectionSubLoan->schemaNow(!m_ConnectionSubLoan.Schema.isEmpty());
            QString sql = told.isEmpty() ? toSQL::string("Global:CurrentSchema", connection()) : QString();
            if (!told.isEmpty())
                m_ConnectionSubLoan->setSchema(told);
            else if (!sql.isEmpty())
            {
                queryImpl* Query = m_ConnectionSubLoan->createQuery(this);
                //m_ConnectionSubLoan->setQuery(this);
                Query->execute(sql);
                QString schema = (QString)Query->readValue();
                m_ConnectionSubLoan->setSchema(schema);
                delete Query;
            }
        }
        catch (...)
        {
        }
    }

    return retval;
}

toQValue toQueryAbstr::readValue(void)
{
    if (connection().Abort)
        throw qApp->translate("toQuery", "Query aborted");
    return m_Query->readValue();
}

toQColumnDescriptionList toQueryAbstr::describe(void)
{
    // eof() has let go of a query that is read to its end
    if (!m_Query)
        return toQColumnDescriptionList();
    return m_Query->describe();
}

void toQuery::readRemarks(toConnectionSubLoan &conn, toQueryRemarks &remarks, int most)
{
    if (remarks.warnings <= 0 || !remarks.texts.isEmpty() || remarks.listedBy.isEmpty())
        return;
    try
    {
        toQuery list(conn, remarks.listedBy, toQueryParams());
        const unsigned columns = list.columns();
        while (!list.eof())
        {
            // (level, code, message)
            QString last;
            for (unsigned i = 0; i < columns && !list.eof(); ++i)
                last = (QString) list.readValue();
            if (!last.isEmpty() && remarks.texts.size() < most)
                remarks.texts << last;
        }
    }
    catch (...)
    {
        // the count is said without them
    }
}

void toQuery::init()
{
    try
    {
        // Restore the login schema before resolving unqualified names for a
        // borrower without a schema. Discard the session if reset fails.
        if (m_ConnectionSubLoan.Schema.isEmpty() && m_ConnectionSubLoan->schemaSwitched())
        {
            const QString sql = m_ConnectionSubLoan.ParentConnection.getTraits().schemaResetSQL(m_ConnectionSubLoan.ParentConnection);
            try
            {
                if (sql.isEmpty())
                    throw QString("The session is on another schema and cannot be put back.");
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                toSchemaStatement own(*m_ConnectionSubLoan);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            catch (...)
            {
                m_ConnectionSubLoan->setBroken();
                throw;
            }
            m_ConnectionSubLoan->setSchemaSwitched(false);
            m_ConnectionSubLoan->setSchema(QString());
        }

        // Try to switch the current db schema
        if (m_ConnectionSubLoan.SchemaInitialized == false && !m_ConnectionSubLoan.Schema.isEmpty())
        {
            QString sql = m_ConnectionSubLoan.ParentConnection.getTraits().schemaSwitchSQL(m_ConnectionSubLoan.Schema);
            if (!sql.isEmpty())
            {
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                toSchemaStatement own(*m_ConnectionSubLoan);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            m_ConnectionSubLoan.SchemaInitialized = true;
            m_ConnectionSubLoan->setSchema(m_ConnectionSubLoan.Schema); // assign value in toConnectionSub from toConnectionSubLoan
            m_ConnectionSubLoan->setSchemaSwitched(true);
        }

        // Try to switch the current NLS_SETTINGS (not implemented yet)
        if ( m_ConnectionSubLoan->isInitialized() == false)
        {
            for (const auto initStrings = m_ConnectionSubLoan.initStrings(); const QString &sql : initStrings)
            {
                if (sql.isEmpty())
                    continue;
                m_Query = m_ConnectionSubLoan->createQuery(this);
                m_ConnectionSubLoan->setQuery(this);
                m_Query->execute(sql);
                delete m_Query;
                m_Query = NULL;
            }
            m_ConnectionSubLoan->setInitialized(true);
        }

        toTestBarrier::failAt("query.start");
        m_Query = m_ConnectionSubLoan->createQuery(this);
        m_ConnectionSubLoan->setQuery(this);
        m_Query->execute();
    }
    catch (...)
    {
        if (m_Query)
            delete m_Query;
        m_ConnectionSubLoan->setQuery(NULL);
        m_Query = NULL;
        throw;
    }
}

toQList toQuery::readQuery(toConnection &conn, toSQL const& sql, toQueryParams const& params)
{
    Utils::toBusy busy;
    toConnectionSubLoan loan(conn);
    toQuery query(loan, sql, params);
    toQList ret;
    while (!query.eof())
        ret.insert(ret.end(), query.readValue());
    return ret;
}

toQList toQuery::readQuery(toConnection &conn, QString const& sql, toQueryParams const& params)
{
    Utils::toBusy busy;
    toConnectionSubLoan loan(conn);
    toQuery query(loan, sql, params);
    toQList ret;
    while (!query.eof())
        ret.insert(ret.end(), query.readValue());
    return ret;
}
