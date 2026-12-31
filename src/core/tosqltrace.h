// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QByteArray>
#include <QIODevice>
#include <QMap>
#include <QList>
#include <QString>
#include <array>
#include <atomic>
#include <memory>

namespace toSqlTrace
{
    // A request to stop, shared by the one who asks and the reader that
    // looks: std::stop_source and std::stop_token, with their names, for
    // the C++ libraries TOra is built with that do not have them.
    class StopToken
    {
    public:
        // (one made by itself is never asked to stop)
        bool stop_requested() const { return flag && flag->load(); }

    private:
        friend class StopSource;
        std::shared_ptr<std::atomic<bool>> flag;
    };

    class StopSource
    {
    public:
        StopSource() : flag(std::make_shared<std::atomic<bool>>(false)) {}
        void request_stop() { flag->store(true); }
        StopToken get_token() const
        {
            StopToken token;
            token.flag = flag;
            return token;
        }

    private:
        std::shared_ptr<std::atomic<bool>> flag;
    };

    // Keep Oracle's microseconds until display. A missing row-source time
    // differs from an observed zero.
    struct Call
    {
        qint64 count = 0, elapsed = 0, cpu = 0, rows = 0, gets = 0, reads = 0;
    };

    struct Wait
    {
        qint64 count = 0, total = 0, maximum = 0;
    };

    struct Operation
    {
        qint64 id, parent, rows, elapsed;
        QString operation;
    };

    struct Plan
    {
        qint64 line;
        QList<Operation> operations;
    };

    enum Phase { Parse, Execute, Fetch };
    struct Statement
    {
        QString sqlId, sql;
        qint64 firstLine = 0, lastLine = 0, depth = 0;
        qint64 error = 0;   // the ORA- number of its last failure
        qint64 plan = 0;    // the hash value of the plan it ran with, when the trace gives one
        std::array<Call, 3> calls;
        Call total;
        QMap<QString, Wait> waits;
        QList<Plan> plans;
    };

    struct Report
    {
        QList<Statement> statements;
        // outside: LOB calls and non-idle waits that belong to no statement
        QMap<QString, Wait> idle, unclassified, outside;
        qint64 elapsed = 0, skipped = 0, firstSkipped = 0, cuts = 0;
        bool truncated = false, canceled = false;
        QString error;

        bool partial() const { return truncated || skipped || canceled || !error.isEmpty(); }
    };

    // SQL with an SQL ID is one entry however often the server was given it,
    // with its calls added up. It is an entry of its own for each plan it ran
    // with and for each depth, so that different plans and recursive
    // executions are not merged. A cursor without an SQL ID stays by itself.
    Report read(QIODevice &source, StopToken stop = {});
}

namespace toSqlTrace
{
    struct Reader;

    // Decode only the records bracketed by this capture. Diagnostic files
    // can contain previous uses of the same server process. The records are
    // read as they arrive, so a capture has no size of its own to outgrow.
    class Capture
    {
    public:
        Capture();
        Capture(const Capture &other);
        Capture &operator=(const Capture &other);
        ~Capture();
        QString startSql() const;
        QString stopSql() const;
        // cut: the server left out what follows this payload
        void append(qint64 line, bool ownSession, const QString &payload, bool cut = false);
        // Nothing more is taken: the end was found, the order broke, or
        // the reader met one of its limits.
        bool finished() const;
        Report report(StopToken stop = {}) const;

    private:
        void take(const QString &text);
        QString marker, header, closePrefix;
        std::unique_ptr<Reader> reader;
        qint64 last = -1, cuts = 0;
        bool started = false, done = false, invalid = false, headerOwned = false;
    };
}
