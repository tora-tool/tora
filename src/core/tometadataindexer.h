// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"
#include "core/tometadataindexrows.h"

#include <QtCore/QElapsedTimer>
#include <QtCore/QObject>

#include <functional>
#include <memory>

class toConnection;
class toSQL;
class QThread;

/** Builds the local index of a connection's database and keeps it current.
 *
 * It reads the dictionary with fixed statements on ALL_ views, in the
 * background and one after the other, and has them written to the file by a
 * thread of its own, so that the program stays usable while a large schema
 * is read. What is indexed: the schema of the user connected as, and those
 * added for the connection.
 *
 * A build replaces a schema in one transaction: until it is committed, the
 * index answers with what it had.
 */
class TORA_EXPORT toMetadataIndexer : public QObject
{
        Q_OBJECT;
    public:
        /** The one of a connection; made when first asked for, gone with the connection */
        static toMetadataIndexer &of(toConnection &connection);
        ~toMetadataIndexer();

        /** For a connection that has just been made: find out which
         * database it is to; if there is an index for it, bring it up to
         * date; if there is none, ask whether to build one, unless the user
         * has said never to for this connection. */
        void start();

        /** The index to read from, or null if there is none (yet) */
        toMetadataIndex *index() const;
        /** Which database this is has been found out; nothing below works before */
        bool identified() const;
        bool busy() const;

        /** The file the index is or would be in */
        QString file() const;
        /** Which database this is, whoever is connected and however: its
         * DBID (of the container, in a PDB), or "name-" and its name where
         * that cannot be asked for. Empty until identified. */
        QString database() const;
        /** The schema of the user connected as */
        QString ownSchema() const;
        /** The schemas indexed besides that; kept in the settings for the database and user */
        QStringList extraSchemas() const;
        void setExtraSchemas(const QStringList &schemas);
        /** The user has said never to ask to build an index for this connection */
        bool neverAsk() const;
        void setNeverAsk(bool never);
        /** What the last build or refresh did, for the user */
        QString lastResult() const;

        /** Read every schema anew */
        void build();
        /** Read what has changed since the index was written, going by LAST_DDL_TIME;
         * schemas that are new to the list are read, those taken off it removed */
        void refresh();
        /** Delete the file */
        void remove();

    signals:
        /** @param done steps finished @param total steps known of so far @param what the step under way */
        void progress(int done, int total, const QString &what);
        /** A build or refresh is over */
        void finished(const QString &result, bool ok);
        /** The index has other content now, or is there, or gone */
        void changed();

    private:
        explicit toMetadataIndexer(toConnection &connection);

        typedef toMetadataIndexRows::Rows Rows;
        typedef toMetadataIndexRows::Step Step;
        // One piece of work; it calls "next" when it is done
        typedef std::function<void()> Task;
        class Writer;

        void fetch(const toSQL &sql, const QStringList &binds, int width, std::function<void(bool ok, const Rows &)> done);
        void write(std::function<void(toMetadataIndex &)> job);
        void identify(std::function<void()> then);
        void ask();
        void run(bool full);
        void queueBuild(const QString &schema, bool atFront);
        void queueRefresh(const QString &schema);
        void queueStep(Step step, const QString &schema, const QString &object, const QString &what, qsizetype at);
        void next();
        void fail(const QString &why);
        void commitOrFail(class toMetadataIndex &index, const QString &schema, int generation);
        void end();
        QString settingsKey(const QString &name) const;

        toConnection &m_connection;
        QString m_file;
        QString m_database;
        QString m_identity;     // whose index the file is, as the file itself names it
        std::unique_ptr<toMetadataIndex> m_index; // read through, in the thread of the program
        QThread *m_thread = nullptr;
        Writer *m_writer = nullptr;               // written through, in m_thread
        QList<Task> m_queue;
        bool m_busy = false, m_full = false;
        bool m_again = false;   // a check was asked for while one ran: the dictionary may have changed after its reading
        bool m_builtSchema = false; // this run built every schema from nothing
        int m_done = 0, m_total = 0;
        // counts builds and removals: what arrives for an earlier one is dropped
        int m_generation = 0;
        QElapsedTimer m_timer;
        QString m_lastResult;
};
