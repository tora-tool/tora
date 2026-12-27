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
#include <stop_token>

namespace toSqlTrace
{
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

    // A separate entry for each cursor generation avoids merging different
    // plans or recursive executions that happen to have the same SQL ID.
    Report read(QIODevice &source, std::stop_token stop = {});
}

namespace toSqlTrace
{
    // Decode only the records bracketed by this capture. Diagnostic files
    // can contain previous uses of the same server process.
    class Capture
    {
    public:
        Capture();
        QString startSql() const;
        QString stopSql() const;
        // cut: the server left out what follows this payload
        void append(qint64 line, bool ownSession, const QString &payload, bool cut = false);
        bool finished() const { return done || invalid; }
        Report report(std::stop_token stop = {});

    private:
        QString marker, header, closePrefix;
        QByteArray data;
        qint64 last = -1, cuts = 0;
        bool started = false, done = false, invalid = false, headerOwned = false;
    };
}
