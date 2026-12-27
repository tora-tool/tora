// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosqltrace.h"

#include <QHash>
#include <QUuid>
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

}

// What has been read of one trace so far.
struct toSqlTrace::Reader
{
    Report report;
    QHash<QString, qsizetype> cursors;
    // Cursors the session keeps after their close, and the plan each ran
    // with last: the server opens them again without repeating their SQL.
    QHash<QString, qsizetype> kept;
    // SQL by its SQL ID and depth: the entry it ran under last, and the
    // entry of each plan
    QHash<QString, qsizetype> latest, variants;
    qsizetype openSize = 0;                    // the size of the text that is open
    qint64 line = 0;
    QString current;
    Statement pending;
    bool seen = false, inSql = false, inBinds = false;
    qsizetype textSize = 0, planRows = 0;
    qint64 failedChars = 0, failedBytes = 0;   // of a failed statement's text, still to come
    qint64 failedWidest = 0;                   // the same, were every other character four bytes wide
    bool gap = false;                          // the capture has marked a place where part of the text is missing
    qint64 textWidest = -1;                    // of a statement's text with a length, as failedWidest
    bool ending = false;                       // "END OF STMT" before that length: the next line says whose it is
    QString held;                              // a line of "=" in such a text: the next line says whose it is
    bool holding = false;

    void skip()
    {
        if (!report.skipped++)
            report.firstSkipped = line;
    }

    void addEvent(QMap<QString, Wait> &events, const QString &name, qint64 elapsed)
    {
        if (elapsed < 0 || (events.size() >= 4096 && !events.contains(name)))
            return skip();
        Wait &event = events[name];
        if (!fits(event.total, elapsed))
            return skip();
        event.total += elapsed;
        ++event.count;
        event.maximum = std::max(event.maximum, elapsed);
    }

    bool limited()
    {
        if (report.statements.size() < 100000)
            return false;
        report.error = "Cursor limit reached";
        return true;
    }

    // Begin the SQL text that follows this record.
    void open(const QString &cursor, qint64 depth)
    {
        cursors.remove(cursor);
        kept.remove(cursor);
        pending = {};
        openSize = 0;
        gap = false;
        textWidest = -1;
        current = cursor;
        inSql = true;
        pending.firstLine = line;
        pending.depth = depth;
    }

    void endSql()
    {
        inSql = false;
        if (pending.sql.trimmed().isEmpty() || pending.depth < 0)
            return skip();
        pending.sql.chop(1);
        pending.lastLine = line;
        if (!pending.error && !pending.sqlId.isEmpty())
        {
            // Given to the server again: the entry it has, and its text once.
            // The plan is not known before a call, so it is taken to be the
            // one this SQL ran with last until a call says otherwise.
            const QString key = pending.sqlId + '/' + QString::number(pending.depth);
            if (const auto known = latest.constFind(key); known != latest.cend())
            {
                report.statements[*known].lastLine = line;
                cursors.insert(current, *known);
                textSize -= openSize;
                pending = {};
                return;
            }
            latest.insert(key, report.statements.size());
        }
        cursors.insert(current, report.statements.size());
        report.statements.append(std::move(pending));
    }

    // The entry of this call's cursor, by the plan the call names.
    Statement *planned(const QString &cursor, Statement *st, qint64 plan)
    {
        if (plan <= 0 || plan == st->plan)
            return st;
        if (st->sqlId.isEmpty() || st->error)
        {
            st->plan = plan;
            return st;
        }
        const QString key = st->sqlId + '/' + QString::number(st->depth);
        const QString mine = key + '/' + QString::number(plan);
        if (!st->plan)
        {
            st->plan = plan;
            variants.insert(mine, cursors.value(cursor));
            return st;
        }
        auto other = variants.constFind(mine);
        if (other == variants.cend())
        {
            if (limited())
                return nullptr;
            Statement next;
            next.sqlId = st->sqlId;
            next.sql = st->sql;
            next.depth = st->depth;
            next.plan = plan;
            next.firstLine = next.lastLine = line;
            other = variants.insert(mine, report.statements.size());
            report.statements.append(next);
        }
        cursors.insert(cursor, *other);
        latest.insert(key, *other);
        report.statements[*other].lastLine = line;
        return &report.statements[*other];
    }

    // A line of the SQL text that is open.
    void text(const QString &s)
    {
        textSize += s.size() + 1;
        openSize += s.size() + 1;
        if (textSize > 32 * 1024 * 1024)
        {
            report.error = "SQL text limit reached";
            return;
        }
        pending.sql += s + '\n';
        const qint64 widest = s.size() + 1 + 3 * std::count_if(s.cbegin(), s.cend(), [](QChar c) { return c.unicode() > 127; });
        if (textWidest >= 0)
            textWidest = std::max<qint64>(0, textWidest - widest);
        if (pending.error)
        {
            failedChars -= s.size() + 1;
            failedBytes -= s.toUtf8().size() + 1;
            failedWidest -= widest;
            if (failedChars <= 0)
                endSql();
        }
    }

    // A record ends the text of a failed statement. Text that is shorter
    // than its length in any character set did not come whole: said at its
    // end, unless the place is marked already.
    void endFailed()
    {
        if (failedWidest >= 0 && !gap)
            pending.sql.insert(pending.sql.size() - 1, QChar(0x2026));
        endSql();
    }

    void process(const QString &s)
    {
        // The text of a failed statement has a length and no end record. The
        // length is in bytes of the server's character set: the text is over
        // with that many characters, else with the next record. A line of
        // the text can look like the server's own: one of "=" is the
        // server's when a statement follows it, and one that begins "***"
        // when it is a time, a name with its value or a note in capitals.
        static const QRegularExpression record(
            R"(^(?:[A-Z][A-Z ]+ #[0-9]+[: ]|\*\*\* (?:\d{4}-\d\d-\d\d|[A-Z][A-Z ]+:|[A-Z][A-Z0-9 ]+\*\*\*$)|XCTEND |APPNAME |LOB[A-Z]+: ))");
        static const QRegularExpression rule(R"(^={5,}$)");
        if (ending)
        {
            // the server's when a record follows, else a line of the text
            ending = false;
            if (record.match(s).hasMatch() || rule.match(s).hasMatch())
            {
                --line;
                endSql();
                ++line;
            }
            else
                text("END OF STMT");
            if (!report.error.isEmpty())
                return;
        }
        if (holding)
        {
            holding = false;
            if (s.startsWith("PARSING IN CURSOR #") || s.startsWith("PARSE ERROR #"))
                endFailed();
            else
                text(held);
            if (!report.error.isEmpty())
                return;
        }
        if (inSql && pending.error && !pending.sql.isEmpty())
        {
            if (record.match(s).hasMatch())
                endFailed();
            else if (rule.match(s).hasMatch())
            {
                held = s;
                holding = true;
                return;
            }
        }
        if (inSql)
        {
            if (!pending.error && s == "END OF STMT")
            {
                // With the text shorter than the length its header gives,
                // however wide its characters are, this can be a line of it.
                if (textWidest <= 0)
                    return endSql();
                ending = true;
                return;
            }
            return text(s);
        }

        if (s.startsWith("*** SESSION ID:"))
        {
            cursors.clear();
            kept.clear();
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
        // A call for a LOB names no cursor.
        static const QRegularExpression lob(R"(^(LOB[A-Z]+): (.*)$)");
        if (const auto call = lob.match(s); call.hasMatch())
        {
            inBinds = false;
            return addEvent(report.outside, call.captured(1), Fields(call.captured(2))["e"]);
        }
        static const QRegularExpression prefix(
            R"(^(PARSING IN CURSOR|PARSE|EXEC|FETCH|WAIT|STAT|CLOSE|ERROR|PARSE ERROR|XCTEND) #([0-9]+)(?:\s+|:\s*)(.*)$)");
        auto match = prefix.match(s);
        if (!match.hasMatch())
        {
            if (s.startsWith("XCTEND ") || s.startsWith("APPNAME "))
                return;
            if (s.startsWith("PARSING IN CURSOR"))
            {
                cursors.clear();
                kept.clear();
            }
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
            if (limited())
                return;
            const Fields fields(body);
            open(cursor, fields["dep"]);
            // (the last line's end is not part of the length)
            textWidest = fields["len"] < 0 ? -1 : fields["len"] + 1;
            static const QRegularExpression id(R"(\bsqlid='([a-z0-9]{13})')");
            pending.sqlId = id.match(body).captured(1);
            return;
        }
        if (type == "PARSE ERROR")
        {
            const Fields fields(body);
            if (fields["len"] < 0 || fields["err"] <= 0 || fields["dep"] < 0)
                return skip();
            if (limited())
                return;
            open(cursor, fields["dep"]);
            pending.error = fields["err"];
            failedChars = failedBytes = failedWidest = fields["len"];
            return;
        }
        auto index = cursors.value(cursor, -1);
        if (type == "CLOSE")
        {
            // type 0 frees the cursor; any other leaves it in the session's
            // cache, from where it is run again under the same number
            if (index >= 0)
            {
                report.statements[index].lastLine = line;
                if (Fields(body)["type"] > 0)
                    kept.insert(cursor, index);
            }
            cursors.remove(cursor);
            return;
        }
        if (index < 0 && kept.contains(cursor))
        {
            // The waits of a call stand before it. Without an SQL ID, a call
            // that names another plan is not taken for the same SQL.
            const qsizetype was = kept.value(cursor);
            if (type == "PARSE" || type == "EXEC" || type == "FETCH")
            {
                kept.remove(cursor);
                const Statement &known = report.statements[was];
                const qint64 plan = Fields(body)["plh"];
                if (!known.sqlId.isEmpty() || plan <= 0 || known.plan <= 0 || plan == known.plan)
                {
                    index = was;
                    cursors.insert(cursor, index);
                }
            }
            else
                index = was;
        }
        Statement *st = index < 0 ? nullptr : &report.statements[index];
        if (st)
            st->lastLine = line;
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
            // a commit waits as cursor 0, outside any statement
            return addEvent(kind == Kind::Idle ? report.idle : kind == Kind::Unknown ? report.unclassified
                            : st ? st->waits : report.outside, name, elapsed);
        }
        // A cursor opened before the trace runs without an SQL header, and
        // so does one whose close is not known to have kept it. Keep the
        // measurements under a new, unidentified cursor. A reused handle
        // alone does not establish the SQL or SQL ID.
        if (!st && (type == "PARSE" || type == "EXEC" || type == "FETCH"))
        {
            const Fields fields(body);
            if (fields["dep"] < 0 || fields["e"] < 0 || fields["c"] < 0
                || fields["p"] < 0 || fields["r"] < 0 || !fits(fields["cr"], fields["cu"]))
                return skip();
            if (limited())
                return;
            cursors.insert(cursor, report.statements.size());
            report.statements.append(Statement{});
            st = &report.statements.last();
            st->firstLine = st->lastLine = line;
            st->depth = fields["dep"];
        }
        // the plan of a cursor whose calls all came before the trace
        if (!st && type == "STAT")
            return;
        if (!st)
            return skip();
        if (type == "ERROR")
        {
            const auto error = Fields(body)["err"];
            if (error <= 0)
                return skip();
            st->error = error;
            return;
        }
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
        st = planned(cursor, st, f["plh"]);
        if (!st)
            return;
        const Call delta{1, f["e"], f["c"], f["r"], f["cr"] + f["cu"], f["p"]};
        Call &phase = st->calls[type == "PARSE" ? Parse : type == "EXEC" ? Execute : Fetch];
        if (!canAdd(st->total, delta) || (st->depth == 0 && !fits(report.elapsed, delta.elapsed)))
            return skip();
        add(phase, delta);
        add(st->total, delta);
        if (st->depth == 0)
            report.elapsed += delta.elapsed;
    }

    // The report once the last record is in. Nothing is read after it.
    Report finish()
    {
        if (ending)
            endSql();
        if (inSql && pending.error && failedBytes <= 0)
            endSql();
        report.truncated |= inSql;
        std::stable_sort(report.statements.begin(), report.statements.end(),
                         [](const Statement &a, const Statement &b) {
            if (!!a.depth != !!b.depth)
                return !a.depth;
            return a.total.elapsed > b.total.elapsed;
        });
        return std::move(report);
    }
};

namespace
{
constexpr qint64 maxLine = 1024 * 1024;
}

toSqlTrace::Report toSqlTrace::read(QIODevice &source, std::stop_token stop)
{
    Reader reader;
    auto &result = reader.report;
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
    return reader.finish();
}


namespace toSqlTrace
{
Capture::Capture() : marker(QUuid::createUuid().toString(QUuid::Id128)), reader(new Reader)
{
}

Capture::Capture(const Capture &other)
    : marker(other.marker), header(other.header), closePrefix(other.closePrefix), reader(new Reader(*other.reader))
    , last(other.last), cuts(other.cuts), started(other.started), done(other.done), invalid(other.invalid)
    , headerOwned(other.headerOwned)
{
}

Capture &Capture::operator=(const Capture &other)
{
    if (this != &other)
    {
        marker = other.marker;
        header = other.header;
        closePrefix = other.closePrefix;
        *reader = *other.reader;
        last = other.last;
        cuts = other.cuts;
        started = other.started;
        done = other.done;
        invalid = other.invalid;
        headerOwned = other.headerOwned;
    }
    return *this;
}

Capture::~Capture() = default;

bool Capture::finished() const
{
    return done || invalid || !reader->report.error.isEmpty();
}

// As read() takes a file: line by line, a SQL text with its line breaks.
void Capture::take(const QString &text)
{
    for (const QStringView part : QStringView(text).split(u'\n'))
    {
        if (!reader->report.error.isEmpty())
            return;
        ++reader->line;
        const QStringView line = part.endsWith(u'\r') ? part.chopped(1) : part;
        if (line.size() > maxLine / 4 && line.toUtf8().size() > maxLine)
        {
            reader->report.error = "Trace line exceeds 1 MiB";
            return;
        }
        reader->process(line.toString());
    }
}

QString Capture::startSql() const
{
    return QStringLiteral("select /* %1_START */ 1 from dual").arg(marker);
}

QString Capture::stopSql() const
{
    return QStringLiteral("begin /* %1_STOP */ dbms_session.session_trace_disable; end;").arg(marker);
}

void Capture::append(qint64 number, bool ownSession, const QString &payload, bool cut)
{
    if (finished())
        return;
    const bool parsing = payload.startsWith("PARSING IN CURSOR #");
    if (!started)
    {
        if (payload == startSql() && !header.isEmpty() && headerOwned && ownSession)
        {
            started = true;
            closePrefix = "CLOSE #" + header.section('#', 1).section(' ', 0, 0) + ":";
            last = number;
            header.clear();
            return;
        }
        header = parsing ? payload : QString();
        headerOwned = ownSession;
        return;
    }
    // Records arrive in the order of the file. 19c gives some neighbors,
    // and 26ai the pieces of a long SQL text, the same number.
    if (!ownSession || number < 0 || number < last)
    {
        invalid = true;
        return;
    }
    last = number;
    if (!closePrefix.isEmpty())
    {
        if (payload.startsWith(closePrefix))
            closePrefix.clear();
        else if (parsing)
            invalid = true;
        return;
    }
    if (!header.isEmpty())
    {
        if (payload == stopSql())
        {
            done = true;
            return;
        }
        take(header);
        header.clear();
    }
    cuts += cut;
    const QString text = cut ? payload + QChar(0x2026) : payload;
    if (parsing)
        header = text;
    else
    {
        take(text);
        if (cut && reader->inSql)
            reader->gap = true;
    }
}

Report Capture::report(std::stop_token stop) const
{
    // A limit of the reader ends the reading before the end is found: what
    // was read is the capture's own, and the report says which limit.
    if (invalid || (!done && reader->report.error.isEmpty()))
    {
        Report missing;
        missing.error = QStringLiteral("The trace boundaries or record order could not be verified.");
        return missing;
    }
    if (stop.stop_requested())
    {
        Report canceled;
        canceled.canceled = true;
        return canceled;
    }
    auto result = Reader(*reader).finish();
    result.cuts = cuts;
    return result;
}
}
