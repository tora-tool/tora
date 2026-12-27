// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "binaryio.h"
#include "core/tosqltrace.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstdio>

namespace
{
using namespace toSqlTrace;

QJsonArray waits(const QMap<QString, Wait> &events)
{
    QJsonArray result;
    for (auto it = events.cbegin(); it != events.cend(); ++it)
        result.append(QJsonObject{{"event", it.key()}, {"count", it->count},
                                  {"totalUs", it->total}, {"maxUs", it->maximum}});
    return result;
}

QJsonObject summary(const Report &report)
{
    QJsonObject result{{"statementElapsedUs", report.elapsed}, {"linesSkipped", report.skipped},
                       {"traceCutOff", report.truncated}, {"partial", report.partial()}};
    if (report.partial() || !report.elapsed || report.statements.isEmpty())
        return result;

    const Statement &lead = report.statements.first();
    result.insert("sqlId", lead.sqlId);
    result.insert("elapsedUs", lead.total.elapsed);
    result.insert("sharePercent", 100.0 * double(lead.total.elapsed) / double(report.elapsed));
    qint64 longest = 0;
    for (auto it = lead.waits.cbegin(); it != lead.waits.cend(); ++it)
    {
        if (it->total > longest)
        {
            longest = it->total;
            result.insert("largestNonIdleWait", it.key());
            result.insert("waitUs", longest);
        }
    }
    return result;
}

QJsonObject dump(const Report &report)
{
    QJsonArray statements;
    for (const Statement &st : report.statements)
    {
        QJsonArray calls, plans;
        for (const Call &call : st.calls)
            calls.append(QJsonObject{{"count", call.count}, {"cpuUs", call.cpu},
                                     {"elapsedUs", call.elapsed}, {"rows", call.rows}});
        for (const Plan &plan : st.plans)
        {
            QJsonArray rows;
            for (const auto &op : plan.operations)
                rows.append(QJsonObject{{"id", op.id}, {"parent", op.parent}, {"rows", op.rows},
                                        {"operation", op.operation},
                                        {"elapsedUs", op.elapsed < 0 ? QJsonValue() : QJsonValue(op.elapsed)}});
            plans.append(rows);
        }
        statements.append(QJsonObject{
            {"sqlId", st.sqlId}, {"sql", st.sql}, {"firstLine", st.firstLine}, {"lastLine", st.lastLine},
            {"depth", st.depth}, {"error", st.error}, {"cpuUs", st.total.cpu}, {"elapsedUs", st.total.elapsed},
            {"gets", st.total.gets}, {"reads", st.total.reads}, {"calls", calls}, {"waits", waits(st.waits)},
            {"plans", plans}});
    }
    return {{"summary", summary(report)}, {"partial", report.partial()}, {"truncated", report.truncated},
            {"skipped", report.skipped}, {"firstSkipped", report.firstSkipped},
            {"elapsedUs", report.elapsed}, {"statements", statements},
            {"idle", waits(report.idle)}, {"unclassified", waits(report.unclassified)},
            {"outside", waits(report.outside)}};
}

Report sample(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        Report failure;
        failure.error = file.errorString();
        return failure;
    }
    return read(file);
}

Report parse(QByteArray text, std::stop_token stop = {})
{
    QBuffer buffer(&text);
    buffer.open(QIODevice::ReadOnly);
    return read(buffer, stop);
}

int test(const QString &dir)
{
    // Keep these checks active in release builds as well.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #expr); return 1; } } while (false)
    const auto full = sample(dir + "/complete.txt");
    CHECK(!full.partial() && full.statements.size() == 3 && full.elapsed == 1092000);
    CHECK(full.idle.size() == 1 && full.idle.value("SQL*Net message from client").total == 16400000);
    CHECK(summary(full)["largestNonIdleWait"] == "db file sequential read");
    CHECK(summary(full)["waitUs"].toInteger() == 552000);
    const auto &first = full.statements.first();
    CHECK(first.sqlId == "9usnwhxk592q3" && first.sql.startsWith("SELECT d.department_name,\n"));
    CHECK(first.total.elapsed == 842000 && first.total.cpu == 184000);
    CHECK(first.total.gets == 12418 && first.total.reads == 97);
    CHECK(first.calls[Fetch].rows == 11 && first.calls[Fetch].count == 2);
    CHECK(first.waits.size() == 3 && !first.waits.contains("SQL*Net message from client"));
    const auto readWait = first.waits.value("db file sequential read");
    CHECK(readWait.total == 552000 && readWait.maximum == 22000 && readWait.count == 92);
    CHECK(first.plans.size() == 1 && first.plans.first().operations.size() == 5);
    const auto &scan = first.plans.first().operations.last();
    CHECK(scan.rows == 65 && scan.parent == 3 && scan.elapsed == 657000);
    CHECK(full.statements[1].calls[Execute].count == 3 && full.statements[1].plans.size() == 1);
    const auto partial = sample(dir + "/partial.txt");
    CHECK(partial.partial() && partial.truncated && partial.skipped == 1 && partial.firstSkipped > 0);
    CHECK(!summary(partial).contains("sharePercent") && !summary(partial).contains("sqlId"));
    CHECK(summary(partial)["linesSkipped"].toInteger() == 1 && summary(partial)["traceCutOff"].toBool());
    CHECK(partial.statements.size() == 1 && partial.elapsed == 842000);

    const QByteArray head = "PARSING IN CURSOR #9 dep=0\r\nselect 'café' from dual\r\nEND OF STMT\r\n";
    const QByteArray call = "EXEC #9:c=2,e=8,p=0,cr=1,cu=2,r=1,dep=0\n";
    const auto reused = parse(head + call + "BINDS #9:\n Bind#0\n value=\"private\"\n"
                              "WAIT #9: nam='unknown event' ela= 30000\n"
                              "WAIT #9: nam='SQL*Net message from dblink' ela= 3\n"
                              + head + call + "STAT #9 id=1 cnt=0 pid=0 pos=1 obj=0 op='FAST DUAL'\n"
                              + QByteArray(head).replace("dep=0", "dep=1") + "EXEC #9:c=6,e=200,p=0,cr=1,cu=0,r=2,dep=1\n");
    CHECK(!reused.partial() && reused.elapsed == 16 && reused.statements.size() == 3);
    CHECK(reused.statements.first().total.gets == 3 && reused.statements.first().sql.contains("café"));
    CHECK(reused.statements.first().waits.size() == 1 && reused.unclassified.size() == 1);
    CHECK(reused.statements[1].plans.size() == 1 && reused.statements[1].plans.first().operations.first().elapsed == -1);
    CHECK(!QJsonDocument(dump(reused)).toJson().contains("private"));
    // Another session, or a cursor closed before, does not lend its SQL.
    for (const QByteArray &between : {"*** SESSION ID:(8.3)\n", "CLOSE #9:c=1,e=2\n"})
    {
        const auto apart = parse(head + call + between + call);
        CHECK(!apart.partial() && apart.statements.size() == 2 && apart.elapsed == 16);
        CHECK(apart.statements.first().total.count == 1 && apart.statements.last().total.count == 1);
        CHECK(apart.statements.first().sql.isEmpty() != apart.statements.last().sql.isEmpty());
    }
    CHECK(parse(head + "EXEC #9:c=2,e=8,p=0,cu=2,r=1,dep=0\n").skipped == 1);
    CHECK(parse(head + call + "FETCH #9:c=0,e=9223372036854775807,p=0,cr=0,cu=0,r=1\n").skipped == 1);
    CHECK(parse(head + call.chopped(1)).truncated);
    CHECK(parse(head + "FETCH #9:c=2,e=8,p=0,cr=1,cu=2,r=1,dep=0\n"
               "WAIT #9: nam='SQL*Net message from client' ela= 90100\n").idle.size() == 1);
    CHECK(parse(head + "PARSE #9:c=2,e=bad\n").partial());
    CHECK(parse(head + "STAT #9 id=1 cnt=1 pid=0 op='FAST DUAL (cr=0 time=3 us)'\n"
               "STAT #9 id=1 cnt=1 pid=0 op='FAST DUAL (cr=0 time=4 us)'\n")
              .statements.first().plans.size() == 2);
    CHECK(parse(head + "*** DUMP FILE SIZE IS LIMITED TO 1024 BYTES ***\n").truncated);
    CHECK(parse(head + "PARSING IN CURSOR #9 dep=0\nselect 1\n").truncated);
    // "END OF STMT" as a line of the text itself: the length in the header
    // tells it from the server's. A length that counts more than came
    // (line ends of two bytes, a part left out) takes no record into the text.
    const auto sized = [](const QByteArray &text, qsizetype length) {
        return "PARSING IN CURSOR #9 len=" + QByteArray::number(length) + " dep=0\n" + text + "\nEND OF STMT\n";
    };
    const QByteArray inner = "select /* the marker is\nEND OF STMT\nin a caf\xc3\xa9 */ 1 from dual";
    const auto within = parse(sized(inner, inner.size()) + call);
    CHECK(!within.partial() && within.statements.size() == 1 && within.statements.first().sql == QString::fromUtf8(inner));
    CHECK(within.statements.first().calls[Execute].count == 1);
    const auto twice = parse(sized("select '\nEND OF STMT\nEND OF STMT\n' from dual", 43) + call);
    CHECK(!twice.partial() && twice.statements.first().sql.endsWith("STMT\n' from dual") && twice.statements.first().total.count == 1);
    const auto longer = parse(sized("select 1\nfrom dual", 40) + call);
    CHECK(!longer.partial() && longer.statements.size() == 1 && longer.statements.first().sql == "select 1\nfrom dual");
    CHECK(longer.statements.first().calls[Execute].count == 1);
    const auto last = parse(sized("select 1 from dual", 40));
    CHECK(!last.truncated && last.statements.size() == 1 && last.statements.first().sql == "select 1 from dual");
    // The text of a failed statement ends with its length, with the next
    // record when the length counts other bytes, or with the file.
    const QByteArray wrong = "PARSE ERROR #9:len=%1 dep=0 uid=7 oct=3 lid=7 tim=1 err=923\nselect 'caf\xc3\xa9'\n\n  frm dual\n";
    for (const char *length : {"26", "27", "28"})
    {
        const auto failed = parse(QByteArray(wrong).replace("%1", length) + "WAIT #9: nam='SQL*Net message to client' ela= 4\n"
                                  "CLOSE #9:c=0,e=1,dep=0\n" + head + call);
        CHECK(!failed.partial() && failed.statements.size() == 2 && failed.elapsed == 8);
        CHECK(failed.statements.last().error == 923 && failed.statements.last().waits.size() == 1);
        CHECK(failed.statements.last().sql.endsWith("\n\n  frm dual") && !failed.statements.first().error);
    }
    CHECK(!parse(QByteArray(wrong).replace("%1", "27")).partial());
    // Text that a record ends before its length is reached, however wide
    // its characters are, is marked as not whole.
    for (const char *length : {"29", "90"})
    {
        const auto shorter = parse(QByteArray(wrong).replace("%1", length) + "WAIT #9: nam='SQL*Net message to client' ela= 4\n" + head + call);
        CHECK(!shorter.partial() && shorter.statements.size() == 2 && shorter.statements.last().waits.size() == 1);
        CHECK(shorter.statements.last().sql.endsWith(QString::fromUtf8("\n\n  frm dual\u2026")));
    }
    // Lines of the text that look like the server's own stay in the text;
    // the server's line of "=" before the next statement ends it.
    const QByteArray ruled = "PARSE ERROR #9:len=%1 dep=0 uid=7 oct=3 lid=7 tim=1 err=923\nselect /*\n==========\n*** a title\n"
                             "===== and more =====\n*/ 1\n  frm dual\n";
    const auto own = parse(QByteArray(ruled).replace("%1", "70") + "=====================\n" + head + call);
    CHECK(!own.partial() && own.statements.size() == 2 && own.statements.last().error == 923);
    CHECK(own.statements.last().sql == "select /*\n==========\n*** a title\n===== and more =====\n*/ 1\n  frm dual");
    const auto early = parse(QByteArray(ruled).replace("%1", "70").replace("*** a title\n", "")
                             .replace("==========\n", "=====================\n" + head + call));
    CHECK(early.statements.size() == 2 && early.statements.last().sql == QString::fromUtf8("select /*\u2026"));
    CHECK(parse(QByteArray(ruled).replace("%1", "200") + "*** 2026-01-05T10:00:00.000000+00:00\n" + head + call)
              .statements.last().sql.endsWith(QString::fromUtf8("frm dual\u2026")));
    CHECK(parse(QByteArray(wrong).replace("%1", "90")).truncated);
    CHECK(parse(QByteArray(wrong).replace("%1", "bad")).partial());
    const auto thrown = parse(head + "ERROR #9:err=1476 tim=5\n" + call);
    CHECK(!thrown.partial() && thrown.statements.first().error == 1476);
    CHECK(parse(head + call + "ERROR #9:err=bad\n").skipped == 1);
    // Calls for LOBs, a commit's wait, and cursors opened before the trace.
    const auto outside = parse(head + call + "LOBREAD: type=TEMPORARY LOB,bytes=2,c=0,e=18,p=0,cr=0,cu=0,tim=1\n"
                               "LOBREAD: type=PERSISTENT LOB,bytes=2,c=0,e=20,p=0,cr=0,cu=0,tim=2\n"
                               "WAIT #0: nam='log file sync' ela= 700 p1=0\n"
                               "WAIT #0: nam='SQL*Net message from client' ela= 5 p1=0\n"
                               "STAT #8 id=1 cnt=0 pid=0 op='FAST DUAL (cr=0 time=3 us)'\n"
                               "FETCH #8:c=2,e=5,p=0,cr=1,cu=0,r=1,dep=0\n");
    CHECK(!outside.partial() && outside.elapsed == 13 && outside.statements.size() == 2);
    CHECK(outside.outside.size() == 2 && outside.outside.value("LOBREAD").count == 2 && outside.outside.value("LOBREAD").total == 38);
    CHECK(outside.outside.value("log file sync").total == 700 && outside.idle.size() == 1);
    CHECK(outside.statements.last().sql.isEmpty() && outside.statements.last().calls[Fetch].rows == 1);
    const auto untimed = parse(head + call + "LOBREAD: type=TEMPORARY LOB,bytes=2,c=0,e=bad\n");
    CHECK(untimed.skipped == 1 && untimed.outside.isEmpty());
    const auto cached = parse(head + "CLOSE #9:c=0,e=1\n"
                              "PARSE #9:c=1,e=2,p=0,cr=0,cu=0,r=0,dep=0\n"
                              "WAIT #9: nam='db file scattered read' ela= 4\n" + call);
    CHECK(!cached.partial() && cached.elapsed == 10 && cached.statements.size() == 2);
    CHECK(cached.statements.first().sqlId.isEmpty() && cached.statements.first().sql.isEmpty());
    CHECK(cached.statements.first().calls[Execute].rows == 1 && cached.statements.first().waits.size() == 1);
    CHECK(cached.statements.last().total.count == 0);
    // A cursor the session keeps after its close runs again under the same
    // number, without its SQL: one statement, however often.
    const QByteArray kept = "CLOSE #9:c=0,e=1,dep=0,type=3\n";
    const QByteArray again = "WAIT #9: nam='db file scattered read' ela= 4\n"
                             "EXEC #9:c=2,e=8,p=0,cr=1,cu=2,r=1,dep=0,plh=77\n";
    const auto loop = parse(head + (again + kept).repeated(100000));
    CHECK(!loop.partial() && loop.statements.size() == 1 && loop.outside.isEmpty());
    CHECK(loop.statements.first().sql.contains("café") && loop.statements.first().calls[Execute].count == 100000);
    CHECK(loop.statements.first().waits.value("db file scattered read").count == 100000 && loop.elapsed == 800000);
    // Not so a cursor that was freed, a call that names another plan, or
    // SQL that is given again.
    const auto freed = parse(head + again + "CLOSE #9:c=0,e=1,dep=0,type=0\n" + again);
    CHECK(!freed.partial() && freed.statements.size() == 2 && freed.outside.size() == 1);
    const auto other = parse(head + again + kept + QByteArray(again).replace("plh=77", "plh=78"));
    CHECK(!other.partial() && other.statements.size() == 2);
    CHECK(other.statements.first().sql.isEmpty() != other.statements.last().sql.isEmpty());
    const auto given = parse(head + again + kept + QByteArray(head).replace("café", "tea") + again);
    CHECK(!given.partial() && given.statements.size() == 2);
    CHECK(given.statements.first().calls[Execute].count == 1 && given.statements.last().calls[Execute].count == 1);
    // SQL with an SQL ID is one statement however often the server is given
    // it, with its runs and parses added up: more often than there may be
    // statements, and with more text than may be kept.
    const QByteArray named = "PARSING IN CURSOR #9 len=12 dep=0 uid=7 oct=3 sqlid='9usnwhxk592q3'\nselect 1 tea\nEND OF STMT\n";
    const QByteArray ran = "PARSE #9:c=1,e=2,p=0,cr=0,cu=0,mis=0,r=0,dep=0,plh=77\n"
                           "EXEC #9:c=2,e=8,p=0,cr=1,cu=2,r=1,dep=0,plh=77\nCLOSE #9:c=0,e=1,dep=0,type=0\n";
    const auto often = parse((named + ran).repeated(120000));
    CHECK(!often.partial() && often.statements.size() == 1 && often.elapsed == 1200000);
    CHECK(often.statements.first().calls[Execute].count == 120000 && often.statements.first().calls[Parse].count == 120000);
    CHECK(often.statements.first().sql == "select 1 tea" && often.statements.first().plan == 77);
    const QByteArray wide = QByteArray(named).replace("len=12", "len=40011").replace("tea", "tea" + QByteArray(39999, 'x'));
    const auto much = parse((wide + ran).repeated(1000));
    CHECK(!much.partial() && much.statements.size() == 1 && much.statements.first().calls[Execute].count == 1000);
    // Another plan, and another depth, is a statement of its own; each
    // plan has its runs, in whatever order they came.
    const QByteArray second = QByteArray(ran).replace("plh=77", "plh=78").replace("e=8", "e=9");
    const auto plans = parse(named + ran + named + second + named + ran + named + second + named + second);
    CHECK(!plans.partial() && plans.statements.size() == 2 && plans.statements.first().sql == plans.statements.last().sql);
    CHECK(plans.statements.first().plan == 78 && plans.statements.first().calls[Execute].count == 3
          && plans.statements.first().calls[Execute].elapsed == 27);
    CHECK(plans.statements.last().plan == 77 && plans.statements.last().calls[Execute].count == 2);
    const auto deep = parse(named + ran + QByteArray(named + ran).replace("dep=0", "dep=1"));
    CHECK(!deep.partial() && deep.statements.size() == 2 && deep.statements.first().depth != deep.statements.last().depth);
    // A cursor opened before the trace is one statement too.
    const auto before = parse("*** SESSION ID:(8.3)\n" + (again + kept).repeated(3));
    CHECK(!before.partial() && before.statements.size() == 1 && before.statements.first().calls[Execute].count == 3);
    const auto idleOnly = parse(head + call + "WAIT #9: nam='SQL*Net message from client' ela= 90100\n");
    CHECK(!summary(idleOnly).contains("largestNonIdleWait"));
    CHECK(summary(parse(head + call + "bad record\n"))["linesSkipped"].toInteger() == 1);
    CHECK(summary(parse(head + call.chopped(1)))["traceCutOff"].toBool());
    auto large = parse(head + call.repeated(25000));
    CHECK(!large.partial() && large.elapsed == 200000 && large.statements.first().total.rows == 25000);
    CHECK(parse(head + "*** TRACE FILE TRUNCATED ***\n").truncated);
    CHECK(!parse(QByteArray(1024 * 1024 + 2, 'x')).error.isEmpty());
    CHECK(!sample(dir + "/does-not-exist").error.isEmpty());
    std::stop_source cancel;
    cancel.request_stop();
    CHECK(parse(head, cancel.get_token()).canceled);
    Capture capture;
    capture.append(1, false, "PARSING IN CURSOR #8 dep=0");
    capture.append(2, false, "previous session");
    capture.append(3, true, "PARSING IN CURSOR #10 dep=0");
    capture.append(4, true, capture.startSql());
    capture.append(5, true, "END OF STMT");
    capture.append(6, true, "CLOSE #10:c=0,e=0");
    capture.append(7, true, "PARSING IN CURSOR #9 dep=0");
    capture.append(8, true, "select 1 from dual");
    capture.append(9, true, "END OF STMT");
    capture.append(10, true, "FETCH #9:c=1,e=10,p=0,cr=0,cu=0,r=1,dep=0");
    CHECK(!capture.report().error.isEmpty());
    Capture mixed = capture, backward = capture, shared = capture;
    mixed.append(11, false, "CLOSE #9:c=0,e=1");
    CHECK(mixed.finished() && !mixed.report().error.isEmpty());
    backward.append(9, true, "CLOSE #9:c=0,e=1");
    CHECK(backward.finished() && !backward.report().error.isEmpty());
    // Neighbors with one number, as 19c gives them, and SQL text that came in
    // three pieces with 96 bytes missing after each of the first two.
    shared.append(10, true, "CLOSE #9:c=0,e=1");
    shared.append(10, true, "PARSING IN CURSOR #9 dep=0");
    shared.append(10, true, "select '" + QString(3992, 'x'), true);
    shared.append(10, true, QString(4000, 'y'), true);
    shared.append(11, true, "z' from dual");
    shared.append(11, true, "END OF STMT");
    shared.append(12, true, "EXEC #9:c=1,e=7,p=0,cr=0,cu=0,r=1,dep=0");
    shared.append(12, true, "STAT #9 id=1 cnt=1 pid=0 op='FAST DUAL (cr=0 time=3 us)'");
    shared.append(13, true, "PARSING IN CURSOR #10 dep=0");
    shared.append(13, true, shared.stopSql());
    const auto pieces = shared.report();
    CHECK(shared.finished() && !pieces.partial() && pieces.cuts == 2 && pieces.statements.size() == 2);
    CHECK(pieces.elapsed == 17 && pieces.statements.last().plans.size() == 1);
    CHECK(pieces.statements.last().sql.contains(QString::fromUtf8("xx\u2026\nyy"))
          && pieces.statements.last().sql.endsWith(QString::fromUtf8("yy\u2026\nz' from dual")));
    // A failed statement whose missing part the capture has marked gets no
    // second mark at its end.
    Capture marked = capture;
    marked.append(10, true, "CLOSE #9:c=0,e=1");
    marked.append(11, true, "PARSE ERROR #9:len=9000 dep=0 uid=7 oct=3 lid=7 tim=1 err=923");
    marked.append(12, true, "select '" + QString(3992, 'x'), true);
    marked.append(12, true, "z' frm dual");
    marked.append(13, true, "WAIT #9: nam='SQL*Net message to client' ela= 4");
    marked.append(14, true, "PARSING IN CURSOR #10 dep=0");
    marked.append(14, true, marked.stopSql());
    const auto once = marked.report();
    CHECK(marked.finished() && !once.partial() && once.cuts == 1 && once.statements.size() == 2);
    CHECK(once.statements.last().error == 923 && once.statements.last().sql.count(QChar(0x2026)) == 1
          && once.statements.last().sql.endsWith("z' frm dual"));
    // More records than 32 MB hold: they are read as they arrive.
    Capture big = capture;
    const QString wait = "WAIT #9: nam='db file sequential read' ela= 10 file#=1 block#=2 blocks=1 obj#=3 tim=123456789";
    qint64 bytes = 0;
    for (int i = 0; i < 450000; ++i, bytes += wait.size() + 1)
        big.append(11 + i, true, wait);
    big.append(500000, true, "PARSING IN CURSOR #10 dep=0");
    CHECK(!big.finished());
    big.append(500001, true, big.stopSql());
    const auto whole = big.report();
    CHECK(bytes > 32 * 1024 * 1024 && big.finished() && !whole.partial() && whole.statements.size() == 1);
    CHECK(whole.statements.first().waits["db file sequential read"].count == 450000 && whole.elapsed == 10);
    // A limit of the reader's own ends the reading, and is named.
    Capture texts = capture;
    texts.append(11, true, "PARSING IN CURSOR #7 dep=0");
    for (int i = 0; i < 9000 && !texts.finished(); ++i)
        texts.append(12 + i, true, QString(4000, 'x'));
    CHECK(texts.finished() && texts.report().error == "SQL text limit reached");
    capture.append(10, true, "STAT #9 id=1 cnt=1 pid=0 op='FAST DUAL (cr=0 time=3 us)'");
    capture.append(11, true, "PARSING IN CURSOR #10 dep=0");
    capture.append(12, true, capture.stopSql());
    capture.append(13, false, "unrelated session");
    const auto bounded = capture.report();
    CHECK(capture.finished() && !bounded.partial() && bounded.statements.size() == 1);
    CHECK(bounded.elapsed == 10 && bounded.statements.first().plans.size() == 1);

    return 0;
}
}

int main(int argc, char **argv)
{
    useBinaryStandardStreams();
    QCoreApplication app(argc, argv);
    const auto args = app.arguments();
    if (args.size() == 3 && args[1] == "--test")
        return test(args[2]);
    if (args.size() != 2)
    {
        std::fprintf(stderr, "Usage: sqltracedump FILE\n");
        return 2;
    }
    const Report report = sample(args[1]);
    if (!report.error.isEmpty() || report.statements.isEmpty())
    {
        std::fprintf(stderr, "%s\n", report.error.isEmpty() ? "No complete SQL found" : qPrintable(report.error));
        return 1;
    }
    const auto json = QJsonDocument(dump(report)).toJson();
    return std::fwrite(json.constData(), 1, size_t(json.size()), stdout) == size_t(json.size()) ? 0 : 1;
}
