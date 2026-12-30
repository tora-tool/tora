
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

#ifndef __ORACLE_CONNECTION__
#define __ORACLE_CONNECTION__

#undef  TORA_MAKE_DLL
#ifndef TORA_DLL
#define TORA_DLL
#endif
#ifndef TROTL_DLL
#define TROTL_DLL
#endif

#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/utils.h"

#include <memory>

class toOracleProvider;

namespace trotl
{
    struct OciEnv;
    struct OciEnvAlloc;
    struct OciConnection;
    struct OciLogin;
    struct OciException;
    class SqlStatement;
};

/** re-throw an exception while converting it from @ref trotl::OciException
* into @ref toConnection::exception
*/
_Noreturn void ReThrowException(const ::trotl::OciException &exc);
// For a statement of a session that was open: a lost session is said as such.
_Noreturn void ReThrowInSession(const ::trotl::OciException &exc);

class toOracleConnectionImpl: public toConnection::connectionImpl
{
        friend class toOracleProvider;
        typedef toConnection::connectionImpl super;
    protected:
        toOracleConnectionImpl(toConnection &conn, ::trotl::OciEnv &env);
    public:
        /** Create a new connection to the database. */
        virtual toConnectionSub *createConnection(void);

        /** Close a connection to the database. */
        virtual void closeConnection(toConnectionSub *);

        ::trotl::OciEnv &_env;

    private:
        /** Asks the user for a new password and changes it at the server;
         * interface thread only. False: the user did not want to. Throws a
         * QString or trotl::OciException when it was not changed. */
        bool changeExpiredPassword(const QString &expired, unsigned mode);
        /** A thread that may show no window met the expired password: the
         * interface thread asks, once however many of them there are. */
        void askLater(const QString &expired, unsigned mode);

        bool _asks = false;     // the question is open
};

/** A session at the database: its connection and its login. The session
 * object shares it with the LOB and collection values read through it; it
 * is ended by the last of them to go. */
/* The OCI environment of one session. The client keeps memory in an
 * environment, and sessions that share one use it from their threads at the
 * same time. A session is used by one thread at a time. */
struct toOracleEnvironment
{
    toOracleEnvironment();
    ~toOracleEnvironment();
    toOracleEnvironment(const toOracleEnvironment &) = delete;
    toOracleEnvironment &operator=(const toOracleEnvironment &) = delete;

    ::trotl::OciEnvAlloc *alloc;
    ::trotl::OciEnv *env;
};

struct toOraclePhysical
{
    toOraclePhysical(::trotl::OciConnection *c, ::trotl::OciLogin *l, toOracleEnvironment *e) : conn(c), login(l), environment(e) {}
    ~toOraclePhysical();
    toOraclePhysical(const toOraclePhysical &) = delete;
    toOraclePhysical &operator=(const toOraclePhysical &) = delete;

    ::trotl::OciConnection *conn;
    ::trotl::OciLogin *login;
    // (the last to go: all of the session is made in it)
    toOracleEnvironment *environment;
};

class toOracleConnectionSub: public toConnectionSub
{
        friend class oracleQuery;
        typedef toConnectionSub super;
    public:
        toOracleConnectionSub(::trotl::OciConnection *, ::trotl::OciLogin *, toOracleEnvironment *);

        virtual ~toOracleConnectionSub();
        void cancel() override;
        void close() override;
        void commit() override;
        void rollback() override;
        QString version() override;
        toQueryParams sessionId() override;
        bool hasTransaction() override;
        void keepAlive() override;
        queryImpl* createQuery(toQueryAbstr *query) override;

        toQAdditionalDescriptions* decribe(toCache::ObjectRef const&) override;
        toCache::ObjectRef resolve(toCache::ObjectRef const& objectName) override;

    private:
        enum TransactionFlagStateEnum   // three state boolean NO/YES/DUNNO
        {
            NO_TRANSACTION,
            HAS_TRANSACTION,
            DIRTY_FLAG
        };
        std::shared_ptr<toOraclePhysical> _physical;
        ::trotl::OciConnection *_conn;      // _physical's
        ::trotl::SqlStatement *_hasTransactionStat;
        mutable TransactionFlagStateEnum _hasTransaction; // cache calls to hasTransaction()
};


#endif
