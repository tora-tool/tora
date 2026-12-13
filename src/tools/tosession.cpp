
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

#include "tools/tosession.h"
#include "core/toicons.h"
#include <QtCore/QRegularExpression>
#include "core/toconfiguration.h"
#include "core/utils.h"
#include "core/tochangeconnection.h"
#include "tools/tooraclecluster.h"
#include "core/toconnectionregistry.h"
#include "widgets/toresultschema.h"
#include "widgets/toresultitem.h"
#include "widgets/torefreshcombo.h"
#include "tools/tosgastatement.h"
#include "tools/tosgatrace.h"
#include "tools/towaitevents.h"
#include "core/toeventquery.h"
#include "core/toquery.h"
#include "core/toconnectionsubloan.h"
#include "core/toglobalevent.h"
#include "core/totool.h"

#include <QtCore/QTimer>
#include <QtCore/QEvent>
#include <QKeyEvent>
#include <QLayout>
#include <QLineEdit>
#include <QToolButton>
#include <QSplitter>
#include <QToolBar>


#include "tools/toresultbar.h"
#include "tools/toresultstats.h"
#include "tools/toresulttableview.h"
#include "tools/toresultplan.h"
#include "result/toresultsql.h"
#include <QMessageBox>

#include "result/toresultlock.h"

// 
#include "editor/tosyntaxanalyzernl.h"

using namespace ToConfiguration;

QVariant ToConfiguration::Session::defaultValue(int option) const
{
	switch (option)
	{
	case KillProcUseKillProcBool:
	    return QVariant(false);
	case KillProcName:
		return QVariant("KILL_ADMIN.KILL_SESSION");
	case KillProcSID:
		return QVariant("SID");
	case KillProcSerial:
		return QVariant("SERIAL");
	case KillProcInstance:
		return QVariant("INST_ID");
	case KillProcInstanceBool:
		return QVariant(false);
	case KillProcImmediate:
		return QVariant("IMMEDIAT");
	case KillProcImmediateBool:
		return QVariant(false);
	case KillSessionModeInt:
	    return QVariant(KillImmediate); // 1 disconnect, 2 kill, 3 kill immediate
	default:
		Q_ASSERT_X(false, qPrintable(__QHERE__), qPrintable(QString("Context Session un-registered enum value: %1").arg(option)));
		return QVariant();
	}
}

class toSessionTool : public toTool
{
    protected:
        const char *iconName(void) override
        {
            return "tosession";
        }
    public:
        toSessionTool() : toTool(210, "Sessions")
        { }

        const char *menuItem() override
        {
            return "Sessions";
        }

        toToolWidget* toolWindow(QWidget *parent, toConnection &connection) override
        {
            if (connection.providerIs("Oracle") || connection.providerIs("QPSQL") || connection.providerIs("QMYSQL"))
                return new toSession(parent, connection);

            return NULL;
        }
        QWidget *configurationTab(QWidget *parent) override
        {
            return new toSessionSetting(this, parent);
        }
        bool canHandle(const toConnection &conn) override
        {
            return conn.providerIs("Oracle") || conn.providerIs("QPSQL") || conn.providerIs("QMYSQL");
        }

        void closeWindow(toConnection &connection) override {};
    private:
        static ToConfiguration::Session s_sessionConf;
};


ToConfiguration::Session toSessionTool::s_sessionConf;

static toSessionTool SessionTool;

class toSessionFilter  : public toViewFilter
{
    QRegularExpression Filter;

    public:
        toSessionFilter()
        {
        }


        virtual toViewFilter* clone()
        {
            toSessionFilter *f = new toSessionFilter;
            f->Filter = Filter;
            return f;
        }

        // The pattern of a wildcard found anywhere in the text: * any text,
        // ? one character, [abc] or [!abc] a set; '/' is no path separator
        // (what NonPathWildcardConversion does, which Qt has from 6.6 only)
        static QString wildcard(const QString &f)
        {
            QString pattern;
            for (qsizetype i = 0; i < f.size(); ++i)
            {
                const QChar c = f.at(i);
                if (c == '*')
                    pattern += QLatin1String(".*");
                else if (c == '?')
                    pattern += '.';
                else if (c == '[' && f.indexOf(']', i + 2) > i)
                {
                    const qsizetype end = f.indexOf(']', i + 2);
                    QString set = f.mid(i + 1, end - i - 1);
                    if (set.startsWith('!'))
                        set[0] = '^';
                    set.replace('\\', QLatin1String("\\\\"));
                    pattern += '[' + set + ']';
                    i = end;
                }
                else
                    pattern += QRegularExpression::escape(QString(c));
            }
            return pattern;
        }

        void setFilterString(const QString &f)
        {
            if (f.isEmpty())
            {
                QRegularExpression filter;
                Filter = filter;
            }
            else
            {
                QRegularExpression filter(wildcard(f),
                                          QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
                Filter = filter;
            }
        }


        /**
         * return true to show, false to hide
         *
         */
        virtual bool check(const toResultModel *model, const int row)
        {
            if (Filter.pattern().isEmpty())
                return true;

            int rows = model->rowCount();
            for (int col = 0; col < rows; col++)
            {
                QString data = model->data(row, col).toString();
                if (data.isEmpty())
                    continue;

                if (Filter.match(data).hasMatch())
                    return true;
            }

            return false;
        }
};


static toSQL SQLConnectInfo(
    "toSession:ConnectInfo",
    "select * \n"
    "  from v$session_connect_info /*g*/ where sid = :f1<char[101]>\n"
    "--rac and inst_id = :inst<char[10],in>\n",
    "Get connection info for a session");

static toSQL SQLLockedObject(
    "toSession:LockedObject",
    "select b.Object_Name \"Object Name\",\n"
    "       b.Object_Type \"Type\",\n"
    "       DECODE(a.locked_mode,0,'None',1,'Null',2,'Row-S',\n"
    "                            3,'Row-X',4,'Share',5,'S/Row-X',\n"
    "                            6,'Exclusive',a.Locked_Mode) \"Locked Mode\"\n"
    "  from v$locked_object /*g*/ a,sys.all_objects b\n"
    " where a.object_id = b.object_id\n"
    "   and a.session_id = :f1<char[101]>\n"
    "--rac and a.inst_id = :inst<char[10],in>\n",
    "Display info about objects locked by this session");

static toSQL SQLLockedObjectPg(
    "toSession:LockedObject",
    "SELECT l.locktype AS \"Type\",\n"
    "       n.nspname AS \"Schema\",\n"
    "       c.relname AS \"Object\",\n"
    "       l.mode AS \"Mode\",\n"
    "       CASE WHEN l.granted THEN 'GRANTED' ELSE 'WAITING' END AS \"Status\",\n"
    "       l.virtualxid AS \"Virtual transaction\",\n"
    "       cast(l.transactionid AS text) AS \"Transaction\",\n"
    "       l.page AS \"Page\",\n"
    "       l.tuple AS \"Row\"\n"
    "  FROM pg_locks l\n"
    "  LEFT JOIN pg_class c ON c.oid = l.relation\n"
    "  LEFT JOIN pg_namespace n ON n.oid = c.relnamespace\n"
    " WHERE l.pid = cast(:f1<char[101]> AS integer)\n"
    " ORDER BY l.granted, n.nspname, c.relname",
    "",
    "1000",
    "QPSQL");

static toSQL SQLStatementPg(
    "toSession:MySQLStatement",
    "SELECT query FROM pg_stat_activity WHERE pid = cast(:f1<char[101]> AS integer)",
    "",
    "1000",
    "QPSQL");

static toSQL SQLTransactionPg(
    "toSession:MySQLTransaction",
    "SELECT xact_start AS \"Started\",\n"
    "       date_trunc('second', now() - xact_start) AS \"Open for\",\n"
    "       cast(backend_xid AS text) AS \"Transaction ID\",\n"
    "       cast(backend_xmin AS text) AS \"Oldest row version it may read (xmin)\",\n"
    "       state AS \"State\",\n"
    "       state_change AS \"In this state since\",\n"
    "       wait_event_type AS \"Wait type\",\n"
    "       wait_event AS \"Waiting for\"\n"
    "  FROM pg_stat_activity\n"
    " WHERE pid = cast(:f1<char[101]> AS integer)",
    "",
    "1000",
    "QPSQL");

// the sessions that block this one, and those it blocks
static toSQL SQLLockWaitsPg(
    "toSession:MySQLLockWaits",
    "SELECT o.pid AS \"Session\",\n"
    "       CASE WHEN o.pid = ANY (pg_blocking_pids(s.pid)) THEN 'blocks it' ELSE 'waits for it' END AS \"Relation\",\n"
    "       o.usename AS \"User\",\n"
    "       o.state AS \"Status\",\n"
    "       o.wait_event_type || ': ' || o.wait_event AS \"Waiting\",\n"
    "       date_trunc('second', now() - o.xact_start) AS \"Transaction open for\",\n"
    "       o.query AS \"Statement\"\n"
    "  FROM pg_stat_activity s\n"
    "  JOIN pg_stat_activity o ON o.pid = ANY (pg_blocking_pids(s.pid)) OR s.pid = ANY (pg_blocking_pids(o.pid))\n"
    " WHERE s.pid = cast(:f1<char[101]> AS integer)",
    "",
    "1000",
    "QPSQL");

static toSQL SQLConnectInfoPg(
    "toSession:MySQLConnectInfo",
    "SELECT v.name AS \"Name\",\n"
    "       v.value AS \"Value\"\n"
    "  FROM pg_stat_activity a\n"
    "  LEFT JOIN pg_stat_ssl l ON l.pid = a.pid\n"
    " CROSS JOIN LATERAL (VALUES ('User', cast(a.usename AS text)),\n"
    "                            ('Database', cast(a.datname AS text)),\n"
    "                            ('Program', a.application_name),\n"
    "                            ('Client address', host(a.client_addr)),\n"
    "                            ('Client host name', a.client_hostname),\n"
    "                            ('Client port', cast(a.client_port AS text)),\n"
    "                            ('Connected at', cast(a.backend_start AS text)),\n"
    "                            ('Process type', a.backend_type),\n"
    "                            ('SSL', CASE WHEN l.ssl THEN l.version || ' ' || l.cipher ELSE 'no' END)) v (name, value)\n"
    " WHERE a.pid = cast(:f1<char[101]> AS integer)",
    "",
    "1000",
    "QPSQL");

static toSQL SQLOpenCursors(
    "toSession:OpenCursor",
	" select SQL_Text SQL, CURSOR_TYPE, c.SQL_ID  as \" sql_id\", child_number as \" child_number\", rawtohex(c.ADDRESS) as \" address\" \n"
	" from v$open_cursor c \n"
	" join (select distinct ADDRESS, HASH_VALUE, SQL_ID, child_number from v$sql_plan) p on c.ADDRESS = p.ADDRESS and c.HASH_VALUE = p.HASH_VALUE and c.sql_id = p.sql_id \n"
	" where sid = :f1<char[101]>",
    "Display open cursors of this session");

static toSQL SQLOpenCursors11g(
    "toSession:OpenCursor",
        " select SQL_Text SQL                        \n"
        "       , CURSOR_TYPE                        \n"
        "       , LAST_SQL_ACTIVE_TIME               \n"
        "       , SQL_EXEC_ID                        \n"
        "       , c.SQL_ID     as \" sql_id\"        \n"
        "       , child_number as \" child_number\"  \n"
        "       , rawtohex(c.ADDRESS) as \" address\" \n"
        " from v$open_cursor c \n"
        " join (select distinct ADDRESS, HASH_VALUE, SQL_ID, child_number from v$sql_plan) p on c.ADDRESS = p.ADDRESS and c.HASH_VALUE = p.HASH_VALUE and c.sql_id = p.sql_id \n"
        " where sid = :f1<char[101]>",
        "",
        "1101");

// Since 12.2 V$OPEN_CURSOR names the child cursor that is open (CHILD_ADDRESS),
// so each open cursor is one row with its own child number (issue #41). The
// join above lists a cursor once for every child of its statement that has a
// plan, whichever of them the session has open, and leaves out what has no
// plan (PL/SQL blocks). A cursor whose child has left the shared pool keeps
// its row, without a child number: its text can still be read.
static toSQL SQLOpenCursors122(
    "toSession:OpenCursor",
        " select c.SQL_Text SQL                      \n"
        "       , c.CURSOR_TYPE                      \n"
        "       , c.LAST_SQL_ACTIVE_TIME             \n"
        "       , c.SQL_EXEC_ID                      \n"
        "       , c.SQL_ID     as \"SQL ID\"         \n"
        "       , c.SQL_ID     as \" sql_id\"        \n"
        "       , s.child_number as \" child_number\" \n"
        "       , rawtohex(c.ADDRESS) as \" address\" \n"
        " from v$open_cursor /*g*/ c \n"
        " left join v$sql /*g*/ s on s.child_address = c.child_address \n"
        "--rac                 and s.inst_id = c.inst_id \n"
        " where c.sid = :f1<char[101]>\n"
        "--rac and c.inst_id = :inst<char[10],in>\n",
        "",
        "1202");

static toSQL SQLSessionWait(
    TO_SESSION_WAIT,
    "select sysdate,\n"
    "       cpu*10 \"CPU\",\n"
    "       parallel*10 \"Parallel execution\",\n"
    "       filewrite*10 \"DB File Write\",\n"
    "       writecomplete*10 \"Write Complete\",\n"
    "       fileread*10 \"DB File Read\",\n"
    "       singleread*10 \"DB Single File Read\",\n"
    "       control*10 \"Control File I/O\",\n"
    "       direct*10 \"Direct I/O\",\n"
    "       log*10 \"Log file\",\n"
    "       net*10 \"SQL*Net\",\n"
    "       (total-parallel-filewrite-writecomplete-fileread-singleread-control-direct-log-net)*10 \"Other\"\n"
    "  from (select SUM(DECODE(SUBSTR(event,1,2),'PX',time_waited,0))-SUM(DECODE(event,'PX Idle Wait',time_waited,0)) parallel,\n"
    "               SUM(DECODE(event,'db file parallel write',time_waited,'db file single write',time_waited,0)) filewrite,\n"
    "               SUM(DECODE(event,'write complete waits',time_waited,NULL)) writecomplete,\n"
    "               SUM(DECODE(event,'db file parallel read',time_waited,'db file sequential read',time_waited,0)) fileread,\n"
    "               SUM(DECODE(event,'db file scattered read',time_waited,0)) singleread,\n"
    "               SUM(DECODE(SUBSTR(event,1,12),'control file',time_waited,0)) control,\n"
    "               SUM(DECODE(SUBSTR(event,1,11),'direct path',time_waited,0)) direct,\n"
    "               SUM(DECODE(SUBSTR(event,1,3),'log',time_waited,0)) log,\n"
    "               SUM(DECODE(SUBSTR(event,1,7),'SQL*Net',time_waited,0))-SUM(DECODE(event,'SQL*Net message from client',time_waited,0)) net,\n"
    "      SUM(DECODE(event,'PX Idle Wait',0,'SQL*Net message from client',0,time_waited)) total\n"
    "          from v$session_event where sid in (select b.sid from v$session a,v$session b where a.sid = :f1<char[101]> and a.audsid = b.audsid)),\n"
    "       (select value*10 cpu from v$sesstat a\n"
    "         where statistic# = 12 and a.sid in (select b.sid from v$session a,v$session b where a.sid = :f1<char[101]> and a.audsid = b.audsid))",
    "Used to generate chart for session wait time.");

static toSQL SQLSessionIO(
    TO_SESSION_IO,
    "select sysdate,\n"
    "       sum(block_gets) \"Block gets\",\n"
    "       sum(consistent_gets) \"Consistent gets\",\n"
    "       sum(physical_reads) \"Physical reads\",\n"
    "       sum(block_changes) \"Block changes\",\n"
    "       sum(consistent_changes) \"Consistent changes\"\n"
    "  from v$sess_io where sid in (select b.sid from v$session a,v$session b where a.sid = :f1<char[101]> and a.audsid = b.audsid)",
    "Display chart of session generated I/O");

static toSQL SQLSessionTXN(
    TO_SESSION_TXN,
    "SELECT TO_CHAR(s.sid)||','||TO_CHAR(s.serial#) sid_serial,                                     \n"
    "           NVL(s.username, 'None') OraUser,                                                    \n"
    "           s.program,                                                                          \n"
    "           case when t.used_ublk is not null then t.used_ublk * TO_NUMBER(x.value)/1024/1024||'M'   \n"
    "	        else null end as \"Undo\",                                                          \n"
    "	   t.*                                                                                      \n"
    "      FROM sys.v_$session /*g*/     s,                                                         \n"
    "           sys.v_$transaction /*g*/ t,                                                         \n"
    "           sys.v_$parameter   x                                                                \n"
    "     WHERE s.taddr = t.addr(+)                                                                 \n"
    "       AND x.name  = 'db_block_size'                                                           \n"
    "       AND SID = :f1<char[101]> AND SERIAL# = :f2<char[101]>                                   \n"
    "--rac  AND t.inst_id(+) = s.inst_id AND s.inst_id = :inst<char[10],in>                         \n",
    "Display transaction details");

static toSQL SQLAccessedObjects(
    "toSession:AccessedObjects",
    "SELECT owner,\n"
    "       OBJECT,\n"
    "       TYPE FROM v$access /*g*/\n"
    " WHERE sid=:f1<char[101]>\n"
    "--rac AND inst_id = :inst<char[10],in>\n"
    " ORDER BY owner,\n"
    "   OBJECT,\n"
    "   TYPE",
    "Which objects are accessed by the current session");

static toSQL SQLSessions(
    "toSession:ListSession",
    "SELECT a.Sid \"SID\",\n"
    "       a.Serial# \"Serial#\",\n"
    "--rac  a.Inst_Id \"Inst\",\n"
    "       a.UserName \"Username\",\n"
    "       a.SchemaName \"Schema\",\n"
    "       a.Status \"Status\",\n"
    "       a.Server \"Server\",\n"
    "       a.OsUser \"Osuser\",\n"
    "       a.Machine \"Machine\",\n"
    "       a.Program \"Program\",\n"
    "       a.Type \"Type\",\n"
    "       a.Module \"Module\",\n"
    "       a.Action \"Action\",\n"
    "       a.Client_Info \"Client Info\",\n"
    "--io   b.Block_Gets \"Block Gets\",\n"
    "--io   b.Consistent_Gets \"Consistent Gets\",\n"
    "--io   b.Physical_Reads \"Physical Reads\",\n"
    "--io   b.Block_Changes \"Block Changes\",\n"
    "--io   b.Consistent_Changes \"Consistent Changes\",\n"
    "--cpu  c.Value*10 \"CPU (ms)\",\n"
    "       sw.wait_class, \n"
    "       sw.event,      \n"
    "       a.last_call_et \"Last Call(s)\",\n"
    "       a.Process \"Cl. PID\",\n"
    "       e.SPid \"Srv. PID\",\n"
    "       d.sql_text \"Current statement\",\n"
    "       a.SQL_ID \"SQL ID\",\n"
    "       a.SQL_Address||':'||a.SQL_Hash_Value \" SQL Address\",          \n"
    "       a.Prev_SQL_Addr||':'||a.Prev_Hash_Value \" Prev SQl Address\",  \n"
    "       a.SQL_ID as            \" SQL_ID\",                             \n"
    "       a.SQL_CHILD_NUMBER as  \" SQL_CHILD_NUMBER\",                   \n"
    "       a.PREV_SQL_ID as       \" PREV_SQL_ID\",                        \n"
    "       a.PREV_CHILD_NUMBER as \" PREV_CHILD_NUMBER\"                   \n"
    "  FROM v$session /*g*/ a                                              \n"
    "--io   left join v$sess_io b on ( a.sid = b.sid)                      \n"
    "--cpu  left join v$sesstat c on ( a.sid = c.sid)                      \n"
    "       left join v$sql /*g*/ d on (a.sql_address = d.address and      \n"
    "                             a.sql_hash_value=d.hash_value and        \n"
    "                             a.sql_child_number = d.child_number      \n"
    "--rac                        and d.inst_id = a.inst_id                \n"
    "                            )                                         \n"
    "       left join v$process /*g*/ e on (a.paddr = e.addr               \n"
    "--rac                        and e.inst_id = a.inst_id                \n"
    "                            )                                         \n"
    "       left join v$session_wait /*g*/ sw on (sw.sid = a.SID           \n"
    "--rac                        and sw.inst_id = a.inst_id               \n"
    "                            )                                         \n"
    " WHERE 1=1                                                            \n"
//    "       and (c.statistic# = 12 OR c.statistic# IS NULL)                \n"
    "%1 ORDER BY a.Sid",
    "List sessions, must have same number of columns and the first and last 2 must be the same",
    "1000");

static toSQL SQLSessions7(
    "toSession:ListSession",
    "SELECT a.Sid \"SID\",\n"
    "       a.Serial# \"Serial#\",\n"
    "       a.SchemaName \"Schema\",\n"
    "       a.Status \"Status\",\n"
    "       a.Server \"Server\",\n"
    "       a.OsUser \"Osuser\",\n"
    "       a.Machine \"Machine\",\n"
    "       a.Program \"Program\",\n"
    "       a.Type \"Type\",\n"
    "       a.Module \"Module\",\n"
    "       a.Action \"Action\",\n"
    "       a.Client_Info \"Client Info\",\n"
    "--io   b.Block_Gets \"Block Gets\",\n"
    "--io   b.Consistent_Gets \"Consistent Gets\",\n"
    "--io   b.Physical_Reads \"Physical Reads\",\n"
    "--io   b.Block_Changes \"Block Changes\",\n"
    "--io   b.Consistent_Changes \"Consistent Changes\",\n"
    "--cpu  c.Value*10 \"CPU (ms)\",\n"
    "       a.last_call_et \"Last SQL\",\n"
    "       a.Process \"Client PID\",\n"
    "       e.SPid \"Server PID\",\n"
    "       d.sql_text \"Current statement\",\n"
    "       a.SQL_Address||':'||a.SQL_Hash_Value \" SQL Address\",\n"
    "       a.Prev_SQL_Addr||':'||a.Prev_Hash_Value \" Prev SQl Address\"\n"
    "  FROM v$session a,\n"
    "--io   v$sess_io b,\n"
    "--cpu  v$sesstat c,\n"
    "       v$sql d,\n"
    "       v$process e\n"
    " WHERE 1=1\n"
    "--io  ANF a.sid = b.sid(+)\n"
    "--cpu AND a.sid = c.sid(+) AND (c.statistic# = 12 OR c.statistic# IS NULL)\n"
    "   AND a.sql_address = d.address(+) AND a.sql_hash_value = d.hash_value(+)\n"
    "   AND (d.child_number = 0 OR d.child_number IS NULL)\n"
    "   AND a.paddr = e.addr(+)\n"
    "%1 ORDER BY a.Sid",
    "",
    "0703");

// pg_stat_activity, the client sessions: another user's statement is shown
// to members of pg_read_all_stats and to superusers only
static toSQL SQLSessionsPg(
    "toSession:ListSession",
    "SELECT a.pid AS \"SID\",\n"
    "       a.usename AS \"User\",\n"
    "       a.datname AS \"Database\",\n"
    "       a.application_name AS \"Program\",\n"
    "       a.client_addr AS \"From\",\n"
    "       a.backend_type AS \"Type\",\n"
    "       a.state AS \"Status\",\n"
    "       a.wait_event_type || ': ' || a.wait_event AS \"Waiting\",\n"
    "       a.xact_start AS \"Transaction Start\",\n"
    "       a.query_start AS \"Statement Start\",\n"
    "       left(regexp_replace(a.query, '\\s+', ' ', 'g'), 200) AS \"Statement\"\n"
    "  FROM pg_stat_activity a\n"
    " WHERE 1 = 1\n"
    "%1 ORDER BY a.pid",
    "",
    "1000",
    "QPSQL");

// MySQL 8.0.22 or later: performance_schema.processlist. A session sees
// the others only with the PROCESS privilege. "SID" is the id KILL takes.
static toSQL SQLSessionsMySQL(
    "toSession:ListSession",
    "SELECT p.id \"SID\",\n"
    "       p.user \"User\",\n"
    "       p.host \"Host\",\n"
    "       p.db \"Database\",\n"
    "       p.command \"Command\",\n"
    "       p.time \"Seconds\",\n"
    "       p.state \"State\",\n"
    "       t.trx_state \"Transaction\",\n"
    "       t.trx_started \"Since\",\n"
    "       t.trx_rows_modified \"Rows changed\",\n"
    "       LEFT(REPLACE(REPLACE(p.info, '\\n', ' '), '\\r', ' '), 200) \"Statement\"\n"
    "  FROM performance_schema.processlist p\n"
    "  LEFT JOIN information_schema.innodb_trx t ON t.trx_mysql_thread_id = p.id\n"
    " WHERE 1 = 1\n"
    "%1 ORDER BY p.id",
    "",
    "",
    "QMYSQL");

// The same without the transactions, which need the PROCESS privilege
static toSQL SQLSessionsMySQLPlain(
    "toSession:MySQLListSessionPlain",
    "SELECT p.id \"SID\",\n"
    "       p.user \"User\",\n"
    "       p.host \"Host\",\n"
    "       p.db \"Database\",\n"
    "       p.command \"Command\",\n"
    "       p.time \"Seconds\",\n"
    "       p.state \"State\",\n"
    "       LEFT(REPLACE(REPLACE(p.info, '\\n', ' '), '\\r', ' '), 200) \"Statement\"\n"
    "  FROM performance_schema.processlist p\n"
    " WHERE 1 = 1\n"
    "%1 ORDER BY p.id",
    "The sessions of MySQL, for a login without the PROCESS privilege",
    "",
    "QMYSQL");

// MariaDB has no performance_schema.processlist (and performance_schema is
// off by default there): information_schema.processlist, which needs the
// PROCESS privilege for other users' sessions all the same
static toSQL SQLSessionsMariaDb(
    "toSession:ListSession",
    "SELECT p.id \"SID\",\n"
    "       p.user \"User\",\n"
    "       p.host \"Host\",\n"
    "       p.db \"Database\",\n"
    "       p.command \"Command\",\n"
    "       p.time \"Seconds\",\n"
    "       p.state \"State\",\n"
    "       t.trx_state \"Transaction\",\n"
    "       t.trx_started \"Since\",\n"
    "       t.trx_rows_modified \"Rows changed\",\n"
    "       LEFT(REPLACE(REPLACE(p.info, '\\n', ' '), '\\r', ' '), 200) \"Statement\"\n"
    "  FROM information_schema.processlist p\n"
    "  LEFT JOIN information_schema.innodb_trx t ON t.trx_mysql_thread_id = p.id\n"
    " WHERE 1 = 1\n"
    "%1 ORDER BY p.id",
    "",
    "0000",
    "QMARIADB");

static toSQL SQLSessionsMariaDbPlain(
    "toSession:MySQLListSessionPlain",
    "SELECT p.id \"SID\",\n"
    "       p.user \"User\",\n"
    "       p.host \"Host\",\n"
    "       p.db \"Database\",\n"
    "       p.command \"Command\",\n"
    "       p.time \"Seconds\",\n"
    "       p.state \"State\",\n"
    "       LEFT(REPLACE(REPLACE(p.info, '\\n', ' '), '\\r', ' '), 200) \"Statement\"\n"
    "  FROM information_schema.processlist p\n"
    " WHERE 1 = 1\n"
    "%1 ORDER BY p.id",
    "",
    "0000",
    "QMARIADB");

static toSQL SQLStatementMariaDb(
    "toSession:MySQLStatement",
    "SELECT info FROM information_schema.processlist WHERE id = :f1<char[101]>",
    "",
    "0000",
    "QMARIADB");

// MariaDB has no performance_schema.data_locks: InnoDB lists there the locks
// a transaction waits for and those that block another one
static toSQL SQLLockedObjectMariaDb(
    "toSession:LockedObject",
    "SELECT l.lock_table \"Table\",\n"
    "       l.lock_index \"Index\",\n"
    "       l.lock_type \"Type\",\n"
    "       l.lock_mode \"Mode\",\n"
    "       CASE WHEN t.trx_requested_lock_id = l.lock_id THEN 'WAITING' ELSE 'GRANTED' END \"Status\",\n"
    "       l.lock_data \"Row\"\n"
    "  FROM information_schema.innodb_locks l\n"
    "  JOIN information_schema.innodb_trx t ON t.trx_id = l.lock_trx_id\n"
    " WHERE t.trx_mysql_thread_id = :f1<char[101]>",
    "",
    "0000",
    "QMARIADB");

static toSQL SQLStatementMySQL(
    "toSession:MySQLStatement",
    "SELECT info FROM performance_schema.processlist WHERE id = :f1<char[101]>",
    "The whole statement a MySQL session runs",
    "",
    "QMYSQL");

static toSQL SQLTransactionMySQL(
    "toSession:MySQLTransaction",
    "SELECT * FROM information_schema.innodb_trx WHERE trx_mysql_thread_id = :f1<char[101]>",
    "The transaction of a MySQL session",
    "",
    "QMYSQL");

static toSQL SQLLockedObjectMySQL(
    "toSession:LockedObject",
    "SELECT dl.object_schema \"Schema\",\n"
    "       dl.object_name \"Table\",\n"
    "       dl.index_name \"Index\",\n"
    "       dl.lock_type \"Type\",\n"
    "       dl.lock_mode \"Mode\",\n"
    "       dl.lock_status \"Status\",\n"
    "       dl.lock_data \"Row\"\n"
    "  FROM performance_schema.data_locks dl\n"
    "  JOIN performance_schema.threads th ON th.thread_id = dl.thread_id\n"
    " WHERE th.processlist_id = :f1<char[101]>",
    "",
    "",
    "QMYSQL");

static toSQL SQLLockWaitsMySQL(
    "toSession:MySQLLockWaits",
    "SELECT w.wait_age \"Waiting for\",\n"
    "       w.locked_table \"Table\",\n"
    "       w.locked_index \"Index\",\n"
    "       w.locked_type \"Lock\",\n"
    "       w.waiting_pid \"Waiting session\",\n"
    "       w.waiting_query \"Waiting statement\",\n"
    "       w.blocking_pid \"Blocking session\",\n"
    "       w.blocking_query \"Blocking statement\"\n"
    "  FROM sys.innodb_lock_waits w\n"
    " WHERE :f1<char[101]> IN (w.waiting_pid, w.blocking_pid)",
    "Row lock waits a MySQL session is in, waiting or blocking",
    "",
    "QMYSQL");

static toSQL SQLMetadataLocksMySQL(
    "toSession:MySQLMetadataLocks",
    "SELECT ml.object_type \"Type\",\n"
    "       ml.object_schema \"Schema\",\n"
    "       ml.object_name \"Object\",\n"
    "       ml.lock_type \"Mode\",\n"
    "       ml.lock_duration \"Duration\",\n"
    "       ml.lock_status \"Status\"\n"
    "  FROM performance_schema.metadata_locks ml\n"
    "  JOIN performance_schema.threads th ON th.thread_id = ml.owner_thread_id\n"
    " WHERE th.processlist_id = :f1<char[101]>",
    "Metadata locks of a MySQL session, held or waited for",
    "",
    "QMYSQL");

static toSQL SQLHistoryMySQL(
    "toSession:MySQLHistory",
    "SELECT h.sql_text \"Statement\",\n"
    "       ROUND(h.timer_wait / 1e12, 3) \"Seconds\",\n"
    "       h.rows_sent \"Rows sent\",\n"
    "       h.rows_examined \"Rows examined\",\n"
    "       h.rows_affected \"Rows changed\",\n"
    "       h.errors \"Errors\",\n"
    "       h.message_text \"Message\"\n"
    "  FROM performance_schema.events_statements_history h\n"
    "  JOIN performance_schema.threads th ON th.thread_id = h.thread_id\n"
    " WHERE th.processlist_id = :f1<char[101]>\n"
    " ORDER BY h.event_id DESC",
    "The last statements of a MySQL session, the newest first",
    "",
    "QMYSQL");

static toSQL SQLStatusMySQL(
    "toSession:MySQLStatus",
    "SELECT s.variable_name \"Name\",\n"
    "       s.variable_value \"Value\"\n"
    "  FROM performance_schema.status_by_thread s\n"
    "  JOIN performance_schema.threads th ON th.thread_id = s.thread_id\n"
    " WHERE th.processlist_id = :f1<char[101]>\n"
    " ORDER BY s.variable_name",
    "Status counters of a MySQL session",
    "",
    "QMYSQL");

static toSQL SQLConnectInfoMySQL(
    "toSession:MySQLConnectInfo",
    "SELECT a.attr_name \"Name\",\n"
    "       a.attr_value \"Value\"\n"
    "  FROM performance_schema.session_connect_attrs a\n"
    " WHERE a.processlist_id = :f1<char[101]>\n"
    " ORDER BY a.ordinal_position",
    "What the client of a MySQL session told the server about itself",
    "",
    "QMYSQL");


namespace
{
bool shouldFitSessionColumn(const QAbstractItemModel &model, int column)
{
    const auto header = model.headerData(column, Qt::Horizontal, Qt::UserRole)
                            .value<toQueryAbstr::HeaderDesc>();
    return header.name_orig.compare(QLatin1String("Server"), Qt::CaseInsensitive) == 0
        || header.name_orig.compare(QLatin1String("Machine"), Qt::CaseInsensitive) == 0
        || header.name_orig.compare(QLatin1String("Program"), Qt::CaseInsensitive) == 0
        || header.name_orig.compare(QLatin1String("Event"), Qt::CaseInsensitive) == 0;
}
}

int Sessions::TableView::sizeHintForColumn(int column) const
{
    if (model() && shouldFitSessionColumn(*model(), column))
        return QTableView::sizeHintForColumn(column);

    return Views::toTableView::sizeHintForColumn(column);
}

void Sessions::TableView::fitSessionColumns()
{
    for (int column = 0; column < model()->columnCount(); ++column)
    {
        if (!isColumnHidden(column) && shouldFitSessionColumn(*model(), column))
            resizeColumnToContents(column);
    }
}

toResultSessions::toResultSessions(QWidget *parent, const char *name)
    : Sessions::MVC(parent)
{
}

void toResultSessions::observeDone()
{
    view()->fitSessionColumns();
    emit queryDone();
}

toSession::toSession(QWidget *main, toConnection &connection)
    : super(SessionTool,
                   "session.html",
                   main,
                   connection,
                   "toSession")
    , SessionFilter(new toSessionFilter)
{
    if (connection.providerIs("Oracle"))
    {
        Cluster = toOracleCluster::is(connection);
        OwnInstance = toOracleCluster::own(connection);
    }
    QToolBar *toolbar = Utils::toAllocBar(this, tr("Session manager"));
    layout()->addWidget(toolbar);

    refreshAct =
        toolbar->addAction(
            toIcons::icon("refresh"),
            tr("Update sessionlist(F5)\nRefresh Detail(R)"),
            this,
            &toSession::slotRefresh);
    refreshAct->setShortcut(QKeySequence::Refresh);

    connect(this, qOverload<>(&toSession::connectionChange), this, &toSession::slotRefresh);
    // A connection of TOra that closes takes its sessions with it: the list
    // is read again (a moment later, when the server has let them go). It
    // went on showing them until the next refresh.
    connect(&toConnectionRegistrySing::Instance(), &QAbstractItemModel::rowsRemoved, this, [this]
    {
        QTimer::singleShot(1000, this, &toSession::slotRefresh);
    });

    Select = nullptr;
    Transaction = nullptr;
    CurrentStatement = nullptr;
    const bool mysql = connection.providerIs("QMYSQL");
    const bool pg = connection.providerIs("QPSQL");
    if (pg)
    {
        // PostgreSQL: by state and kind; the schema list means nothing here
        toolbar->addSeparator();
        PgSelect = new QComboBox(toolbar);
        PgSelect->addItem(tr("Only active sessions"));
        PgSelect->addItem(tr("All client sessions"));
        PgSelect->addItem(tr("Also the server's own processes"));
        PgSelect->addItem(tr("Sessions of this database"));
        PgSelect->setToolTip(tr("Sessions to show"));
        toolbar->addWidget(PgSelect);
        connect(PgSelect, &QComboBox::activated, this, &toSession::slotRefresh);
    }
    if (connection.providerIs("Oracle") || mysql)
    {
        toolbar->addSeparator();

        Select = new toResultSchema(toolbar);
        Select->additionalItem(tr("Only active users"));
        Select->additionalItem(tr("All"));
        Select->additionalItem(tr("No background"));
        Select->additionalItem(tr("No system"));
        Select->setSelected(tr("Only active users"));
        Select->refresh();
        Select->setToolTip(tr("Sessions to show"));
        toolbar->addWidget(Select);

        connect(Select, &QComboBox::activated, this, &toSession::slotRefresh);
    }
    if (mysql || pg)
    {
        enableTimedAct  = NULL;
        disableTimedAct = NULL;

        toolbar->addSeparator();
        killQueryAct = toolbar->addAction(toIcons::icon("stop"), tr("Stop the statement of the selected sessions"));
        connect(killQueryAct, &QAction::triggered, this, [this]{ killSessions(false); });
        disconnectAct = toolbar->addAction(toIcons::icon("kill"), tr("Disconnect the selected sessions"));
        connect(disconnectAct, &QAction::triggered, this, [this]{ killSessions(true); });
        toolbar->addSeparator();
    }
    else if (connection.providerIs("Oracle"))
    {
        toolbar->addSeparator();

        enableTimedAct = toolbar->addAction(toIcons::icon("clock"), tr("Enable timed statistics"));
        QObject::connect(enableTimedAct, &QAction::triggered, this, [this]{ enableStatistics(true); });

        disableTimedAct = toolbar->addAction(toIcons::icon("noclock"), tr("Disable timed statistics"));
        connect(disableTimedAct, &QAction::triggered, this, [this]{ enableStatistics(false); });

        toolbar->addSeparator();

        disconnectAct =  toolbar->addAction(toIcons::icon("kill"), tr("Disconnect selected session"));
        connect(disconnectAct, &QAction::triggered, this, [this]{ slotDisconnectSession(); } );

        toolbar->addSeparator();
    }
    else
    {
        enableTimedAct  = NULL;
        disableTimedAct = NULL;

        disconnectAct =  toolbar->addAction(toIcons::icon("kill"), tr("Cancel selected backend"));
        connect(disconnectAct, &QAction::triggered, this, [this]{ slotCancelBackend(); } );
    }

    toolbar->addWidget(new QLabel(tr("Refresh") + " ", toolbar));

    Refresh = new toRefreshCombo(toolbar);
    // the tabs of the session chosen, then the list itself (which was not read again)
    connect(Refresh->timer(), &QTimer::timeout, this, [this]{ slotRefreshTabs(); slotRefresh(); });
    toolbar->addWidget(Refresh);

    toolbar->addSeparator();
#if 0
    auto selectAll = toolbar->addAction(toIcons::icon("add"), tr("Select all sessions"));
    connect(selectAll, &QAction::triggered, this, [this]{ slotSelectAll(); } );

    auto deselectAll = toolbar->addAction(toIcons::icon("minus"), tr("Deselect all sessions"));
    connect(selectAll, &QAction::triggered, this, [this]{ slotSelectNone(); } );
#endif

    toolbar->addWidget(new QLabel(tr("Filter")));

    QLineEdit *filter = new QLineEdit;
    filter->setObjectName("sessionFilter");
    filter->setMinimumWidth(50);
    filter->setMaximumWidth(150);
    filter->setToolTip(tr("Show only the sessions that contain this text"));
    toolbar->addWidget(filter);

    connect(filter,
            &QLineEdit::textChanged,
            this,
            &toSession::slotFilterChanged);

    toolbar->addWidget(new Utils::toSpacer());

    Total = new QLabel("");
    Total->setAlignment(Qt::AlignRight | Qt::AlignVCenter/* | Qt::ExpandTabs*/);
    toolbar->addWidget(Total);

    new toChangeConnection(toolbar);

    QSplitter *splitter = new QSplitter(Qt::Vertical, this);
    layout()->addWidget(splitter);

    Sessions = new toResultSessions(splitter, "session list");
    splitter->addWidget(Sessions->view());
    Sessions->view()->horizontalHeader()->setStretchLastSection(true);
    Sessions->view()->setAlternatingRowColors(true);
    Sessions->view()->setSelectionBehavior(QAbstractItemView::SelectRows);
    Sessions->view()->setSelectionMode(QAbstractItemView::ExtendedSelection);
    //Sessions->view()->setFilter(SessionFilter);

    connect(Sessions, &toResultSessions::queryDone, this, [this]{ slotDone(); });

    ResultTab = new QTabWidget(splitter);

    if (!mysql && !pg)
    {
        CurrentStatement = new toSGAStatement(ResultTab);
        ResultTab->addTab(CurrentStatement, tr("Current Statement"));
    }

    if (mysql)
    {
        LongOps           = NULL;
        StatisticSplitter = NULL;
        SessionStatistics = NULL;
#ifdef TORA_EXPERIMENTAL
        WaitBar           = NULL;
        IOBar             = NULL;
#endif
        Waits             = NULL;
        ConnectInfo       = NULL;
        PendingLocks      = NULL;
        AccessedObjects   = NULL;
        PreviousStatement = NULL;
        OpenSplitter      = NULL;
        OpenCursors       = NULL;
        OpenStatement     = NULL;

        // What the login may read decides the tabs: without the PROCESS
        // privilege it sees its own sessions alone and no transactions, and
        // the rest needs SELECT on performance_schema (and sys). A row is
        // read: with none asked for, MySQL does not look at the privilege
        const auto readable = [&connection](const char *table)
        {
            try
            {
                toConnectionSubLoan conn(connection);
                toQuery probe(conn, QString::fromLatin1("SELECT 1 FROM %1 LIMIT 1").arg(table), toQueryParams());
                probe.eof();
                return true;
            }
            catch (...)
            {
                return false;
            }
        };
        MySqlTransactions = readable("information_schema.innodb_trx");
        OwnSessionsOnly = !MySqlTransactions;
        // performance_schema may be switched off in the server's
        // configuration (MariaDB's default): its tables are there, empty
        bool performanceOn = true;
        try
        {
            toConnectionSubLoan conn(connection);
            toQuery on(conn, QString::fromLatin1("SELECT @@performance_schema"), toQueryParams());
            if (!on.eof())
                performanceOn = on.readValue().toInt() != 0;
        }
        catch (...)
        {
        }
        // MariaDB has no data_locks; its locks are read from InnoDB's tables
        const bool mariaDb = connection.mariaDb();
        const bool performance = performanceOn && readable("performance_schema.threads")
                                 && (mariaDb || readable("performance_schema.data_locks"));
        const bool lockedRows = mariaDb ? MySqlTransactions && readable("information_schema.innodb_locks") : performance;
        const bool lockWaits = lockedRows && readable("sys.innodb_lock_waits");
        // the statements a session ran are kept only while the consumer is
        // on (MariaDB switches it off even with performance_schema on)
        bool historyKept = true;
        if (performance)
            try
            {
                toConnectionSubLoan conn(connection);
                toQuery kept(conn, QString::fromLatin1("SELECT enabled FROM performance_schema.setup_consumers "
                                                       "WHERE name = 'events_statements_history'"), toQueryParams());
                if (!kept.eof())
                    historyKept = ((QString)kept.readValue()).compare("YES", Qt::CaseInsensitive) == 0;
            }
            catch (...)
            {
            }

        MySqlStatement = new toResultSql(ResultTab);
        MySqlStatement->setSQL(SQLStatementMySQL);
        ResultTab->addTab(MySqlStatement->view(), tr("Current Statement"));

        MySqlPlan = new toResultPlanConnection(ResultTab);
        ResultTab->addTab(MySqlPlan, tr("Plan"));

        if (MySqlTransactions)
        {
            Transaction = new toResultItem(2, true, ResultTab, "SessionTXN");
            Transaction->setSQL(SQLTransactionMySQL);
            ResultTab->addTab(Transaction, tr("Transaction"));
        }

        const auto table = [this](const toSQL &sql, const QString &title)
        {
            toResultTableView *view = new toResultTableView(false, false, ResultTab);
            view->setSQL(sql);
            ResultTab->addTab(view, title);
            return view;
        };
        LockedObjects = nullptr;
        if (lockedRows)
        {
            LockedObjects = table(SQLLockedObjectMySQL, tr("Locked Rows"));
            if (lockWaits)
                LockWaits = table(SQLLockWaitsMySQL, tr("Lock Waits"));
        }
        if (performance)
        {
            MetadataLocks = table(SQLMetadataLocksMySQL, tr("Metadata Locks"));
            if (historyKept)
                History = table(SQLHistoryMySQL, tr("History"));
            MySqlStatus = table(SQLStatusMySQL, tr("Statistics"));
            ConnectAttributes = table(SQLConnectInfoMySQL, tr("Connect Info"));
        }
        QStringList missing;
        if (!MySqlTransactions)
            missing << tr("Other users' sessions and the transactions need the PROCESS privilege.");
        if (!performanceOn)
            missing << tr("performance_schema is off on this server (performance_schema = OFF in its "
                          "configuration), so there are no metadata locks, statements a session ran, "
                          "statistics or connect information.");
        else if (!performance)
            missing << tr("Metadata locks, the statements a session ran, its statistics and connect information "
                          "need SELECT on performance_schema.");
        if (performance && !historyKept)
            missing << tr("The server does not keep the statements sessions ran: the performance_schema consumer "
                          "events_statements_history is off (performance-schema-consumer-events-statements-history = ON "
                          "in its configuration, or UPDATE performance_schema.setup_consumers).");
        if (!lockedRows && (mariaDb || performanceOn))
            missing << (mariaDb ? tr("Locked rows need the PROCESS privilege.")
                                : tr("Locked rows need SELECT on performance_schema."));
        else if (lockedRows && !lockWaits)
            missing << tr("Lock waits need SELECT on the sys schema.");
        if (!missing.isEmpty())
        {
            QLabel *note = new QLabel(tr("Your login may not read all of this:") + "<ul><li>" + missing.join("</li><li>") + "</li></ul>",
                                      ResultTab);
            note->setAlignment(Qt::AlignTop | Qt::AlignLeft);
            note->setWordWrap(true);
            note->setMargin(8);
            ResultTab->addTab(note, tr("Privileges"));
        }
    }
    else if (pg)
    {
        LongOps           = NULL;
        StatisticSplitter = NULL;
        SessionStatistics = NULL;
#ifdef TORA_EXPERIMENTAL
        WaitBar           = NULL;
        IOBar             = NULL;
#endif
        Waits             = NULL;
        ConnectInfo       = NULL;
        PendingLocks      = NULL;
        AccessedObjects   = NULL;
        PreviousStatement = NULL;
        OpenSplitter      = NULL;
        OpenCursors       = NULL;
        OpenStatement     = NULL;

        // Other users' statements, states and waits are shown to superusers
        // and members of pg_read_all_stats only; the rest see NULL there
        try
        {
            toConnectionSubLoan conn(connection);
            toQuery all(conn, QString::fromLatin1("SELECT CASE WHEN r.rolsuper OR pg_has_role('pg_read_all_stats', 'MEMBER') "
                                                  "THEN 1 ELSE 0 END FROM pg_roles r WHERE r.rolname = current_user"),
                        toQueryParams());
            HiddenStatements = all.eof() || all.readValue().toInt() == 0;
        }
        catch (...)
        {
            HiddenStatements = true;
        }

        MySqlStatement = new toResultSql(ResultTab);
        MySqlStatement->setSQL(SQLStatementPg);
        ResultTab->addTab(MySqlStatement->view(), tr("Current Statement"));

        Transaction = new toResultItem(2, true, ResultTab, "SessionTXN");
        Transaction->setSQL(SQLTransactionPg);
        ResultTab->addTab(Transaction, tr("Transaction"));

        const auto table = [this](const toSQL &sql, const QString &title)
        {
            toResultTableView *view = new toResultTableView(false, false, ResultTab);
            view->setSQL(sql);
            ResultTab->addTab(view, title);
            return view;
        };
        LockedObjects = table(SQLLockedObjectPg, tr("Locks"));
        LockWaits = table(SQLLockWaitsPg, tr("Lock Waits"));
        ConnectAttributes = table(SQLConnectInfoPg, tr("Connect Info"));
        if (HiddenStatements)
        {
            QLabel *note = new QLabel(tr("Your login may not read all of this: other users' statements, states, waits and "
                                         "transactions are shown to superusers and to members of the role pg_read_all_stats "
                                         "only (GRANT pg_read_all_stats TO ...)."), ResultTab);
            note->setAlignment(Qt::AlignTop | Qt::AlignLeft);
            note->setWordWrap(true);
            note->setMargin(8);
            ResultTab->addTab(note, tr("Privileges"));
        }
    }
    else if (connection.providerIs("Oracle"))
    {
        PreviousStatement = new toSGAStatement(ResultTab);
        ResultTab->addTab(PreviousStatement, tr("Previous Statement"));

        Transaction = new toResultItem(2, true, ResultTab, "SessionTXN");
        ResultTab->addTab(Transaction, tr("Transaction"));

        QString sql = toSQL::string(TOSQL_LONGOPS, connection);
        sql += " AND b.sid = :sid<char[101]> AND b.serial# = :ser<char[101]> order by b.start_time desc";
        LongOps = new toResultLong(true, false, ResultTab);
        LongOps->setSQL(sql);
        ResultTab->addTab(LongOps, tr("Long ops"));

        StatisticSplitter = new QSplitter(Qt::Horizontal, ResultTab);
        SessionStatistics = new toResultStats(false, 0, StatisticSplitter);
#ifdef TORA_EXPERIMENTAL
        WaitBar = new toResultBar(StatisticSplitter);
        WaitBar->setSQL(SQLSessionWait);
        WaitBar->setTitle(tr("Session wait states"));
        WaitBar->setYPostfix(QString::fromLatin1("ms/s"));
        IOBar = new toResultBar(StatisticSplitter);
        IOBar->setSQL(SQLSessionIO);
        IOBar->setTitle(tr("Session I/O"));
        IOBar->setYPostfix(QString::fromLatin1("blocks/s"));
#endif
        ResultTab->addTab(StatisticSplitter, tr("Statistics"));

        Waits = new toWaitEvents(0, ResultTab, "waits");
        ResultTab->addTab(Waits, tr("Wait events"));

        ConnectInfo = new toResultItem(1, true, ResultTab);
        ResultTab->addTab(ConnectInfo, tr("Connect Info"));

        PendingLocks = new toResultLock(ResultTab);
        ResultTab->addTab(PendingLocks->view(), tr("Pending Locks"));

        LockedObjects = new toResultTableView(false, false, ResultTab);
        ResultTab->addTab(LockedObjects, tr("Locked Objects"));

        AccessedObjects = new toResultTableView(false, false, ResultTab);
        ResultTab->addTab(AccessedObjects, tr("Accessing"));

        OpenSplitter = new QSplitter(Qt::Horizontal, ResultTab);
        ResultTab->addTab(OpenSplitter, tr("Open Cursors"));
        OpenCursors = new toResultTableView(true, false, OpenSplitter);
        clusterStatements();   // of this tab and the four before it
        // the whole list: one row for each open cursor, not the first screen of them
        OpenCursors->setReadAll(true);
        OpenCursors->setSelectionBehavior(QAbstractItemView::SelectRows);

        connect(OpenCursors,
                qOverload<>(&toResultTableView::selectionChanged),
                this,
                &toSession::slotChangeCursor);
        connect(OpenCursors, &toResultTableView::done, this, &toSession::slotCursorsRead);
        connect(OpenCursors, &toResultTableView::firstResult, this, &toSession::slotCursorsRead);

        OpenStatement = new toSGAStatement(OpenSplitter);
    }
    else
    {
        LongOps           = NULL;
        StatisticSplitter = NULL;
        SessionStatistics = NULL;
#ifdef TORA_EXPERIMENTAL
        WaitBar           = NULL;
        IOBar             = NULL;
#endif
        Waits             = NULL;
        ConnectInfo       = NULL;
        PendingLocks      = NULL;
        AccessedObjects   = NULL;
        PreviousStatement = NULL;
        OpenSplitter      = NULL;
        OpenCursors       = NULL;
        OpenStatement     = NULL;

        LockedObjects = new toResultTableView(false, false, ResultTab);
        ResultTab->addTab(LockedObjects, tr("Locked Objects"));
        LockedObjects->setSQL(SQLLockedObject);
    }

    connect(Sessions->view()->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &cur, const QModelIndex &old) { slotChangeItem(cur, old); });
    connect(ResultTab, &QTabWidget::currentChanged, this, &toSession::slotChangeTab);

    CurrentTab = mysql || pg ? MySqlStatement->view() : static_cast<QWidget*>(CurrentStatement);

    ToolMenu = NULL;
    slotRefresh();

    // the list above, the session's details below with room for their rows
    // (they had a sliver: three lines before scrolling), as Toad splits it
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({ 600, 400 });

// dunno what is this
#if 0
    QList<toResultItem*> resultItems = findChildren<toResultItem*>();
    for(toResultItem* i: resultItems)
    {
    	i->installEventFilter(this);
    }
    QList<toResultTableView*> resultViews = findChildren<toResultTableView*>();
    for(toResultItem* i: resultItems)
    {
    	i->installEventFilter(this);
    }
#endif

    // queued: it is told from inside the failed statement's own end
    connect(&toOracleClusterWatch::instance(), &toOracleClusterWatch::fellBack,
            this, &toSession::slotClusterChanged, Qt::QueuedConnection);

    setFocusProxy(Sessions->view());
}

// The statements that differ on a cluster database, as they are to run now
void toSession::clusterStatements()
{
    toConnection &conn = connection();
    if (!conn.providerIs("Oracle"))
        return;
    Transaction->setSQL(toOracleCluster::sql(toSQL::string(SQLSessionTXN, conn), Cluster));
    ConnectInfo->setSQL(toOracleCluster::sql(toSQL::string(SQLConnectInfo, conn), Cluster));
    LockedObjects->setSQL(toOracleCluster::sql(toSQL::string(SQLLockedObject, conn), Cluster));
    AccessedObjects->setSQL(toOracleCluster::sql(toSQL::string(SQLAccessedObjects, conn), Cluster));
    OpenCursors->setSQL(toOracleCluster::sql(toSQL::string(SQLOpenCursors, conn), Cluster));
}

// One of the cluster statements failed on this connection (or the answer
// whether it is a cluster came after the window was made): the statements
// are set again, and the list read again
void toSession::slotClusterChanged(const toConnection *changed)
{
    if (changed != &connection() || !connection().providerIs("Oracle"))
        return;
    const bool now = toOracleCluster::is(connection());
    if (now == Cluster)
        return;
    Cluster = now;
    OwnInstance = toOracleCluster::own(connection());
    clusterStatements();
    slotRefresh();
}

toSession::~toSession()
{
    if (SessionFilter)
    {
        //Sessions->setFilter(NULL);
        //delete SessionFilter;
    }
}

bool toSession::canHandle(const toConnection &conn)
{
    return conn.providerIs("Oracle") || conn.providerIs("QPSQL");
}

const QString toSession::DISCONNECT = "ALTER SYSTEM DISCONNECT SESSION '%1,%2' %3;\n";
const QString toSession::ALTER = "ALTER SYSTEM KILL SESSION '%1,%2' %3 ;\n";
const QString toSession::KPROC =
        "begin\n"
        " %KILL_PROC%(\n"
        "%SID%\n"
        "%SERIAL%\n"
        "%INST_ID%"
        "%IMMEDIAT%"
        " );\n"
        "end;\n";

QString toSession::sessionKillProcOracle(Session::KillSessionModeEnum mode, const QMap<QString,QString> params)
{
    bool useKillProc = toConfigurationNewSingle::Instance().option(Session::KillProcUseKillProcBool).toBool();
    QString killProcName        = toConfigurationNewSingle::Instance().option(Session::KillProcName).toString();
    QString killProcSid         = toConfigurationNewSingle::Instance().option(Session::KillProcSID).toString();
    QString killProcSerial      = toConfigurationNewSingle::Instance().option(Session::KillProcSerial).toString();
    QString killProcInstance    = toConfigurationNewSingle::Instance().option(Session::KillProcInstance).toString();
    QString killProcImmediate   = toConfigurationNewSingle::Instance().option(Session::KillProcImmediate).toString();
    bool killProcInstanceBool   = toConfigurationNewSingle::Instance().option(Session::KillProcInstanceBool).toBool();
    bool killProcImmediateBool  = toConfigurationNewSingle::Instance().option(Session::KillProcImmediateBool).toBool();

    QString retval;

    if (!useKillProc)
    {
        // On a cluster the session is named with its instance: 'sid,serial#,@inst'.
        // Only KILL SESSION takes that; DISCONNECT SESSION is for the instance
        // connected to, so a session of a cluster is ended with KILL ... IMMEDIATE
        // in its place (which ends it at once as well).
        static const QRegularExpression number("^[0-9]+$");
        const QString instance = params.value("INST_ID");
        if (number.match(instance).hasMatch())
            retval = ALTER.arg(params.value("SID")).arg(params.value("SERIAL") + ",@" + instance)
                          .arg(mode == Session::Disconnect || params.value("IMMEDIAT") == "true" ? "IMMEDIATE" : "");
        else if (mode == Session::Disconnect)
            retval = DISCONNECT.arg(params.value("SID")).arg(params.value("SERIAL")).arg(params.value("IMMEDIAT") == "true" ? "IMMEDIATE" : "POST_TRANSACTION");
        else
            retval = ALTER.arg(params.value("SID")).arg(params.value("SERIAL")).arg(params.value("IMMEDIAT") == "true" ? "IMMEDIATE" : "");
    } else {
        retval = QString(KPROC)
            .replace("%KILL_PROC%", killProcName)
            .replace("%SID%", QString("   %1 => %2").arg(killProcSid).arg(params.value("SID")))
            .replace("%SERIAL%", QString("   , %1 => %2").arg(killProcSerial).arg(params.value("SERIAL")));
        if (killProcInstanceBool)
            retval = retval.replace("%INST_ID%", QString("   , %1 => %2\n").arg(killProcInstance).arg(params.value("INST_ID")));
        else
            retval = retval.replace("%INST_ID%", QString(""));

        if (killProcImmediateBool)
            retval = retval.replace("%IMMEDIAT%", QString("   , %1 => %2\n").arg(killProcImmediate).arg(params.value("IMMEDIAT")));
        else
            retval = retval.replace("%IMMEDIAT%", QString(""));
    }

    return retval;
}

void toSession::slotSelectAll()
{
    //Sessions->selectAll();
}

void toSession::slotSelectNone()
{
    //Sessions->clearSelection();
}


void toSession::slotWindowActivated(toToolWidget* widget)
{
    if (!widget)
        return;
    if (widget == this)
    {
        if (!ToolMenu)
        {
            // (named apart from the main menu "Session" beside it: there were two)
            ToolMenu = new QMenu(tr("Session &Manager"), this);

            // don't use toIs<connection type> here. causes crash on
            // shutdown when windows are closed/changed.

            if (refreshAct)
                ToolMenu->addAction(refreshAct);

            ToolMenu->addSeparator();

            if (enableTimedAct)
                ToolMenu->addAction(enableTimedAct);
            if (disableTimedAct)
                ToolMenu->addAction(disableTimedAct);

            if (enableTimedAct || disableTimedAct)
                ToolMenu->addSeparator();

            if (killQueryAct)
                ToolMenu->addAction(killQueryAct);
            if (disconnectAct)
            {
                ToolMenu->addAction(disconnectAct);
                ToolMenu->addSeparator();
            }

            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }
    }
    else
    {
        delete ToolMenu;
        ToolMenu = NULL;
    }
}

void toSession::slotRefresh(void)
{
    try
    {
        // (whether the database is a cluster is asked in the background when
        // the connection is made: the answer may have come since)
        if (connection().providerIs("Oracle") && toOracleCluster::is(connection()) != Cluster)
        {
            Cluster = !Cluster;
            OwnInstance = toOracleCluster::own(connection());
            clusterStatements();
        }
        QModelIndex item = Sessions->view()->currentIndex();
        if (item.isValid())
        {
            int idxSid = Sessions->headers().indexOf("SID");
            int idxSer = Sessions->headers().indexOf("Serial#");

            Session = Sessions->data(item.siblingAtColumn(idxSid)).toString(); // Qt 5.11
            Serial  = Sessions->data(item.siblingAtColumn(idxSer)).toString(); // Qt 5.11
        }
        else
            Session = Serial = QString();
        QString sql = toSQL::string(SQLSessions, connection());
        if (connection().providerIs("QMYSQL") && !MySqlTransactions)
            sql = toSQL::string(SQLSessionsMySQLPlain, connection());

        if (connection().providerIs("Oracle"))
        {
            QString extra;
            switch (Select->currentIndex())
            {
                case 0:
                    extra = "   AND a.Type != 'BACKGROUND' AND a.Status != 'INACTIVE'\n";
                    break;
                case 1:
                    break;
                case 2:
                    extra = "   AND a.Type != 'BACKGROUND'\n";
                    break;
                case 3:
                    extra = "   AND a.SchemaName NOT IN ('SYS','SYSTEM')\n";
                    break;
                default:
                    extra = "   AND a.SchemaName = '" + Select->currentText().replace(QChar('\''), QLatin1String("''")) + "'\n";
                    break;
            }
            // on a cluster: every instance's sessions, with the instance as a column
            sql = toOracleCluster::sql(sql, Cluster).arg(extra);
        }
        else if (connection().providerIs("QMYSQL"))
        {
            QString extra;
            switch (Select->currentIndex())
            {
                case 0: // only active users: what runs a statement now
                    extra = "   AND p.command NOT IN ('Sleep', 'Daemon')\n";
                    break;
                case 1:
                    break;
                case 2: // no background: the server's own threads
                    extra = "   AND p.command <> 'Daemon'\n";
                    break;
                case 3:
                    extra = "   AND p.user NOT IN ('system user', 'event_scheduler')\n";
                    break;
                default:
                {
                    // a database: its name as a string, quotes and backslashes escaped
                    QString name = Select->currentText();
                    name.replace("\\", "\\\\").replace("'", "''");
                    extra = "   AND p.db = '" + name + "'\n";
                    break;
                }
            }
            sql = sql.arg(extra);
        }

        else if (connection().providerIs("QPSQL"))
        {
            QString extra;
            switch (PgSelect ? PgSelect->currentIndex() : 0)
            {
                case 0: // what runs a statement now, or waits in a transaction
                    extra = "   AND a.backend_type = 'client backend' AND a.state IS DISTINCT FROM 'idle'\n";
                    break;
                case 1:
                    extra = "   AND a.backend_type = 'client backend'\n";
                    break;
                case 2:
                    break;
                case 3:
                    extra = "   AND a.backend_type = 'client backend' AND a.datname = current_database()\n";
                    break;
            }
            sql = sql.arg(extra);
        }

        Sessions->setSQL(sql);
        Sessions->refreshWithParams(toQueryParams());
    }
    TOCATCH;
}

void toSession::slotDone(void)
{
    applyFilter();   // the rows just read, by the Filter box
    int system = 0;
    int total  = 0;
    int active = 0;

    QModelIndex item = Sessions->view()->currentIndex();

    int idxSid = Sessions->headers().indexOf("SID");
    int idxSer = Sessions->headers().indexOf("Serial#");
    int idxType = Sessions->headers().indexOf("Type");
    int idxStat = Sessions->headers().indexOf("Status");
    const int idxCommand = connection().providerIs("QMYSQL") ? Sessions->headers().indexOf("Command") : -1;
    const int idxUser = Sessions->headers().indexOf("User");

    QModelIndex parent = QModelIndex();
    for(int r = 0; r < Sessions->rowCount(parent); ++r)
    {
        QModelIndex index = Sessions->index(r, 0, parent);
        QVariant name = Sessions->data(index);

        QString session = Sessions->data(index.siblingAtColumn(idxSid)).toString();
        QString serial  = Sessions->data(index.siblingAtColumn(idxSer)).toString();
        QString user    = Sessions->data(index.siblingAtColumn(idxType)).toString();
        QString act     = Sessions->data(index.siblingAtColumn(idxStat)).toString();

        /* in case index row is not already selected */
        if (!item.isValid() && session == Session && serial == Serial)
        {
            Sessions->view()->selectionModel()->select(
                QItemSelection(index, index),
                QItemSelectionModel::ClearAndSelect);
            Sessions->view()->setCurrentIndex(index);
            Sessions->view()->scrollTo(index);
        }

        total++;
        if (connection().providerIs("QPSQL"))
        {
            // the server's own processes, and sessions that run something
            if (user != "client backend")
                system++;
            else if (act == "active")
                active++;
        }
        else if (idxCommand >= 0)
        {
            // MySQL: the server's own threads, and sessions that run something
            const QString command = Sessions->data(index.siblingAtColumn(idxCommand)).toString();
            const QString login = Sessions->data(index.siblingAtColumn(idxUser)).toString();
            if (command == "Daemon" || login == "system user" || login == "event_scheduler")
                system++;
            else if (command != "Sleep")
                active++;
        }
        else if (user != "USER")
            system++;
        else if (act == "ACTIVE")
            active++;
    }

    QString text = QString("Total <B>%1</B> (Active <B>%3</B>, System <B>%2</B>)").arg(total).arg(system).arg(active);
    if (OwnSessionsOnly)
        text = tr("Only your own sessions: other users' need the PROCESS privilege.") + "  " + text;
    if (HiddenStatements)
        text = tr("Other users' statements are hidden: they need pg_read_all_stats.") + "  " + text;
    Total->setText(text);
    Total->setToolTip(OwnSessionsOnly ? tr("MySQL shows a login without the PROCESS privilege its own sessions alone.") : QString());
}

void toSession::enableStatistics(bool enable)
{
    TLOG(0, toDecorator, __HERE__) << std::endl;
//    QString sql;
//    if (enable)
//        sql = QString::fromLatin1("ALTER SYSTEM SET TIMED_STATISTICS = TRUE");
//    else
//        sql = QString::fromLatin1("ALTER SYSTEM SET TIMED_STATISTICS = FALSE");
//    try
//    {
//        toConnectionSubLoan conn(connection());
//        conn.execute(sql);
//    }
//    catch (...)
//    {
//        Utils::toStatusMessage(tr("No access to timed statistics flags"));
//    }
//    Sessions->model()->setHeaderData()

    toQueryAbstr::HeaderList &headers = Sessions->headers();
    for(auto& h : headers)
    {
        if (h.name_orig != "Action")
            continue;

        if (h.name.startsWith(' '))
        {
            h.name = h.name.remove(0, 1);
        } else {
            h.name = QString(" ").append(h.name);
        }
    }
    Sessions->view()->applyColumnRules(); //TODO
    int h1 = Sessions->view()->height();
    int h2 = Sessions->view()->viewport()->height();
    int h3 = Sessions->rowCount();
}

void toSession::slotChangeTab(int index)
{
    QWidget *tab = ResultTab->widget(index);

    if (tab != CurrentTab)
    {
        CurrentTab = tab;
        QModelIndex item = Sessions->view()->currentIndex();

        if (!item.isValid())
            return;

        int idx1 = Sessions->headers().indexOf("SID");
        int idx2 = Sessions->headers().indexOf("Serial#");
        QString connectionId = Sessions->data(item.siblingAtColumn(idx1)).toString(); // Qt 5.11
        QString serial       = Sessions->data(item.siblingAtColumn(idx2)).toString(); // Qt 5.11

        if (CurrentTab == StatisticSplitter)
        {
            int ses = connectionId.toInt();
            try
            {
                if (onOwnInstance(item, tr("Statistics")))
                    SessionStatistics->slotChangeSession(ses);
            }
            TOCATCH;
        }
        else if (CurrentTab == ConnectInfo)
        {
            ConnectInfo->refreshWithParams(ofSession(item, toQueryParams() << connectionId));
        }
        else if (CurrentTab == LongOps)
        {
            if (onOwnInstance(item, tr("Long ops")))
                LongOps->refreshWithParams(toQueryParams() << connectionId << serial);
        }
        else if (PendingLocks && CurrentTab == PendingLocks->view())
        {
            if (onOwnInstance(item, tr("Pending Locks")))
                PendingLocks->refreshWithParams(toQueryParams() << connectionId);
        }
        else if (Waits && CurrentTab == Waits)
        {
            // (the tab reads by itself, for the session given in slotChangeItem)
            onOwnInstance(item, tr("Wait events"));
        }
        else if (CurrentTab == OpenSplitter)
        {
            // The cursor chosen is chosen again when the list has been read
            // anew (slotCursorsRead). It was looked for by the third column,
            // an address before 11g and a date since, and right after the
            // read was started, in a list still empty: every refresh of the
            // list let go of the cursor and its statement.
            int sqlId = -1, child = -1, address = -1;
            KeptCursor.clear();
            // (the list read up to now says it is done when it is given up:
            // that is not the new list)
            KeptModel = OpenCursors->model();
            if (cursorColumns(sqlId, child, address) && OpenCursors->selectedIndex(sqlId).isValid())
                KeptCursor << connectionId << OpenCursors->selectedIndex(sqlId).data().toString()
                           << OpenCursors->selectedIndex(child).data().toString()
                           << (address < 0 ? QString() : OpenCursors->selectedIndex(address).data().toString());
            OpenCursors->clearParams();
            OpenCursors->refreshWithParams(ofSession(item, toQueryParams() << connectionId));
        }
        else if (CurrentTab == CurrentStatement)
        {
// TODO (PostgreSQL, MySQL)
            int idx1 = Sessions->headers().indexOf(" SQL_ID");
            int idx2 = Sessions->headers().indexOf(" SQL_CHILD_NUMBER");
            QString sql_id = Sessions->data(item.siblingAtColumn(idx1)).toString();
            QString cursor = Sessions->data(item.siblingAtColumn(idx2)).toString();
            // with the address of the cursor (V$SESSION.SQL_ADDRESS): SQL ID
            // and child number are not a key of V$SQL (issue #41)
            CurrentStatement->changeAddress(toSqlCursor(sql_id, cursor, cursorAddress(item, " SQL Address"), instanceOf(item)));
        }
        else if (CurrentTab == PreviousStatement)
        {
// TODO (PostgreSQL, MySQL)
            int idx1 = Sessions->headers().indexOf(" PREV_SQL_ID");
            int idx2 = Sessions->headers().indexOf(" PREV_CHILD_NUMBER");
            QString sql_id = Sessions->data(item.siblingAtColumn(idx1)).toString();
            QString cursor = Sessions->data(item.siblingAtColumn(idx2)).toString();
            // (it went to CurrentStatement: this tab stayed empty)
            PreviousStatement->changeAddress(toSqlCursor(sql_id, cursor, cursorAddress(item, " Prev SQl Address"), instanceOf(item)));
        }
        else if (CurrentTab == AccessedObjects)
        {
            AccessedObjects->refreshWithParams(ofSession(item, toQueryParams() << connectionId));
        }
        else if (CurrentTab && CurrentTab == LockedObjects)
        {
            LockedObjects->refreshWithParams(ofSession(item, toQueryParams() << connectionId));
        }
        else if (MySqlStatement && CurrentTab == MySqlStatement->view())
        {
            MySqlStatement->refreshWithParams(toQueryParams() << connectionId);
        }
        else if (MySqlPlan && CurrentTab == MySqlPlan)
        {
            MySqlPlan->refreshWithParams(toQueryParams() << connectionId);
        }
        else if (CurrentTab && (CurrentTab == LockWaits || CurrentTab == MetadataLocks || CurrentTab == History
                                || CurrentTab == MySqlStatus || CurrentTab == ConnectAttributes))
        {
            static_cast<toResultTableView*>(CurrentTab)->refreshWithParams(toQueryParams() << connectionId);
        }
        else if (CurrentTab && CurrentTab == Transaction)
        {
            if (connection().providerIs("QMYSQL") || connection().providerIs("QPSQL"))
                Transaction->refreshWithParams(toQueryParams() << connectionId);
            else
                Transaction->refreshWithParams(ofSession(item, toQueryParams() << connectionId << serial));
        }
    }
}

QString toSession::instanceOf(const QModelIndex &session) const
{
    const int column = Cluster ? Sessions->headers().indexOf("Inst") : -1;
    return column < 0 || !session.isValid() ? QString() : Sessions->data(session.siblingAtColumn(column)).toString().trimmed();
}

toQueryParams toSession::ofSession(const QModelIndex &session, toQueryParams values) const
{
    if (Cluster)
        values << instanceOf(session);
    return values;
}

// Statistics, Wait events, Pending Locks and Long ops read V$ views: the
// instance TOra is connected to. On a cluster a session of another instance
// has the SID of some other session here, whose numbers must not be shown as
// its own: the tab is left as it is and the status bar says why.
bool toSession::onOwnInstance(const QModelIndex &session, const QString &tab)
{
    const QString instance = instanceOf(session);
    if (!Cluster || instance.isEmpty() || instance == OwnInstance)
        return true;
    Utils::toStatusMessage(tr("%1 reads the instance TOra is connected to (%2); this session is on instance %3")
                           .arg(tab, OwnInstance, instance), false, false);
    return false;
}

// The address of a session's cursor from the hidden column that holds it as
// "address:hash value"; empty when the list has no such column (Oracle 7) or
// the session runs nothing ("00:0")
QString toSession::cursorAddress(const QModelIndex &session, const QString &heading) const
{
    const int column = Sessions->headers().indexOf(heading);
    if (column < 0)
        return QString();
    const QString address = Sessions->data(session.siblingAtColumn(column)).toString().section(':', 0, 0).trimmed();
    return address.count('0') == address.size() ? QString() : address;
}

bool toSession::cursorColumns(int &sqlId, int &child, int &address) const
{
    sqlId = child = address = -1;
    for (int c = 0; OpenCursors && OpenCursors->model() && c < OpenCursors->model()->columnCount(); ++c)
    {
        // (the grid writes " sql_id" as " Sql Id")
        const QString heading = OpenCursors->model()->headerData(c, Qt::Horizontal, Qt::DisplayRole).toString().toLower().remove(' ').remove('_');
        if (heading == QLatin1String("sqlid"))
            sqlId = c;
        else if (heading == QLatin1String("childnumber"))
            child = c;
        else if (heading == QLatin1String("address"))
            address = c;
    }
    return sqlId >= 0 && child >= 0;
}

// The list of cursors was read again: the cursor that was chosen before, of
// the same session, is chosen again
void toSession::slotCursorsRead()
{
    if (KeptCursor.size() != 4 || !OpenCursors || !OpenCursors->model() || OpenCursors->model() == KeptModel)
        return;
    const QModelIndex session = Sessions->view()->currentIndex();
    int sqlId = -1, child = -1, address = -1;
    if (!session.isValid()
            || Sessions->data(session.siblingAtColumn(Sessions->headers().indexOf("SID"))).toString() != KeptCursor.at(0)
            || !cursorColumns(sqlId, child, address))
        return;
    QAbstractItemModel *cursors = OpenCursors->model();
    for (int row = 0; row < cursors->rowCount(); ++row)
        if (cursors->index(row, sqlId).data().toString() == KeptCursor.at(1)
                && cursors->index(row, child).data().toString() == KeptCursor.at(2)
                && (address < 0 || cursors->index(row, address).data().toString() == KeptCursor.at(3)))
        {
            KeptCursor.clear();
            OpenCursors->selectionModel()->setCurrentIndex(cursors->index(row, 1),
                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            return;
        }
}

void toSession::slotChangeCursor()
{
    // The two hidden columns, found by their names: by position they were
    // the columns of the statement for Oracle before 11g, and with today's
    // (two more columns) the statement's text and plan stayed empty (issue #91)
    int sqlId = -1, child = -1, address = -1;
    if (!cursorColumns(sqlId, child, address))
        return;
    QModelIndex sql_id_item = OpenCursors->selectedIndex(sqlId);
    QModelIndex cursor_item = OpenCursors->selectedIndex(child);
    if (sql_id_item.isValid() && cursor_item.isValid())
        // by the address of the cursor too (issue #41)
        OpenStatement->changeAddress(toSqlCursor(sql_id_item.data().toString(), cursor_item.data().toString(),
                                                 address < 0 ? QString() : OpenCursors->selectedIndex(address).data().toString(),
                                                 instanceOf(Sessions->view()->currentIndex())));
}

// MySQL: KILL QUERY stops what a session runs, KILL ends the session.
// PostgreSQL: pg_cancel_backend and pg_terminate_backend.
void toSession::killSessions(bool wholeSession)
{
    const int column = Sessions->headers().indexOf("SID");
    if (column < 0)
        return;
    QStringList ids;
    for (const QModelIndex &row : Sessions->view()->selectionModel()->selectedRows(column))
    {
        bool number = false;
        const qulonglong id = Sessions->data(row).toString().toULongLong(&number);
        if (number)
            ids << QString::number(id);
    }
    if (ids.isEmpty())
        return;
    const QString question = wholeSession
                             ? tr("Disconnect the session(s) %1? What they have not committed is rolled back.")
                             : tr("Stop the statement of the session(s) %1?");
    if (QMessageBox::question(this, wholeSession ? tr("Disconnect sessions") : tr("Stop statements"), question.arg(ids.join(", ")),
                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
        return;
    for (const QString &id : std::as_const(ids))
    {
        try
        {
            toConnectionSubLoan conn(connection());
            if (connection().providerIs("QPSQL"))
            {
                // false: the session was gone, or the login may not signal it
                toQuery signal(conn, QString::fromLatin1(wholeSession ? "SELECT pg_terminate_backend(%1)" : "SELECT pg_cancel_backend(%1)").arg(id),
                               toQueryParams());
                const QString signaled = signal.eof() ? QString() : (QString)signal.readValue();
                if (signaled == "false" || signaled == "f" || signaled == "0")
                    Utils::toStatusMessage(tr("Session %1 was not signaled: it ended already, or your login may not signal it "
                                              "(it needs to be the same user, a superuser or a member of pg_signal_backend).").arg(id));
            }
            else
                conn.execute(QString::fromLatin1(wholeSession ? "KILL CONNECTION %1" : "KILL QUERY %1").arg(id));
        }
        TOCATCH;
    }
    slotRefresh();
}

void toSession::slotCancelBackend()
{
    QModelIndexList selected = Sessions->view()->selectionModel()->selectedRows(1);
    for (const QModelIndex &item : std::as_const(selected))
    {
        if (!item.isValid())
            return;

        try
        {
            toConnectionSubLoan conn(connection());
            conn.execute(QString("SELECT pg_cancel_backend ( %1 )").arg(item.data().toString()));
        }
        TOCATCH;
    }
}

void toSession::slotDisconnectSession()
{
    disconnectSelected(true);
}

// The dialog shows the statements for the selected sessions (ALTER SYSTEM
// DISCONNECT or KILL SESSION, or the procedure of the preferences), which
// may be changed there, and runs them.
void toSession::disconnectSelected(bool ask)
{
    if (Sessions->view()->selectionModel()->selectedRows().isEmpty())
    {
        Utils::toStatusMessage(tr("Select the sessions to disconnect in the list first"), false, false);
        return;
    }
    const int sid = Sessions->headers().indexOf("SID"), serial = Sessions->headers().indexOf("Serial#");
    if (sid < 0 || serial < 0)
        return;

    toSessionDisconnect dialog(Sessions->view(), sid, serial, Cluster ? Sessions->headers().indexOf("Inst") : -1, this);
    if (ask)
        dialog.exec();
    else
        dialog.slotExecuteAll();
    // run or not: the list as it is now
    slotRefresh();
}

void toSession::slotChangeItem(const QModelIndex &current, const QModelIndex &previous)
{
    if (!current.isValid())
        return;

    QString item = Sessions->data(current.siblingAtColumn(1)).toString();
    // (on a cluster a session is its SID on its instance)
    const QString instance = instanceOf(current);
    const bool own = !Cluster || instance.isEmpty() || instance == OwnInstance;
    if (LastSession != item + '@' + instance)
    {
        if (!item.isEmpty())
        {
#ifdef TORA_EXPERIMENTAL
            if (WaitBar)
                WaitBar->refreshWithParams(toQueryParams() << item);
            if (IOBar)
                IOBar->refreshWithParams(toQueryParams() << item);
#endif
            // the wait events are read from the instance connected to: a
            // session of another instance of a cluster has none to show here
            // (no session has the number -1)
            if (Waits)
                Waits->setSession(own ? item.toInt() : -1);
        }

        LastSession = item + '@' + instance;
    }

    QWidget *t = CurrentTab;
    CurrentTab = NULL;
    slotChangeTab(ResultTab->indexOf(t));
}

void toSession::slotRefreshTabs(void)
{
    slotChangeItem(Sessions->view()->currentIndex(), QModelIndex());
}


void toSession::slotFilterChanged(const QString &text)
{
#if 0
    SessionFilter->setFilterString(text);
    Sessions->applyFilter();
#endif
    FilterText = text;
    applyFilter();
}

// The rows that hold the text of the Filter box in any column stay; the
// others are hidden (wildcards as toSessionFilter reads them).
void toSession::applyFilter()
{
    const QRegularExpression wanted(toSessionFilter::wildcard(FilterText),
                                    QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    QAbstractItemModel *model = Sessions->view()->model();
    if (!model)
        return;
    for (int row = 0; row < model->rowCount(); ++row)
    {
        bool show = FilterText.isEmpty();
        for (int column = 0; !show && column < model->columnCount(); ++column)
            show = wanted.match(model->index(row, column).data().toString()).hasMatch();
        Sessions->view()->setRowHidden(row, !show);
    }
}

bool toSession::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::KeyPress)
    {
        if (obj != Sessions)
        {
        	if (toResult *result = dynamic_cast<toResult*>(obj))
            {
        		result->refresh();
            }
        }
    }
    return super::eventFilter(obj, event);
}

toSessionDisconnect::toSessionDisconnect(QAbstractItemView *sessionView, int sidColumn, int serialColumn, int instanceColumn, QWidget *parent, const char *name)
    : QDialog(parent)
    , SessionView(sessionView)
    , SidColumn(sidColumn)
    , SerialColumn(serialColumn)
    , InstanceColumn(instanceColumn)
{
    Q_UNUSED(name);
    setupUi(this);
    setWindowTitle(tr("Disconnect sessions"));
    // TOra's own question: the user's to answer, never an agent's
    setProperty("assistantGate", true);
    progressBar->setHidden(true);

    int killMode = toConfigurationNewSingle::Instance().option(Session::KillSessionModeInt).toInt();
    DisconnectRdio->setChecked(killMode==Session::Disconnect);
    KillRdio->setChecked(killMode==Session::Kill);
    KImmediateRdio->setChecked(killMode==Session::KillImmediate);

    switch(killMode)
    {
    case Session::Disconnect:
        slotKillDisconnect();
        break;
    case Session::Kill:
        slotKill();
        break;
    case Session::KillImmediate:
        slotKillImmediate();
        break;
    }

    connect(DisconnectBtn, &QAbstractButton::clicked, this, &toSessionDisconnect::slotExecuteAll);
    connect(CopyBtn, &QAbstractButton::clicked, this, &toSessionDisconnect::slotCopy);
    connect(CancelBtn, &QAbstractButton::clicked, this, &QDialog::reject);

    connect(DisconnectRdio, &QAbstractButton::pressed, this, &toSessionDisconnect::slotKillDisconnect);
    connect(KillRdio, &QAbstractButton::pressed, this, &toSessionDisconnect::slotKill);
    connect(KImmediateRdio, &QAbstractButton::pressed, this, &toSessionDisconnect::slotKillImmediate);
}

void toSessionDisconnect::showStatements(Session::KillSessionModeEnum mode, bool immediate)
{
    toConfigurationNewSingle::Instance().setOption(Session::KillSessionModeInt, (int)mode);

    QString sql;
    const QModelIndexList selected = SessionView->selectionModel()->selectedRows();
    for (const QModelIndex &item : selected)
    {
        if (!item.isValid())
            continue;

        QMap<QString,QString> params;
        params["SID"] = item.siblingAtColumn(SidColumn).data().toString();
        params["SERIAL"] = item.siblingAtColumn(SerialColumn).data().toString();
        if (InstanceColumn >= 0)
            params["INST_ID"] = item.siblingAtColumn(InstanceColumn).data().toString();
        params["IMMEDIAT"] = immediate ? "true" : "false";
        sql += toSession::sessionKillProcOracle(mode, params);
        sql += "\n";
    }
    SQLText->setText(sql);
}

void toSessionDisconnect::slotKillDisconnect()
{
    showStatements(Session::Disconnect, true);
}

void toSessionDisconnect::slotKill()
{
    showStatements(Session::Kill, false);
}

void toSessionDisconnect::slotKillImmediate()
{
    showStatements(Session::KillImmediate, true);
}

void toSessionDisconnect::slotCopy()
{
    this->setResult(Copy);
    SQLText->selectAll();
    SQLText->copy();
    close();
}

toSessionSetting::toSessionSetting(toTool *tool, QWidget* parent, const char* name)
    : QWidget(parent)
    , toSettingTab("TODO")
    , Tool(tool)
{
    setupUi(this);
    toSettingTab::loadSettings(this);

    connect(radioButtonKillProc, &QAbstractButton::toggled, this, &toSessionSetting::killProcToggled);
    connect(radioButtonKillProc, &QAbstractButton::toggled, this, &toSessionSetting::composeKillProc);
    connect(KillProcName, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcSID, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcSerial, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcInstance, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcImmediate, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcInstance, &QLineEdit::textChanged, this, &toSessionSetting::composeKillProc);
    connect(KillProcInstanceBool, &QCheckBox::toggled, this, &toSessionSetting::composeKillProc);
    connect(KillProcImmediateBool, &QCheckBox::toggled, this, &toSessionSetting::composeKillProc);

    toSettingTab::loadSettings(this);
    radioButtonAlter->setChecked(!toConfigurationNewSingle::Instance().option(Session::KillProcUseKillProcBool).toBool());
    radioButtonKillProc->setChecked(toConfigurationNewSingle::Instance().option(Session::KillProcUseKillProcBool).toBool());
}

void toSessionSetting::saveSetting(void)
{
    toSettingTab::saveSettings(this);
}

static toSQL SQLKillProcName(
    "toSession:QueryKillProcName",
    "select owner, object_name from all_procedures where object_name like 'KILL%' and rownum = 1",
    "Guess name of kill_session procedure",
    "0801",
    "Oracle"
);

static toSQL SQLKillProcArgs(
    "toSession:QueryKillProcArgs",
    "select ARGUMENT_NAME from ALL_ARGUMENTS where owner = :owner<char[32],in> and object_name = :name<char[32],in> order by position",
    "Guess parameter names of kill_session procedure",
    "0801",
    "Oracle"
);

void toSessionSetting::killProcToggled(bool toggled)
{
    KillProcInstance->setEnabled(toggled && KillProcInstanceBool->isChecked());
    KillProcImmediate->setEnabled(toggled && KillProcImmediateBool->isChecked());
    toConfigurationNewSingle::Instance().setOption(Session::KillProcUseKillProcBool, toggled);

    if (!toggled)
        return;
    try
    {
        // Check if connection exists
        toConnection &conn = toConnectionRegistrySing::Instance().currentConnection();
        if (conn.providerIs("Oracle"))
        {
            toConnectionSubLoan connSub(conn);
            QString owner, name;
            {
                toQuery queryKill(connSub, SQLKillProcName, toQueryParams());
                if (queryKill.eof())
                    return;
                owner = (QString)queryKill.readValue();
                name  = (QString)queryKill.readValue();
                KillProcName->setText(owner + '.' + name);
            }
            {
                toQuery queryKillArgs(connSub, SQLKillProcArgs, toQueryParams() << owner << name);
                if (!queryKillArgs.eof())
                    KillProcSID->setText((QString)queryKillArgs.readValue());
                if (!queryKillArgs.eof())
                    KillProcSerial->setText((QString)queryKillArgs.readValue());
                if (!queryKillArgs.eof())
                    KillProcImmediate->setText((QString)queryKillArgs.readValue());
                if (!queryKillArgs.eof())
                    KillProcInstance->setText((QString)queryKillArgs.readValue());
            }
        }
    }
	catch (QString const &s)
	{
		QString a = s;
		std::cout << qPrintable(a) << std::endl;
	}
    catch (...)
    {
    }

}

void toSessionSetting::composeKillProc()
{
    QString retval;
    if (radioButtonAlter->isChecked())
    {
        retval = toSession::ALTER;
    } else {
		retval = QString(toSession::KPROC)
			.replace("%KILL_PROC%", KillProcName->text())
			.replace("%SID%", QString("   %1 => :SID").arg(KillProcSID->text()))
			.replace("%SERIAL%", QString("   , %1 => :SERIAL").arg(KillProcSerial->text()));
		if (KillProcInstanceBool->isChecked())
		    retval = retval.replace("%INST_ID%", QString("   , %1 => :INST_ID\n").arg(KillProcInstance->text()));
		else
		    retval = retval.replace("%INST_ID%", QString(""));

		if (KillProcImmediateBool->isChecked())
		    retval = retval.replace("%IMMEDIAT%", QString("   , %1 => :IMMEDIAT\n").arg(KillProcImmediate->text()));
		else
		    retval = retval.replace("%IMMEDIAT%", QString(""));
    }
    SQLText->setText(retval);
};

void toSessionDisconnect::slotExecuteAll()
{
    toSyntaxAnalyzerNL analyzer(SQLText);
    toSyntaxAnalyzer::statementList stats = analyzer.getStatements(SQLText->text());

    QStringList problems;
    int currentStatement = 1;
    progressBar->setMaximum(1);
    progressBar->setMaximum(stats.size());
    progressBar->setVisible(true);

    toConnection &conn = toConnection::currentConnection(SessionView);

    for (toSyntaxAnalyzer::statement statement : std::as_const(stats))
    {
        progressBar->setValue(currentStatement);
        analyzer.sanitizeStatement(statement);
        SQLText->SendScintilla(QsciScintilla::SCI_SETSEL, statement.posFrom, statement.posTo);

        qApp->processEvents();

        try
        {
        	toConnectionSubLoan c(conn);
            toQuery query(c, statement.sql, toQueryParams());
        	query.eof();
        }
        catch (QString const& e)
        {
            problems << e;
        }
        currentStatement++;
    }
    // Run once: a second press ended sessions that were gone (ORA-00030).
    DisconnectBtn->setEnabled(false);
    CancelBtn->setText(tr("Close"));
    if (problems.isEmpty())
    {
        accept();
        return;
    }
    // Said here, over this window: the main window's message window came
    // up beside this one, which let nothing else be clicked, and TOra
    // looked frozen.
    if (isVisible())
        QMessageBox::warning(this, tr("Disconnect sessions"), problems.join("\n\n"));
    else
        Utils::toStatusMessage(problems.join("\n\n"), false, false);
}
