// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosqltrace.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <limits>

namespace
{
using namespace toSqlTrace;

// A trace does not usually carry V$EVENT_NAME.WAIT_CLASS. Keep unknown
// events visible outside the ranking instead of guessing their class.
enum class Kind { Idle, Active, Unknown };
Kind classify(const QString &name)
{
    static const QSet<QString> idle {
        "SQL*Net message from client",
        "rdbms ipc message", "pmon timer", "smon timer", "dispatcher timer",
        "shared server idle wait", "PX Idle Wait",
        "PX Deq: Execution Msg", "PX Deq: Table Q Normal", "PL/SQL lock timer",
        "jobq slave wait", "wait for unread message on broadcast channel",
        "Streams AQ: waiting for messages in the queue"
    };
    static const QSet<QString> active {
        "db file sequential read", "db file scattered read", "db file parallel read",
        "direct path read", "direct path write", "direct path read temp",
        "direct path write temp", "log file sync", "log file parallel write",
        "buffer busy waits", "read by other session", "library cache lock",
        "library cache pin", "latch: cache buffers chains", "cursor: pin S wait on X",
        "enq: TX - row lock contention", "enq: TM - contention", "resmgr:cpu quantum",
        "SQL*Net message from dblink", "SQL*Net message to client", "SQL*Net more data to client", "SQL*Net more data from client"
    };
    return idle.contains(name) ? Kind::Idle : active.contains(name) ? Kind::Active : Kind::Unknown;
}

bool fits(qint64 value, qint64 delta)
{
    return value >= 0 && delta >= 0 && value <= std::numeric_limits<qint64>::max() - delta;
}

bool canAdd(const Call &a, const Call &b)
{
    return fits(a.elapsed, b.elapsed) && fits(a.cpu, b.cpu) && fits(a.rows, b.rows)
        && fits(a.gets, b.gets) && fits(a.reads, b.reads);
}

void add(Call &a, const Call &b)
{
    ++a.count;
    a.elapsed += b.elapsed;
    a.cpu += b.cpu;
    a.rows += b.rows;
    a.gets += b.gets;
    a.reads += b.reads;
}

struct Fields
{
    explicit Fields(const QString &line)
    {
        static const QRegularExpression field(R"((?:^|[ ,])([a-z]+)=\s*(\d+)(?=[ ,]|$))");
        auto m = field.globalMatch(line);
        while (m.hasNext())
        {
            const auto item = m.next();
            bool ok;
            const auto value = item.captured(2).toLongLong(&ok);
            if (ok)
                numbers.insert(item.captured(1), value);
        }
    }
    qint64 operator[](const QString &key) const { return numbers.value(key, -1); }
    QHash<QString, qint64> numbers;
};

struct Reader
{
    Report report;
    QHash<QString, qsizetype> cursors;
    qint64 line = 0;
    QString current;
    Statement pending;
    bool seen = false, inSql = false, inBinds = false;
    qsizetype textSize = 0, planRows = 0;

    void skip()
    {
        if (!report.skipped++)
            report.firstSkipped = line;
    }

    void process(const QString &s)
    {
        if (inSql)
        {
            if (s == "END OF STMT")
            {
                inSql = false;
                if (pending.sql.trimmed().isEmpty() || pending.depth < 0)
                    return skip();
                pending.sql.chop(1);
                pending.lastLine = line;
                cursors.insert(current, report.statements.size());
                report.statements.append(std::move(pending));
            }
            else
            {
                textSize += s.size() + 1;
                if (textSize > 32 * 1024 * 1024)
                    report.error = "SQL text limit reached";
                else
                    pending.sql += s + '\n';
            }
            return;
        }

        if (s.startsWith("*** SESSION ID:"))
        {
            cursors.clear();
            inBinds = false;
            return;
        }
        if (s.startsWith("BINDS #"))
        {
            inBinds = true;
            return;
        }
        if (s.contains("dump file size is limited", Qt::CaseInsensitive)
            || s.contains("dump file size limit", Qt::CaseInsensitive)
            || s.contains("TRACE FILE TRUNCATED", Qt::CaseInsensitive))
        {
            report.truncated = true;
            return;
        }

        if (s.trimmed().isEmpty() || s.startsWith("***") || s.startsWith("===="))
            return;
        static const QRegularExpression prefix(
            R"(^(PARSING IN CURSOR|PARSE|EXEC|FETCH|WAIT|STAT|CLOSE|ERROR|PARSE ERROR|XCTEND) #([0-9]+)(?:\s+|:\s*)(.*)$)");
        auto match = prefix.match(s);
        if (!match.hasMatch())
        {
            if (s.startsWith("XCTEND ") || s.startsWith("APPNAME "))
                return;
            if (s.startsWith("PARSING IN CURSOR"))
                cursors.clear();
            if (!inBinds && (seen || s.contains(" #") || s.startsWith("PARSING")))
                skip();
            return;
        }
        inBinds = false;
        seen = true;
        const auto type = match.captured(1);
        const auto cursor = match.captured(2);
        const auto body = match.captured(3);
        if (type == "PARSING IN CURSOR")
        {
            if (report.statements.size() >= 100000)
            {
                report.error = "Cursor limit reached";
                return;
            }
            cursors.remove(cursor);
            pending = {};
            current = cursor;
            inSql = true;
            pending.firstLine = line;
            pending.depth = Fields(body)["dep"];
            static const QRegularExpression id(R"(\bsqlid='([a-z0-9]{13})')");
            pending.sqlId = id.match(body).captured(1);
            return;
        }
        const auto index = cursors.value(cursor, -1);
        Statement *st = index < 0 ? nullptr : &report.statements[index];
        if (st)
            st->lastLine = line;
        if (type == "CLOSE")
        {
            cursors.remove(cursor);
            return;
        }
        if (type == "WAIT")
        {
            static const QRegularExpression wait(R"(\bnam='([^']{1,256})'\s+ela=\s*(\d+)(?:\s|$))");
            const auto w = wait.match(body);
            bool ok;
            const auto elapsed = w.captured(2).toLongLong(&ok);
            if (!ok)
                return skip();
            const auto name = w.captured(1);
            const auto kind = classify(name);
            if (kind == Kind::Active && !st)
                return skip();
            auto &events = kind == Kind::Idle ? report.idle
                         : kind == Kind::Unknown ? report.unclassified : st->waits;
            if (events.size() >= 4096 && !events.contains(name))
                return skip();
            Wait &event = events[name];
            if (!fits(event.total, elapsed))
                return skip();
            event.total += elapsed;
            ++event.count;
            event.maximum = std::max(event.maximum, elapsed);
            return;
        }
        if (!st)
            return skip();
        if (type == "STAT")
        {
            static const QRegularExpression operation(R"(\bop='(.+)'\s*$)");
            static const QRegularExpression timing(R"(\btime(?:=|\s+)\s*(\d+)\s*us\b)");
            static const QRegularExpression stats(R"(\s+\((?:cr|pr|time|cost)=.*$)");
            const auto op = operation.match(body).captured(1);
            const Fields f(body.section("op='", 0, 0));
            const auto id = f["id"];
            if (id < 0 || f["pid"] < 0 || f["cnt"] < 0 || op.isEmpty() || op.size() > 1024)
                return skip();
            if (++planRows > 250000)
            {
                report.error = "Plan row limit reached";
                return;
            }
            if (st->plans.isEmpty() || id == st->plans.last().operations.first().id)
                st->plans.append(Plan{line, {}});
            bool ok;
            const auto elapsed = timing.match(op).captured(1).toLongLong(&ok);
            st->plans.last().operations.append({id, f["pid"], f["cnt"], ok ? elapsed : -1,
                                                 QString(op).remove(stats)});
            return;
        }
        if (type != "PARSE" && type != "EXEC" && type != "FETCH")
            return skip();
        const Fields f(body);
        if (!fits(f["cr"], f["cu"]) || (f["dep"] >= 0 && f["dep"] != st->depth))
            return skip();
        const Call delta{1, f["e"], f["c"], f["r"], f["cr"] + f["cu"], f["p"]};
        Call &phase = st->calls[type == "PARSE" ? Parse : type == "EXEC" ? Execute : Fetch];
        if (!canAdd(st->total, delta) || (st->depth == 0 && !fits(report.elapsed, delta.elapsed)))
            return skip();
        add(phase, delta);
        add(st->total, delta);
        if (st->depth == 0)
            report.elapsed += delta.elapsed;
    }
};
}

toSqlTrace::Report toSqlTrace::read(QIODevice &source, std::stop_token stop)
{
    Reader reader;
    auto &result = reader.report;
    constexpr qint64 maxLine = 1024 * 1024;
    if (!source.isReadable())
        result.error = "Trace file is not readable";
    while (result.error.isEmpty() && !source.atEnd())
    {
        if (stop.stop_requested())
        {
            result.canceled = true;
            break;
        }
        auto line = source.readLine(maxLine + 1);
        if (line.isEmpty())
        {
            result.error = source.errorString();
            break;
        }
        ++reader.line;
        if (line.endsWith('\n'))
            line.chop(1);
        else if (!source.atEnd())
        {
            result.error = "Trace line exceeds 1 MiB";
            break;
        }
        else
            result.truncated = true;
        if (line.endsWith('\r'))
            line.chop(1);
        reader.process(QString::fromUtf8(line));
    }
    result.truncated |= reader.inSql;
    std::stable_sort(result.statements.begin(), result.statements.end(),
                     [](const Statement &a, const Statement &b) {
        if (!!a.depth != !!b.depth)
            return !a.depth;
        return a.total.elapsed > b.total.elapsed;
    });
    return std::move(result);
}
