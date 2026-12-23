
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

#include "core/toconnection.h"
#include "connection/tosqlsessionthread.h"
#include "core/toconnectionsub.h"

#include <QtCore/QString>
#include <QtSql/QSqlDatabase>

class QSqlError;
class toQSQLProvider;

// Utility class to lock QSqlDriver - TODO move it into Utils or completely remove
// much thanks to:
// http://www.ddj.com/cpp/184403766
// i added lock and unlock
template <typename T> class LockingPtr
{
    public:
        // Constructors/destructors
        LockingPtr(volatile T& obj, QMutex& mtx) : pObj_(const_cast<T*>(&obj)),
            pMtx_(&mtx)
        {
            mtx.lock();
            locked = true;
        }

        /**
         * Overloaded contructor that attempts lock rather than blocking.
         *
         * Will throw an instance of QString if class failed to obtain
         * lock and tryLock is true.
         *
         */
        LockingPtr(volatile T& obj,
                   QMutex& mtx,
                   bool tryLock) : pObj_(const_cast<T*>(&obj)),
            pMtx_(&mtx)
        {
            if (tryLock)
            {
                locked = mtx.tryLock();
                if (!locked)
                    throw QString::fromLatin1("Busy");
            }
            else
            {
                mtx.lock();
                locked = true;
            }
        }

        ~LockingPtr()
        {
            if (locked)
                pMtx_->unlock();
        }

        void lock()
        {
            pMtx_->lock();
            locked = true;
        }

        void unlock()
        {
            locked = false;
            pMtx_->unlock();
        }

        // Pointer behavior
        T& operator*()
        {
            return *pObj_;
        }

        T* operator->()
        {
            return pObj_;
        }

    private:
        bool locked;
        T* pObj_;
        QMutex* pMtx_;
        LockingPtr(const LockingPtr&);
        LockingPtr& operator=(const LockingPtr&);
};

class toQSqlConnectionImpl: public toConnection::connectionImpl
{
        friend class toQSqlProvider;
        friend class toQMySqlProvider;
        friend class toQPSqlProvider;
        friend class toQODBCProvider;
    protected:
        toQSqlConnectionImpl(toConnection &conn) : toConnection::connectionImpl(conn) {};
    public:
        /** Create a new connection to the database. */
        toConnectionSub *createConnection(void) override;

        /** Close a connection to the database. */
        void closeConnection(toConnectionSub *) override;
};

class toQSqlConnectionSub: public toConnectionSub
{
        //friend class oracleQuery;
    public:
        toQSqlConnectionSub(toConnection const& parent, QString const& dbname);

        virtual ~toQSqlConnectionSub();
        void cancel() override;
        void close() override;
        void commit() override;
        void rollback() override;

        QString version() override;
        toQueryParams sessionId() override;

        queryImpl* createQuery(toQueryAbstr *query) final;

        toQAdditionalDescriptions* decribe(toCache::ObjectRef const&) override;

        static QString ErrorString(const QSqlError &err, const QString &sql = QString());
        /** What is said when the server has closed a session: idle for longer
         *  than it allows, killed, or the server went down */
        static QString sessionGone();
        /** What a commit says when its session was lost before the answer came. */
        static QString commitUnknown();

        toSqlSessionThread Owner;
        QMutex Lock;
        QSqlDatabase Connection;
        QString ConnectionID;
    protected:
        virtual queryImpl *driverQuery(toQueryAbstr *query);
        void throwError(const QString &sql);

        QString Name;
        toConnection const& ParentConnection;
        bool HasTransactions;
};
