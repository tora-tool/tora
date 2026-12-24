// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The grammar's headers first: Qt's "emit" would spoil them
#include "debugger/todebugscope.h"

#include "debugger/todebugenginedbmsdebug.h"

#include "core/toconnection.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/toquery.h"
#include "core/tosql.h"
#include "debugger/todebugcall.h"
#include "debugger/todebugdbms.h"
#include "debugger/todebuglog.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDeadlineTimer>
#include <QtCore/QMutex>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/QWaitCondition>
#include <atomic>

using namespace toDebugDbms;

namespace
{
const QString Controller = QStringLiteral("dbms_debug controller");
const QString TargetThread = QStringLiteral("dbms_debug target");

// abort_on_timeout prevents an abandoned target from resuming unattended or
// holding locks indefinitely. This also limits time at a breakpoint. Explicit
// cancellation uses a break.
std::atomic<int> TargetTimeout{3600};
// How long one SYNCHRONIZE or CONTINUE of the controller waits
const int ControllerTimeout = 1;
// How long start() waits for the target session to be ready
const int ReadyMs = 60000;
// The most elements of a collection shown
const int MostElements = 500;
// The longest batch of names given to the value statement
const int BatchChars = 3800;

const QChar Field(31);
const QChar Record(30);

// ---- The target's statements ----

static toSQL SQLOptimize("toDebugDbms:Optimize",
                         "ALTER SESSION SET PLSQL_OPTIMIZE_LEVEL = 1",
                         "Debugger, DBMS_DEBUG: keep every line of the anonymous blocks the target runs");

static toSQL SQLInitialize("toDebugDbms:Initialize",
                           "DECLARE\n"
                           "  timeout BINARY_INTEGER;\n"
                           "BEGIN\n"
                           "  SYS.DBMS_OUTPUT.ENABLE(NULL);\n"
                           "  :id<char[200],out> := SYS.DBMS_DEBUG.INITIALIZE(NULL, 0);\n"
                           "  timeout := SYS.DBMS_DEBUG.SET_TIMEOUT(:timeout<int,in>);\n"
                           "  SYS.DBMS_DEBUG.SET_TIMEOUT_BEHAVIOUR(SYS.DBMS_DEBUG.ABORT_ON_TIMEOUT);\n"
                           "END;",
                           "Debugger, DBMS_DEBUG: make the target session debuggable, end its run when no debugger has answered for the timeout, and give its id");

static toSQL SQLDebugOn("toDebugDbms:DebugOn",
                        "BEGIN\n"
                        "  SYS.DBMS_DEBUG.DEBUG_ON;\n"
                        "END;",
                        "Debugger, DBMS_DEBUG: debug the next call of the target session");

static toSQL SQLDebugOff("toDebugDbms:DebugOff",
                         "BEGIN\n"
                         "  SYS.DBMS_DEBUG.DEBUG_OFF;\n"
                         "END;",
                         "Debugger, DBMS_DEBUG: end debugging in the target session");

static toSQL SQLOutput("toDebugDbms:Output",
                       "WITH FUNCTION tora_lines RETURN SYS.ODCIVARCHAR2LIST IS\n"
                       "  line VARCHAR2(32767);\n"
                       "  status INTEGER;\n"
                       "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                       "BEGIN\n"
                       "  LOOP\n"
                       "    SYS.DBMS_OUTPUT.GET_LINE(line, status);\n"
                       "    EXIT WHEN status <> 0;\n"
                       "    result.EXTEND;\n"
                       "    result(result.COUNT) := SUBSTRB(line, 1, 4000);\n"
                       "  END LOOP;\n"
                       "  RETURN result;\n"
                       "END;\n"
                       "SELECT column_value FROM TABLE(tora_lines)",
                       "Debugger, DBMS_DEBUG: what the run wrote with DBMS_OUTPUT, a line a row");

static toSQL SQLTransaction("toDebugDbms:Transaction",
                            "SELECT SYS.DBMS_TRANSACTION.LOCAL_TRANSACTION_ID FROM sys.dual",
                            "Debugger, DBMS_DEBUG: whether the target session holds uncommitted changes");

// ---- The controller's statements ----

static toSQL SQLAttach("toDebugDbms:Attach",
                       "DECLARE\n"
                       "  timeout BINARY_INTEGER;\n"
                       "BEGIN\n"
                       "  SYS.DBMS_DEBUG.ATTACH_SESSION(:id<char[200],in>, 0);\n"
                       "  timeout := SYS.DBMS_DEBUG.SET_TIMEOUT(:timeout<int,in>);\n"
                       "END;",
                       "Debugger, DBMS_DEBUG: attach the controller to the target session");

static toSQL SQLDetach("toDebugDbms:Detach",
                       "BEGIN\n"
                       "  SYS.DBMS_DEBUG.DETACH_SESSION;\n"
                       "END;",
                       "Debugger, DBMS_DEBUG: detach the controller");

#define TORA_DEBUG_RUNTIME_OUT \
    "  :ret<int,out> := ret;\n" \
    "  :reason<int,out> := NVL(info.reason, 0);\n" \
    "  :line<int,out> := NVL(info.line#, 0);\n" \
    "  :terminated<int,out> := NVL(info.terminated, 0);\n" \
    "  :breakpoint<int,out> := NVL(info.breakpoint, 0);\n" \
    "  :depth<int,out> := NVL(info.stackdepth, 0);\n" \
    "  :owner<char[200],out> := info.program.owner;\n" \
    "  :name<char[200],out> := info.program.name;\n" \
    "  :unittype<int,out> := NVL(CASE WHEN info.program.namespace = SYS.DBMS_DEBUG.namespace_pkg_body AND info.program.libunittype = SYS.DBMS_DEBUG.LibunitType_package THEN SYS.DBMS_DEBUG.LibunitType_package_body ELSE info.program.libunittype END, -1);\n" \
    "  :oer<int,out> := NVL(info.oer, 0);\n" \
    "  :oertext<char[600],out> := CASE WHEN info.oer IS NOT NULL AND info.oer <> 0 THEN SUBSTR(SQLERRM(-ABS(info.oer)), 1, 600) END;\n" \
    "END;"

#define TORA_DEBUG_INFO_FLAGS \
    "SYS.DBMS_DEBUG.info_getStackDepth + SYS.DBMS_DEBUG.info_getBreakpoint + SYS.DBMS_DEBUG.info_getLineinfo + SYS.DBMS_DEBUG.info_getOerInfo"

static toSQL SQLSynchronize("toDebugDbms:Synchronize",
                            "DECLARE\n"
                            "  info SYS.DBMS_DEBUG.RUNTIME_INFO;\n"
                            "  ret BINARY_INTEGER;\n"
                            "BEGIN\n"
                            "  ret := SYS.DBMS_DEBUG.SYNCHRONIZE(info, " TORA_DEBUG_INFO_FLAGS ");\n"
                            TORA_DEBUG_RUNTIME_OUT,
                            "Debugger, DBMS_DEBUG: wait for the target's next event, must have the same binds");

static toSQL SQLContinue("toDebugDbms:Continue",
                         "DECLARE\n"
                         "  info SYS.DBMS_DEBUG.RUNTIME_INFO;\n"
                         "  ret BINARY_INTEGER;\n"
                         "BEGIN\n"
                         "  ret := SYS.DBMS_DEBUG.CONTINUE(info, :flags<int,in>, " TORA_DEBUG_INFO_FLAGS ");\n"
                         TORA_DEBUG_RUNTIME_OUT,
                         "Debugger, DBMS_DEBUG: let the target go on to its next event, must have the same binds");

static toSQL SQLSetBreakpoint("toDebugDbms:SetBreakpoint",
                              "DECLARE\n"
                              "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                              "  number_ BINARY_INTEGER;\n"
                              "  ret BINARY_INTEGER;\n"
                              "BEGIN\n"
                              "  program.namespace := :namespace<int,in>;\n"
                              "  program.owner := :owner<char[200],in>;\n"
                              "  program.name := :name<char[200],in>;\n"
                              "  program.dblink := NULL;\n"
                              "  program.entrypointname := NULL;\n"
                              "  ret := SYS.DBMS_DEBUG.SET_BREAKPOINT(program, :line<int,in>, number_, 0, 0);\n"
                              "  :ret<int,out> := ret;\n"
                              "  :number_<int,out> := NVL(number_, 0);\n"
                              "END;",
                              "Debugger, DBMS_DEBUG: set a breakpoint, must have the same binds");

static toSQL SQLSetOerBreakpoint("toDebugDbms:SetOerBreakpoint",
                                 "DECLARE\n"
                                 "  ret BINARY_INTEGER;\n"
                                 "BEGIN\n"
                                 "  ret := SYS.DBMS_DEBUG.SET_OER_BREAKPOINT(:oer<int,in>);\n"
                                 "  :ret<int,out> := ret;\n"
                                 "END;",
                                 "Debugger, DBMS_DEBUG: halt where an error is raised");

static toSQL SQLDeleteOerBreakpoint("toDebugDbms:DeleteOerBreakpoint",
                                    "DECLARE\n"
                                    "  ret BINARY_INTEGER;\n"
                                    "BEGIN\n"
                                    "  ret := SYS.DBMS_DEBUG.DELETE_OER_BREAKPOINT(:oer<int,in>);\n"
                                    "  :ret<int,out> := ret;\n"
                                    "END;",
                                    "Debugger, DBMS_DEBUG: no longer halt where an error is raised");

static toSQL SQLDeleteBreakpoint("toDebugDbms:DeleteBreakpoint",
                                 "DECLARE\n"
                                 "  ret BINARY_INTEGER;\n"
                                 "BEGIN\n"
                                 "  ret := SYS.DBMS_DEBUG.DELETE_BREAKPOINT(:number_<int,in>);\n"
                                 "  :ret<int,out> := ret;\n"
                                 "END;",
                                 "Debugger, DBMS_DEBUG: delete a breakpoint");

static toSQL SQLBacktrace("toDebugDbms:Backtrace",
                          "WITH FUNCTION tora_frames RETURN SYS.ODCIVARCHAR2LIST IS\n"
                          "  frames SYS.DBMS_DEBUG.BACKTRACE_TABLE;\n"
                          "  i BINARY_INTEGER;\n"
                          "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                          "BEGIN\n"
                          "  SYS.DBMS_DEBUG.PRINT_BACKTRACE(frames);\n"
                          "  i := frames.FIRST;\n"
                          "  WHILE i IS NOT NULL LOOP\n"
                          "    result.EXTEND;\n"
                          "    result(result.COUNT) := frames(i).owner || CHR(31) || frames(i).name || CHR(31)\n"
                          "      || CASE WHEN frames(i).namespace = SYS.DBMS_DEBUG.namespace_pkg_body\n"
                          "              AND frames(i).libunittype = SYS.DBMS_DEBUG.LibunitType_package\n"
                          "         THEN SYS.DBMS_DEBUG.LibunitType_package_body ELSE frames(i).libunittype END\n"
                          "      || CHR(31) || frames(i).line# || CHR(31) || frames(i).entrypointname;\n"
                          "    i := frames.NEXT(i);\n"
                          "  END LOOP;\n"
                          "  RETURN result;\n"
                          "END;\n"
                          "SELECT column_value FROM TABLE(tora_frames)",
                          "Debugger, DBMS_DEBUG: the target's stack, the outermost frame first, a frame a row");

// Each name gives a row: result, length of the whole value, the value (cut)
static toSQL SQLValues("toDebugDbms:Values",
                       "WITH FUNCTION tora_values(names VARCHAR2, frame NUMBER, namespace NUMBER, owner VARCHAR2, unit VARCHAR2)\n"
                       "  RETURN SYS.ODCIVARCHAR2LIST IS\n"
                       "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                       "  value VARCHAR2(32767);\n"
                       "  ret BINARY_INTEGER;\n"
                       "  from_ PLS_INTEGER := 1;\n"
                       "  to_ PLS_INTEGER;\n"
                       "  name VARCHAR2(4000);\n"
                       "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                       "BEGIN\n"
                       "  program.namespace := namespace;\n"
                       "  program.owner := owner;\n"
                       "  program.name := unit;\n"
                       "  program.dblink := NULL;\n"
                       "  program.entrypointname := NULL;\n"
                       "  WHILE from_ <= NVL(LENGTH(names), 0) LOOP\n"
                       "    to_ := INSTR(names, CHR(31), from_);\n"
                       "    IF to_ = 0 THEN\n"
                       "      to_ := LENGTH(names) + 1;\n"
                       "    END IF;\n"
                       "    name := SUBSTR(names, from_, to_ - from_);\n"
                       "    from_ := to_ + 1;\n"
                       "    value := NULL;\n"
                       "    IF unit IS NULL THEN\n"
                       "      ret := SYS.DBMS_DEBUG.GET_VALUE(name, frame, value, NULL);\n"
                       "    ELSE\n"
                       "      ret := SYS.DBMS_DEBUG.GET_VALUE(name, program, value, NULL);\n"
                       "    END IF;\n"
                       "    result.EXTEND;\n"
                       "    result(result.COUNT) := ret || CHR(31) || NVL(LENGTH(value), 0) || CHR(31) || SUBSTRB(value, 1, 3900);\n"
                       "  END LOOP;\n"
                       "  RETURN result;\n"
                       "END;\n"
                       "SELECT column_value\n"
                       "  FROM TABLE(tora_values(:names<char[4000]>, :frame<int>, :namespace<int>, :owner<char[200]>, :unit<char[200]>))",
                       "Debugger, DBMS_DEBUG: values of variables, a row each, must have the same binds");

// The same for one name as a block: some 19c releases end GET_VALUE called
// from a query with ORA-00600 [15216]
static toSQL SQLValueBlock("toDebugDbms:ValueBlock",
                           "DECLARE\n"
                           "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                           "  value VARCHAR2(32767);\n"
                           "  ret BINARY_INTEGER;\n"
                           "  name VARCHAR2(4000) := :name<char[4000],in>;\n"
                           "  frame BINARY_INTEGER := :frame<int,in>;\n"
                           "BEGIN\n"
                           "  program.namespace := :namespace<int,in>;\n"
                           "  program.owner := :owner<char[200],in>;\n"
                           "  program.name := :unit<char[200],in>;\n"
                           "  program.dblink := NULL;\n"
                           "  program.entrypointname := NULL;\n"
                           "  IF program.name IS NULL THEN\n"
                           "    ret := SYS.DBMS_DEBUG.GET_VALUE(name, frame, value, NULL);\n"
                           "  ELSE\n"
                           "    ret := SYS.DBMS_DEBUG.GET_VALUE(name, program, value, NULL);\n"
                           "  END IF;\n"
                           "  :ret<int,out> := ret;\n"
                           "  :length<int,out> := NVL(LENGTH(value), 0);\n"
                           "  :value<char[4000],out> := SUBSTRB(value, 1, 3900);\n"
                           "END;",
                           "Debugger, DBMS_DEBUG: value of one variable, must have the same binds");

// First row: result and count; then the indexes
static toSQL SQLIndexes("toDebugDbms:Indexes",
                        "WITH FUNCTION tora_indexes(name VARCHAR2, frame NUMBER, namespace NUMBER, owner VARCHAR2, unit VARCHAR2,\n"
                        "                           most NUMBER) RETURN SYS.ODCIVARCHAR2LIST IS\n"
                        "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                        "  entries SYS.DBMS_DEBUG.INDEX_TABLE;\n"
                        "  ret BINARY_INTEGER;\n"
                        "  i BINARY_INTEGER;\n"
                        "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                        "BEGIN\n"
                        "  program.namespace := namespace;\n"
                        "  program.owner := owner;\n"
                        "  program.name := unit;\n"
                        "  program.dblink := NULL;\n"
                        "  program.entrypointname := NULL;\n"
                        "  IF unit IS NULL THEN\n"
                        "    ret := SYS.DBMS_DEBUG.GET_INDEXES(name, frame, program, entries);\n"
                        "  ELSE\n"
                        "    ret := SYS.DBMS_DEBUG.GET_INDEXES(name, NULL, program, entries);\n"
                        "  END IF;\n"
                        "  result.EXTEND;\n"
                        "  result(1) := ret || CHR(31) || entries.COUNT;\n"
                        "  IF ret = SYS.DBMS_DEBUG.success THEN\n"
                        "    i := entries.FIRST;\n"
                        "    WHILE i IS NOT NULL AND result.COUNT <= most LOOP\n"
                        "      result.EXTEND;\n"
                        "      result(result.COUNT) := entries(i);\n"
                        "      i := entries.NEXT(i);\n"
                        "    END LOOP;\n"
                        "  END IF;\n"
                        "  RETURN result;\n"
                        "END;\n"
                        "SELECT column_value\n"
                        "  FROM TABLE(tora_indexes(:name<char[4000]>, :frame<int>, :namespace<int>, :owner<char[200]>, :unit<char[200]>,\n"
                        "                          :most<int>))",
                        "Debugger, DBMS_DEBUG: the indexes of a collection, must have the same binds");

// The same as a block, the rows joined by CHR(30), for servers that fail
// DBMS_DEBUG called from a query (see SQLValueBlock)
static toSQL SQLIndexesBlock("toDebugDbms:IndexesBlock",
                             "DECLARE\n"
                             "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                             "  entries SYS.DBMS_DEBUG.INDEX_TABLE;\n"
                             "  ret BINARY_INTEGER;\n"
                             "  i BINARY_INTEGER;\n"
                             "  n PLS_INTEGER := 0;\n"
                             "  name VARCHAR2(4000) := :name<char[4000],in>;\n"
                             "  frame BINARY_INTEGER := :frame<int,in>;\n"
                             "  result VARCHAR2(32767);\n"
                             "BEGIN\n"
                             "  program.namespace := :namespace<int,in>;\n"
                             "  program.owner := :owner<char[200],in>;\n"
                             "  program.name := :unit<char[200],in>;\n"
                             "  program.dblink := NULL;\n"
                             "  program.entrypointname := NULL;\n"
                             "  IF program.name IS NULL THEN\n"
                             "    ret := SYS.DBMS_DEBUG.GET_INDEXES(name, frame, program, entries);\n"
                             "  ELSE\n"
                             "    ret := SYS.DBMS_DEBUG.GET_INDEXES(name, NULL, program, entries);\n"
                             "  END IF;\n"
                             "  result := ret || CHR(31) || entries.COUNT;\n"
                             "  IF ret = SYS.DBMS_DEBUG.success THEN\n"
                             "    i := entries.FIRST;\n"
                             "    WHILE i IS NOT NULL AND n < :most<int,in> AND LENGTH(result) < 31000 LOOP\n"
                             "      result := result || CHR(30) || entries(i);\n"
                             "      n := n + 1;\n"
                             "      i := entries.NEXT(i);\n"
                             "    END LOOP;\n"
                             "  END IF;\n"
                             "  :rows<char[32000],out> := result;\n"
                             "END;",
                             "Debugger, DBMS_DEBUG: the indexes of a collection, must have the same binds");

static toSQL SQLSetValue("toDebugDbms:SetValue",
                         "DECLARE\n"
                         "  program SYS.DBMS_DEBUG.PROGRAM_INFO;\n"
                         "  frame BINARY_INTEGER := :frame<int,in>;\n"
                         "  assignment VARCHAR2(4000) := :assignment<char[4000],in>;\n"
                         "  ret BINARY_INTEGER;\n"
                         "BEGIN\n"
                         "  program.namespace := :namespace<int,in>;\n"
                         "  program.owner := :owner<char[200],in>;\n"
                         "  program.name := :unit<char[200],in>;\n"
                         "  program.dblink := NULL;\n"
                         "  program.entrypointname := NULL;\n"
                         "  IF program.name IS NULL THEN\n"
                         "    ret := SYS.DBMS_DEBUG.SET_VALUE(frame, assignment);\n"
                         "  ELSE\n"
                         "    ret := SYS.DBMS_DEBUG.SET_VALUE(program, assignment);\n"
                         "  END IF;\n"
                         "  :ret<int,out> := ret;\n"
                         "END;",
                         "Debugger, DBMS_DEBUG: change a variable, must have the same binds");

static toSQL SQLSource("toDebugDbms:Source",
                       "SELECT text FROM sys.all_source\n"
                       " WHERE owner = :owner<char[200]> AND name = :name<char[200]> AND type = :type<char[40]>\n"
                       " ORDER BY line",
                       "Debugger, DBMS_DEBUG: the source of a unit, for the names declared in it");

// Run in the halted target by DBMS_DEBUG.EXECUTE (frame -1: its own
// context): what it wrote with DBMS_OUTPUT so far. A row each; a first
// character 31 marks an error of EXECUTE itself.
static toSQL SQLHaltOutput("toDebugDbms:HaltOutput",
                           "WITH FUNCTION tora_output RETURN SYS.ODCIVARCHAR2LIST IS\n"
                           "  lines SYS.DBMS_DEBUG_VC2COLL := SYS.DBMS_DEBUG_VC2COLL();\n"
                           "  problem VARCHAR2(4000);\n"
                           "  result SYS.ODCIVARCHAR2LIST := SYS.ODCIVARCHAR2LIST();\n"
                           "BEGIN\n"
                           "  SYS.DBMS_DEBUG.EXECUTE(\n"
                           "    'DECLARE line VARCHAR2(32767); status INTEGER; '\n"
                           "    || 'lines SYS.DBMS_DEBUG_VC2COLL := SYS.DBMS_DEBUG_VC2COLL(); '\n"
                           "    || 'BEGIN LOOP SYS.DBMS_OUTPUT.GET_LINE(line, status); '\n"
                           "    || 'EXIT WHEN status <> 0 OR lines.COUNT >= 1000; '\n"
                           "    || 'lines.EXTEND; lines(lines.COUNT) := SUBSTRB(line, 1, 1000); END LOOP; '\n"
                           "    || ':1 := lines; END;',\n"
                           "    -1, 1, lines, problem);\n"
                           "  IF problem IS NOT NULL THEN\n"
                           "    result.EXTEND;\n"
                           "    result(1) := CHR(31) || SUBSTRB(problem, 1, 3990);\n"
                           "    RETURN result;\n"
                           "  END IF;\n"
                           "  FOR i IN 1 .. lines.COUNT LOOP\n"
                           "    result.EXTEND;\n"
                           "    result(result.COUNT) := lines(i);\n"
                           "  END LOOP;\n"
                           "  RETURN result;\n"
                           "END;\n"
                           "SELECT column_value FROM TABLE(tora_output)",
                           "Debugger, DBMS_DEBUG: what the halted target wrote with DBMS_OUTPUT");

static toSQL SQLColumns("toDebugDbms:Columns",
                        "SELECT column_name, data_type FROM sys.all_tab_columns\n"
                        " WHERE owner = NVL(:owner<char[200]>, USER) AND table_name = :name<char[200]>\n"
                        " ORDER BY column_id",
                        "Debugger, DBMS_DEBUG: the fields of a %ROWTYPE record");

QString text(const toQValue &value)
{
    return value.isNull() ? QString() : value.displayData();
}

void execute(toConnectionSubLoan &loan, const toSQL &sql, const toQueryParams &params = toQueryParams())
{
    toQuery query(loan, sql, params);
    query.eof();
}

void execute(toConnectionSubLoan &loan, const QString &sql)
{
    toQuery query(loan, sql, toQueryParams());
    query.eof();
}

/** Rows of a one-column query */
QStringList rows(toConnectionSubLoan &loan, const toSQL &sql, const toQueryParams &params = toQueryParams())
{
    QStringList result;
    toQuery query(loan, sql, params);
    while (!query.eof())
        result.append(text(query.readValue()));
    return result;
}

/** What to do about an error of the target before the call ran */
QString hintFor(const QString &error)
{
    if (error.contains(QLatin1String("ORA-01031")))
        return toDebugEngineDbmsDebug::tr("The login needs the privilege DEBUG CONNECT SESSION. A DBA gives it with: GRANT DEBUG CONNECT SESSION TO <user>");
    if (error.contains(QLatin1String("DBMS_DEBUG")) && (error.contains(QLatin1String("PLS-00201")) || error.contains(QLatin1String("ORA-06550"))))
        return toDebugEngineDbmsDebug::tr("SYS.DBMS_DEBUG cannot be used by this login.");
    return QString();
}
}

struct toDebugEngineDbmsDebug::Target
{
    enum Phase
    {
        Idle,
        Preparing,
        Ready,     // initialized: waits for the controller to attach
        Running,   // in the user's call
        Closing,   // after it: DEBUG_OFF, output
        Done
    };

    explicit Target(toConnection &to)
        : connection(&to)
        , use(toConnectionUse::ifOpen(to))
    {
    }
    ~Target()
    {
        // A session that has been debugged is closed, not given to anybody else
        if (loan)
            (*loan)->setBroken();
    }

    QMutex lock;
    QWaitCondition wake;
    toConnection *connection;
    // Taken where the engine is made, on the interface thread: the engine's
    // thread and the target's borrow later.
    toConnectionUse use;
    toDebugEngineDbmsDebug *engine = nullptr;  // null: nobody is to be told anything any more

    std::unique_ptr<toConnectionSubLoan> loan;  // used by the target thread only while a run lasts
    toConnectionSub *sub = nullptr;             // the same, for the break from any thread
    bool initialized = false;
    QString debugId;

    quint64 run = 0;
    Phase phase = Idle;
    bool go = false;        // the controller is attached: the call may run
    bool halted = false;    // waits at a line for the debugger: Stop is ABORT_EXECUTION, not the break
    bool stopped = false;   // the run is to end
    QString failure;        // the controller failed: the run ends as EngineLost with it
    QString failureHint;

    void breakTarget()  // with the lock held
    {
        // A break given to a halted target ends its call, and the abort the
        // controller sends then waits for the next run and aborts that
        // (measured on 26ai)
        if (sub && phase != Idle && phase != Done && !halted)
        {
            try
            {
                sub->cancel();
            }
            catch (...)
            {
            }
        }
    }
};

void toDebugEngineDbmsDebug::runTarget(const std::shared_ptr<Target> &target, const toDebugCall &call)
{
    QString setupError;
    QString callError;
    QStringList lines;
    bool uncommitted = false;
    bool ran = false;
    QList<toDebugResult> results;
    try
    {
        if (!target->loan)
        {
            TODEBUGLOG(TargetThread, QStringLiteral("takes a session"));
            auto loan = std::make_unique<toConnectionSubLoan>(*target->connection);
            QMutexLocker locker(&target->lock);
            target->sub = *loan;
            target->loan = std::move(loan);
        }
        toConnectionSubLoan &loan = *target->loan;
        // The run's schema (the SQL Editor's): switched, or put back on the
        // login's, by the next statement, which comes before the debugging starts
        loan.Schema = call.schema;
        loan.SchemaInitialized = !call.schema.isEmpty() && loan->schema() == call.schema;
        if (!target->initialized)
        {
            TODEBUGLOG(TargetThread, QStringLiteral("-> initialize"));
            execute(loan, SQLOptimize);
            toQuery query(loan, SQLInitialize, toQueryParams() << toQValue(TargetTimeout.load()));
            const QString id = text(query.readValue());
            TODEBUGLOG(TargetThread, QStringLiteral("<- debug id %1").arg(id));
            QMutexLocker locker(&target->lock);
            target->debugId = id;
            target->initialized = true;
        }
        {
            QMutexLocker locker(&target->lock);
            target->phase = Target::Ready;
            target->wake.wakeAll();
            while (!target->go && !target->stopped && target->failure.isEmpty())
                target->wake.wait(&target->lock);
        }
        if (!target->go)
            TODEBUGLOG(TargetThread, QStringLiteral("the call is not run"));
        else
            ran = callTarget(*target, call, &callError, &lines, &uncommitted, &results);
    }
    catch (const QString &error)
    {
        setupError = error.isEmpty() ? QStringLiteral("error") : error;
        TODEBUGLOG(TargetThread, QStringLiteral("<- failed: %1").arg(toDebugLog::cut(setupError)));
    }
    QMutexLocker locker(&target->lock);
    toDebugOutcome outcome;
    outcome.uncommitted = uncommitted;
    bool discard = false;
    if (!target->failure.isEmpty())
    {
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = target->failure;
        outcome.hint = target->failureHint;
        discard = true;
    }
    else if (!setupError.isEmpty())
    {
        if (target->stopped)
            outcome.kind = toDebugOutcome::Stopped;
        else
        {
            outcome.kind = toDebugOutcome::EngineLost;
            outcome.error = setupError;
            outcome.hint = hintFor(setupError);
        }
        discard = true;
    }
    else if (!callError.isEmpty())
    {
        // ORA-06543: aborted by a debugger (ABORT_EXECUTION), ours or not
        if (target->stopped || callError.contains(QLatin1String("ORA-01013")) || callError.contains(QLatin1String("ORA-06543")))
            outcome.kind = toDebugOutcome::Stopped;
        else
        {
            outcome.kind = toDebugOutcome::Failed;
            outcome.error = runError(callError);
            const Place place = raisedAt(callError);
            outcome.unit = place.unit;
            outcome.line = place.line;
        }
    }
    else if (!ran)
        outcome.kind = toDebugOutcome::Stopped;
    else
        outcome.results = results;
    if (discard && target->loan)
    {
        // Its state is not known: never used again
        (*target->loan)->setBroken();
        target->sub = nullptr;
        target->initialized = false;
        target->loan.reset();
    }
    target->phase = Target::Done;
    target->wake.wakeAll();
    TODEBUGLOG(TargetThread, QStringLiteral("run over, outcome %1").arg(int(outcome.kind)));
    if (!target->engine)
        return;
    QMetaObject::invokeMethod(
        target->engine,
        [to = target->engine, of = target->run, outcome, lines]() {
            if (to->run() == of)
                to->finishRun(outcome, lines);
        },
        Qt::QueuedConnection);
}

bool toDebugEngineDbmsDebug::callTarget(Target &target, const toDebugCall &call, QString *callError, QStringList *lines, bool *uncommitted, QList<toDebugResult> *results)
{
    toConnectionSubLoan &loan = *target.loan;
    TODEBUGLOG(TargetThread, QStringLiteral("-> debug on"));
    execute(loan, SQLDebugOn);
    {
        QMutexLocker locker(&target.lock);
        target.phase = Target::Running;
    }
    TODEBUGLOG(TargetThread, QStringLiteral("-> the call"));
    try
    {
        // The values of the binds that are read, in the order written; then
        // those given back, in the same order
        const QList<toDebugBindRef> binds = toDebugBinds(call.text);
        toQueryParams params;
        for (const toDebugBindRef &bind : binds)
        {
            if (!bind.in)
                continue;
            const QString value = call.values.value(bind.name);
            params << (value.isNull() ? toQValue() : toQValue(value));
        }
        toQuery query(loan, call.text, params);
        for (const toDebugBindRef &bind : binds)
        {
            if (!bind.out)
                continue;
            const toQValue value = query.readValue();
            toDebugResult result;
            result.name = bind.name;
            result.isNull = value.isNull();
            result.text = text(value);
            results->append(result);
        }
        if (results->isEmpty())
            query.eof();
        TODEBUGLOG(TargetThread, QStringLiteral("<- the call returned, %1 value(s)").arg(results->size()));
    }
    catch (const QString &error)
    {
        *callError = error.isEmpty() ? QStringLiteral("error") : error;
        TODEBUGLOG(TargetThread, QStringLiteral("<- the call failed: %1").arg(toDebugLog::cut(*callError)));
    }
    bool lost = false;
    {
        QMutexLocker locker(&target.lock);
        target.phase = Target::Closing;
        lost = !target.failure.isEmpty();
    }
    // With the controller gone DEBUG_OFF, debugged itself, would wait for it
    if (lost)
        return true;
    try
    {
        TODEBUGLOG(TargetThread, QStringLiteral("-> debug off"));
        execute(loan, SQLDebugOff);
    }
    catch (const QString &error)
    {
        TODEBUGLOG(TargetThread, QStringLiteral("<- debug off failed: %1").arg(toDebugLog::cut(error)));
    }
    *lines = rows(loan, SQLOutput);
    const QStringList transaction = rows(loan, SQLTransaction);
    *uncommitted = !transaction.isEmpty() && !transaction.first().isEmpty();
    TODEBUGLOG(TargetThread, QStringLiteral("<- %1 line(s) of output, %2").arg(lines->size()).arg(*uncommitted ? QStringLiteral("uncommitted changes") : QStringLiteral("no open transaction")));
    return true;
}

// ---- The engine, in the controller thread ----

toDebugEngineDbmsDebug::toDebugEngineDbmsDebug(toConnection &connection)
    : m_connection(connection)
    , m_target(std::make_shared<Target>(connection))
{
    m_target->engine = this;
}

void toDebugEngineDbmsDebug::setTargetTimeoutForTests(int seconds)
{
    TargetTimeout = seconds;
}

toDebugEngineDbmsDebug::~toDebugEngineDbmsDebug()
{
    // A target thread that is still there must not call into this object
    QMutexLocker locker(&m_target->lock);
    m_target->engine = nullptr;
    m_target->stopped = true;
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

QString toDebugEngineDbmsDebug::name() const
{
    return QStringLiteral("DBMS_DEBUG");
}

void toDebugEngineDbmsDebug::start(const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints)
{
    TODEBUGLOG(Controller, QStringLiteral("-> start run %1, %2 breakpoint(s)").arg(run()).arg(breakpoints.size()));
    m_call = call;
    m_active = m_reported = m_halted = m_armed = m_sqlSaid = m_offStarted = m_offDone = false;
    m_ignored = QSet<int>(call.ignoredErrors.cbegin(), call.ignoredErrors.cend());
    bool onErrors = false;
    for (const toDebugBreakpoint &breakpoint : breakpoints)
        onErrors = onErrors || (breakpoint.error > 0 && breakpoint.enabled);
    // Without the flag no exception event comes, a breakpoint on an error's neither (measured on 26ai)
    m_exceptionFlags = call.breakOnExceptions || onErrors ? BreakException : 0;
    m_raised.clear();
    m_passed = 0;
    m_flags = Run | m_exceptionFlags;
    m_next = -1;
    m_breakpoints.clear();
    for (const toDebugBreakpoint &breakpoint : breakpoints)
        m_breakpoints.insert(breakpoint.id, breakpoint);
    m_oracle.clear();
    m_hits.clear();
    m_runTo = 0;
    m_frames.clear();
    m_scopes.clear();
    m_sources.clear();
    m_values.clear();

    if (m_thread && !m_thread->wait(2000))
    {
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = tr("The debugged session is still busy with the last run.");
        report(outcome, {});
        return;
    }
    delete m_thread;

    try
    {
        if (!m_controller)
        {
            TODEBUGLOG(Controller, QStringLiteral("takes a session"));
            m_controller = std::make_unique<toConnectionSubLoan>(m_connection);
            m_attachedTo.clear();
        }
    }
    catch (const QString &error)
    {
        TODEBUGLOG(Controller, QStringLiteral("<- no session: %1").arg(toDebugLog::cut(error)));
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = error;
        report(outcome, {});
        return;
    }

    {
        QMutexLocker locker(&m_target->lock);
        m_target->run = run();
        m_target->phase = Target::Preparing;
        m_target->go = false;
        m_target->halted = false;
        m_target->stopped = stopRequested();
        m_target->failure.clear();
        m_target->failureHint.clear();
    }
    m_thread = QThread::create([target = m_target, call]() { runTarget(target, call); });
    m_thread->start();

    // The target says when it is initialized; Stop may come meanwhile
    QString id;
    {
        QMutexLocker locker(&m_target->lock);
        QDeadlineTimer deadline(ReadyMs);
        while (m_target->phase == Target::Preparing && !m_target->stopped && !deadline.hasExpired())
            m_target->wake.wait(&m_target->lock, QDeadlineTimer(std::min<qint64>(200, deadline.remainingTime())));
        if (m_target->phase == Target::Done || m_target->stopped)
        {
            // It reports itself
            m_target->wake.wakeAll();
            return;
        }
        if (m_target->phase == Target::Preparing)
        {
            m_target->failure = tr("The debugged session did not start in %1 seconds.").arg(ReadyMs / 1000);
            m_target->breakTarget();
            m_target->wake.wakeAll();
            return;
        }
        id = m_target->debugId;
    }

    if (m_attachedTo != id)
    {
        try
        {
            TODEBUGLOG(Controller, QStringLiteral("-> attach to %1").arg(id));
            execute(*m_controller, SQLAttach, toQueryParams() << toQValue(id) << toQValue(ControllerTimeout));
            m_attachedTo = id;
        }
        catch (const QString &error)
        {
            controllerLost(error);
            return;
        }
    }

    {
        QMutexLocker locker(&m_target->lock);
        m_target->go = true;
        m_target->wake.wakeAll();
    }
    m_active = true;
    m_since.start();
    TODEBUGLOG(Controller, QStringLiteral("<- started"));
    emit started(run());
    schedulePoll();
}

void toDebugEngineDbmsDebug::interruptTarget()
{
    // Any thread
    QMutexLocker locker(&m_target->lock);
    m_target->stopped = true;
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

void toDebugEngineDbmsDebug::abandonTarget()
{
    // Any thread
    QMutexLocker locker(&m_target->lock);
    m_target->engine = nullptr;
    m_target->stopped = true;
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

void toDebugEngineDbmsDebug::report(const toDebugOutcome &outcome, const QStringList &lines)
{
    if (m_reported)
        return;
    m_reported = true;
    m_active = m_halted = false;
    m_frames.clear();
    m_scopes.clear();
    m_values.clear();
    TODEBUGLOG(Controller, QStringLiteral("<- finished, outcome %1%2").arg(int(outcome.kind)).arg(outcome.error.isEmpty() ? QString() : QStringLiteral(": ") + toDebugLog::cut(outcome.error)));
    if (!lines.isEmpty())
        emit output(run(), lines);
    emit finished(run(), outcome);
}

void toDebugEngineDbmsDebug::finishRun(const toDebugOutcome &outcome, const QStringList &lines)
{
    // The target's end, posted from its thread
    if (m_runTo && m_controller)
        removeBreakpoint(m_runTo);
    m_runTo = 0;
    if (m_passed)
        TODEBUGLOG(Controller, QStringLiteral("%1 exception(s) went on without a halt").arg(m_passed));
    m_raised.clear();
    report(outcome, lines);
}

void toDebugEngineDbmsDebug::dropController()
{
    if (m_controller)
    {
        (*m_controller)->setBroken();
        m_controller.reset();
    }
    m_attachedTo.clear();
}

void toDebugEngineDbmsDebug::controllerLost(const QString &error)
{
    // The target may be waiting for the debugger: the break ends its call
    TODEBUGLOG(Controller, QStringLiteral("<- the controller's session failed: %1").arg(toDebugLog::cut(error)));
    dropController();
    m_active = m_halted = false;
    QMutexLocker locker(&m_target->lock);
    m_target->failure = tr("The debugger's own session failed: %1").arg(firstMessage(error));
    m_target->failureHint = tr("Start the run again; a new session is opened for it.");
    m_target->halted = false;  // nobody can send it the abort now
    m_target->breakTarget();
    m_target->wake.wakeAll();
}

void toDebugEngineDbmsDebug::schedulePoll(int ms)
{
    // Through the event loop, so that stop() and shutdown() are taken between two waits
    QTimer::singleShot(ms, this, &toDebugEngineDbmsDebug::poll);
}

toDebugEngineDbmsDebug::Info toDebugEngineDbmsDebug::runtime(int flags)
{
    Info info;
    toQueryParams params;
    if (flags >= 0)
        params << toQValue(flags);
    toQuery query(*m_controller, flags >= 0 ? SQLContinue : SQLSynchronize, params);
    info.result = query.readValue().toInt();
    info.reason = query.readValue().toInt();
    info.line = query.readValue().toInt();
    info.terminated = query.readValue().toInt() != 0;
    info.breakpoint = query.readValue().toInt();
    info.depth = query.readValue().toInt();
    info.unit.owner = text(query.readValue());
    info.unit.name = text(query.readValue());
    info.unit.type = unitType(query.readValue().toInt());
    info.oer = query.readValue().toInt();
    info.oerText = text(query.readValue());
    return info;
}

void toDebugEngineDbmsDebug::poll()
{
    if (!m_active || m_halted)
        return;
    {
        QMutexLocker locker(&m_target->lock);
        if (m_target->phase == Target::Done)
        {
            // finishRun() is on its way
            m_active = false;
            return;
        }
    }
    if (m_offDone && m_next < 0)
    {
        // Only the end of the target thread is left to see
        QMutexLocker locker(&m_target->lock);
        if (m_target->phase != Target::Done)
            m_target->wake.wait(&m_target->lock, 100);
        if (m_target->phase == Target::Done)
        {
            m_active = false;
            return;
        }
        locker.unlock();
        schedulePoll();
        return;
    }
    const int flags = m_next;
    m_next = -1;
    if (flags >= 0)
    {
        QMutexLocker locker(&m_target->lock);
        m_target->halted = false;
    }
    Info info;
    try
    {
        if (flags >= 0)
            TODEBUGLOG(Controller, QStringLiteral("-> continue, flags %1").arg(flags));
        info = runtime(flags);
    }
    catch (const QString &error)
    {
        controllerLost(error);
        return;
    }
    if (info.result == ErrorTimeout)
    {
        bool running = false;
        {
            QMutexLocker locker(&m_target->lock);
            running = m_target->phase == Target::Running;
        }
        if (running && !m_sqlSaid && m_since.elapsed() >= 2000)
        {
            m_sqlSaid = true;
            TODEBUGLOG(Controller, QStringLiteral("<- the target has not reached a line for 2 s: running SQL"));
            emit runningSql(run(), QString());
        }
        schedulePoll();
        return;
    }
    if (info.result != Success)
    {
        // Not in a debugged call (before DEBUG_ON takes, after DEBUG_OFF): wait a little
        TODEBUGLOG(Controller, QStringLiteral("<- %1").arg(resultName(info.result)));
        if (flags >= 0)
            m_next = flags;
        schedulePoll(200);
        return;
    }
    handle(info);
}

void toDebugEngineDbmsDebug::handle(const Info &info)
{
    Target::Phase phase;
    {
        QMutexLocker locker(&m_target->lock);
        phase = m_target->phase;
    }
    const Event event = classify(info.reason, info.terminated);
    TODEBUGLOG(Controller, QStringLiteral("<- %1 at %2 %3:%4, depth %5%6").arg(reasonName(info.reason), info.unit.type, info.unit.text()).arg(info.line).arg(info.depth)
                               .arg(info.oer ? QStringLiteral(", oer %1: %2").arg(info.oer).arg(toDebugLog::cut(info.oerText)) : QString()));

    // No event: the target is between two programs (the call has returned,
    // the next block has not begun). CONTINUE would answer the same at once:
    // wait for the next one instead.
    if (info.reason == ReasonNone)
    {
        m_next = -1;
        schedulePoll();
        return;
    }

    // After the call the target runs DEBUG_OFF, which is debugged too: once
    // that has ended nothing more will be, and the controller need not wait
    // in SYNCHRONIZE (a second) to see the run end
    if (phase == Target::Closing && info.reason == ReasonInterpreterStarting)
        m_offStarted = true;
    else if (phase == Target::Closing && m_offStarted && (info.reason == ReasonKnlExit || info.reason == ReasonExit))
        m_offDone = true;

    // DEBUG_OFF is debugged too, and the end of the call is no place to stop
    if (phase != Target::Running || event == Event::Ending)
    {
        m_next = Run;
        schedulePoll();
        return;
    }
    if (!m_armed)
    {
        m_armed = true;
        armBreakpoints();
    }
    if (stopRequested())
    {
        m_next = AbortExecution;
        schedulePoll();
        return;
    }
    if (event == Event::GoOn)
    {
        m_next = m_flags;
        schedulePoll();
        return;
    }
    // On 26ai, step into skips the routine entry to reach its first line. Step
    // out already lands on the caller's next line.
    // BREAK_NEXT_LINE and BREAK_ANY_RETURN can stop in deeper frames. For
    // over/out, wait for returns until the desired frame or a breakpoint.
    // Report the exception handler without stopping twice.
    if (info.reason == ReasonHandler)
    {
        if (!m_raised.isEmpty())
        {
            TODEBUGLOG(Controller, QStringLiteral("<- %1 handled at %2:%3").arg(m_raised, info.unit.text()).arg(info.line));
            emit handled(run(), m_raised, info.unit, info.line);
            m_raised.clear();
            m_flags &= ~BreakHandler;
        }
        m_next = m_flags;
        schedulePoll();
        return;
    }
    const int way = m_flags & ~(BreakException | BreakHandler);
    const bool deeper = (way == StepOverFlags && info.depth > m_stepDepth) || (way == StepOutFlags && info.depth >= m_stepDepth);
    if (deeper && info.reason != ReasonBreakpoint)
    {
        m_next = BreakAnyReturn;
        schedulePoll();
        return;
    }
    // An exception halts on the line that raises it (Toad's "break on
    // exception"), while its values are there; not one in TOra's own block
    // around the call, nor the cancel of a Stop
    int onError = 0;  // the breakpoint on this error, if any
    if (info.reason == ReasonException)
    {
        for (const toDebugBreakpoint &breakpoint : std::as_const(m_breakpoints))
            if (breakpoint.error > 0 && breakpoint.error == info.oer && breakpoint.enabled && m_oracle.contains(breakpoint.id))
                onError = breakpoint.id;
        const bool ours = info.unit.name.isEmpty() || info.oer == 1013;
        if (ours || (!onError && (!m_call.breakOnExceptions || m_ignored.contains(info.oer))))
        {
            if (!ours)
                ++m_passed;
            m_next = m_flags;
            schedulePoll();
            return;
        }
    }
    if (info.reason == ReasonEnter)
    {
        m_next = m_flags | BreakNextLine;
        schedulePoll();
        return;
    }

    toDebugStop stop;
    stop.reason = stopReason(info.reason);
    stop.unit = info.unit;
    stop.line = info.line;
    stop.frames = info.depth;
    if (info.reason == ReasonException)
    {
        stop.exception = info.oerText.isEmpty() ? QStringLiteral("ORA-%1").arg(info.oer, 5, 10, QLatin1Char('0')) : info.oerText;
        stop.breakpoint = onError;
        m_raised = stop.exception.section(QLatin1Char(':'), 0, 0);
    }
    if (info.reason == ReasonBreakpoint)
    {
        if (m_runTo && info.breakpoint == m_runTo)
            stop.reason = toDebugStop::Step;
        else
        {
            const int id = m_oracle.key(info.breakpoint, 0);
            if (id)
            {
                // The database names one breakpoint for a stop: every one of
                // ours placed on that line counts the hit, and the run halts
                // when any of them is due
                const toDebugBreakpoint hit = m_breakpoints[id];
                int due = 0;
                for (auto each = m_breakpoints.cbegin(); each != m_breakpoints.cend(); ++each)
                {
                    const toDebugBreakpoint &breakpoint = each.value();
                    if (breakpoint.id != id && !(m_oracle.contains(breakpoint.id) && breakpoint.error <= 0 && breakpoint.unit == hit.unit && breakpoint.line == hit.line))
                        continue;
                    const int count = ++m_hits[breakpoint.id];
                    if (!due && (breakpoint.hitCount <= 0 || count == breakpoint.hitCount))
                        due = breakpoint.id;
                }
                if (!due)
                {
                    TODEBUGLOG(Controller, QStringLiteral("breakpoint %1 passed, %2 of %3").arg(id).arg(m_hits[id]).arg(hit.hitCount));
                    m_next = m_flags;
                    schedulePoll();
                    return;
                }
                stop.breakpoint = due;
            }
        }
    }
    if (m_runTo)
    {
        removeBreakpoint(m_runTo);
        m_runTo = 0;
    }
    m_halted = true;
    m_haltDepth = info.depth;
    m_frames.clear();
    m_scopes.clear();
    m_values.clear();
    // SYNCHRONIZE and CONTINUE give no unit type (measured on 26ai): the
    // stack has it, and a package's body apart from its specification
    QString why;
    if (readStack(&why) && m_frames.first().unit.owner == stop.unit.owner && m_frames.first().unit.name == stop.unit.name)
        stop.unit = m_frames.first().unit;
    else if (!why.isEmpty())
        TODEBUGLOG(Controller, QStringLiteral("stack not read: %1").arg(why));
    {
        QMutexLocker locker(&m_target->lock);
        m_target->halted = true;
    }
    // What it wrote so far, before the halt is shown (Toad shows output as it comes)
    try
    {
        QStringList lines = rows(*m_controller, SQLHaltOutput);
        if (!lines.isEmpty() && lines.first().startsWith(Field))
        {
            TODEBUGLOG(Controller, QStringLiteral("output not read: %1").arg(toDebugLog::cut(lines.first().mid(1))));
            lines.clear();
        }
        if (!lines.isEmpty())
            emit output(run(), lines);
    }
    catch (const QString &error)
    {
        TODEBUGLOG(Controller, QStringLiteral("output not read: %1").arg(toDebugLog::cut(error)));
    }
    TODEBUGLOG(Controller, QStringLiteral("<- halted at %1 %2:%3, reason %4").arg(stop.unit.type, stop.unit.text()).arg(stop.line).arg(int(stop.reason)));
    emit stopped(run(), stop);
}

void toDebugEngineDbmsDebug::go(int flags, const QString &request)
{
    TODEBUGLOG(Controller, QStringLiteral("-> %1").arg(request));
    if (!m_halted)
    {
        TODEBUGLOG(Controller, QStringLiteral("<- %1 failed: the target is not halted").arg(request));
        emit requestFailed(run(), request, tr("The debugged code is not halted."));
        return;
    }
    m_halted = false;
    m_frames.clear();
    m_scopes.clear();
    m_values.clear();
    // Every way on halts where an exception is raised (when asked for); after
    // a halt for one, also where a handler takes it
    flags |= m_exceptionFlags;
    if (!m_raised.isEmpty())
        flags |= BreakHandler;
    m_flags = flags;
    m_next = flags;
    m_stepDepth = m_haltDepth;
    m_sqlSaid = false;
    m_since.restart();
    schedulePoll();
}

void toDebugEngineDbmsDebug::resume()
{
    go(Run, QStringLiteral("resume"));
}

void toDebugEngineDbmsDebug::stepInto()
{
    go(StepIntoFlags, QStringLiteral("step into"));
}

void toDebugEngineDbmsDebug::stepOver()
{
    go(StepOverFlags, QStringLiteral("step over"));
}

void toDebugEngineDbmsDebug::stepOut()
{
    go(StepOutFlags, QStringLiteral("step out"));
}

void toDebugEngineDbmsDebug::runTo(const toDebugUnit &unit, int line)
{
    if (!m_halted)
    {
        go(Run, QStringLiteral("run to"));  // refused there
        return;
    }
    toDebugBreakpoint at;
    at.unit = unit;
    at.line = line;
    QString why;
    const int number = placeBreakpoint(at, &why);
    if (!number)
    {
        emit requestFailed(run(), QStringLiteral("run to"), why);
        return;
    }
    m_runTo = number;
    go(Run, QStringLiteral("run to"));
}

void toDebugEngineDbmsDebug::pause()
{
    // canPause() is false: the session does not send it
    TODEBUGLOG(Controller, QStringLiteral("-> pause, refused"));
    emit requestFailed(run(), QStringLiteral("pause"), tr("Running code cannot be halted with DBMS_DEBUG; it halts at the next breakpoint."));
}

void toDebugEngineDbmsDebug::stop()
{
    TODEBUGLOG(Controller, QStringLiteral("-> stop"));
    interruptTarget();
    if (m_halted)
    {
        // The target waits for the debugger: tell it to give up the call
        m_halted = false;
        m_frames.clear();
        m_scopes.clear();
        m_values.clear();
        m_next = AbortExecution;
        schedulePoll();
        return;
    }
    if (m_active)
        return;  // the poll sends the abort at the next event, or the break ends the call
    if ((!m_thread || m_thread->isFinished()) && !m_reported)
    {
        // Nothing runs that could report
        QMutexLocker locker(&m_target->lock);
        if (m_target->phase == Target::Done || m_target->phase == Target::Idle)
        {
            locker.unlock();
            toDebugOutcome outcome;
            outcome.kind = toDebugOutcome::Stopped;
            QMetaObject::invokeMethod(this, [this, of = run(), outcome]() {
                if (run() == of)
                    report(outcome, {});
            }, Qt::QueuedConnection);
        }
    }
}

// ---- Breakpoints ----

int toDebugEngineDbmsDebug::placeBreakpoint(const toDebugBreakpoint &breakpoint, QString *why)
{
    // On an error: kept as minus its number, as Oracle numbers none
    if (breakpoint.error > 0)
    {
        try
        {
            toQuery query(*m_controller, SQLSetOerBreakpoint, toQueryParams() << toQValue(breakpoint.error));
            const int result = query.readValue().toInt();
            if (result == Success)
            {
                m_placed.append(-breakpoint.error);
                return -breakpoint.error;
            }
            *why = tr("DBMS_DEBUG refused it: %1").arg(resultName(result));
        }
        catch (const QString &error)
        {
            *why = firstMessage(error);
        }
        return 0;
    }
    if (breakpoint.unit.owner.isEmpty() || breakpoint.unit.name.isEmpty())
    {
        *why = tr("DBMS_DEBUG sets breakpoints only in stored units.");
        return 0;
    }
    try
    {
        toQuery query(*m_controller, SQLSetBreakpoint,
                      toQueryParams() << toQValue(unitNamespace(breakpoint.unit.type)) << toQValue(breakpoint.unit.owner)
                                      << toQValue(breakpoint.unit.name) << toQValue(breakpoint.line));
        const int result = query.readValue().toInt();
        const int number = query.readValue().toInt();
        if (result == Success && number > 0)
        {
            m_placed.append(number);
            return number;
        }
        switch (result)
        {
        case ErrorIllegalLine:
            *why = tr("There is no code at line %1 of %2.").arg(breakpoint.line).arg(breakpoint.unit.text());
            break;
        case ErrorNoDebugInfo:
            *why = tr("%1 was compiled without debug information.").arg(breakpoint.unit.text());
            break;
        case ErrorNoSuchObject:
            *why = tr("%1 was not found.").arg(breakpoint.unit.text());
            break;
        default:
            *why = tr("DBMS_DEBUG refused it: %1").arg(resultName(result));
        }
    }
    catch (const QString &error)
    {
        *why = firstMessage(error);
    }
    return 0;
}

void toDebugEngineDbmsDebug::removeBreakpoint(int oracle)
{
    m_placed.removeAll(oracle);
    try
    {
        toQuery query(*m_controller, oracle < 0 ? SQLDeleteOerBreakpoint : SQLDeleteBreakpoint, toQueryParams() << toQValue(oracle < 0 ? -oracle : oracle));
        const int result = query.readValue().toInt();
        if (result != Success)
            TODEBUGLOG(Controller, QStringLiteral("delete breakpoint %1: %2").arg(oracle).arg(resultName(result)));
    }
    catch (const QString &error)
    {
        TODEBUGLOG(Controller, QStringLiteral("delete breakpoint %1 failed: %2").arg(oracle).arg(toDebugLog::cut(error)));
    }
}

void toDebugEngineDbmsDebug::armBreakpoints()
{
    // Those of the runs before are still in the target session
    const QList<int> left = m_placed;
    for (int number : left)
        removeBreakpoint(number);
    for (const toDebugBreakpoint &breakpoint : std::as_const(m_breakpoints))
    {
        if (!breakpoint.enabled)
            continue;
        QString why;
        const int number = placeBreakpoint(breakpoint, &why);
        if (number)
        {
            m_oracle.insert(breakpoint.id, number);
            TODEBUGLOG(Controller, QStringLiteral("<- breakpoint %1 set as %2").arg(breakpoint.id).arg(number));
            emit breakpointSet(run(), breakpoint.id, breakpoint.line);
        }
        else
        {
            TODEBUGLOG(Controller, QStringLiteral("<- breakpoint %1 failed: %2").arg(breakpoint.id).arg(why));
            emit breakpointFailed(run(), breakpoint.id, why);
        }
    }
}

void toDebugEngineDbmsDebug::setBreakpoint(const toDebugBreakpoint &breakpoint)
{
    TODEBUGLOG(Controller, QStringLiteral("-> breakpoint %1 at %2:%3").arg(breakpoint.id).arg(breakpoint.unit.text()).arg(breakpoint.line));
    m_breakpoints.insert(breakpoint.id, breakpoint);
    m_hits.remove(breakpoint.id);
    if (breakpoint.error > 0 && breakpoint.enabled)
        m_exceptionFlags = BreakException;  // its exception events are asked for from the next CONTINUE
    if (!m_halted)
        return;  // set when the next run starts
    if (m_oracle.contains(breakpoint.id))
        removeBreakpoint(m_oracle.take(breakpoint.id));
    if (!breakpoint.enabled)
    {
        emit breakpointSet(run(), breakpoint.id, breakpoint.line);
        return;
    }
    QString why;
    const int number = placeBreakpoint(breakpoint, &why);
    if (number)
    {
        m_oracle.insert(breakpoint.id, number);
        emit breakpointSet(run(), breakpoint.id, breakpoint.line);
    }
    else
        emit breakpointFailed(run(), breakpoint.id, why);
}

void toDebugEngineDbmsDebug::clearBreakpoint(int id)
{
    TODEBUGLOG(Controller, QStringLiteral("-> clear breakpoint %1").arg(id));
    m_breakpoints.remove(id);
    m_hits.remove(id);
    if (m_oracle.contains(id))
    {
        const int number = m_oracle.take(id);
        if (m_halted)
            removeBreakpoint(number);
    }
}

// ---- Stack and values ----

bool toDebugEngineDbmsDebug::readStack(QString *why)
{
    if (!m_frames.isEmpty())
        return true;
    try
    {
        const QStringList frames = rows(*m_controller, SQLBacktrace);
        m_frames = parseBacktrace(frames.join(Record));
    }
    catch (const QString &error)
    {
        *why = firstMessage(error);
        return false;
    }
    // Code without a name has a source only if it is the call itself
    for (int i = 0; i < m_frames.size(); ++i)
    {
        if (m_frames.at(i).unit.name.isEmpty())
            m_frames[i].hasSource = i == m_frames.size() - 1;
    }
    if (m_frames.isEmpty())
    {
        *why = tr("DBMS_DEBUG gave no stack.");
        return false;
    }
    return true;
}

void toDebugEngineDbmsDebug::requestStack()
{
    TODEBUGLOG(Controller, QStringLiteral("-> stack"));
    QString why = tr("The debugged code is not halted.");
    if (!m_halted || !readStack(&why))
    {
        emit requestFailed(run(), QStringLiteral("stack"), why);
        return;
    }
    TODEBUGLOG(Controller, QStringLiteral("<- stack, %1 frame(s), top %2:%3").arg(m_frames.size()).arg(m_frames.first().unit.text()).arg(m_frames.first().line));
    emit stack(run(), m_frames);
}

QString toDebugEngineDbmsDebug::sourceOf(const toDebugUnit &unit)
{
    const QString key = unit.owner + QLatin1Char('.') + unit.name + QLatin1Char(' ') + unit.type;
    auto found = m_sources.constFind(key);
    if (found != m_sources.constEnd())
        return *found;
    QString source;
    try
    {
        source = rows(*m_controller, SQLSource, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name) << toQValue(unit.type)).join(QString());
    }
    catch (const QString &error)
    {
        TODEBUGLOG(Controller, QStringLiteral("source of %1 not read: %2").arg(unit.text(), toDebugLog::cut(error)));
    }
    m_sources.insert(key, source);
    return source;
}

std::shared_ptr<const toDebugScope> toDebugEngineDbmsDebug::scopeOf(int frame, QString *why)
{
    if (m_scopes.contains(frame))
        return m_scopes.value(frame);
    if (!readStack(why))
        return {};
    if (frame < 0 || frame >= m_frames.size())
    {
        *why = tr("There is no frame %1.").arg(frame);
        return {};
    }
    const toDebugFrame &at = m_frames.at(frame);
    QString source;
    if (at.unit.name.isEmpty())
    {
        if (!at.hasSource)
        {
            *why = tr("This frame has no source to read its names from.");
            return {};
        }
        source = m_call.text;
    }
    else
        source = sourceOf(at.unit);
    if (source.isEmpty())
    {
        *why = tr("The source of %1 cannot be read (wrapped, or not visible to this login).").arg(at.unit.text());
        return {};
    }
    auto scope = std::make_shared<toDebugScope>(toDebugScopeAt(source, at.line));
    // A package's own variables declared in its specification
    if (at.unit.type == QLatin1String("PACKAGE BODY"))
    {
        toDebugUnit specification = at.unit;
        specification.type = QStringLiteral("PACKAGE");
        const QString text = sourceOf(specification);
        if (!text.isEmpty())
        {
            const toDebugScope inSpecification = toDebugScopeAt(text, int(text.count(QLatin1Char('\n'))));
            for (const toDebugDeclared &declared : inSpecification.globals)
            {
                toDebugDeclared global = declared;
                global.line = -1;  // marks the specification
                scope->globals.append(global);
            }
            for (auto type = inSpecification.types.cbegin(); type != inSpecification.types.cend(); ++type)
            {
                if (!scope->types.contains(type.key()))
                    scope->types.insert(type.key(), type.value());
            }
        }
    }
    m_scopes.insert(frame, scope);
    return scope;
}

toDebugEngineDbmsDebug::Held toDebugEngineDbmsDebug::held(const std::shared_ptr<const toDebugScope> &scope, int frame, const QString &name, const QString &type, int declaredKind) const
{
    Held held;
    held.frame = frame;
    held.expression = name;
    held.shown = name;
    held.type = type;
    held.scope = scope;
    if (declaredKind == toDebugDeclared::Cursor)
    {
        held.kind = Held::Cursor;
        return held;
    }
    if (declaredKind == toDebugDeclared::LoopRecord)
    {
        held.kind = Held::Unknown;
        return held;
    }
    const QString upper = type.trimmed().toUpper();
    if (upper.endsWith(QLatin1String("%ROWTYPE")))
    {
        held.kind = Held::RowType;
        held.element = type.trimmed().chopped(8);
        return held;
    }
    if (upper == QLatin1String("SYS_REFCURSOR"))
    {
        held.kind = Held::Cursor;
        return held;
    }
    if (scope)
    {
        QString base = type.trimmed();
        const int size = base.indexOf(QLatin1Char('('));
        if (size > 0)
            base = base.left(size).trimmed();
        const auto found = scope->types.constFind(toDebugNormalName(base));
        if (found != scope->types.constEnd())
        {
            switch (found->kind)
            {
            case toDebugDeclaredType::Record:
                held.kind = Held::Record;
                held.fields = found->fields;
                break;
            case toDebugDeclaredType::IndexBy:
            case toDebugDeclaredType::NestedTable:
            case toDebugDeclaredType::Varray:
                held.kind = Held::Collection;
                held.element = found->element;
                break;
            case toDebugDeclaredType::RefCursor:
                held.kind = Held::Cursor;
                break;
            case toDebugDeclaredType::Other:
                break;
            }
        }
    }
    return held;
}

namespace
{
    // the smoke test takes the block path on a server that does not need it
    bool blocksForced()
    {
        static const bool forced = QCoreApplication::arguments().contains(QStringLiteral("--smoke-test"))
                                   && qEnvironmentVariableIsSet("TORA_TEST_DEBUG_VALUES_BY_BLOCK");
        return forced;
    }
}

QList<toDebugEngineDbmsDebug::Read> toDebugEngineDbmsDebug::readValues(int frame, const toDebugUnit &unit, int unitNamespace, const QStringList &expressions)
{
    QList<Read> result;
    int next = 0;
    while (next < expressions.size())
    {
        QStringList batch;
        int length = 0;
        while (next < expressions.size() && (batch.isEmpty() || length + expressions.at(next).size() + 1 <= BatchChars))
        {
            length += expressions.at(next).size() + 1;
            batch.append(expressions.at(next++));
        }
        QStringList answers;
        if (blocksForced())
            m_valuesOneByOne = true;
        if (!m_valuesOneByOne)
            try
            {
                answers = rows(*m_controller, SQLValues,
                               toQueryParams() << toQValue(batch.join(Field)) << toQValue(frame) << toQValue(unitNamespace)
                                               << toQValue(unit.owner) << toQValue(unit.name));
            }
            catch (const QString &error)
            {
                if (!error.contains(QLatin1String("ORA-00600")))
                    throw;
                TODEBUGLOG(Controller, QStringLiteral("values: %1; read one by one from now on").arg(error.left(80)));
                m_valuesOneByOne = true;
            }
        if (m_valuesOneByOne)
            for (const QString &name : batch)
            {
                toQuery query(*m_controller, SQLValueBlock,
                              toQueryParams() << toQValue(name) << toQValue(frame) << toQValue(unitNamespace)
                                              << toQValue(unit.owner) << toQValue(unit.name));
                const QString ret = text(query.readValue());
                const QString length = text(query.readValue());
                answers.append(ret + Field + length + Field + text(query.readValue()));
            }
        for (int i = 0; i < batch.size(); ++i)
        {
            Read read;
            if (i < answers.size())
            {
                const QString &answer = answers.at(i);
                const int first = answer.indexOf(Field);
                const int second = answer.indexOf(Field, first + 1);
                read.result = answer.left(first).toInt();
                read.length = answer.mid(first + 1, second - first - 1).toInt();
                read.text = answer.mid(second + 1);
            }
            else
                read.result = ErrorOther;
            result.append(read);
        }
    }
    return result;
}

QStringList toDebugEngineDbmsDebug::indexRows(const toQueryParams &params)
{
    if (blocksForced())
        m_valuesOneByOne = true;
    if (!m_valuesOneByOne)
        try
        {
            return rows(*m_controller, SQLIndexes, params);
        }
        catch (const QString &error)
        {
            if (!error.contains(QLatin1String("ORA-00600")))
                throw;
            TODEBUGLOG(Controller, QStringLiteral("indexes: %1; read by blocks from now on").arg(error.left(80)));
            m_valuesOneByOne = true;
        }
    toQuery query(*m_controller, SQLIndexesBlock, params);
    return text(query.readValue()).split(QChar(30));
}

int toDebugEngineDbmsDebug::countOf(const Held &held, int *result)
{
    const QStringList answer = indexRows(
                                    toQueryParams() << toQValue(held.expression) << toQValue(held.frame) << toQValue(held.unitNamespace)
                                                    << toQValue(held.unit.owner) << toQValue(held.unit.name) << toQValue(0));
    const QString head = answer.value(0);
    *result = head.isEmpty() ? int(ErrorOther) : head.section(Field, 0, 0).toInt();
    return head.section(Field, 1, 1).toInt();
}

toDebugValue toDebugEngineDbmsDebug::value(const Held &given, const Read &read)
{
    Held held = given;
    // A name of no known type that DBMS_DEBUG calls an indexed table: a
    // collection, to be opened like one (as Ivan Brezina's debugger did)
    if (held.kind == Held::Scalar && read.result == ErrorIndexedTable)
        held.kind = Held::Collection;
    toDebugValue value;
    value.name = held.shown;
    value.type = held.type;
    switch (held.kind)
    {
    case Held::Record:
    case Held::RowType:
        value.hasChildren = true;
        value.text = tr("record");
        break;
    case Held::Collection:
    {
        int result = ErrorOther;
        const int count = countOf(held, &result);
        if (result == ErrorNullCollection)
        {
            value.isNull = true;
            value.text = tr("null collection");
        }
        else if (result == Success)
        {
            value.hasChildren = count > 0;
            value.text = tr("%n element(s)", nullptr, count);
        }
        else
        {
            value.hasChildren = true;
            value.text = tr("collection");
        }
        break;
    }
    case Held::Unknown:
        value.available = false;
        value.text = tr("a record of a query: its fields are not known to DBMS_DEBUG");
        break;
    case Held::Cursor:
    case Held::Scalar:
        if (read.result == Success)
        {
            value.text = held.kind == Held::Cursor ? cursorText(read.text) : lobText(read.text);
            // a LOB says its length in the text, and is not changed from here
            const bool lob = held.kind == Held::Scalar && value.text != read.text;
            if (!lob && read.length > read.text.size() && held.kind == Held::Scalar)
                value.text += tr("... (%1 characters)").arg(read.length);
            value.changeable = held.kind == Held::Scalar && !lob && read.length <= read.text.size();
        }
        else if (read.result == ErrorNullValue)
        {
            value.isNull = true;
            value.changeable = held.kind == Held::Scalar;
        }
        else
        {
            value.available = false;
            value.text = valueProblem(read.result);
            if (value.text.isEmpty())
                value.text = resultName(read.result);
        }
        break;
    }
    m_values.append(held);
    value.id = m_values.size();
    return value;
}

QList<toDebugValue> toDebugEngineDbmsDebug::show(const QList<Held> &list)
{
    // The scalars are read in one statement for each frame or package
    QList<Read> reads(list.size());
    QMap<QString, QList<int>> groups;
    for (int i = 0; i < list.size(); ++i)
    {
        const Held &held = list.at(i);
        if (held.kind != Held::Scalar && held.kind != Held::Cursor)
            continue;
        const QString key = QStringLiteral("%1 %2 %3 %4").arg(held.frame).arg(held.unitNamespace).arg(held.unit.owner, held.unit.name);
        groups[key].append(i);
    }
    for (const QList<int> &group : std::as_const(groups))
    {
        const Held &first = list.at(group.first());
        QStringList expressions;
        for (int i : group)
            expressions.append(list.at(i).expression);
        const QList<Read> read = readValues(first.frame, first.unit, first.unitNamespace, expressions);
        for (int i = 0; i < group.size(); ++i)
            reads[group.at(i)] = read.at(i);
    }
    QList<toDebugValue> values;
    for (int i = 0; i < list.size(); ++i)
        values.append(value(list.at(i), reads.at(i)));
    return values;
}

void toDebugEngineDbmsDebug::requestVariables(int frame)
{
    TODEBUGLOG(Controller, QStringLiteral("-> variables of frame %1").arg(frame));
    QString why = tr("The debugged code is not halted.");
    const std::shared_ptr<const toDebugScope> scope = m_halted ? scopeOf(frame, &why) : nullptr;
    if (!scope)
    {
        TODEBUGLOG(Controller, QStringLiteral("<- variables failed: %1").arg(why));
        emit requestFailed(run(), QStringLiteral("variables"), why);
        return;
    }
    QList<Held> list;
    for (const toDebugDeclared &declared : scope->locals)
        list.append(held(scope, frame, declared.name, declared.type, declared.kind));
    const toDebugUnit &unit = m_frames.at(frame).unit;
    for (const toDebugDeclared &declared : scope->globals)
    {
        Held global = held(scope, frame, declared.name, declared.type, declared.kind);
        global.unit = unit;
        global.unit.type = declared.line < 0 ? QStringLiteral("PACKAGE") : unit.type;
        global.unitNamespace = unitNamespace(global.unit.type);
        global.shown = unit.name + QLatin1Char('.') + declared.name;
        list.append(global);
    }
    QList<toDebugValue> values;
    try
    {
        values = show(list);
    }
    catch (const QString &error)
    {
        emit requestFailed(run(), QStringLiteral("variables"), firstMessage(error));
        return;
    }
    TODEBUGLOG(Controller, QStringLiteral("<- variables, %1%2").arg(values.size()).arg(scope->complete ? QString() : QStringLiteral(" (source not fully parsed)")));
    emit variables(run(), frame, values);
}

void toDebugEngineDbmsDebug::requestChildren(qint64 variable)
{
    TODEBUGLOG(Controller, QStringLiteral("-> children of %1").arg(variable));
    if (!m_halted || variable < 1 || variable > m_values.size())
    {
        emit requestFailed(run(), QStringLiteral("children"), tr("The value is gone: the code ran on since it was read."));
        return;
    }
    const Held parent = m_values.at(variable - 1);
    QList<Held> list;
    auto child = [&](const QString &expression, const QString &shown, const QString &type) {
        Held member = held(parent.scope, parent.frame, expression, type, toDebugDeclared::Variable);
        member.shown = shown;
        member.unit = parent.unit;
        member.unitNamespace = parent.unitNamespace;
        list.append(member);
    };
    try
    {
        switch (parent.kind)
        {
        case Held::Record:
            for (const auto &field : parent.fields)
                child(parent.expression + QLatin1Char('.') + field.first, field.first, field.second);
            break;
        case Held::RowType:
        {
            QString owner;
            QString table = parent.element;
            const int dot = table.indexOf(QLatin1Char('.'));
            if (dot > 0)
            {
                owner = toDebugNormalName(table.left(dot));
                table = table.mid(dot + 1);
            }
            else if (m_frames.size() > parent.frame)
                owner = m_frames.at(parent.frame).unit.owner;
            toQuery query(*m_controller, SQLColumns, toQueryParams() << toQValue(owner) << toQValue(toDebugNormalName(table)));
            while (!query.eof())
            {
                const QString column = text(query.readValue());
                const QString type = text(query.readValue());
                child(parent.expression + QLatin1Char('.') + column, column, type);
            }
            if (list.isEmpty())
            {
                emit requestFailed(run(), QStringLiteral("children"), tr("The fields of %1 are not known: it is not a table or view this login can see.").arg(parent.type));
                return;
            }
            break;
        }
        case Held::Collection:
        {
            const QStringList answer = indexRows(toQueryParams() << toQValue(parent.expression) << toQValue(parent.frame) << toQValue(parent.unitNamespace)
                                                            << toQValue(parent.unit.owner) << toQValue(parent.unit.name) << toQValue(MostElements));
            const QString head = answer.value(0);
            const int result = head.section(Field, 0, 0).toInt();
            const int count = head.section(Field, 1, 1).toInt();
            if (result == ErrorNullCollection)
                break;
            if (result != Success)
            {
                QString why = valueProblem(result);
                emit requestFailed(run(), QStringLiteral("children"), why.isEmpty() ? resultName(result) : why);
                return;
            }
            for (int i = 1; i < answer.size(); ++i)
                child(parent.expression + QLatin1Char('(') + answer.at(i) + QLatin1Char(')'), QLatin1Char('(') + answer.at(i) + QLatin1Char(')'), parent.element);
            QList<toDebugValue> values = show(list);
            if (count > list.size())
            {
                toDebugValue more;
                more.name = QStringLiteral("...");
                more.available = false;
                more.text = tr("%1 more elements not shown").arg(count - list.size());
                values.append(more);
            }
            TODEBUGLOG(Controller, QStringLiteral("<- children, %1 of %2").arg(list.size()).arg(count));
            emit children(run(), variable, values);
            return;
        }
        default:
            emit requestFailed(run(), QStringLiteral("children"), tr("This value has no parts to show."));
            return;
        }
        const QList<toDebugValue> values = show(list);
        TODEBUGLOG(Controller, QStringLiteral("<- children, %1").arg(values.size()));
        emit children(run(), variable, values);
    }
    catch (const QString &error)
    {
        emit requestFailed(run(), QStringLiteral("children"), firstMessage(error));
    }
}

void toDebugEngineDbmsDebug::evaluate(int frame, const QString &name)
{
    TODEBUGLOG(Controller, QStringLiteral("-> evaluate %1 in frame %2").arg(name).arg(frame));
    if (!m_halted)
    {
        emit requestFailed(run(), QStringLiteral("evaluate"), tr("The debugged code is not halted."));
        return;
    }
    QString why;
    const std::shared_ptr<const toDebugScope> scope = scopeOf(frame, &why);
    // A name declared there gets its type; anything else is given to GET_VALUE as written
    Held asked;
    bool found = false;
    if (scope)
    {
        const QString normal = toDebugNormalName(name.trimmed());
        for (const toDebugDeclared &declared : scope->locals)
        {
            if (declared.name == normal)
            {
                asked = held(scope, frame, name.trimmed(), declared.type, declared.kind);
                found = true;
            }
        }
        if (!found)
        {
            for (const toDebugDeclared &declared : scope->globals)
            {
                if (declared.name != normal)
                    continue;
                const toDebugUnit &unit = m_frames.at(frame).unit;
                asked = held(scope, frame, name.trimmed(), declared.type, declared.kind);
                asked.unit = unit;
                asked.unit.type = declared.line < 0 ? QStringLiteral("PACKAGE") : unit.type;
                asked.unitNamespace = unitNamespace(asked.unit.type);
                found = true;
            }
        }
    }
    if (!found)
        asked = held(scope, frame, name.trimmed(), QString(), toDebugDeclared::Variable);
    asked.shown = name;
    try
    {
        // Not declared here and written pkg.var or owner.pkg.var: if the frame
        // does not know it, a package's variable, of its body or its
        // specification (as Ivan Brezina's debugger looked)
        const QStringList parts = name.trimmed().split(QLatin1Char('.'));
        if (!found && (parts.size() == 2 || parts.size() == 3))
        {
            const Read here = readValues(frame, toDebugUnit(), 0, {asked.expression}).value(0);
            const bool known = here.result == Success || here.result == ErrorNullValue || here.result == ErrorIndexedTable || here.result == ErrorNullCollection;
            if (!known)
            {
                toDebugUnit package;
                package.owner = parts.size() == 3 ? toDebugNormalName(parts.at(0)) : (m_frames.size() > frame ? m_frames.at(frame).unit.owner : QString());
                package.name = toDebugNormalName(parts.at(parts.size() - 2));
                const QString variable = parts.last().trimmed();
                for (const QString &type : {QStringLiteral("PACKAGE BODY"), QStringLiteral("PACKAGE")})
                {
                    package.type = type;
                    const Read there = readValues(frame, package, unitNamespace(type), {variable}).value(0);
                    if (there.result != ErrorNoSuchObject && there.result != ErrorBogusFrame && there.result != ErrorOther)
                    {
                        asked.unit = package;
                        asked.unitNamespace = unitNamespace(type);
                        asked.expression = variable;
                        break;
                    }
                }
            }
        }
        const toDebugValue value = show({asked}).first();
        TODEBUGLOG(Controller, QStringLiteral("<- %1 = %2").arg(name, toDebugLog::cut(value.text)));
        emit evaluated(run(), frame, name, value);
    }
    catch (const QString &error)
    {
        emit requestFailed(run(), QStringLiteral("evaluate"), firstMessage(error));
    }
}

void toDebugEngineDbmsDebug::setValue(qint64 variable, const QString &text)
{
    TODEBUGLOG(Controller, QStringLiteral("-> set value of %1").arg(variable));
    if (!m_halted || variable < 1 || variable > m_values.size())
    {
        emit requestFailed(run(), QStringLiteral("set value"), tr("The value is gone: the code ran on since it was read."));
        return;
    }
    const Held which = m_values.at(variable - 1);
    if (which.kind != Held::Scalar)
    {
        emit requestFailed(run(), QStringLiteral("set value"), tr("Only a single value can be changed, not a record, a collection or a cursor."));
        return;
    }
    QString statement;
    QString why;
    if (!assignment(which.expression, which.type, text, &statement, &why))
    {
        emit requestFailed(run(), QStringLiteral("set value"), why);
        return;
    }
    try
    {
        toQuery query(*m_controller, SQLSetValue,
                      toQueryParams() << toQValue(which.frame) << toQValue(statement) << toQValue(which.unitNamespace) << toQValue(which.unit.owner)
                                      << toQValue(which.unit.name));
        const int result = query.readValue().toInt();
        if (result != Success)
        {
            QString problem = valueProblem(result);
            emit requestFailed(run(), QStringLiteral("set value"), problem.isEmpty() ? resultName(result) : problem);
            return;
        }
        toDebugValue value = show({which}).first();
        value.id = variable;
        TODEBUGLOG(Controller, QStringLiteral("<- value set"));
        emit valueSet(run(), variable, value);
    }
    catch (const QString &error)
    {
        emit requestFailed(run(), QStringLiteral("set value"), firstMessage(error));
    }
}

void toDebugEngineDbmsDebug::endTransaction(bool commit)
{
    TODEBUGLOG(Controller, commit ? QStringLiteral("-> commit") : QStringLiteral("-> rollback"));
    QString error;
    if (m_active || (m_thread && !m_thread->isFinished()))
        error = tr("A debug run is not over.");
    else if (m_target->loan)
    {
        // No run: the target thread has ended and nothing else uses the session
        try
        {
            if (commit)
                (*m_target->loan)->commit();
            else
                (*m_target->loan)->rollback();
        }
        catch (const QString &problem)
        {
            error = problem;
        }
    }
    TODEBUGLOG(Controller, error.isEmpty() ? QStringLiteral("<- done") : QStringLiteral("<- failed: %1").arg(toDebugLog::cut(error)));
    emit transactionEnded(commit, error);
}

void toDebugEngineDbmsDebug::shutdown()
{
    TODEBUGLOG(Controller, QStringLiteral("-> shutdown"));
    const bool wasHalted = m_halted;
    m_active = m_halted = false;
    interruptTarget();
    if (wasHalted && m_controller)
    {
        try
        {
            TODEBUGLOG(Controller, QStringLiteral("-> continue, flags %1").arg(int(AbortExecution)));
            {
                QMutexLocker locker(&m_target->lock);
                m_target->halted = false;
            }
            runtime(AbortExecution);
        }
        catch (const QString &error)
        {
            TODEBUGLOG(Controller, QStringLiteral("abort failed: %1").arg(toDebugLog::cut(error)));
        }
    }
    if (m_thread && !m_thread->wait(1000))
    {
        // The abort did not end the call: the break does
        QMutexLocker locker(&m_target->lock);
        m_target->halted = false;
        m_target->breakTarget();
    }
    if (m_thread)
    {
        if (m_thread->wait(2000))
        {
            // This thread's event loop ends after this function
            delete m_thread;
        }
        else
        {
            TODEBUGLOG(Controller, QStringLiteral("the target did not end in 2 s: abandoned"));
            abandon();
        }
    }
    if (m_controller)
    {
        try
        {
            if (!m_attachedTo.isEmpty())
                execute(*m_controller, SQLDetach);
        }
        catch (const QString &error)
        {
            TODEBUGLOG(Controller, QStringLiteral("detach failed: %1").arg(toDebugLog::cut(error)));
        }
        dropController();
    }
    {
        // The target's session is closed with the engine; a thread still in
        // it holds the shared state and closes it when it ends
        QMutexLocker locker(&m_target->lock);
        if (m_target->loan && (!m_thread || m_thread->isFinished()))
        {
            // What the user did not commit is not committed by the close
            try
            {
                (*m_target->loan)->rollback();
            }
            catch (const QString &error)
            {
                TODEBUGLOG(Controller, QStringLiteral("rollback before the close failed: %1").arg(toDebugLog::cut(error)));
            }
            (*m_target->loan)->setBroken();
            m_target->sub = nullptr;
            m_target->loan.reset();
        }
    }
    TODEBUGLOG(Controller, QStringLiteral("<- shut down"));
}
