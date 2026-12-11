// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonObject>
#include <QtCore/QList>
#include <QtCore/QMap>
#include <QtCore/QString>
#include <QtCore/QStringList>

// The import recipe, format version 1 (docs/RECIPE-FORMAT.md): what is in
// the file, read strictly and written the same way every time, and the
// digest an approval is tied to.
//
// Nothing here runs a step or knows a database. The operation keys of a
// step, its `where`, its evidence stay JSON: this class checks their names
// and types, toImportSteps gives them their meaning.
class toImportRecipe
{
        Q_DECLARE_TR_FUNCTIONS(toImportRecipe)
    public:
        enum { Version = 1, MaxSources = 50, MaxSteps = 500, MaxItems = 5000, MaxNote = 500 };

        struct Column
        {
            QString id;         // c1, c2 ...: never reused
            int position = 0;   // from 1, as first seen; for the reader only
            QString heading;
            QString kind;       // text number date datetime time boolean empty
        };
        struct Source
        {
            QString id;
            QString kind;       // xlsx csv table
            QString file;       // xlsx, csv: relative to the recipe's folder
            QString sha256;
            qint64 size = 0;
            QString sheet;      // xlsx
            QJsonObject csv;    // csv: delimiter quote encoding
            QJsonObject table;  // table: schema name columns session
            qint64 headerRow = 0, firstRow = 1, lastRow = 0;
            QList<Column> columns;
        };
        struct Approval
        {
            QString at;
            QString how;        // one group replay
            QString digest;
            QMap<QString, QString> sources;     // source id -> its sha256 then
            bool given() const { return !digest.isEmpty(); }
            QJsonObject toJson() const;
            static Approval fromJson(const QJsonObject &object);
        };
        struct Step
        {
            QString id;         // s1, s2 ...
            QString op;
            QString on;
            QJsonObject keys;   // the keys of the operation
            QJsonObject where;  // empty: every row
            QString note;
            QString cls;        // mechanical judgment; TOra's, never the proposer's
            QJsonObject evidence;
            Approval approved;
        };
        struct Load
        {
            QString id;         // l1 ...
            QString from;
            QString schema, name;
            QString mode;       // insert update merge delete
            QStringList keys;
            QJsonObject columns;    // table column -> {column} | {constant} | {sequence}
            QJsonObject options;    // as chosen in the window: good_rows_only, commit, every
            QJsonObject evidence;
            Approval approved;
        };
        struct Output
        {
            QString id;         // o1 ...
            QString kind;       // corrected fixit results
            QString from;
            QString file;
        };

        QString name, writtenBy, created, modified;
        QList<Source> sources;
        QList<Step> steps;
        QList<Load> loads;
        QList<Output> outputs;
        QJsonArray replays;

        // The file's text: the keys in the format's order, the same bytes
        // for the same recipe. Characters that cannot be seen are written
        // as \u escapes, so that a pair of a map shows what it holds.
        QByteArray write() const;
        // Strict: an unknown key, a missing one, a wrong type, a number
        // with a fraction, a later version are all refused, and `error`
        // says where. The recipe is unchanged then.
        bool read(const QByteArray &text, QString &error);
        // What read checks beyond the shape: ids, names of files, what
        // each step is on. Empty when sound.
        QString problem() const;

        const Source *source(const QString &id) const;
        Source *source(const QString &id);
        const Step *step(const QString &id) const;
        Step *step(const QString &id);
        // s<n>, l<n>, o<n>: one over the highest ever used here
        QString nextStepId() const;
        // the tables a step may be `on` after the steps before `before`
        // (all of them when it is -1): the sources and what stack and
        // combine made
        QStringList tablesBefore(int before = -1) const;
        // the sources a step reads, for its approval
        QStringList reads(const Step &step) const;

        // ---- operations
        static QStringList operations();
        static bool knownOperation(const QString &op);
        // Empty, or what is wrong with the step's keys and `where`
        static QString stepProblem(const Step &step);
        static QString whereProblem(const QJsonObject &where);
        static QJsonObject stepToJson(const Step &step);
        static bool stepFromJson(const QJsonObject &object, Step &step, QString &error);

        // ---- approvals
        // SHA-256, hex, of the step in canonical form: without note,
        // evidence, approved (at any depth) and the counts TOra adds to
        // items; keys sorted, no spaces, UTF-8
        static QString digest(const Step &step);
        // of one item of a judgment step: tied to the step it belongs to
        static QString itemDigest(const Step &step, const QJsonObject &item);
        static QString digest(const Load &load);

        // ---- names of files
        // A path inside the recipe's folder: relative, with "/", no ".."
        static bool validFile(const QString &file);
        // The absolute path of `file` under `folder`, or empty with
        // `error`: also when a link leads out of the folder
        static QString resolve(const QString &folder, const QString &file, QString &error);
};
