// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtCore/QVariant>
#include <QtCore/QVector>

typedef struct pg_conn PGconn;
typedef struct pg_result PGresult;

/** One statement's rows read from libpq one at a time.
 *
 * A result that TOra keeps is read here and not through Qt's driver: with
 * bind values Qt prepares and executes the statement, and the whole result
 * is in the client's memory before the first row is given. Here the
 * statement is sent with its values as text parameters of no stated type,
 * single-row mode is set at once, and each row is converted to the values
 * Qt's driver and the provider give for the same column today.
 *
 * The connection is Qt's (QSqlDriver::handle()); nothing else may use it
 * until next() has said End or Error, after which the result is read to
 * its end. */
class toPgRows
{
    public:
        enum Next
        {
            Row,
            /** Rows over (or none: a statement without rows). */
            End,
            /** The server's error; the rows before it were given. */
            Error,
        };

        explicit toPgRows(PGconn *connection);
        ~toPgRows();
        toPgRows(const toPgRows &) = delete;
        toPgRows &operator=(const toPgRows &) = delete;

        /** `:name` bind markers as Qt's driver finds them (outside quotes,
         * not behind another ':'), each replaced by $1, $2..., and the names
         * in the order met. */
        static QString positional(const QString &sql, QStringList *names);

        /** Sends the statement. False, with the reason, when it could not
         * be sent. `refused` is set when single-row mode was not taken
         * after the send: the result must not be read then (all of it
         * would come into memory), and the session is to be given up. */
        bool send(const QString &sql, const QVector<QByteArray> &values, QString *problem, bool *refused);

        Next next();

        int columns() const
        {
            return Names.size();
        }
        const QStringList &names() const
        {
            return Names;
        }
        unsigned typeOf(int column) const
        {
            return Types.value(column);
        }
        /** A column's length and precision as Qt's driver gives them in a
         * QSqlField (-1 where unknown). */
        int lengthOf(int column) const
        {
            return Lengths.value(column, -1);
        }
        int precisionOf(int column) const
        {
            return Precisions.value(column, -1);
        }
        /** Rows given so far. */
        qint64 rowsRead() const
        {
            return Read;
        }
        /** The current row's value, as Qt's driver gives it and the
         * provider then keeps it. */
        QVariant value(int column) const;
        /** Rows of a statement without rows (INSERT and the like). */
        qint64 affected() const
        {
            return Affected;
        }
        /** The statement changed rows (INSERT, UPDATE, DELETE, MERGE by its
         * command tag), also when it returns them with RETURNING. */
        bool changedRows() const
        {
            return Changed;
        }
        QString message() const
        {
            return Message;
        }
        QString sqlState() const
        {
            return SqlState;
        }
        /** Reads what is left up to the result's end and the null after it,
         * so that the connection is free. True when nothing was left. */
        bool finish();
        /** Gives the result up without reading what is left: only for a
         * session that is closed next. */
        void abandon()
        {
            Over = true;
        }
        /** The result has been read to its end. */
        bool over() const
        {
            return Over;
        }

        /** The conversion, for a value of type `oid` as the server sent it. */
        static QVariant convert(unsigned oid, const char *text, int length, bool null);

    private:
        void take(PGresult *result);
        PGconn *Connection;
        PGresult *Current = nullptr;
        QStringList Names;
        QVector<unsigned> Types;
        QVector<int> Lengths;
        QVector<int> Precisions;
        qint64 Read = 0;
        bool Described = false;
        bool Over = true;
        qint64 Affected = 0;
        bool Changed = false;
        QString Message;
        QString SqlState;
};
