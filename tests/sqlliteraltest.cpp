// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Export as SQL: a value written as a literal, toSqlLiteral, for each kind
// of column and each database.

#include "core/tosqlliteral.h"
#include "parsing/toscriptsplit.h"

#include <QtCore/QDate>
#include <QtCore/QDateTime>
#include <QtCore/QTime>
#include <QtCore/QTimeZone>

#include <cstdio>

using namespace toSqlLiteral;

static int failed = 0;

static void same(const char *what, const QString &got, const QString &expected)
{
    if (got != expected)
    {
        ++failed;
        printf("FAIL  %s\n  got      %s\n  expected %s\n", what, qPrintable(got), qPrintable(expected));
    }
}

int main()
{
    Formats formats;
    formats.date = "YYYY-MM-DD HH24:MI:SS";
    formats.timestamp = "YYYY-MM-DD HH24:MI:SSXFF";
    formats.timestampTz = "YYYY-MM-DD HH24:MI:SSXFF TZH:TZM";
    const Formats none;

    // texts: a quote, a semicolon, a line end, a backslash, a place holder
    const QString nasty = QString::fromUtf8("it's; a \"test\"\nline two;\r\n\nlast & \\ %1 end");
    same("Oracle text", text(Oracle, nasty),
         "'it''s; a \"test\"' || CHR(10) || 'line two;' || CHR(13) || CHR(10) || CHR(10) || 'last & \\ %1 end'");
    same("MySQL text", text(MySql, nasty), "'it''s; a \"test\"\\nline two;\\r\\n\\nlast & \\\\ %1 end'");
    same("PostgreSQL text", text(PostgreSql, nasty), "E'it''s; a \"test\"\\nline two;\\r\\n\\nlast & \\\\ %1 end'");
    same("PostgreSQL plain text", text(PostgreSql, "it's; plain"), "'it''s; plain'");
    same("other text", text(Other, "it's"), "'it''s'");
    same("Oracle line end alone", text(Oracle, "\n"), "CHR(10)");
    same("Oracle empty text", text(Oracle, ""), "''");
    same("MySQL NUL and Ctrl+Z", text(MySql, QString("a") + QChar(0) + QChar(26) + "b"), "'a\\0\\Zb'");
    same("non-ASCII as it is", text(MySql, QString::fromUtf8("Łódź € 表")), QString::fromUtf8("'Łódź € 表'"));
    // a session with NO_BACKSLASH_ESCAPES: a backslash is itself, nothing is written with one
    same("MySQL text, backslashes plain", text(MySql, nasty, toScriptSplit::NoBackslashEscapes), "'it''s; a \"test\"\nline two;\r\n\nlast & \\ %1 end'");
    same("MySQL path, backslashes plain", text(MySql, "D:\\new\\table", toScriptSplit::NoBackslashEscapes), "'D:\\new\\table'");
    same("MySQL path, backslashes escaped", text(MySql, "D:\\new\\table"), "'D:\\\\new\\\\table'");
    same("MySQL long text takes the mode", longText(MySql, "a\\b", toScriptSplit::NoBackslashEscapes), "'a\\b'");
    // a session whose mode is not known: what is written the same either way is written, the rest is refused
    same("MySQL, mode unknown, a text alike in both", text(MySql, "it's \"so\"", toScriptSplit::ModesUnknown), "'it''s \"so\"'");
    {
        QString refused;
        try { text(MySql, "a\\b", toScriptSplit::ModesUnknown); } catch (const QString &said) { refused = said; }
        same("MySQL, mode unknown, a backslash is refused", refused.contains("sql_mode") ? "refused" : refused, "refused");
        refused.clear();
        try { text(MySql, "two\nlines", toScriptSplit::ModesUnknown | toScriptSplit::NoBackslashEscapes); } catch (const QString &said) { refused = said; }
        same("MySQL, mode unknown, a line break is refused", refused.contains("sql_mode") ? "refused" : refused, "refused");
    }

    // by the column's type
    same("null", value(Oracle, "VARCHAR2", QVariant(), formats), "NULL");
    same("Oracle empty is null", value(Oracle, "VARCHAR2", QString(""), formats), "NULL");
    same("MySQL empty is empty", value(MySql, "VARCHAR", QString(""), none), "''");
    same("Oracle number", value(Oracle, "NUMBER", QString("-12.50"), formats), "-12.50");
    same("Oracle number, small", value(Oracle, "NUMBER", QString(".5"), formats), ".5");
    same("Oracle number with a decimal comma", value(Oracle, "NUMBER", QString("12,5"), formats), "'12,5'");
    same("not a number in a number column", value(Oracle, "BINARY_DOUBLE", QString("Nan"), formats), "'Nan'");
    // without the letter Oracle reads a NUMBER, where this one is 0
    same("Oracle BINARY_DOUBLE", value(Oracle, "BINARY_DOUBLE", QString("1.0E-200"), formats), "1.0E-200d");
    same("Oracle BINARY_FLOAT", value(Oracle, "BINARY_FLOAT", QString("3.4E+038"), formats), "3.4E+038f");
    same("a double elsewhere has no letter", value(MySql, "DOUBLE", QString("1.5e-200"), none), "1.5e-200");
    same("a number that is a statement", value(Other, "INT", QString("1); drop table t; --"), none), "'1); drop table t; --'");
    same("Oracle date", value(Oracle, "DATE", QString("2026-01-02 03:04:05"), formats),
         "TO_DATE('2026-01-02 03:04:05', 'YYYY-MM-DD HH24:MI:SS')");
    same("Oracle timestamp", value(Oracle, "TIMESTAMP(6)", QString("2026-01-02 03:04:05.123456"), formats),
         "TO_TIMESTAMP('2026-01-02 03:04:05.123456', 'YYYY-MM-DD HH24:MI:SSXFF')");
    same("Oracle timestamp with time zone", value(Oracle, "TIMESTAMP(6) WITH TIME ZONE", QString("2026-01-02 03:04:05.123456 +02:00"), formats),
         "TO_TIMESTAMP_TZ('2026-01-02 03:04:05.123456 +02:00', 'YYYY-MM-DD HH24:MI:SSXFF TZH:TZM')");
    same("Oracle timestamp with local time zone", value(Oracle, "TIMESTAMP(6) WITH LOCAL TIME ZONE", QString("2026-01-02 03:04:05.123456"), formats),
         "TO_TIMESTAMP('2026-01-02 03:04:05.123456', 'YYYY-MM-DD HH24:MI:SSXFF')");
    same("Oracle interval year", value(Oracle, "INTERVAL YEAR(2) TO MONTH", QString("+01-02"), formats), "TO_YMINTERVAL('+01-02')");
    same("Oracle interval day", value(Oracle, "INTERVAL DAY(2) TO SECOND(6)", QString("+01 02:03:04.500000"), formats),
         "TO_DSINTERVAL('+01 02:03:04.500000')");
    same("Oracle raw", value(Oracle, "RAW", QString("00FF27"), formats), "HEXTORAW('00FF27')");
    same("Oracle long text column", value(Oracle, "CLOB", QString("it's"), formats), "TO_CLOB('it''s')");
    same("Oracle rowid", value(Oracle, "ROWID", QString("AAAR5pAAEAAAACXAAA"), formats), "'AAAR5pAAEAAAACXAAA'");

    // more than a literal of Oracle holds: pieces of 1,000 characters
    {
        const QString big = QString(999, 'a') + "';\n" + QString(3500, 'b');
        const QString got = value(Oracle, "VARCHAR2", big, formats);
        same("Oracle text over 4,000 bytes", got,
             "TO_CLOB('" + QString(999, 'a') + "''') || TO_CLOB(';' || CHR(10) || '" + QString(998, 'b') + "') || TO_CLOB('"
             + QString(1000, 'b') + "') || TO_CLOB('" + QString(1000, 'b') + "') || TO_CLOB('" + QString(502, 'b') + "')");
        same("Oracle empty CLOB", longText(Oracle, ""), "EMPTY_CLOB()");
        // a character outside the basic plane is not cut in two
        const QString pair = QString(999, 'a') + QString::fromUtf8("😀") + "b";
        same("Oracle pieces keep a surrogate pair whole", longText(Oracle, pair),
             "TO_CLOB('" + QString(999, 'a') + "') || TO_CLOB('" + QString::fromUtf8("😀") + "b')");
    }

    // bytes
    const QByteArray bytes = QByteArray::fromHex("00ff27275c0a3b");
    same("Oracle bytes", binary(Oracle, bytes), "HEXTORAW('00FF27275C0A3B')");
    same("MySQL bytes", binary(MySql, bytes), "X'00FF27275C0A3B'");
    same("PostgreSQL bytes", binary(PostgreSql, bytes), "'\\x00FF27275C0A3B'");
    same("MySQL bytes of a Qt driver", value(MySql, "BLOB", bytes, none), "X'00FF27275C0A3B'");
    same("PostgreSQL bytes of a Qt driver", value(PostgreSql, "BYTEAOID", bytes, none), "'\\x00FF27275C0A3B'");
    same("MySQL text that came as bytes", value(MySql, "VARCHAR", QByteArray("it's"), none), "'it''s'");
    same("Oracle bytes over 2,000", binary(Oracle, QByteArray(2001, 'x')), "NULL /* 2001 bytes: more than a literal can hold, not exported */");
    same("no bytes", binary(MySql, QByteArray()), "''");

    // what the Qt drivers hand over
    same("MySQL date", value(MySql, "DATE", QDate(2026, 1, 2), none), "'2026-01-02'");
    same("MySQL datetime", value(MySql, "DATETIME", QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5, 120)), none), "'2026-01-02 03:04:05.120'");
    same("MySQL datetime, whole seconds", value(MySql, "DATETIME", QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5)), none), "'2026-01-02 03:04:05'");
    same("MySQL time", value(MySql, "TIME", QTime(3, 4, 5), none), "'03:04:05'");
    same("PostgreSQL timestamptz", value(PostgreSql, "TIMESTAMPTZOID",
                                         QDateTime(QDate(2026, 1, 2), QTime(3, 4, 5), QTimeZone::fromSecondsAheadOfUtc(7200)), none),
         "'2026-01-02 01:04:05+00:00'");
    same("PostgreSQL boolean", value(PostgreSql, "BOOLOID", true, none), "TRUE");
    same("PostgreSQL boolean as text", value(PostgreSql, "BOOLOID", QString("f"), none), "FALSE");
    same("PostgreSQL integer", value(PostgreSql, "INT4OID", 42, none), "42");
    same("PostgreSQL numeric", value(PostgreSql, "NUMERICOID", QString("1.50"), none), "1.50");
    same("PostgreSQL interval", value(PostgreSql, "INTERVALOID", QString("1 day 02:03:04"), none), "'1 day 02:03:04'");
    same("PostgreSQL json", value(PostgreSql, "JSONBOID", QString("{\"a\": \"it's\"}"), none), "'{\"a\": \"it''s\"}'");
    // Qt 6.8 and later: the PostgreSQL driver does not name the type
    same("PostgreSQL integer, type not known", value(PostgreSql, "UNKNOWN(0)", 42, none), "42");
    same("PostgreSQL bytes, type not known", value(PostgreSql, "UNKNOWN(0)", bytes, none), "'\\x00FF27275C0A3B'");
    same("PostgreSQL not a number", value(PostgreSql, "FLOAT8OID", qQNaN(), none), "'nan'");
    same("MySQL decimal", value(MySql, "DECIMAL(10)", QString("1.50"), none), "1.50");
    same("MySQL double", value(MySql, "DOUBLE", 1.5, none), "1.5");

    // a statement in lines, for a script SQL*Plus reads
    {
        // what is wrong with the lines: too long, or an end or a line SQL*Plus takes for its own
        const auto lines = [](const QString &written) {
            QStringList wrong;
            const QStringList all = written.split('\n');
            for (int i = 0; i < all.size(); ++i)
            {
                const QString &line = all.at(i);
                if (line.toUtf8().size() > OracleLineBytes)
                    wrong << QString("line %1 has %2 bytes").arg(i + 1).arg(line.toUtf8().size());
                if (QString::fromUtf8(line.toUtf8()) != line)
                    wrong << QString("line %1 has half a character").arg(i + 1);
                if (i + 1 < all.size() && !line.endsWith(',') && !line.endsWith('\'') && !line.endsWith(')'))
                    wrong << QString("line %1 ends with [%2]").arg(i + 1).arg(line.right(3));
                if (i && all.at(i - 1).endsWith('\'') && !line.startsWith("||"))
                    wrong << QString("line %1 begins with [%2]").arg(i + 1).arg(line.left(3));
            }
            return wrong.isEmpty() ? QString("%1 lines").arg(all.size()) : wrong.join("; ");
        };
        // the statement the lines are, with the texts joined again
        const auto joined = [](QString written) {
            written.replace("'\n|| '", "");
            written.replace(",\n", ",");
            written.replace("\n||", " ||");
            return written;
        };
        const QString small = "INSERT INTO \"A\".\"T\" (\"ID\",\"NAME\") VALUES (1,'it''s, here || there');";
        same("a statement that fits is left as it is", inLines(Oracle, small), small);
        const QString longLine = "INSERT INTO t VALUES (" + QStringList(QList<QString>(900, "'a, b || c'")).join(",") + ");";
        same("other dialects have no lines to keep", inLines(MySql, longLine), longLine);
        const QString byValue = inLines(Oracle, longLine);
        same("many values: lines that fit", lines(byValue), "5 lines");
        same("many values: the same statement", joined(byValue), longLine);
        same("many values: no text is divided", QString::number(byValue.count("'\n")), "0");
        // a text longer than a line, of nothing but quotes, commas and bars
        const QString quotes = "INSERT INTO t VALUES (" + text(Oracle, QString(1300, '\'') + QString(", || ").repeated(300)) + ",2);";
        const QString divided = inLines(Oracle, quotes);
        same("a long text: lines that fit", lines(divided), "2 lines");
        same("a long text: the same statement", joined(divided), quotes);
        // a CLOB by pieces, three bytes to a character, and one of characters in two halves
        const QString clob = "INSERT INTO t VALUES (" + longText(Oracle, QString(2500, QChar(0x20AC))) + ");";
        same("pieces of a CLOB: lines that fit", lines(inLines(Oracle, clob)), "4 lines");
        same("pieces of a CLOB: the same statement", joined(inLines(Oracle, clob)), clob);
        const QString pairs = "INSERT INTO t VALUES (" + text(Oracle, QString::fromUcs4(U"\U0001F600").repeated(700)) + ");";
        same("characters in two halves: lines that fit", lines(inLines(Oracle, pairs)), "2 lines");
        same("characters in two halves: the same statement", joined(inLines(Oracle, pairs)), pairs);
        // a comma or bars in a name or a comment end no line
        const QString named = "INSERT INTO t (\"A,B\",\"C||D\") VALUES (NULL /* a, b || c */," + QStringList(QList<QString>(600, "12345")).join(",") + ");";
        const QString byName = inLines(Oracle, named);
        same("names and comments: the same statement", joined(byName), named);
        same("names and comments are whole", QString::number(byName.contains("\"A,B\",\"C||D\") VALUES (NULL /* a, b || c */,")), "1");
    }

    if (failed)
        printf("%d failed\n", failed);
    return failed ? 1 : 0;
}
