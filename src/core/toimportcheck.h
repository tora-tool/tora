// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toimportreader.h"

#include <QtCore/QChar>
#include <QtCore/QHash>
#include <QtCore/QList>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QStringList>

#include <memory>
#include <utility>

// Validate and convert input using supplied dictionary rows. Keep this
// independent of database, file and configuration access
// (tests/importchecktest.cpp).
namespace toImport
{
    enum Dialect { Oracle, MySql, MariaDb, PostgreSql };

    // A column of the table loaded into
    struct Column
    {
        enum Kind
        {
            Text,       // characters, up to length (none: as long as it likes)
            Number,     // exact or floating, see precision and scale
            Date,       // a day
            DateTime,   // a day and a time, to `fraction` digits of a second
            Time,       // a time of day
            Boolean,
            Enum,       // one of `values`
            Set,        // any of `values` (MySQL), written with commas
            Other,      // a type TOra does not check (uuid, inet, json...): sent as text, the database judges
            Unsupported // a type that cannot be loaded from a file (bytes, objects)
        };
        QString name;
        QString type;           // as the user knows it: "VARCHAR2(20 CHAR)", "decimal(8,2) unsigned"
        Kind kind = Text;
        int length = -1;        // Text: the most characters or bytes; -1 for none
        bool bytes = false;     // Text: length counts bytes, not characters
        int precision = -1;     // Number: the most digits in all; -1 for any
        int scale = -1;         // Number: the most digits after the point (may be negative, Oracle); -1 with precision -1 for any
        bool floating = false;  // Number: a binary floating point, any digits
        QString lowest, highest;// Number: the range of an integer type, or nothing
        int fraction = 0;       // DateTime, Time: digits of a second kept
        bool nullable = true;
        bool hasDefault = false;// a default, or a value the database gives when none is sent
        bool generated = false; // the database always fills it itself: it takes no value
        bool key = false;       // part of the primary key
        QStringList values;     // Enum, Set
        QStringList allowed;    // a column of characters: the values a CHECK of the table lets in, when it is a plain list

        bool operator==(const Column &) const = default;

        // NOT NULL with nothing to fill it: the file, a constant or a sequence has to
        bool required() const
        {
            return !nullable && !hasDefault && !generated;
        }
    };

    // How the bytes of a text are counted by a column that counts bytes
    enum ByteCount { Utf8, OneByte };

    // Can a rollback take back what a load did to a table
    enum Undo { Undoable, NotUndoable, UndoNotKnown };

    struct Table
    {
        Dialect dialect = Oracle;
        QString schema, name;
        QList<Column> columns;
        ByteCount byteCount = Utf8;
        QStringList sequences;  // that may be chosen as a source, "SCHEMA.NAME"
        QString problem;        // why it cannot be loaded into, or nothing
        // MySQL, MariaDB: false when the table's storage engine keeps no
        // transactions (MyISAM, MEMORY, Aria): a row stored is in for good
        bool transactions = true;
        // false when that could not be read (a view names no engine, a
        // lookup can fail): transactions are then not taken for granted
        bool transactionsKnown = true;
        QString engine;
        // The one answer everything that loads, asks or promises goes by
        Undo undo() const { return !transactionsKnown ? UndoNotKnown : transactions ? Undoable : NotUndoable; }

        int indexOf(const QString &column) const;
        // Whether values are checked, converted and stored for it as for the
        // other: the same columns, counted and kept the same way. (Not the
        // sequences of the schema: they come and go beside the table.)
        bool sameAs(const Table &other) const;
    };

    // --- the dictionary rows of each database, as their own columns give them

    // ALL_TAB_COLS: DATA_TYPE, DATA_LENGTH, CHAR_LENGTH, CHAR_USED ("B"/"C"),
    // DATA_PRECISION and DATA_SCALE (empty for null), NULLABLE ("Y"/"N"),
    // whether DATA_DEFAULT is there, IDENTITY generation ("ALWAYS",
    // "BY DEFAULT" or empty), VIRTUAL_COLUMN ("YES"/"NO")
    Column oracleColumn(const QString &name, const QString &dataType, int dataLength, int charLength, const QString &charUsed,
                        const QString &precision, const QString &scale, const QString &nullable, bool hasDefault,
                        const QString &identity, const QString &virtualColumn);
    // information_schema.columns: COLUMN_TYPE ("decimal(8,2) unsigned",
    // "enum('a','b')"), CHARACTER_MAXIMUM_LENGTH, NUMERIC_PRECISION,
    // NUMERIC_SCALE, DATETIME_PRECISION (empty for null), IS_NULLABLE
    // ("YES"/"NO"), whether COLUMN_DEFAULT is there, EXTRA, COLUMN_KEY
    Column mysqlColumn(const QString &name, const QString &columnType, const QString &charLength, const QString &precision,
                       const QString &scale, const QString &datetimePrecision, const QString &nullable, bool hasDefault,
                       const QString &extra, const QString &columnKey);
    // pg_attribute and pg_type: format_type(atttypid, atttypmod)
    // ("character varying(20)", "numeric(8,2)", "timestamp(3) without time
    // zone"), typtype ("b", "e" for an enum, "d"...), attnotnull, atthasdef,
    // attidentity ("a", "d" or empty), attgenerated ("s" or empty), the
    // labels of an enum
    Column postgresColumn(const QString &name, const QString &formatType, const QString &typtype, bool notNull, bool hasDefault,
                          const QString &identity, const QString &generated, const QStringList &enumLabels);

    // The byte count of Oracle's NLS_CHARACTERSET
    ByteCount oracleByteCount(const QString &characterSet);

    // --- from a value of the file to a value of the column

    // What is done to a column's values on their way
    struct Transform
    {
        enum Case { AsIs, Upper, Lower };
        bool trim = false;          // spaces at both ends are data unless this is on
        Case letters = AsIs;
        QString dateFormat;         // for texts: "DD/MM/YYYY", "YYYY-MM-DD HH24:MI:SS"... Empty: ISO, YYYY-MM-DD[ HH24:MI:SS[.FF]]
        QChar decimal = QLatin1Char('.');
        QString thousands;          // a separator of thousands to take out, or nothing
        QString currency;           // a currency symbol to take out, or nothing
        bool cutToFit = false;      // a text too long is cut, not refused
        bool emptyIsNull = true;    // a text of no length is NULL
        bool nullWord = false;      // the word NULL is NULL
    };

    struct Failure
    {
        enum Kind
        {
            None, Required, TooLong, NotNumber, TooManyDigits, TooManyDecimals, OutOfRange, NotDate, NotTime, TimeLost,
            NotBoolean, NotInList, CellError, Duplicate, KeyEmpty, RowShape, Unsupported, DigitsLost
        };
        Kind kind = None;
        qint64 row = 0;     // of the file
        int column = -1;    // of the table; -1: the row itself
        QString value;      // as read
        QString reason;     // for the user
    };

    // A value as it is sent: null, or its text in one fixed form whatever
    // the file looked like. Numbers plain ("-1234.5"), dates "YYYY-MM-DD",
    // date and time "YYYY-MM-DD HH:MM:SS.ffffff" (the fraction as long as
    // the column keeps), times "HH:MM:SS.ffffff", booleans "true"/"false".
    struct Converted
    {
        bool null = true;
        QString text;
        Failure::Kind failed = Failure::None;
        QString reason;
    };

    Converted convert(const Table &table, const Column &column, const Transform &transform, const toImportValue &value);

    // Populate `allowed` only for single-column value lists such as c IN ('Y',
    // 'N'). Return false for constraints that require database validation.
    bool takeCheck(Table &table, const QString &condition);

    // The value as the user sees it in a failure
    QString shown(const toImportValue &value);

    // A number in any spelling ("1E+3", "+01.50", ".5") as plain digits:
    // sign, whole part without leading zeros, fraction without trailing
    // zeros ("1000", "1.5", "0.5"). false: no number.
    bool plainNumber(const QString &text, QString &plain);

    // A text read by a date format. The format's words: YYYY YY MM DD MON
    // MONTH HH24 HH MI SS FF AM; anything else stands for itself. A time
    // may be left off the end of the text. false: it does not fit.
    bool parseDate(const QString &text, const QString &format, QDate &date, QTime &time, bool &hasTime);
    // A time of day: HH:MM[:SS[.fff]] with or without AM/PM
    bool parseTime(const QString &text, QTime &time);

    // --- the formats suggested from the data

    struct Suggestion
    {
        Transform transform;
        // No one reading takes every value, or more than one does and they
        // differ (DD/MM and MM/DD with no day over 12, "1,234"): the user
        // has to say which, and nothing is loaded until then
        bool ambiguous = false;
        QString note;   // what was assumed or what is in doubt, for the user
        bool seen = false;  // a text value was read: without one there is nothing to say
    };
    // How a file column's values are written, found by reading every value
    // given in each way it could be meant: a point or a comma as the decimal
    // sign, each date format of the list. A format is settled when it is
    // the only reading that takes every value (readings that give the same
    // result count as one). The check feeds it the whole file; the first
    // rows give what is shown until then.
    class Reading
    {
    public:
        // transform: for what counts as no value (the word NULL)
        Reading(const Column &column, const Transform &transform);
        ~Reading();
        Reading(const Reading &other);
        Reading &operator=(const Reading &other);
        // row: of the file, for the value named in a doubt; 0 for none
        void add(const toImportValue &value, qint64 row);
        Suggestion result() const;
    private:
        struct Private;
        std::unique_ptr<Private> P;
    };
    // The same over a sample of a file column's values, for the column they feed
    Suggestion suggest(const Column &column, const QList<toImportValue> &sample);
    // The date formats offered in the lists
    QStringList dateFormats();

    // --- which file column feeds which table column

    struct Source
    {
        enum Kind { Nothing, File, Constant, Sequence };
        Kind kind = Nothing;
        int column = -1;    // File: of the file, from 0
        QString text;       // Constant: the value; Sequence: its name
    };

    struct Mapping
    {
        // one of each per table column
        QList<Source> sources;
        QList<Transform> transforms;
        QList<bool> keys;   // the columns rows are found by (Update, Merge, Delete)
    };

    // A heading and a column name are the same when they differ only in
    // case, spaces, underscores and other signs
    QString plainName(const QString &name);
    // Every table column that takes a value gets the file column of its
    // name, the others nothing: the heading that is the name first (case
    // and the spaces around it aside), then one that differs in signs only.
    // Where two headings could be meant for a column, or one heading for two
    // columns, none is taken. Transforms and keys at their defaults (the
    // primary key).
    Mapping mapByHeading(const Table &table, const QStringList &headings);
    // One text for each table column, for the user: the headings mapByHeading
    // could not choose between, while the column still has no source
    QStringList undecided(const Table &table, const Mapping &mapping, const QStringList &headings);
    // The first file column to the first table column that takes a value, and so on
    Mapping mapByPosition(const Table &table, int fileColumns);
    // The mapping for a table whose columns were changed since `before` was
    // read. A column keeps its source, options and key by its name; a new one
    // is fed by the heading of its name, if no other column has that file
    // column. A key the user had not touched follows the table's primary key.
    // `gone` gets a sentence for each column that left the table with a
    // source or a tick of the user's key; with such a tick gone, no column is
    // a key.
    Mapping mapOnto(const Table &before, const Mapping &mapping, const Table &now, const QStringList &headings, QStringList &gone);
    // The mapping of a file that was saved again with other columns, `before`
    // and `now` their headings (empty texts where it had none). A source goes with its heading; what was
    // matched by name is matched by name again; constants, sequences and what
    // the user left out stay. A column whose source is not found again, or
    // could be two, has none: `lost` says so, one text for each table column.
    // What it said before stays for a column that still has no source.
    Mapping mapAgain(const Table &table, const Mapping &mapping, const QStringList &before, const QStringList &now, QStringList &lost);
    // Table columns fed by a file column whose heading is the name of
    // another table column: mapped one off, as a rule. Texts for the user.
    QStringList misfits(const Table &table, const Mapping &mapping, const QStringList &headings);
    // Whether the first of these rows is headings: texts in every cell,
    // and names of the table among them or other kinds of values below
    bool looksLikeHeadings(const Table &table, const QList<toImportRow> &firstRows);

    enum Mode { Insert, Update, Merge, Delete };

    // Why this mapping cannot be loaded at all (a required column fed by
    // nothing, no key for an update), or nothing
    QStringList mappingProblems(const Table &table, const Mapping &mapping, Mode mode);

    // --- a file checked row by row

    struct RowResult
    {
        // per table column: what is sent. Columns with no source, a
        // sequence or generated: null and not looked at.
        QList<Converted> values;
        QList<Failure> failures;
    };

    class Checker
    {
    public:
        // fileColumns: the fields every record of a text file has to have; -1
        // for a sheet, whose rows end at their last cell with something in it
        Checker(const Table &table, const Mapping &mapping, Mode mode, int fileColumns);

        // The row checked; duplicates of a key are told against the rows
        // checked before (so: one pass over the file per Checker)
        RowResult check(const toImportRow &row);

        // Failures per column and kind, over all rows checked ("SALARY: not a number" -> 12)
        struct Count
        {
            int column;
            Failure::Kind kind;
            qint64 count;
        };
        QList<Count> counts() const;
        // Per table column: how the values of its file column are written,
        // by every row checked (Reading). Not seen: the column takes no
        // number or date from the file, or the file gave it no text.
        QList<Suggestion> readings() const;
        qint64 rows() const { return Rows; }
        qint64 failingRows() const { return FailingRows; }

    private:
        Table T;
        Mapping M;
        Mode Mode_;
        int FileColumns;
        QList<Converted> Constants;     // per table column, converted once
        QList<int> KeyColumns;
        QSet<std::pair<quint64, quint64>> Keys;   // digests of the key values seen
        QHash<quint64, qint64> Counts;  // column * 64 + kind
        QHash<int, Reading> Readings;   // by table column
        qint64 Rows = 0, FailingRows = 0;
    };

    // What a kind of failure is called in a count ("too long", "not a number")
    QString kindName(Failure::Kind kind);
}
