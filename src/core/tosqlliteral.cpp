// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosqlliteral.h"
#include "parsing/toscriptsplit.h"

#include <QtCore/QCoreApplication>

#include <QtCore/QDate>
#include <QtCore/QDateTime>
#include <QtCore/QRegularExpression>
#include <QtCore/QTime>

namespace
{
    using namespace toSqlLiteral;

    // 'it''s': the one rule every database shares
    QString doubled(const QString &value)
    {
        QString copy = value;
        copy.replace(QLatin1Char('\''), QLatin1String("''"));
        return QLatin1Char('\'') + copy + QLatin1Char('\'');
    }

    // Oracle: one line for the statement, whatever the text holds. SQL*Plus
    // ends a statement at an empty line and at a ";" that ends a line, inside
    // a literal too, so a line end is written as CHR(10)
    QString oracleText(const QString &value)
    {
        QStringList pieces;
        QString piece;
        auto close = [&]() {
            if (!piece.isEmpty())
                pieces << doubled(piece);
            piece.clear();
        };
        for (const QChar c : value)
        {
            if (c == QLatin1Char('\n') || c == QLatin1Char('\r') || c.unicode() == 0)
            {
                close();
                pieces << QString::fromLatin1("CHR(%1)").arg(int(c.unicode()));
            }
            else
                piece += c;
        }
        close();
        return pieces.isEmpty() ? QString::fromLatin1("''") : pieces.join(QLatin1String(" || "));
    }

    // MySQL: the backslash is its escape, unless the session runs with
    // NO_BACKSLASH_ESCAPES, where it is a backslash and "\\" is two of
    // them. No text with one is right for both, so it is written for the
    // session that reads it; the quote is right in both as ''
    QString mySqlText(const QString &value, int modes)
    {
        const bool plain = modes & toScriptSplit::NoBackslashEscapes;
        bool byMode = false;
        QString result = QString(QLatin1Char('\''));
        for (const QChar c : value)
        {
            const char16_t code = c.unicode();
            if (code == '\'')
                result += QLatin1String("''");
            else if (code != 0 && code != '\n' && code != '\r' && code != 26 && code != '\\')
                result += c;
            else
            {
                byMode = true;
                if (plain)
                    result += c;
                else
                    result += code == 0 ? QLatin1String("\\0") : code == '\n' ? QLatin1String("\\n") : code == '\r' ? QLatin1String("\\r")
                              : code == 26 ? QLatin1String("\\Z") : QLatin1String("\\\\");
            }
        }
        if (byMode && (modes & toScriptSplit::ModesUnknown))
            throw QCoreApplication::translate("toSqlLiteral", "The session's sql_mode could not be read, so it is not known how it reads a backslash: "
                                              "a text with a backslash, a line break or a NUL cannot be written for it.");
        return result + QLatin1Char('\'');
    }

    // Use PostgreSQL E'' for backslashes and line breaks to keep SQL on one line
    // regardless of standard_conforming_strings.
    QString pgText(const QString &value)
    {
        if (!value.contains(QLatin1Char('\\')) && !value.contains(QLatin1Char('\n')) && !value.contains(QLatin1Char('\r')))
            return doubled(value);
        QString result = QStringLiteral("E'");
        for (const QChar c : value)
        {
            switch (c.unicode())
            {
                case '\n': result += QLatin1String("\\n"); break;
                case '\r': result += QLatin1String("\\r"); break;
                case '\\': result += QLatin1String("\\\\"); break;
                case '\'': result += QLatin1String("''"); break;
                default:   result += c;
            }
        }
        return result + QLatin1Char('\'');
    }

    bool isNumber(const QString &text)
    {
        static const QRegularExpression number(QStringLiteral(R"(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)"));
        return number.match(text).hasMatch();
    }

    // the kind of column, from the name of its type
    enum Kind { Number, Boolean, Date, Timestamp, TimestampTz, Time, IntervalYear, IntervalDay, Binary, LongText, Text };

    Kind kindOf(const QString &type)
    {
        QString name = type.toUpper().trimmed();
        // PostgreSQL's are the names of its type numbers: INT4OID, TIMESTAMPTZOID
        if (name.endsWith(QLatin1String("OID")) && name != QLatin1String("OID"))
            name.chop(3);
        static const QRegularExpression number(QStringLiteral(
            R"(^(NUMBER|NUMERIC|DEC|DECIMAL|INT|INTEGER|SMALLINT|TINYINT|MEDIUMINT|BIGINT|FLOAT|DOUBLE|DOUBLE PRECISION|REAL|BINARY_FLOAT|BINARY_DOUBLE|SERIAL|BIGSERIAL|SMALLSERIAL|INT2|INT4|INT8|FLOAT4|FLOAT8|OID|YEAR|LONGLONG|SHORT|TINY)\b(?!\s*RAW))"));
        if (name.startsWith(QLatin1String("TIMESTAMP")) || name.startsWith(QLatin1String("DATETIME")))
            return (name.contains(QLatin1String("WITH TIME ZONE")) || name.startsWith(QLatin1String("TIMESTAMPTZ"))) ? TimestampTz : Timestamp;
        if (name.startsWith(QLatin1String("INTERVAL")))
            return name.contains(QLatin1String("YEAR")) ? IntervalYear : IntervalDay;
        if (name.startsWith(QLatin1String("DATE")))
            return Date;
        if (name.startsWith(QLatin1String("TIME")))   // TIME, TIMETZ
            return Time;
        if (name.startsWith(QLatin1String("BOOL")))
            return Boolean;
        if (name.contains(QLatin1String("RAW")) || name.contains(QLatin1String("BLOB")) || name.contains(QLatin1String("BINARY"))
                || name.startsWith(QLatin1String("BYTEA")) || name.startsWith(QLatin1String("BFILE")))
            return name.startsWith(QLatin1String("BINARY_")) ? Number : Binary;
        if (name.contains(QLatin1String("CLOB")) || name == QLatin1String("LONG") || name.contains(QLatin1String("TEXT")))
            return LongText;
        if (number.match(name).hasMatch())
            return Number;
        return Text;
    }
}

QString toSqlLiteral::text(Dialect dialect, const QString &value, int textModes)
{
    switch (dialect)
    {
        case Oracle:     return oracleText(value);
        case MySql:      return mySqlText(value, textModes);
        case PostgreSql: return pgText(value);
        default:         return doubled(value);
    }
}

QString toSqlLiteral::longText(Dialect dialect, const QString &value, int textModes)
{
    if (dialect != Oracle)
        return text(dialect, value, textModes);
    // 1,000 characters are at most 4,000 bytes, the most a literal may hold
    QStringList pieces;
    int from = 0;
    while (from < value.size())
    {
        int length = qMin(1000, int(value.size()) - from);
        // not between the two halves of a character outside the basic plane
        if (from + length < value.size() && value.at(from + length - 1).isHighSurrogate())
            --length;
        pieces << QLatin1String("TO_CLOB(") + oracleText(value.mid(from, length)) + QLatin1Char(')');
        from += length;
    }
    return pieces.isEmpty() ? QString::fromLatin1("EMPTY_CLOB()") : pieces.join(QLatin1String(" || "));
}

QString toSqlLiteral::inLines(Dialect dialect, const QString &statement)
{
    if (dialect != Oracle || statement.toUtf8().size() <= OracleLineBytes)
        return statement;
    // the pieces a line may end between: each ends after a "," or before a "||"
    enum Where { Code, Text, Name, Comment };
    QStringList pieces;
    {
        Where in = Code;
        int from = 0;
        for (int i = 0; i < statement.size(); ++i)
        {
            const QChar c = statement.at(i), next = i + 1 < statement.size() ? statement.at(i + 1) : QChar();
            switch (in)
            {
                case Text:
                    if (c == QLatin1Char('\'') && next == QLatin1Char('\''))
                        ++i;
                    else if (c == QLatin1Char('\''))
                        in = Code;
                    break;
                case Name:
                    if (c == QLatin1Char('"'))
                        in = Code;
                    break;
                case Comment:
                    if (c == QLatin1Char('*') && next == QLatin1Char('/'))
                    {
                        ++i;
                        in = Code;
                    }
                    break;
                case Code:
                    if (c == QLatin1Char('\''))
                        in = Text;
                    else if (c == QLatin1Char('"'))
                        in = Name;
                    else if (c == QLatin1Char('/') && next == QLatin1Char('*'))
                    {
                        ++i;
                        in = Comment;
                    }
                    else if (c == QLatin1Char(','))
                    {
                        pieces << statement.mid(from, i + 1 - from);
                        from = i + 1;
                    }
                    else if (c == QLatin1Char('|') && next == QLatin1Char('|'))
                    {
                        if (i > from)
                            pieces << statement.mid(from, i - from);
                        from = i;
                        ++i;
                    }
                    break;
            }
        }
        pieces << statement.mid(from);
    }
    QString out;
    qsizetype line = 0;         // the bytes of the line being written
    const auto newLine = [&]() {
        while (out.endsWith(QLatin1Char(' ')))
            out.chop(1);
        out += QLatin1Char('\n');
        line = 0;
    };
    for (QString piece : pieces)
    {
        qsizetype bytes = piece.toUtf8().size();
        if (line && line + bytes > OracleLineBytes)
        {
            newLine();
            while (piece.startsWith(QLatin1Char(' ')))
                piece.remove(0, 1);
            bytes = piece.toUtf8().size();
        }
        if (bytes <= OracleLineBytes)
        {
            out += piece;
            line += bytes;
            continue;
        }
        // longer than a line by itself: its texts are divided
        Where in = Code;
        for (int i = 0; i < piece.size(); ++i)
        {
            // what stays together: a character of two halves, the two quotes that are one in a text
            int length = 1;
            if (piece.at(i).isHighSurrogate() && i + 1 < piece.size())
                length = 2;
            const bool quote = piece.at(i) == QLatin1Char('\'');
            if (in == Text && quote && i + 1 < piece.size() && piece.at(i + 1) == QLatin1Char('\''))
                length = 2;
            const QString unit = piece.mid(i, length);
            const qsizetype size = unit.toUtf8().size();
            const bool closes = in == Text && quote && length == 1;
            // room is kept for the quote that closes the line's part of the text
            if (in == Text && !closes && line + size + 1 > OracleLineBytes)
            {
                out += QLatin1Char('\'');
                newLine();
                out += QLatin1String("|| '");
                line = 4;
            }
            out += unit;
            line += size;
            i += length - 1;
            if (in == Code && quote)
                in = Text;
            else if (closes)
                in = Code;
            else if (in == Code && piece.at(i) == QLatin1Char('"'))
                in = Name;
            else if (in == Name && piece.at(i) == QLatin1Char('"'))
                in = Code;
        }
    }
    return out;
}

QString toSqlLiteral::binary(Dialect dialect, const QByteArray &bytes)
{
    const QString hex = QString::fromLatin1(bytes.toHex().toUpper());
    switch (dialect)
    {
        case Oracle:
            if (bytes.isEmpty())
                return QString::fromLatin1("NULL");
            if (bytes.size() > 2000)
                return QString::fromLatin1("NULL /* %1 bytes: more than a literal can hold, not exported */").arg(bytes.size());
            return QLatin1String("HEXTORAW('") + hex + QLatin1String("')");
        case PostgreSql:
            return QLatin1String("'\\x") + hex + QLatin1Char('\'');
        default:
            return bytes.isEmpty() ? QString::fromLatin1("''") : QLatin1String("X'") + hex + QLatin1Char('\'');
    }
}

QString toSqlLiteral::value(Dialect dialect, const QString &type, const QVariant &value, const Formats &formats)
{
    if (!value.isValid() || value.isNull())
        return QString::fromLatin1("NULL");

    const Kind kind = kindOf(type);

    // what a Qt driver hands over says what it is, whatever the column is called
    switch (value.typeId())
    {
        case QMetaType::QByteArray:
            // Qt's PostgreSQL driver hands over bytes for a bytea only, and
            // no longer says what type a column is
            if (kind == Binary || dialect == PostgreSql)
                return binary(dialect, value.toByteArray());
            break;
        case QMetaType::Int:
        case QMetaType::UInt:
        case QMetaType::LongLong:
        case QMetaType::ULongLong:
        case QMetaType::Double:
        {
            // not a number: NaN, infinity
            const QString number = value.toString();
            return isNumber(number) ? number : text(dialect, number);
        }
        case QMetaType::Bool:
            return QString::fromLatin1(value.toBool() ? "TRUE" : "FALSE");
        case QMetaType::QDateTime:
        {
            QDateTime when = value.toDateTime();
            // with a time zone: the instant, whatever zone the session reading it is in
            if (kind == TimestampTz)
            {
                when = when.toUTC();
                return doubled(when.toString(when.time().msec() ? QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz") : QStringLiteral("yyyy-MM-dd HH:mm:ss")) + QLatin1String("+00:00"));
            }
            const QString written = when.toString(when.time().msec() ? QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz") : QStringLiteral("yyyy-MM-dd HH:mm:ss"));
            return doubled(written);
        }
        case QMetaType::QDate:
            return doubled(value.toDate().toString(Qt::ISODate));
        case QMetaType::QTime:
        {
            const QTime time = value.toTime();
            return doubled(time.toString(time.msec() ? QStringLiteral("HH:mm:ss.zzz") : QStringLiteral("HH:mm:ss")));
        }
        default:
            break;
    }

    const QString written = value.toString();
    // Oracle has no empty text: it is NULL there
    if (dialect == Oracle && written.isEmpty())
        return QString::fromLatin1("NULL");

    switch (kind)
    {
        case Number:
            // a number as the database wrote it; anything else (NaN, a
            // decimal comma of the session) in quotes, for the database to read
            if (!isNumber(written))
                return text(dialect, written);
            // Oracle reads a number without a letter as a NUMBER, which has
            // a smaller range than these two types
            if (dialect == Oracle)
            {
                const QString name = type.toUpper().trimmed();
                if (name.startsWith(QLatin1String("BINARY_DOUBLE")))
                    return written + QLatin1Char('d');
                if (name.startsWith(QLatin1String("BINARY_FLOAT")))
                    return written + QLatin1Char('f');
            }
            return written;
        case Boolean:
        {
            const QString word = written.toLower();
            if (word == QLatin1String("true") || word == QLatin1String("t") || word == QLatin1String("1"))
                return QString::fromLatin1("TRUE");
            if (word == QLatin1String("false") || word == QLatin1String("f") || word == QLatin1String("0"))
                return QString::fromLatin1("FALSE");
            return text(dialect, written);
        }
        case Date:
            if (dialect == Oracle && !formats.date.isEmpty())
                return QLatin1String("TO_DATE(") + doubled(written) + QLatin1String(", ") + doubled(formats.date) + QLatin1Char(')');
            return text(dialect, written);
        case Timestamp:
            if (dialect == Oracle && !formats.timestamp.isEmpty())
                return QLatin1String("TO_TIMESTAMP(") + doubled(written) + QLatin1String(", ") + doubled(formats.timestamp) + QLatin1Char(')');
            return text(dialect, written);
        case TimestampTz:
            if (dialect == Oracle && !formats.timestampTz.isEmpty())
                return QLatin1String("TO_TIMESTAMP_TZ(") + doubled(written) + QLatin1String(", ") + doubled(formats.timestampTz) + QLatin1Char(')');
            return text(dialect, written);
        case IntervalYear:
            return dialect == Oracle ? QLatin1String("TO_YMINTERVAL(") + doubled(written) + QLatin1Char(')') : text(dialect, written);
        case IntervalDay:
            return dialect == Oracle ? QLatin1String("TO_DSINTERVAL(") + doubled(written) + QLatin1Char(')') : text(dialect, written);
        case Binary:
            // Oracle's RAW comes as its hexadecimal digits
            if (dialect == Oracle)
            {
                static const QRegularExpression hex(QStringLiteral("^([0-9A-Fa-f]{2})+$"));
                if (hex.match(written).hasMatch())
                    return binary(dialect, QByteArray::fromHex(written.toLatin1()));
            }
            return text(dialect, written);
        case LongText:
            return longText(dialect, written);
        default:
            // over 4,000 bytes Oracle takes no literal. (Its XMLTYPE takes a
            // text, but the CLOB the pieces make only by its own name.)
            if (dialect == Oracle && written.toUtf8().size() > 4000)
                return type.trimmed().endsWith(QLatin1String("XMLTYPE"), Qt::CaseInsensitive)
                       ? QLatin1String("XMLTYPE(") + longText(dialect, written) + QLatin1Char(')')
                       : longText(dialect, written);
            return text(dialect, written);
    }
}

QString toSqlLiteral::year(const QString &text)
{
    static const QRegularExpression digits(QStringLiteral("^\\s*([0-9]+)\\s*$"));
    const QString written = digits.match(text).captured(1);
    bool whole = false;
    const uint number = written.toUInt(&whole);
    if (!whole)
        return text;
    if (number > 99 || written == QLatin1String("0000"))
        return written;
    return QString::number(number + (number < 70 ? 2000 : 1900));
}

bool toSqlLiteral::readsByType(Dialect dialect, bool bound)
{
    return dialect == MySql || (dialect == Oracle && bound);
}

QString toSqlLiteral::typed(Dialect dialect, const QString &declared, const QString &operand, Use use, bool bound, const QString &text)
{
    // the type's name, without its length and what follows it
    static const QRegularExpression word(QStringLiteral("^\\s*([A-Za-z0-9_]+)"));
    const QString type = word.match(declared).captured(1).toLower();
    if (dialect == MySql && type == QLatin1String("bit"))
        return QStringLiteral("CAST(%1 AS UNSIGNED)").arg(operand);
    if (dialect == MySql && type == QLatin1String("year") && !bound && !text.isEmpty())
        return toSqlLiteral::text(MySql, text == QLatin1String("0") ? QStringLiteral("0000") : year(text));
    if (dialect == Oracle && bound && use == Find)
    {
        if (type == QLatin1String("char") && text.toUtf8().size() <= OracleCharBytes)
            return QStringLiteral("CAST(%1 AS CHAR(%2))").arg(operand).arg(int(OracleCharBytes));
        if (type == QLatin1String("nchar") && text.size() <= OracleNCharLength)
            return QStringLiteral("CAST(%1 AS NCHAR(%2))").arg(operand).arg(int(OracleNCharLength));
    }
    return operand;
}
