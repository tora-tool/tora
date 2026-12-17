// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"
#include "parsing/tosqlcomplete.h"

#include <QtCore/QList>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariant>

/** The local index of the structure of a database: a SQLite file that holds
 * what the dictionary says about the schemas the user chose, so that
 * completion and the AI assistant need not ask the database for it.
 *
 * It holds structure only: objects, columns with types and nullability,
 * primary, unique and foreign keys, indexes, the signatures of procedures
 * and functions, synonyms, comments, and the row count of the optimizer's
 * statistics. No rows of tables and no other statistics.
 *
 * It is filled by toMetadataIndexer with fixed statements on ALL_ views;
 * this class knows nothing of the database and can be tested without one.
 *
 * There is one file for a database and user, see fileName(). An object of
 * this class belongs to the thread that made it; the indexer writes through
 * one of its own while the program reads through another.
 */
class TORA_EXPORT toMetadataIndex
{
    public:
        struct Object
        {
            QString name;
            QString type;    // as ALL_OBJECTS names it: "TABLE", "PACKAGE", ...
            QString lastDdl; // LAST_DDL_TIME as YYYYMMDDHH24MISS: what a refresh compares
            QString status;  // "VALID" or "INVALID"
            qint64 numRows = -1; // of a table, from its statistics; -1 if there are none
            QString comment;
        };
        struct Column
        {
            QString name;
            QString type; // as declared: "VARCHAR2(10)"
            bool nullable = true;
            QString comment;
        };
        struct Constraint
        {
            QString name;
            QChar type; // P primary key, U unique, R foreign key
            QStringList columns;
            // of a foreign key: what it points to
            QString refSchema, refTable;
            QStringList refColumns;
        };
        struct Index
        {
            QString name;
            bool unique = false;
            QStringList columns;
        };
        struct Synonym
        {
            QString name;
            QString targetSchema, targetName, dbLink;
        };
        /** A column found by findColumns(), with what it takes part in */
        struct ColumnUse
        {
            QString schema, object;
            QString objectType; // "TABLE", "VIEW" or "MATERIALIZED VIEW"
            Column column;
            /** Its place in the primary key, from 1; 0 if it is not in it. And how many columns that key has. */
            int primaryKeyPosition = 0, primaryKeyColumns = 0;
            /** The foreign keys it is in, each with what it points to */
            QList<Constraint> foreignKeys;
            /** The indexes it is in */
            QList<Index> indexes;
        };

        /** Something found by search() */
        struct Hit
        {
            QString schema;
            QString kind;   // the type of an object, "COLUMN", "PROCEDURE" or "FUNCTION"
            QString parent; // of a column its table, of a routine its package; else empty
            QString name;
            QString comment;
        };

        /** The file for a database, in the program's data directory.
         * @param databaseId the DBID of the database (of the container, in a multitenant one)
         * @param service the service the connection is to
         * @param user the user connected as */
        static QString fileName(const QString &databaseId, const QString &service, const QString &user);

        /** The file where the schema indexed is not the login (MySQL,
         * PostgreSQL): one for each login, since each may read other names.
         * Two identities that differ at all have different files. */
        static QString fileName(const QString &databaseId, const QString &service, const QString &schema, const QString &login);

        /** As fileName(), in the directory given. A path too long for every
         * system to open gets shorter readable parts and a digest. */
        static QString fileNameIn(const QString &directory, const QString &databaseId, const QString &service, const QString &user);
        static QString fileNameIn(const QString &directory, const QString &databaseId, const QString &service, const QString &schema, const QString &login);

        /** Whether the file is the index of this identity. A file that names
         * none yet takes it. */
        bool belongsTo(const QString &identity);

        /** Opens the file, creating it and its tables if need be. A file in
         * the format of another version of the program is emptied. */
        explicit toMetadataIndex(const QString &file);
        ~toMetadataIndex();

        /** False if the file could not be opened; then nothing is stored and nothing found */
        bool isOpen() const;
        QString file() const;
        /** In bytes */
        qint64 fileSize() const;
        /** Close the file and delete it. Nothing may be read or written afterwards. */
        bool deleteFile();

        /** Free text kept with the index: when it was built, how long that took */
        QString note(const QString &key) const;
        void setNote(const QString &key, const QString &value);

        // --- reading

        /** The schemas that are indexed in full */
        QStringList schemas() const;
        bool covers(const QString &schema) const;

        /** The objects of a schema. @param types only of these types; empty for all
         * @param nameLike only names like this, with the wildcards of LIKE; empty for all */
        QList<Object> objects(const QString &schema, const QStringList &types = QStringList(),
                              const QString &nameLike = QString(), int limit = -1) const;
        /** The types an object of this name has in the schema: "PACKAGE" and "PACKAGE BODY", say */
        QList<Object> object(const QString &schema, const QString &name) const;
        QList<Column> columns(const QString &schema, const QString &object) const;
        QList<Constraint> constraints(const QString &schema, const QString &table) const;
        /** The foreign keys of indexed tables that point to this table; refSchema and refTable name the table they are on */
        QList<Constraint> referencedBy(const QString &schema, const QString &table) const;
        QList<Index> indexes(const QString &schema, const QString &table) const;
        /** The procedures and functions of a package or, with an empty
         * package, those that stand for themselves. @param name only of this name; empty for all */
        QList<toCompletionSchema::Routine> routines(const QString &schema, const QString &package, const QString &name = QString()) const;
        bool synonym(const QString &schema, const QString &name, Synonym &synonym) const;
        /** The column names that more than half of the tables of the schema have, if it has ten tables or more */
        QStringList commonColumns(const QString &schema) const;

        /** The columns of a name, in every table and view that has one,
         * each with its type and its part in keys and indexes: the answer
         * to "which tables have column X" in one go.
         * @param nameLike the name, or a pattern with the wildcards of LIKE
         * @param schema only in this schema; empty for all that are indexed
         * @param more set if there were more than limit */
        QList<ColumnUse> findColumns(const QString &nameLike, const QString &schema = QString(), int limit = 500, bool *more = nullptr) const;

        /** Look for words in names and comments. Each word has to be there,
         * as a word or the beginning of one; "_" and "." separate words.
         * The best matches come first, a match in a name before one in a comment. */
        QList<Hit> search(const QString &text, int limit = 50) const;

        // --- writing: between begin() and commit()

        bool begin();
        /** Commits what was written since begin(). When one of those writes
         *  failed (a full disk, a file that cannot be written) nothing of
         *  them is kept: rolled back, false, and failure() says why */
        bool commit();
        /** The first write that failed since begin(), empty when none did */
        QString failure() const { return m_failed; }
        /** Move what the journal holds into the file itself, so that the file's size is the index's */
        void compact();
        /** Give up what was written since begin() */
        void rollback();
        /** Take everything of a schema out, the mark that it is indexed included */
        void removeSchema(const QString &schema);
        /** Take an object out in all its types, with its columns, keys, indexes and routines */
        void removeObject(const QString &schema, const QString &name);
        /** Take the indexes of all tables of a schema out, to be put in anew */
        void removeIndexes(const QString &schema);
        void addObject(const QString &schema, const Object &object);
        void addColumn(const QString &schema, const QString &object, int position, const Column &column);
        void addConstraint(const QString &schema, const QString &table, const Constraint &constraint);
        void addIndex(const QString &schema, const QString &table, const Index &index);
        /** @param position where it stands in its package, which tells overloads apart: its SUBPROGRAM_ID */
        void addRoutine(const QString &schema, const QString &package, int position, const toCompletionSchema::Routine &routine);
        void addSynonym(const QString &schema, const Synonym &synonym);
        void setNumRows(const QString &schema, const QString &table, qint64 numRows);
        void setComment(const QString &schema, const QString &object, const QString &comment);
        void setColumnComment(const QString &schema, const QString &object, const QString &column, const QString &comment);
        /** Make what is stored of the schema searchable, and mark the schema as indexed in full */
        void finishSchema(const QString &schema);

        /** The format of the file; a file of another is emptied when opened,
         *  and the next refresh builds it again. 2: MySQL's parameter types
         *  with their sizes (decimal(5,2)) */
        static const int Format = 2;

    private:
        toMetadataIndex(const toMetadataIndex &) = delete;
        bool exec(const QString &sql, const QVariantList &binds = QVariantList()) const;

        QString m_name; // of the QSqlDatabase connection
        QString m_file;
        bool m_open = false;
        mutable QString m_failed;
        bool m_writing = false; // between begin() and commit() or rollback()
        mutable bool m_blocked = false; // after a failed begin() or write, until the transaction ends
};
