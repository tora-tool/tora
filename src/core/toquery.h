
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

#pragma once

#include "core/tora_export.h"
#include "core/tocache.h"
#include "core/toqvalue.h"
#include "core/toqueryimpl.h"
#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"

class toConnection;
class toConnectionSub;
class toConnectionSubLoan;
class toSQL;
class queryImpl;

#include <QtCore/QPointer>

/** This class is used to perform a query on a database connection.
 *  Runs synchronously in foreground thread
 */
class toQueryAbstr : public QObject
{
        Q_OBJECT;
        friend class queryImpl;

    public:
        struct HeaderDesc
        {
            QString           name;        /* column name */
            QString           name_orig;   /* if this starts with space column if hidden */
            QString           datatype;    /* data type */
            bool              hidden;
        };

        typedef QList<toQValue> Row;
        typedef QList<Row> RowList;
        struct HeaderList: public QList<HeaderDesc>
        {
            // return column index from header name
            int indexOf(QString const& name) const
            {
                for (int i = 0; i < size(); i++)
                {
                    if (this->at(i).name_orig == name)
                        return i;
                }
                for (int i = 0; i < size(); i++)
                {
                    if (this->at(i).name_orig.contains(name))
                        return i;
                }
                return -1;
            }
        };

        /** Create a normal query.
         * @param conn Connection to create query on.
         * @param sql SQL to run.
         * @param params Parameters to pass to query.
         */
        toQueryAbstr(toConnectionSubLoan &conn, const toSQL &sql, toQueryParams const &params);

        /** Create a normal query.
         * @param conn Connection to create query on.
         * @param sql SQL to run.
         * @param params Parameters to pass to query.
         */
        //toQuery(toConnection &conn, const QString &sql, toQueryParams const &params);
        toQueryAbstr(toConnectionSubLoan &conn, const QString &sql, toQueryParams const &params);

        /** Destroy query.
         */
        virtual ~toQueryAbstr();

        // GETTERS

        /** Connection object of this object. */
        inline toConnection const& connection(void)
        {
            return m_ConnectionSubLoan.ParentConnection;
        }

        /** Actual database connection that this query is currently using. */
        inline toConnectionSubLoan& connectionSub(void)
        {
            return m_ConnectionSubLoan;
        }

        inline toConnectionSub* connectionSubPtr(void)
        {
            return m_ConnectionSubLoan.ConnectionSub;
        }

        /** Parameters of the current query. */
        inline toQueryParams & params(void)
        {
            return m_Params;
        }

        /** SQL to run. Observe that this string is in UTF8 format. */
        inline QString const& sql(void) const
        {
            return m_SQL;
        }

        /** The result is to be kept whole by TOra (toEventQuery::setKept):
         * a provider that can reads it one row at a time, and says so by
         * queryImpl::streams(). */
        void setKept(bool on)
        {
            m_Kept = on;
        }
        bool kept() const
        {
            return m_Kept;
        }
        /** The text is one statement or it is not run: the server is asked,
         * whose reading counts (toEventQuery::setOneStatement). */
        void setOneStatement(bool on)
        {
            m_OneStatement = on;
        }
        bool oneStatement() const
        {
            return m_OneStatement;
        }
        /** Whether the statement is read one row at a time for keeping. */
        bool streams()
        {
            return m_Query && m_Query->streams();
        }
        /** See queryImpl::mayHaveWritten(). */
        QString mayHaveWritten()
        {
            return m_Query ? m_Query->mayHaveWritten() : QString();
        }
        /** See queryImpl::undo(). */
        bool undo(QString &why)
        {
            if (!m_Query)
            {
                why = QObject::tr("the statement is no longer there");
                return false;
            }
            return m_Query->undo(why);
        }

        /** Read a value from the query.
         * @return Value read.
         */
        toQValue readValue(void);

        /** Check if end of query is reached.
         * @return True if end of query is reached.
         */
        bool eof(void);

        /** Ends the statement on the session, on the calling thread: the
         * session can take its next one when this has returned. */
        void release();

        /** Get the number of rows processed by the query. */
        inline unsigned long rowsProcessed(void)
        {
            if (m_Query)
                return m_Query->rowsProcessed();
            else
                return m_rowsProcessed;
        }

        /** What the server remarked on the statement (warnings), complete
         * when it has ended. */
        toQueryRemarks remarks();

        /** Get a list of descriptions for the columns. This function is relatively slow. */
        toQColumnDescriptionList describe(void);

        /** Get the number of columns in the resultset of the query.*/
        inline unsigned columns(void) const
        {
            // the statement is given up at its end (eof()): none then, as
            // for one that is no query
            return m_Query ? m_Query->columns() : 0;
        }

    protected:
        toConnectionSub* sub()
        {
            return m_ConnectionSubLoan.ConnectionSub;
        }

        virtual void init() = 0;

        toConnectionSubLoan& m_ConnectionSubLoan;
        toQueryParams m_Params;
        QString m_SQL;
        QString m_SQLName;
        quint64 m_Statement;   // toConnectionSub::started() of this one
        bool m_eof;
        bool m_Kept = false;
        bool m_OneStatement = false;
        unsigned long m_rowsProcessed;
        toQueryRemarks m_remarks;

        queryImpl *m_Query;
        toQueryAbstr(const toQuery &);
};

class toQuery : public toQueryAbstr
{
public:
	toQuery(toConnectionSubLoan &conn, const toSQL &sql, toQueryParams const& params)
		: toQueryAbstr(conn, sql, params)
	{
	    init();
	}

	/** @param oneStatement see setOneStatement(), which comes too late here: this runs it */
	toQuery(toConnectionSubLoan &conn, QString const& sql, toQueryParams const& params, bool oneStatement = false)
		: toQueryAbstr(conn, sql, params)
	{
		setOneStatement(oneStatement);
		init();
	}

    /** Execute a query and return all the values returned by it.
     * @param conn Connection to run query on.
     * @param sql SQL to run.
     * @param params Parameters to pass to query.
     * @return A list of @ref toQValue(s) read from the query.
     */
    static std::list<toQValue> readQuery(toConnection &conn, const toSQL &sql, toQueryParams const &params);

    /** Execute a query and return all the values returned by it.
     * @param conn Connection to run query on.
     * @param sql SQL to run.
     * @param params Parameters to pass to query.
     * @return A list of @ref toQValues:s read from the query.
     */
    static std::list<toQValue> readQuery(toConnection &conn, const QString &sql, toQueryParams const &params);

    /** The texts of the warnings a statement left, read by the statement
     * its provider names (toQueryRemarks::listedBy), into @p remarks. Only
     * for a session that is TOra's own, and before anything else runs in
     * it: the warnings are those of its last statement. At most @p most
     * texts; a failure leaves the count without them.
     */
    static void readRemarks(toConnectionSubLoan &conn, toQueryRemarks &remarks, int most = 20);

protected:
    void init() override;
private:
    /** This class contains a reference onto loaned connection
     * therefore an instance of toQuery it MUST not live longer
     * than instance of toConnectionSubLoan
     *
     * An instance of toQuery can be allocated on stack only.
     */
    void *operator new(size_t);
    void *operator new[](size_t);
};

Q_DECLARE_METATYPE(toQueryAbstr::HeaderDesc);
