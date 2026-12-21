// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportsession.h"

#include <QtCore/QJsonObject>
#include <QtCore/QObject>
#include <QtCore/QThread>

#include <atomic>
#include <functional>
#include <memory>

// The approvals the user gave, in TOra's settings (Import/Approvals): the
// one place an approval counts from. A recipe file that says "approved"
// without a record here is pending.
class toImportApprovalsSettings : public toImportApprovals
{
    public:
        bool given(const QString &digest) const override;
        void record(const QString &digest, const QString &at) override;
};

// Each import owns a worker thread for its session. Queue file and recipe work
// via run() while the UI displays the latest snapshot.
class toImportAssist : public QObject
{
        Q_OBJECT;
    public:
        struct Item
        {
            QString label;
            toImportSession::State state = toImportSession::Pending;
        };
        struct Row
        {
            QString id, op, on, cls, note, reason, summary;
            QJsonObject evidence;
            toImportSession::State state = toImportSession::Pending;
            QList<Item> items;
        };
        struct Snapshot
        {
            QList<Row> steps;
            QStringList declinedNote;       // what the proposer said of each
            QList<QJsonObject> declinedKeys;
            QStringList declined;   // "s1  trim on orders", the steps the user declined
            QStringList sources;    // "orders: orders.xlsx, 297 rows"
            QString stopped;        // an original was changed: why nothing runs
            QString scratch;        // the file of the scratch database
            int generation = 0;     // counts up with every change of the work copy
            QHash<QString, QStringList> headings;   // by working table, in the order of its columns
            QHash<QString, qint64> rows;
            QHash<QString, QString> files;          // by source: its file, with its folder
        };

        toImportAssist(const QString &folder, QObject *parent);
        ~toImportAssist() override;

        // What is done with the session on its thread; gives why not, or nothing
        using Work = std::function<QString(toImportSession &)>;
        // then: on the thread of context, with what work gave; left out when context is gone
        void run(const Work &work, QObject *context = nullptr, const std::function<void(const QString &)> &then = {});
        // Nothing handed over waits or runs
        bool idle() const { return Waiting.load() == 0; }

        QString folder() const { return Folder; }
        const Snapshot &snapshot() const { return Last; }

        // TOra's folder for scratch databases: in its data, never beside the user's files
        static QString scratchFolder();

    signals:
        void changed();
        // What the session did that the activity log keeps: approvals above all
        void logged(const QString &text);

    private:
        Snapshot take();

        QString Folder;
        QThread Thread;
        QObject *There;     // lives on the thread: what is posted to it runs there
        toImportApprovalsSettings Store;
        std::unique_ptr<toImportSession> Session;
        Snapshot Last;
        std::atomic<int> Waiting { 0 };
};
