// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toqueryremarks.h"
#include "core/toconnectionlife.h"
#include "core/tocsvreader.h"
#include "core/toimportcheck.h"
#include "core/toimportcopy.h"

#include <QtCore/QMetaType>
#include <QtCore/QObject>
#include <QtCore/QJsonArray>

#include <functional>
#include <memory>

class toConnection;
class QThread;

// The file an import reads, and which of its rows
struct toImportFile
{
    QString path;
    bool csv = true;                // else a workbook
    QChar delimiter;                // csv: the user's; none: as found in the file
    int encoding = -1;              // csv: a toCsvReader::Encoding, the user's; -1: as found in the file
    QString sheet;                  // a workbook: the name of the sheet; none: its first one
    qint64 headerRow = 0;           // the row of the headings; 0 for none
    qint64 firstRow = 1;            // the first row of data
    qint64 lastRow = 0;             // the last one; 0 for the end of the file
    // A workbook: formula results it does not confirm are taken, on the
    // user's word, given for the file of this SHA-256 and no other
    QByteArray takeUnconfirmedOf;
    // A working table of an assisted import in place of a file: the
    // scratch database and the table's id. `path` then only names what
    // is written beside the user's files (the reject file).
    QString scratch, scratchTable;

    static bool isWorkbook(const QString &path);
};

struct toImportPreview
{
    QString error;
    QList<toImportReader::Sheet> sheets;
    toCsvReader::Format format;     // csv: as detected, or as given
    QList<toImportRow> rows;        // the first rows of the file, from its row 1
    int columns = 0;                // the widest of them

    void add(const toImportRow &row)
    {
        columns = qMax(columns, int(row.values.size()));
        rows << row;
    }
};

// What a check read: a sum over the row of headings and the wanted rows of the file. A load given
// it refuses a file that no longer reads the same.
struct toImportRowsSeen
{
    bool known = false;
    quint64 a = 0, b = 0;
    qint64 rows = 0;
};

struct toImportOptions
{
    enum Commit { AtEnd, EveryN, Never };
    enum Before { Keep, DeleteAll, Truncate };
    toImport::Mode mode = toImport::Insert;
    bool goodOnly = false;          // failing rows are left out and written to the reject file; else one failure loads nothing
    Commit commit = AtEnd;
    int every = 1000;
    Before before = Keep;
    bool reuseStorage = false;      // Oracle's TRUNCATE ... REUSE STORAGE
    bool toFile = false;            // statements written to sqlFile, nothing sent
    QString sqlFile;
    toImportRowsSeen checked;       // from the check the user saw; not known: the file is loaded as it reads
};

// A row as the grid shows it
struct toImportShownRow
{
    qint64 number = 0;
    QStringList values;             // per table column: as sent, or as read where it failed
    QList<int> failed;              // the table columns that failed
    QStringList reasons;
};

struct toImportCheckResult
{
    QString error;                  // the file could not be read to its end
    bool canceled = false;
    qint64 rows = 0, failingRows = 0, failures = 0;
    QList<toImport::Failure> first; // the first failures, 500 at most
    QList<toImport::Checker::Count> counts;
    QList<toImport::Suggestion> readings;   // per table column: its format as every row of the file has it (toImport::Reading)
    QList<toImportShownRow> sample;         // the first rows
    QList<toImportShownRow> failingSample;  // the first failing rows
    toImportRowsSeen seen;          // for the load that follows
    toImportUnconfirmed unconfirmed;        // formula results the file does not confirm, in the rows read
    QByteArray hash;                // a workbook: the SHA-256 of the file the check read
    // The table is not as the check was given it: as it is now. Nothing was checked.
    bool tableChanged = false;
    toImport::Table table;
    toImportPreview read;           // the file as this check read it: it may have been saved again since the preview
};

struct toImportLoadResult
{
    QString error;                  // why the load stopped, or nothing
    qint64 errorRow = 0;            // the row of the file it stopped at
    bool canceled = false;
    qint64 rows = 0;                // read
    qint64 done = 0;                // statements that ran (or were written)
    qint64 rejected = 0;            // left out
    qint64 unmatched = 0;           // update, delete: rows of the file that matched no row of the table
    qint64 several = 0;             // update, delete, merge: rows of the file that changed more than one row of the table
    qint64 extra = 0;               // the rows of the table those changed beyond one each
    qint64 committedSeveral = 0;    // `several`, `extra` and `unmatched` of the rows in `committed`
    qint64 committedExtra = 0;
    qint64 committedUnmatched = 0;
    qint64 committed = 0;           // of `done`, in the table for good
    qint64 committedTo = 0;         // the last row of the file that is committed
    bool commitFailed = false;      // a commit failed: the rows after committedTo, up to uncertainTo, may or may not be in the table
                                    // (uncertainTo also after a rollback of which it is not known what it took back: undo)
    qint64 uncertainTo = 0;
    bool uncommitted = false;       // the session is kept: commit() or rollback() ends it
    QString rejectFile, sqlFile;
    QString rejectProblem;          // the reject file could not be written whole: rejectFile is then empty
    qint64 emptied = -1;            // rows the table had before it was emptied; -1: not emptied
    bool emptiedForGood = false;    // by a TRUNCATE no rollback brings back (not PostgreSQL's), or in a table without transactions
    toImport::Undo undo = toImport::Undoable;   // the table's answer (toImport::Table::undo) for this load. NotUndoable: every row
                                    // stored was in for good at once. UndoNotKnown: what a rollback took back is not known.
    QString engine;                 // the table's storage engine, where it has one that was read
    qint64 skipped = 0;             // of `rejected`: rows the database took and did not store
    toQueryRemarks remarks;         // the server's warnings on the statements that stored rows: how many, and the first that differ
    double seconds = 0;

    // The server's warnings count where rows of the load stay or wait
    bool warned() const { return !remarks.isEmpty() && (uncommitted || committed > 0 || (undo == toImport::NotUndoable && done > 0)); }
    // Rows of the table that were changed, as the database counted them: a
    // key that several rows have changes each of them for one row of the file.
    qint64 tableRows() const { return done - unmatched + extra; }
    // The same of what is committed: `committed` counts rows of the file
    qint64 committedTableRows() const { return committed - committedUnmatched + committedExtra; }
};

Q_DECLARE_METATYPE(toImportPreview)
Q_DECLARE_METATYPE(toImportCheckResult)
Q_DECLARE_METATYPE(toImportLoadResult)
Q_DECLARE_METATYPE(toImport::Table)

// Serialize file reads, column discovery, validation and loading off the UI
// thread. Signal completion on the object's thread. Loads use a dedicated pool
// loan.
class toImportEngine : public QObject
{
        Q_OBJECT;
    public:
        toImportEngine(toConnection &connection, QObject *parent);
        ~toImportEngine() override;

        bool busy() const;
        // Each returns false, and does nothing, while another runs
        enum { PreviewRows = 200 };
        bool preview(const toImportFile &file, int rows = PreviewRows);
        bool describe(const QString &schema, const QString &table);
        bool check(const toImportFile &file, const toImport::Table &table, const toImport::Mapping &mapping, toImport::Mode mode, int fileColumns);
        bool load(const toImportFile &file, const toImport::Table &table, const toImport::Mapping &mapping, const toImportOptions &options,
                  int fileColumns, const QStringList &headings);
        // Stops a check or a load: the statement that runs is broken off
        void cancel();
        // The same for whoever must not wait: the break is sent from a thread of its own, since on a
        // dead network sending it can itself stand still
        void cancelApart();
        // A commit or rollback of the rows loaded is under way
        bool ending() const;
        // Ends the engine in place of delete: it waits a while for the statement under way, and if the
        // database does not answer, the engine lives on by itself until its thread ends. The caller
        // is never held for longer than that while.
        void letGo();
        static int letGoWait();     // milliseconds

        // A load that was not committed keeps its session
        bool uncommitted() const;
        bool commit();
        bool rollback();
        // What the session of a load not committed sees in a table: how many
        // rows, and the first of them. Reads only. Ends with looked().
        bool look(const QString &table, int rows);

        // The rows the last load put into the table for good (inserted,
        // updated or merged, and committed) can be written out as a copy
        // of the file: exactly those rows, as they went in.
        bool copyKnown() const;
        // Whether Windows-1252 holds every value of those rows
        bool copyFits1252() const;
        // Writes that copy: a workbook, or a text file as `text` says.
        // Ends with copySaved().
        bool saveCopy(const QString &path, bool workbook, const toImportCopy::Text &text);

        // The dialect of a connection, or false if it is none the import knows
        static bool dialectOf(const toConnection &connection, toImport::Dialect &dialect);
        // "schema.table" as typed, with or without quotes, into its parts
        // as the dictionary names them; no schema typed: the connection's
        static void tableName(const toConnection &connection, const QString &typed, QString &schema, QString &table);
        // The table's columns, read in the caller's thread (not the UI's)
        static toImport::Table readTable(toConnection &connection, const QString &schema, const QString &table);

    signals:
        void previewed(const toImportPreview &preview);
        void described(const toImport::Table &table);
        void checked(const toImportCheckResult &result);
        // rows read so far, failing or rejected, statements done
        void progress(qint64 rows, qint64 failing, qint64 done);
        void loaded(const toImportLoadResult &result);
        void transactionEnded(bool committed, const QString &error);
        void looked(qint64 count, const QJsonArray &columns, const QJsonArray &rows, const QString &error);
        void copySaved(const QString &path, qint64 rows, const QString &error);

    private:
        struct State;
        bool start(std::function<void()> work);
        toConnection &Connection;
        toConnectionUse Use;    // its threads borrow after they have started
        std::shared_ptr<State> S;
        QThread *Thread = nullptr;
};
