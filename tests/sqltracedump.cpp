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
            {"depth", st.depth}, {"cpuUs", st.total.cpu}, {"elapsedUs", st.total.elapsed},
            {"gets", st.total.gets}, {"reads", st.total.reads}, {"calls", calls}, {"waits", waits(st.waits)},
            {"plans", plans}});
    }
    return {{"summary", summary(report)}, {"partial", report.partial()}, {"truncated", report.truncated},
            {"skipped", report.skipped}, {"firstSkipped", report.firstSkipped},
            {"elapsedUs", report.elapsed}, {"statements", statements},
            {"idle", waits(report.idle)}, {"unclassified", waits(report.unclassified)}};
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
    CHECK(parse(head + call + "*** SESSION ID:(8.3)\n" + call).skipped == 1);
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
    CHECK(parse(head + "CLOSE #9:c=1,e=2\n" + call).skipped == 1);
    const auto cached = parse(head + "CLOSE #9:c=0,e=1\n"
                              "PARSE #9:c=1,e=2,p=0,cr=0,cu=0,r=0,dep=0\n"
                              "WAIT #9: nam='db file scattered read' ela= 4\n" + call);
    CHECK(!cached.partial() && cached.elapsed == 10 && cached.statements.size() == 2);
    CHECK(cached.statements.first().sqlId.isEmpty() && cached.statements.first().sql.isEmpty());
    CHECK(cached.statements.first().calls[Execute].rows == 1 && cached.statements.first().waits.size() == 1);
    CHECK(cached.statements.last().total.count == 0);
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
