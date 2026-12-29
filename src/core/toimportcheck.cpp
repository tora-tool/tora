// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportcheck.h"
#include "core/toimportnumber.h"
#include "core/tosqlliteral.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QRegularExpression>

#include <cstring>

namespace toImport
{

namespace
{
QString tr(const char *text)
{
    return QCoreApplication::translate("toImport", text);
}

// characters as the databases count them: code points, not UTF-16 units
int characters(const QString &text)
{
    int count = 0;
    for (QChar c : text)
        if (!c.isLowSurrogate())
            ++count;
    return count;
}

// the first `count` characters
QString firstCharacters(const QString &text, int count)
{
    int at = 0;
    while (at < text.size() && count > 0)
    {
        if (text.at(at).isHighSurrogate() && at + 1 < text.size())
            ++at;
        ++at;
        --count;
    }
    return text.left(at);
}

int sizeOf(const Table &table, const Column &column, const QString &text)
{
    if (column.bytes && table.byteCount == Utf8)
        return int(text.toUtf8().size());
    return characters(text);
}

QString cut(const Table &table, const Column &column, const QString &text)
{
    if (!(column.bytes && table.byteCount == Utf8))
        return firstCharacters(text, column.length);
    QString result = firstCharacters(text, column.length);
    while (result.toUtf8().size() > column.length)
        result = firstCharacters(result, characters(result) - 1);
    return result;
}

Converted failed(Failure::Kind kind, const QString &reason)
{
    Converted c;
    c.failed = kind;
    c.reason = reason;
    return c;
}

Converted value(const QString &text)
{
    Converted c;
    c.null = false;
    c.text = text;
    return c;
}

// --- numbers

struct Digits
{
    bool negative = false;
    QString whole;      // no leading zeros; "" for zero
    QString fraction;   // no trailing zeros
};

bool digitsOf(const QString &text, Digits &d)
{
    const QString t = text.trimmed();
    int at = 0;
    const int n = int(t.size());
    d = Digits();
    if (at < n && (t.at(at) == QLatin1Char('-') || t.at(at) == QLatin1Char('+')))
        d.negative = t.at(at++) == QLatin1Char('-');
    QString whole, fraction;
    while (at < n && t.at(at) >= QLatin1Char('0') && t.at(at) <= QLatin1Char('9'))
        whole += t.at(at++);
    if (at < n && t.at(at) == QLatin1Char('.'))
    {
        ++at;
        while (at < n && t.at(at) >= QLatin1Char('0') && t.at(at) <= QLatin1Char('9'))
            fraction += t.at(at++);
    }
    if (whole.isEmpty() && fraction.isEmpty())
        return false;
    int exponent = 0;
    if (at < n && (t.at(at) == QLatin1Char('e') || t.at(at) == QLatin1Char('E')))
    {
        ++at;
        bool minus = false;
        if (at < n && (t.at(at) == QLatin1Char('-') || t.at(at) == QLatin1Char('+')))
            minus = t.at(at++) == QLatin1Char('-');
        QString e;
        while (at < n && t.at(at) >= QLatin1Char('0') && t.at(at) <= QLatin1Char('9'))
            e += t.at(at++);
        if (e.isEmpty() || e.size() > 4)
            return false;
        exponent = minus ? -e.toInt() : e.toInt();
    }
    if (at != n)
        return false;
    // the point moved by the exponent
    QString all = whole + fraction;
    int point = int(whole.size()) + exponent;
    if (point < 0)
    {
        all = QString(-point, QLatin1Char('0')) + all;
        point = 0;
    }
    if (point > all.size())
        all += QString(point - all.size(), QLatin1Char('0'));
    d.whole = all.left(point);
    d.fraction = all.mid(point);
    int zeros = 0;
    while (zeros < d.whole.size() && d.whole.at(zeros) == QLatin1Char('0'))
        ++zeros;
    d.whole.remove(0, zeros);
    while (d.fraction.endsWith(QLatin1Char('0')))
        d.fraction.chop(1);
    if (d.whole.isEmpty() && d.fraction.isEmpty())
        d.negative = false;     // no minus zero
    return true;
}

QString plainOf(const Digits &d)
{
    QString plain = d.negative ? QStringLiteral("-") : QString();
    plain += d.whole.isEmpty() ? QStringLiteral("0") : d.whole;
    if (!d.fraction.isEmpty())
        plain += QLatin1Char('.') + d.fraction;
    return plain;
}

// Round fractional values to 15 significant digits to suppress spreadsheet
// floating-point noise. Preserve integers, and a number with more than 15
// digits before the point: rounding it would take digits from its whole part.
void roundToFifteen(Digits &d)
{
    if (d.fraction.isEmpty() || d.whole.size() > 15)
        return;
    QString all = d.whole + d.fraction;
    int lead = 0;
    while (lead < all.size() && all.at(lead) == QLatin1Char('0'))
        ++lead;
    if (all.size() - lead <= 15)
        return;
    const int keep = lead + 15;
    const bool up = all.at(keep) >= QLatin1Char('5');
    all.truncate(keep);
    if (up)
    {
        int at = keep - 1;
        while (at >= 0 && all.at(at) == QLatin1Char('9'))
            all[at--] = QLatin1Char('0');
        if (at >= 0)
            all[at] = QChar(all.at(at).unicode() + 1);
        else
        {
            all.prepend(QLatin1Char('1'));
            d.whole.prepend(QLatin1Char('0'));  // one digit more before the point
        }
    }
    const int point = int(d.whole.size());
    d.whole = all.left(point);
    d.fraction = all.mid(point);
    int zeros = 0;
    while (zeros < d.whole.size() && d.whole.at(zeros) == QLatin1Char('0'))
        ++zeros;
    d.whole.remove(0, zeros);
    while (d.fraction.endsWith(QLatin1Char('0')))
        d.fraction.chop(1);
}

// -1, 0, 1: a against b, both plain numbers
int compare(const Digits &a, const Digits &b)
{
    if (a.negative != b.negative)
        return a.negative ? -1 : 1;
    int result = 0;
    if (a.whole.size() != b.whole.size())
        result = a.whole.size() < b.whole.size() ? -1 : 1;
    else if (a.whole != b.whole)
        result = a.whole < b.whole ? -1 : 1;
    else
    {
        const int n = int(qMax(a.fraction.size(), b.fraction.size()));
        const QString fa = a.fraction.leftJustified(n, QLatin1Char('0')), fb = b.fraction.leftJustified(n, QLatin1Char('0'));
        if (fa != fb)
            result = fa < fb ? -1 : 1;
    }
    return a.negative ? -result : result;
}

Converted number(const Table &table, const Column &column, Digits d)
{
    if (column.floating)
        return value(plainOf(d));
    const int whole = int(d.whole.size()), fraction = int(d.fraction.size());
    if (column.precision < 0)
    {
        // Oracle keeps 38 digits and rounds the rest away without a word
        QString significant = d.whole + d.fraction;
        int lead = 0;
        while (lead < significant.size() && significant.at(lead) == QLatin1Char('0'))
            ++lead;
        if (table.dialect == Oracle && significant.size() - lead > 38)
            return failed(Failure::TooManyDigits, tr("%1 digits, a NUMBER keeps 38").arg(significant.size() - lead));
    }
    else
    {
        const int scale = qMax(column.scale, 0);
        if (fraction > scale)
            return failed(Failure::TooManyDecimals,
                          scale == 0 ? tr("has decimals, the column holds whole numbers")
                                     : tr("%1 decimals, the column keeps %2").arg(fraction).arg(scale));
        if (column.scale < 0)
        {
            // NUMBER(p,-s): rounded to tens, hundreds...
            const QString tail = d.whole.right(-column.scale);
            if (!d.whole.isEmpty() && (tail.size() < -column.scale || tail.count(QLatin1Char('0')) != tail.size()))
                return failed(Failure::TooManyDecimals, tr("the column rounds to %1 places before the point").arg(-column.scale));
        }
        if (whole > column.precision - column.scale)
            return failed(Failure::TooManyDigits,
                          tr("%1 digits before the point, the column holds %2").arg(whole).arg(qMax(column.precision - column.scale, 0)));
    }
    Digits bound;
    if (!column.lowest.isEmpty() && digitsOf(column.lowest, bound) && compare(d, bound) < 0)
        return failed(Failure::OutOfRange, tr("below %1, the least the column holds").arg(column.lowest));
    if (!column.highest.isEmpty() && digitsOf(column.highest, bound) && compare(d, bound) > 0)
        return failed(Failure::OutOfRange, tr("above %1, the most the column holds").arg(column.highest));
    return value(plainOf(d));
}

// a text as the user wrote a number: currency, thousands, the decimal sign, (negative)
bool numberOfText(const QString &text, const Transform &transform, Digits &d, bool *misplaced = nullptr)
{
    QString t = text.trimmed();
    bool negative = false;
    if (t.startsWith(QLatin1Char('(')) && t.endsWith(QLatin1Char(')')))
    {
        negative = true;
        t = t.mid(1, t.size() - 2).trimmed();
    }
    if (!transform.currency.isEmpty())
        t = t.remove(transform.currency).trimmed();
    if (t.endsWith(QLatin1Char('-')))   // 100-
    {
        negative = !negative;
        t.chop(1);
    }
    if (!transform.thousands.isEmpty() && t.contains(transform.thousands))
    {
        if (!toImportNumber::groupedBy(t, transform.thousands, transform.decimal))
        {
            if (misplaced)
                *misplaced = true;
            return false;
        }
        t.remove(transform.thousands);
    }
    if (transform.decimal != QLatin1Char('.'))
    {
        if (t.contains(QLatin1Char('.')))
            return false;
        t.replace(transform.decimal, QLatin1Char('.'));
    }
    if (t.contains(QLatin1Char(' ')) || t.contains(QChar(0xA0)))
        return false;
    if (!digitsOf(t, d))
        return false;
    if (negative && !(d.whole.isEmpty() && d.fraction.isEmpty()))
        d.negative = !d.negative;
    return true;
}

// --- dates

const char *const Months[] = { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december" };

bool digitsAt(const QString &t, int &at, int least, int most, int &out)
{
    int n = 0;
    out = 0;
    while (at + n < t.size() && n < most && t.at(at + n) >= QLatin1Char('0') && t.at(at + n) <= QLatin1Char('9'))
    {
        out = out * 10 + t.at(at + n).unicode() - '0';
        ++n;
    }
    if (n < least)
        return false;
    at += n;
    return true;
}

void spacesAt(const QString &t, int &at)
{
    while (at < t.size() && t.at(at).isSpace())
        ++at;
}

// HH:MI[:SS[.FF]] [AM|PM] from `at` to the end of the text
bool timeAt(const QString &t, int at, QTime &time, QString &fraction)
{
    int h = 0, m = 0, s = 0;
    fraction.clear();
    if (!digitsAt(t, at, 1, 2, h) || at >= t.size() || t.at(at) != QLatin1Char(':'))
        return false;
    ++at;
    if (!digitsAt(t, at, 2, 2, m))
        return false;
    if (at < t.size() && t.at(at) == QLatin1Char(':'))
    {
        ++at;
        if (!digitsAt(t, at, 2, 2, s))
            return false;
        if (at < t.size() && (t.at(at) == QLatin1Char('.') || t.at(at) == QLatin1Char(',')))
        {
            ++at;
            while (at < t.size() && t.at(at) >= QLatin1Char('0') && t.at(at) <= QLatin1Char('9'))
                fraction += t.at(at++);
            if (fraction.isEmpty() || fraction.size() > 9)
                return false;
        }
    }
    spacesAt(t, at);
    const QString rest = t.mid(at).toLower().remove(QLatin1Char('.'));
    if (rest == QLatin1String("am") || rest == QLatin1String("pm"))
    {
        if (h < 1 || h > 12)
            return false;
        h = h % 12 + (rest == QLatin1String("pm") ? 12 : 0);
    }
    else if (!rest.isEmpty())
        return false;   // a zone too: nothing here carries one
    while (fraction.endsWith(QLatin1Char('0')))
        fraction.chop(1);
    time = QTime(h, m, s);
    return time.isValid();
}

// The zone behind a time ("Z", "UTC", "+02:00", "-0500"), or nothing
QString zoneBehind(const QString &text)
{
    static const QRegularExpression zone(QStringLiteral("\\d{1,2}:\\d{2}(?::\\d{2}(?:[.,]\\d+)?)?\\s*(Z|UTC|GMT|[+-]\\d{2}(?::?\\d{2})?)$"),
                                         QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = zone.match(text.trimmed());
    return match.hasMatch() ? match.captured(1) : QString();
}

QString zoneRefused(const QString &zone)
{
    return tr("a time with the zone \"%1\": no zone is carried into the table, and the time is not loaded as if it had none").arg(zone);
}

bool dateOf(const QString &text, const QString &formatGiven, QDate &date, QTime &time, bool &hasTime, QString &fraction)
{
    const QString format = formatGiven.isEmpty() ? QStringLiteral("YYYY-MM-DD") : formatGiven;
    const QString t = text.trimmed();
    const QString f = format.toUpper();
    int at = 0, year = -1, month = -1, day = -1, hour = -1, minute = 0, second = 0;
    int half = 0;   // 1 am, 2 pm
    fraction.clear();
    hasTime = false;
    static const char *const words[] = { "YYYY", "MONTH", "HH24", "MON", "YY", "MM", "DD", "HH", "MI", "SS", "FF", "AM", "PM" };
    int fa = 0;
    while (fa < f.size())
    {
        QString word;
        for (const char *w : words)
            if (f.mid(fa).startsWith(QLatin1String(w)))
            {
                word = QLatin1String(w);
                break;
            }
        if (word.isEmpty())
        {
            const QChar c = f.at(fa++);
            if (c.isSpace())
            {
                // the text may end where the time of the format begins
                if (at >= t.size())
                    break;
                // "T" between an ISO date and its time
                if (t.at(at) == QLatin1Char('T') || t.at(at) == QLatin1Char('t'))
                    ++at;
                spacesAt(t, at);
                continue;
            }
            if (at >= t.size())
                break;
            if (t.at(at).toUpper() != c)
                return false;
            ++at;
            continue;
        }
        fa += int(word.size());
        if (at >= t.size())
        {
            // only the time may be missing
            if (word == QLatin1String("YYYY") || word == QLatin1String("YY") || word == QLatin1String("MM") || word == QLatin1String("DD")
                    || word == QLatin1String("MON") || word == QLatin1String("MONTH"))
                return false;
            continue;
        }
        bool ok = true;
        if (word == QLatin1String("YYYY"))
            ok = digitsAt(t, at, 4, 4, year);
        else if (word == QLatin1String("YY"))
        {
            ok = digitsAt(t, at, 2, 2, year);
            // a digit more would be a year of four digits read by halves
            if (ok && at < t.size() && t.at(at).isDigit())
                return false;
            year += year < 50 ? 2000 : 1900;
        }
        else if (word == QLatin1String("MM"))
            ok = digitsAt(t, at, 1, 2, month);
        else if (word == QLatin1String("DD"))
            ok = digitsAt(t, at, 1, 2, day);
        else if (word == QLatin1String("HH24") || word == QLatin1String("HH"))
        {
            ok = digitsAt(t, at, 1, 2, hour);
            hasTime = true;
        }
        else if (word == QLatin1String("MI"))
            ok = digitsAt(t, at, 1, 2, minute);
        else if (word == QLatin1String("SS"))
            ok = digitsAt(t, at, 1, 2, second);
        else if (word == QLatin1String("FF"))
        {
            while (at < t.size() && t.at(at) >= QLatin1Char('0') && t.at(at) <= QLatin1Char('9'))
                fraction += t.at(at++);
            ok = !fraction.isEmpty() && fraction.size() <= 9;
        }
        else if (word == QLatin1String("AM") || word == QLatin1String("PM"))
        {
            const QString two = t.mid(at, 2).toLower();
            if (two == QLatin1String("am"))
                half = 1;
            else if (two == QLatin1String("pm"))
                half = 2;
            else
                return false;
            at += 2;
        }
        else    // MON, MONTH
        {
            month = -1;
            const QString rest = t.mid(at).toLower();
            for (int m = 0; m < 12 && month < 0; ++m)
            {
                const QString name = QLatin1String(Months[m]);
                if (word == QLatin1String("MONTH") ? rest.startsWith(name) : rest.startsWith(name.left(3)))
                {
                    month = m + 1;
                    // "MON" takes the whole name too (September), "MONTH" only that
                    at += rest.startsWith(name) ? int(name.size()) : 3;
                }
            }
            ok = month > 0;
        }
        if (!ok)
            return false;
    }
    if (year < 1 || month < 1 || day < 1)
        return false;
    date = QDate(year, month, day);
    if (!date.isValid())
        return false;
    time = QTime(0, 0);
    if (hour >= 0)
    {
        if (half)
        {
            if (hour < 1 || hour > 12)
                return false;
            hour = hour % 12 + (half == 2 ? 12 : 0);
        }
        time = QTime(hour, minute, second);
        if (!time.isValid())
            return false;
        while (fraction.endsWith(QLatin1Char('0')))
            fraction.chop(1);
        spacesAt(t, at);
        return at == t.size();
    }
    // a time behind a date whose format names none
    int rest = at;
    if (rest < t.size() && (t.at(rest) == QLatin1Char('T') || t.at(rest) == QLatin1Char('t')))
        ++rest;
    spacesAt(t, rest);
    if (rest == t.size())
        return true;
    if (rest == at)
        return false;   // something stuck to the date
    hasTime = true;
    return timeAt(t, rest, time, fraction);
}

QString two(int n)
{
    return QString::number(n).rightJustified(2, QLatin1Char('0'));
}

QString isoDate(const QDate &date)
{
    return QString::number(date.year()).rightJustified(4, QLatin1Char('0')) + QLatin1Char('-') + two(date.month()) + QLatin1Char('-') + two(date.day());
}

QString isoTime(const QTime &time)
{
    return two(time.hour()) + QLatin1Char(':') + two(time.minute()) + QLatin1Char(':') + two(time.second());
}

// the fraction of a second as the column keeps it, or why it cannot
bool fractionFor(const Column &column, QString fraction, QString &out, Converted &failure)
{
    while (fraction.endsWith(QLatin1Char('0')))
        fraction.chop(1);
    if (fraction.size() > column.fraction)
    {
        failure = failed(Failure::TimeLost,
                         column.fraction == 0 ? tr("has a fraction of a second, the column keeps none")
                                              : tr("%1 digits of a second, the column keeps %2").arg(fraction.size()).arg(column.fraction));
        return false;
    }
    out = column.fraction > 0 ? QLatin1Char('.') + fraction.leftJustified(column.fraction, QLatin1Char('0')) : QString();
    return true;
}

QString milliseconds(const QTime &time)
{
    return time.msec() ? QString::number(time.msec()).rightJustified(3, QLatin1Char('0')) : QString();
}

Converted dateValue(const Column &column, const QDate &date, const QTime &time, bool hasTime, const QString &fraction)
{
    if (!date.isValid() || date.year() < 1 || date.year() > 9999)
        return failed(Failure::NotDate, tr("not a date the column can hold"));
    if (column.kind == Column::Date)
    {
        if (hasTime && (time != QTime(0, 0) || !fraction.isEmpty()))
            return failed(Failure::TimeLost, tr("has a time of day, the column holds the day only"));
        return value(isoDate(date));
    }
    QString tail;
    Converted failure;
    if (!fractionFor(column, fraction, tail, failure))
        return failure;
    return value(isoDate(date) + QLatin1Char(' ') + isoTime(hasTime ? time : QTime(0, 0)) + tail);
}

bool booleanOf(const QString &text, bool &truth)
{
    const QString t = text.trimmed().toLower();
    static const QStringList yes = { "true", "t", "yes", "y", "on", "1" }, no = { "false", "f", "no", "n", "off", "0" };
    if (yes.contains(t))
        truth = true;
    else if (no.contains(t))
        truth = false;
    else
        return false;
    return true;
}

// a value of the file as a text, for a column of characters
QString textOf(const toImportValue &v)
{
    switch (v.kind)
    {
        case toImportValue::Number:
        {
            Digits d;
            if (!digitsOf(v.text, d))
                return v.text;
            roundToFifteen(d);
            return plainOf(d);
        }
        case toImportValue::Boolean:
            return v.truth ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
        case toImportValue::Date:
            return isoDate(v.date);
        case toImportValue::Time:
            return isoTime(v.time);
        case toImportValue::DateTime:
            return isoDate(v.date) + QLatin1Char(' ') + isoTime(v.time);
        default:
            return v.text;
    }
}

QStringList quotedList(const QString &columnType)
{
    // enum('a','it''s') -> a, it's
    QStringList values;
    const int open = int(columnType.indexOf(QLatin1Char('(')));
    if (open < 0)
        return values;
    QString current;
    bool inside = false;
    for (int i = open + 1; i < columnType.size(); ++i)
    {
        const QChar c = columnType.at(i);
        if (!inside)
        {
            if (c == QLatin1Char('\''))
            {
                inside = true;
                current.clear();
            }
            continue;
        }
        if (c == QLatin1Char('\''))
        {
            if (i + 1 < columnType.size() && columnType.at(i + 1) == QLatin1Char('\''))
            {
                current += c;
                ++i;
                continue;
            }
            values << current;
            inside = false;
            continue;
        }
        if (c == QLatin1Char('\\') && i + 1 < columnType.size())
        {
            current += columnType.at(++i);
            continue;
        }
        current += c;
    }
    return values;
}

// the number in the first brackets: "timestamp(3) with time zone" -> 3
int bracketed(const QString &type, int otherwise)
{
    static const QRegularExpression re(QStringLiteral("\\((\\d+)"));
    const QRegularExpressionMatch m = re.match(type);
    return m.hasMatch() ? m.captured(1).toInt() : otherwise;
}
}   // namespace

bool Table::sameAs(const Table &other) const
{
    return dialect == other.dialect && schema == other.schema && name == other.name && columns == other.columns && byteCount == other.byteCount
           && problem == other.problem && transactions == other.transactions && transactionsKnown == other.transactionsKnown && engine == other.engine;
}

int Table::indexOf(const QString &column) const
{
    for (int i = 0; i < columns.size(); ++i)
        if (columns.at(i).name == column)
            return i;
    return -1;
}

// ---------------------------------------------------------------- columns

Column oracleColumn(const QString &name, const QString &dataType, int dataLength, int charLength, const QString &charUsed,
                    const QString &precision, const QString &scale, const QString &nullable, bool hasDefault,
                    const QString &identity, const QString &virtualColumn)
{
    Column c;
    c.name = name;
    c.type = dataType;
    c.nullable = nullable != QLatin1String("N");
    c.hasDefault = hasDefault;
    c.generated = identity == QLatin1String("ALWAYS") || virtualColumn == QLatin1String("YES");
    if (identity == QLatin1String("BY DEFAULT") || identity == QLatin1String("BY DEFAULT ON NULL"))
        c.hasDefault = true;
    const QString t = dataType.toUpper();
    if (t == QLatin1String("VARCHAR2") || t == QLatin1String("CHAR") || t == QLatin1String("NVARCHAR2") || t == QLatin1String("NCHAR")
            || t == QLatin1String("VARCHAR"))
    {
        c.kind = Column::Text;
        const bool national = t.startsWith(QLatin1Char('N'));
        c.bytes = !national && charUsed != QLatin1String("C");
        c.length = c.bytes ? dataLength : charLength;
        c.type = national ? QStringLiteral("%1(%2)").arg(t).arg(c.length)
                          : QStringLiteral("%1(%2 %3)").arg(t).arg(c.length).arg(c.bytes ? QStringLiteral("BYTE") : QStringLiteral("CHAR"));
    }
    else if (t == QLatin1String("CLOB") || t == QLatin1String("NCLOB") || t == QLatin1String("LONG"))
        c.kind = Column::Text;
    else if (t == QLatin1String("NUMBER"))
    {
        c.kind = Column::Number;
        if (!precision.isEmpty())
        {
            c.precision = precision.toInt();
            c.scale = scale.isEmpty() ? 0 : scale.toInt();
            c.type = c.scale ? QStringLiteral("NUMBER(%1,%2)").arg(c.precision).arg(c.scale) : QStringLiteral("NUMBER(%1)").arg(c.precision);
        }
        else if (!scale.isEmpty())
        {
            // NUMBER(*,s)
            c.precision = 38;
            c.scale = scale.toInt();
            c.type = QStringLiteral("NUMBER(*,%1)").arg(c.scale);
        }
    }
    else if (t == QLatin1String("FLOAT") || t == QLatin1String("BINARY_FLOAT") || t == QLatin1String("BINARY_DOUBLE"))
    {
        c.kind = Column::Number;
        c.floating = true;
    }
    else if (t == QLatin1String("DATE"))
        c.kind = Column::DateTime;      // Oracle's DATE has a time, to the second
    else if (t.startsWith(QLatin1String("TIMESTAMP")))
    {
        c.kind = Column::DateTime;
        c.fraction = bracketed(t, scale.isEmpty() ? 6 : scale.toInt());
    }
    else if (t == QLatin1String("BOOLEAN"))
        c.kind = Column::Boolean;
    else if (t == QLatin1String("JSON") || t.startsWith(QLatin1String("INTERVAL")) || t == QLatin1String("VECTOR"))
        c.kind = Column::Other;
    else
        c.kind = Column::Unsupported;   // RAW, BLOB, BFILE, ROWID, XMLTYPE, objects
    return c;
}

Column mysqlColumn(const QString &name, const QString &columnType, const QString &charLength, const QString &precision,
                   const QString &scale, const QString &datetimePrecision, const QString &nullable, bool hasDefault,
                   const QString &extra, const QString &columnKey)
{
    Column c;
    c.name = name;
    c.type = columnType;
    c.nullable = nullable.toUpper() != QLatin1String("NO");
    c.hasDefault = hasDefault;
    c.key = columnKey == QLatin1String("PRI");
    const QString e = extra.toLower();
    if (e.contains(QLatin1String("auto_increment")))
        c.hasDefault = true;
    if (e.contains(QLatin1String("virtual")) || e.contains(QLatin1String("stored generated")) || e.contains(QLatin1String("persistent")))
        c.generated = true;
    const QString t = columnType.toLower();
    static const QRegularExpression word(QStringLiteral("^[a-z]+"));
    const QString base = word.match(t).captured(0);
    const bool isUnsigned = t.contains(QLatin1String("unsigned"));
    struct Whole { const char *name; const char *low, *high, *uhigh; };
    static const Whole wholes[] =
    {
        { "tinyint", "-128", "127", "255" },
        { "smallint", "-32768", "32767", "65535" },
        { "mediumint", "-8388608", "8388607", "16777215" },
        { "int", "-2147483648", "2147483647", "4294967295" },
        { "integer", "-2147483648", "2147483647", "4294967295" },
        { "bigint", "-9223372036854775808", "9223372036854775807", "18446744073709551615" },
    };
    for (const Whole &w : wholes)
        if (base == QLatin1String(w.name))
        {
            c.kind = Column::Number;
            c.lowest = isUnsigned ? QStringLiteral("0") : QLatin1String(w.low);
            c.highest = QLatin1String(isUnsigned ? w.uhigh : w.high);
            c.precision = int(c.highest.size());
            c.scale = 0;
            return c;
        }
    if (base == QLatin1String("char") || base == QLatin1String("varchar"))
    {
        c.kind = Column::Text;
        c.length = charLength.isEmpty() ? bracketed(t, -1) : charLength.toInt();
    }
    else if (base == QLatin1String("tinytext") || base == QLatin1String("text") || base == QLatin1String("mediumtext") || base == QLatin1String("longtext"))
    {
        c.kind = Column::Text;
        c.bytes = true;     // these count bytes
        c.length = base == QLatin1String("tinytext") ? 255 : base == QLatin1String("text") ? 65535 : base == QLatin1String("mediumtext") ? 16777215 : -1;
    }
    else if (base == QLatin1String("decimal") || base == QLatin1String("numeric") || base == QLatin1String("dec") || base == QLatin1String("fixed"))
    {
        c.kind = Column::Number;
        c.precision = precision.isEmpty() ? 10 : precision.toInt();
        c.scale = scale.isEmpty() ? 0 : scale.toInt();
        if (isUnsigned)
            c.lowest = QStringLiteral("0");
    }
    else if (base == QLatin1String("float") || base == QLatin1String("double") || base == QLatin1String("real"))
    {
        c.kind = Column::Number;
        c.floating = true;
    }
    else if (base == QLatin1String("year"))
    {
        c.kind = Column::Number;
        c.precision = 4;
        c.scale = 0;
        c.lowest = QStringLiteral("0");
        c.highest = QStringLiteral("2155");
    }
    else if (base == QLatin1String("date"))
        c.kind = Column::Date;
    else if (base == QLatin1String("datetime") || base == QLatin1String("timestamp"))
    {
        c.kind = Column::DateTime;
        c.fraction = datetimePrecision.isEmpty() ? bracketed(t, 0) : datetimePrecision.toInt();
    }
    else if (base == QLatin1String("time"))
    {
        c.kind = Column::Time;
        c.fraction = datetimePrecision.isEmpty() ? bracketed(t, 0) : datetimePrecision.toInt();
    }
    else if (base == QLatin1String("enum") || base == QLatin1String("set"))
    {
        c.kind = base == QLatin1String("enum") ? Column::Enum : Column::Set;
        c.values = quotedList(columnType);
    }
    else if (base == QLatin1String("bit"))
    {
        // a whole number of as many bits (1 to 64): a text is stored as its bytes
        const int bits = qBound(1, bracketed(t, 1), 64);
        c.kind = Column::Number;
        c.lowest = QStringLiteral("0");
        c.highest = QString::number(bits == 64 ? ~quint64(0) : (quint64(1) << bits) - 1);
        c.precision = int(c.highest.size());
        c.scale = 0;
    }
    else if (base == QLatin1String("json") || base == QLatin1String("uuid") || base == QLatin1String("inet"))
        c.kind = Column::Other;
    else
        c.kind = Column::Unsupported;   // binary, blobs, geometry
    return c;
}

Column postgresColumn(const QString &name, const QString &formatType, const QString &typtype, bool notNull, bool hasDefault,
                      const QString &identity, const QString &generated, const QStringList &enumLabels)
{
    Column c;
    c.name = name;
    c.type = formatType;
    c.nullable = !notNull;
    c.hasDefault = hasDefault || identity == QLatin1String("d");
    c.generated = identity == QLatin1String("a") || !generated.isEmpty();
    const QString t = formatType.toLower();
    if (typtype == QLatin1String("e"))
    {
        c.kind = Column::Enum;
        c.values = enumLabels;
    }
    else if (t.endsWith(QLatin1String("[]")))
        c.kind = Column::Other;
    else if (t.startsWith(QLatin1String("character varying")) || t.startsWith(QLatin1String("character")) || t == QLatin1String("text")
             || t == QLatin1String("name") || t == QLatin1String("citext") || t.startsWith(QLatin1String("bpchar")))
    {
        c.kind = Column::Text;
        // "character" alone is one character; "character varying" alone has no limit
        c.length = bracketed(t, t == QLatin1String("character") ? 1 : -1);
        if (t == QLatin1String("name"))
        {
            c.length = 63;
            c.bytes = true;
        }
    }
    else if (t == QLatin1String("smallint") || t == QLatin1String("integer") || t == QLatin1String("bigint") || t == QLatin1String("oid"))
    {
        c.kind = Column::Number;
        c.scale = 0;
        c.lowest = t == QLatin1String("smallint") ? QStringLiteral("-32768") : t == QLatin1String("integer") ? QStringLiteral("-2147483648")
                   : t == QLatin1String("oid") ? QStringLiteral("0") : QStringLiteral("-9223372036854775808");
        c.highest = t == QLatin1String("smallint") ? QStringLiteral("32767") : t == QLatin1String("integer") ? QStringLiteral("2147483647")
                    : t == QLatin1String("oid") ? QStringLiteral("4294967295") : QStringLiteral("9223372036854775807");
        c.precision = int(c.highest.size());
    }
    else if (t.startsWith(QLatin1String("numeric")))
    {
        c.kind = Column::Number;
        static const QRegularExpression ps(QStringLiteral("\\((\\d+)(?:,\\s*(-?\\d+))?\\)"));
        const QRegularExpressionMatch m = ps.match(t);
        if (m.hasMatch())
        {
            c.precision = m.captured(1).toInt();
            c.scale = m.captured(2).isEmpty() ? 0 : m.captured(2).toInt();
        }
    }
    else if (t == QLatin1String("real") || t == QLatin1String("double precision"))
    {
        c.kind = Column::Number;
        c.floating = true;
    }
    else if (t == QLatin1String("date"))
        c.kind = Column::Date;
    else if (t.startsWith(QLatin1String("timestamp")))
    {
        c.kind = Column::DateTime;
        c.fraction = bracketed(t, 6);
    }
    else if (t.startsWith(QLatin1String("time")))
    {
        c.kind = Column::Time;
        c.fraction = bracketed(t, 6);
    }
    else if (t == QLatin1String("boolean"))
        c.kind = Column::Boolean;
    else if (t == QLatin1String("bytea"))
        c.kind = Column::Unsupported;
    else
        c.kind = Column::Other;     // uuid, json, inet, interval, money, domains...
    return c;
}

ByteCount oracleByteCount(const QString &characterSet)
{
    const QString s = characterSet.toUpper();
    // one byte a character: the names of Oracle's single-byte sets say 7 or 8 bits
    static const QRegularExpression single(QStringLiteral("^[A-Z]+[78][A-Z0-9]+$"));
    return single.match(s).hasMatch() ? OneByte : Utf8;
}

// ----------------------------------------------------------------- values

QString shown(const toImportValue &v)
{
    if (v.kind == toImportValue::Empty)
        return QString();
    return textOf(v);
}

bool plainNumber(const QString &text, QString &plain)
{
    Digits d;
    if (!digitsOf(text, d))
        return false;
    plain = plainOf(d);
    return true;
}

bool parseDate(const QString &text, const QString &format, QDate &date, QTime &time, bool &hasTime)
{
    QString fraction;
    return dateOf(text, format, date, time, hasTime, fraction);
}

bool parseTime(const QString &text, QTime &time)
{
    QString fraction;
    return timeAt(text.trimmed(), 0, time, fraction);
}

static Converted convertPlain(const Table &table, const Column &column, const Transform &transform, const toImportValue &v);

Converted convert(const Table &table, const Column &column, const Transform &transform, const toImportValue &v)
{
    Converted out = convertPlain(table, column, transform, v);
    // what a CHECK of the table lets into the column, where it is a plain list of values
    if (out.failed == Failure::None && !out.null && !column.allowed.isEmpty() && (column.kind == Column::Text || column.kind == Column::Other))
    {
        // a CHAR column compares without the spaces at its end
        QString stored = out.text;
        while (stored.endsWith(QLatin1Char(' ')))
            stored.chop(1);
        bool found = false;
        for (const QString &one : column.allowed)
            found = found || one == stored || (table.dialect == MySql && one.compare(stored, Qt::CaseInsensitive) == 0);
        if (!found)
            return failed(Failure::NotInList, tr("not one of the values the table's check allows (%1)").arg(column.allowed.join(QStringLiteral(", "))));
    }
    return out;
}

bool takeCheck(Table &table, const QString &condition)
{
    // ((active = ANY (ARRAY['Y'::bpchar, 'N'::bpchar])))   "ACTIVE" in ('Y','N')   (`active` in (_utf8mb4'Y',_utf8mb4'N'))
    static const QRegularExpression head(QStringLiteral("^[\\s(]*[\"`]?(\\w+)[\"`]?\\s*\\)?(?:::\\w+(?:\\s+varying)?)?\\s*\\)*\\s*(?:IN\\b|=\\s*ANY\\b)"),
                                         QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression literal(QStringLiteral("'((?:[^']|'')*)'"));
    static const QRegularExpression rest(QStringLiteral("::\\w+(?:\\s+varying)?(?:\\(\\d+\\))?(?:\\[\\])?|\\bARRAY\\b|\\b_\\w+(?=\\s*$|\\s*[,)\\]])|[\\s,()\\[\\]]"),
                                         QRegularExpression::CaseInsensitiveOption);
    // MySQL writes the quotes of its texts with a backslash before each
    const QString written = table.dialect == MySql ? QString(condition).replace(QLatin1String("\\'"), QLatin1String("'")) : condition;
    const QRegularExpressionMatch start = head.match(written);
    if (!start.hasMatch())
        return false;
    QString list = written.mid(start.capturedEnd());
    QStringList values;
    auto it = literal.globalMatch(list);
    while (it.hasNext())
        values << it.next().captured(1).replace(QLatin1String("''"), QLatin1String("'"));
    // a character set before a text (_utf8mb4'Y') goes with the text
    list.replace(QRegularExpression(QStringLiteral("(?:\\b_\\w+)?'(?:[^']|'')*'")), QString());
    list.remove(rest);
    if (values.isEmpty() || !list.isEmpty())
        return false;
    for (Column &column : table.columns)
        if (column.name.compare(start.captured(1), table.dialect == Oracle || table.dialect == MySql ? Qt::CaseInsensitive : Qt::CaseSensitive) == 0)
        {
            if (column.kind != Column::Text && column.kind != Column::Other)
                return false;
            for (QString &one : values)
                while (one.endsWith(QLatin1Char(' ')))
                    one.chop(1);
            // two checks on a column: what both let in
            if (column.allowed.isEmpty())
                column.allowed = values;
            else
                column.allowed.removeIf([&](const QString &had) { return !values.contains(had); });
            return true;
        }
    return false;
}

static Converted convertPlain(const Table &table, const Column &column, const Transform &transform, const toImportValue &v)
{
    if (v.kind == toImportValue::Error)
        return failed(Failure::CellError, v.text.startsWith(QLatin1Char('#')) ? tr("the cell holds the error %1").arg(v.text) : v.text);

    // what is null
    bool null = v.kind == toImportValue::Empty;
    QString text;
    if (v.kind == toImportValue::Text)
    {
        text = v.text;
        const bool characters = column.kind == Column::Text || column.kind == Column::Other;
        // only a column of characters keeps spaces at the ends; a number or a date never has them
        if (transform.trim || !characters)
            text = text.trimmed();
        // Oracle has no text of no length: it is NULL there whatever is chosen
        if (text.isEmpty() && (transform.emptyIsNull || !characters || table.dialect == Oracle))
            null = true;
        if (transform.nullWord && text.compare(QLatin1String("NULL"), Qt::CaseInsensitive) == 0)
            null = true;
    }
    if (null)
    {
        if (!column.nullable && !column.hasDefault)
            return failed(Failure::Required, tr("required, and the cell is empty"));
        return Converted();
    }

    // A sheet keeps 15 digits of a number. A longer one comes out of it with
    // zeros where its last digits were: an identifier that is no longer the
    // real one, and must never be loaded as if it were.
    if (v.kind == toImportValue::Number)
    {
        Digits d;
        if (digitsOf(v.text, d) && d.whole.size() > 15 && d.fraction.isEmpty())
        {
            // Excel leaves zeros there; a writer that keeps the whole floating
            // point number leaves other digits, as far from the real ones.
            // Above 2^53 no whole number is sure in a cell, whatever it shows.
            bool zeros = true;
            for (qsizetype i = 15; i < d.whole.size(); ++i)
                zeros = zeros && d.whole.at(i) == QLatin1Char('0');
            if (zeros || d.whole.size() > 16 || d.whole > QLatin1String("9007199254740992"))
                return failed(Failure::DigitsLost, tr("a number of %1 digits: the sheet kept 15, the rest are not the real ones").arg(d.whole.size()));
        }
        // nor does a sheet keep a fraction behind more than 15 digits
        else if (d.whole.size() > 15 && !d.fraction.isEmpty())
            return failed(Failure::DigitsLost, tr("a number of %1 digits before the point and a fraction: a sheet keeps 15 digits in all").arg(d.whole.size()));
    }

    switch (column.kind)
    {
        case Column::Text:
        case Column::Other:
        {
            QString t = v.kind == toImportValue::Text ? text : textOf(v);
            if (transform.letters == Transform::Upper)
                t = t.toUpper();
            else if (transform.letters == Transform::Lower)
                t = t.toLower();
            if (column.kind == Column::Text && column.length >= 0)
            {
                const int size = sizeOf(table, column, t);
                if (size > column.length)
                {
                    if (!transform.cutToFit)
                        return failed(Failure::TooLong,
                                      column.bytes && table.byteCount == Utf8 ? tr("%1 bytes, the column holds %2").arg(size).arg(column.length)
                                                                              : tr("%1 characters, the column holds %2").arg(size).arg(column.length));
                    t = cut(table, column, t);
                }
            }
            return value(t);
        }
        case Column::Number:
        {
            Digits d;
            if (v.kind == toImportValue::Number)
            {
                if (!digitsOf(v.text, d))
                    return failed(Failure::NotNumber, tr("not a number"));
                roundToFifteen(d);
            }
            else if (v.kind == toImportValue::Boolean)
                digitsOf(v.truth ? QStringLiteral("1") : QStringLiteral("0"), d);
            else if (v.kind == toImportValue::Text)
            {
                bool misplaced = false;
                if (!numberOfText(text, transform, d, &misplaced))
                    return failed(Failure::NotNumber,
                                  misplaced ? tr("\"%1\" is the thousands sign, and does not stand where one does").arg(transform.thousands)
                                  : transform.decimal == QLatin1Char('.') ? tr("not a number")
                                  : tr("not a number with \"%1\" as its decimal sign").arg(transform.decimal));
            }
            else
                return failed(Failure::NotNumber, tr("a date or a time, the column holds numbers"));
            const Converted read = number(table, column, d);
            if (read.failed != Failure::None || (table.dialect != MySql && table.dialect != MariaDb)
                    || !column.type.startsWith(QLatin1String("year"), Qt::CaseInsensitive))
                return read;
            // the digits as the file has them: 0000 and 00 are two years
            static const QRegularExpression digits(QStringLiteral("^[0-9]+$"));
            return value(toSqlLiteral::year(v.kind == toImportValue::Text && digits.match(text).hasMatch() ? text : read.text));
        }
        case Column::Date:
        case Column::DateTime:
        {
            if (v.kind == toImportValue::Date)
                return dateValue(column, v.date, QTime(0, 0), false, QString());
            if (v.kind == toImportValue::DateTime)
                return dateValue(column, v.date, v.time, true, milliseconds(v.time));
            if (v.kind == toImportValue::Number)
                return failed(Failure::NotDate, tr("a number, not a date (in the spreadsheet, format the cells as dates)"));
            if (v.kind != toImportValue::Text)
                return failed(Failure::NotDate, tr("not a date"));
            QDate date;
            QTime time;
            bool hasTime = false;
            QString fraction;
            if (!dateOf(text, transform.dateFormat, date, time, hasTime, fraction))
            {
                // a date and time but for the zone behind it: say that, and not that it is no date
                const QString zone = zoneBehind(text);
                if (!zone.isEmpty() && dateOf(text.trimmed().chopped(zone.size()), transform.dateFormat, date, time, hasTime, fraction))
                    return failed(Failure::NotDate, zoneRefused(zone));
                return failed(Failure::NotDate, tr("not a date in %1").arg(transform.dateFormat.isEmpty() ? QStringLiteral("YYYY-MM-DD") : transform.dateFormat));
            }
            return dateValue(column, date, time, hasTime, fraction);
        }
        case Column::Time:
        {
            QTime time;
            QString fraction;
            if (v.kind == toImportValue::Time)
            {
                time = v.time;
                fraction = milliseconds(v.time);
            }
            else if (v.kind != toImportValue::Text || !timeAt(text, 0, time, fraction))
            {
                const QString zone = v.kind == toImportValue::Text ? zoneBehind(text) : QString();
                if (!zone.isEmpty() && timeAt(text.trimmed().chopped(zone.size()), 0, time, fraction))
                    return failed(Failure::NotTime, zoneRefused(zone));
                return failed(Failure::NotTime, tr("not a time of day"));
            }
            QString tail;
            Converted failure;
            if (!fractionFor(column, fraction, tail, failure))
                return failure;
            return value(isoTime(time) + tail);
        }
        case Column::Boolean:
        {
            bool truth = false;
            if (v.kind == toImportValue::Boolean)
                truth = v.truth;
            else if (!((v.kind == toImportValue::Text || v.kind == toImportValue::Number) && booleanOf(v.kind == toImportValue::Text ? text : textOf(v), truth)))
                return failed(Failure::NotBoolean, tr("not true or false"));
            return value(truth ? QStringLiteral("true") : QStringLiteral("false"));
        }
        case Column::Enum:
        case Column::Set:
        {
            const QString t = v.kind == toImportValue::Text ? text : textOf(v);
            const QStringList wanted = column.kind == Column::Set ? t.split(QLatin1Char(',')) : QStringList(t);
            QStringList stored;
            for (const QString &one : wanted)
            {
                int found = int(column.values.indexOf(one));
                // MySQL takes the values whatever their case; PostgreSQL as they are written
                if (found < 0 && table.dialect != PostgreSql)
                    for (int i = 0; i < column.values.size() && found < 0; ++i)
                        if (column.values.at(i).compare(one, Qt::CaseInsensitive) == 0)
                            found = i;
                if (found < 0)
                    return failed(Failure::NotInList, tr("not one of the column's values (%1)").arg(column.values.join(QStringLiteral(", "))));
                stored << column.values.at(found);
            }
            return value(stored.join(QLatin1Char(',')));
        }
        case Column::Unsupported:
            break;
    }
    return failed(Failure::Unsupported, tr("the type %1 cannot be loaded from a file").arg(column.type));
}

// ------------------------------------------------------------ suggestions

QStringList dateFormats()
{
    return { QStringLiteral("YYYY-MM-DD"), QStringLiteral("DD/MM/YYYY"), QStringLiteral("MM/DD/YYYY"), QStringLiteral("DD.MM.YYYY"),
             QStringLiteral("DD-MM-YYYY"), QStringLiteral("MM-DD-YYYY"), QStringLiteral("YYYY/MM/DD"), QStringLiteral("YYYYMMDD"),
             QStringLiteral("DD-MON-YYYY"), QStringLiteral("DD-MON-YY"), QStringLiteral("DD MON YYYY"), QStringLiteral("MON DD, YYYY"),
             QStringLiteral("DD/MM/YY"), QStringLiteral("MM/DD/YY"),
             QStringLiteral("YYYY-MM-DD HH24:MI:SS"), QStringLiteral("DD/MM/YYYY HH24:MI:SS"), QStringLiteral("MM/DD/YYYY HH:MI:SS AM") };
}

// One reading of a column's values: every value is read in each way it
// could be meant, and the readings that take every value are what is left.
// No shape of a value is looked for: the reader that loads it is the test.
struct Reading::Private
{
    Column column;
    Transform transform;
    qint64 values = 0;
    // numbers: read with a point as the decimal sign only, with a comma
    // only, both ways and not alike. neither: values no reading takes, of
    // numbers and of dates
    qint64 onlyPoint = 0, onlyComma = 0, either = 0, neither = 0;
    struct Seen { QString text; qint64 row = 0; QString point, comma; } aPoint, aComma, anEither, aNeither;
    bool commas = false;
    QStringList currencies;
    // dates: per format of the list, how many values it read, whether it
    // has read every one, and what it read (so that two formats that read
    // the same dates count as one)
    QStringList formats;
    QList<qint64> fits;
    QList<bool> alive;
    QList<size_t> read;
    QList<Seen> missed;     // per format: the first value it did not read
};

Reading::Reading(const Column &column, const Transform &transform)
    : P(new Private)
{
    P->column = column;
    P->transform = transform;
    if (column.kind == Column::Date || column.kind == Column::DateTime)
    {
        P->formats = dateFormats();
        P->fits = QList<qint64>(P->formats.size(), 0);
        P->alive = QList<bool>(P->formats.size(), true);
        P->read = QList<size_t>(P->formats.size(), 0);
        P->missed = QList<Private::Seen>(P->formats.size());
    }
}

Reading::~Reading() = default;
Reading::Reading(const Reading &other) : P(new Private(*other.P)) {}
Reading &Reading::operator=(const Reading &other)
{
    if (this != &other)
        *P = *other.P;
    return *this;
}

void Reading::add(const toImportValue &v, qint64 row)
{
    // a number or a date of a workbook is no text, and needs no format; nor does a column of another kind
    if (v.kind != toImportValue::Text || (P->column.kind != Column::Number && P->column.kind != Column::Date && P->column.kind != Column::DateTime))
        return;
    const QString t = v.text.trimmed();
    if (t.isEmpty() || (P->transform.nullWord && t.compare(QLatin1String("NULL"), Qt::CaseInsensitive) == 0))
        return;
    ++P->values;
    const auto seen = [&](Private::Seen &one, const QString &point = QString(), const QString &comma = QString())
    {
        if (one.text.isEmpty())
            one = Private::Seen { t, row, point, comma };
    };
    if (P->column.kind == Column::Number)
    {
        Transform point, comma;
        point.thousands = QStringLiteral(",");
        comma.decimal = QLatin1Char(',');
        comma.thousands = QStringLiteral(".");
        for (const QString &symbol : { QStringLiteral("$"), QStringLiteral("€"), QStringLiteral("£"), QStringLiteral("¥") })
            if (t.contains(symbol))
            {
                if (point.currency.isEmpty())
                    point.currency = comma.currency = symbol;
                if (!P->currencies.contains(symbol))
                    P->currencies << symbol;
            }
        P->commas = P->commas || t.contains(QLatin1Char(','));
        Digits dp, dc;
        const bool byPoint = numberOfText(t, point, dp), byComma = numberOfText(t, comma, dc);
        if (byPoint && byComma && plainOf(dp) != plainOf(dc))
        {
            ++P->either;
            seen(P->anEither, plainOf(dp), plainOf(dc));
        }
        else if (byPoint && !byComma)
        {
            ++P->onlyPoint;
            seen(P->aPoint);
        }
        else if (byComma && !byPoint)
        {
            ++P->onlyComma;
            seen(P->aComma);
        }
        else if (!byPoint)
        {
            ++P->neither;
            seen(P->aNeither);
        }
    }
    else
    {
        QList<bool> reads(P->formats.size(), false);
        QList<size_t> as(P->formats.size(), 0);
        bool any = false;
        for (int f = 0; f < P->formats.size(); ++f)
        {
            QDate date;
            QTime time;
            bool hasTime = false;
            reads[f] = parseDate(t, P->formats.at(f), date, time, hasTime);
            if (reads.at(f))
                as[f] = qHashMulti(P->read.at(f), date.toJulianDay(), hasTime ? time.msecsSinceStartOfDay() : -1);
            any = any || reads.at(f);
        }
        // a value no format reads says nothing of the format: its row fails the check
        if (!any)
        {
            ++P->neither;
            seen(P->aNeither);
            return;
        }
        for (int f = 0; f < P->formats.size(); ++f)
            if (reads.at(f))
            {
                ++P->fits[f];
                P->read[f] = as.at(f);
            }
            else
            {
                P->alive[f] = false;
                seen(P->missed[f]);
            }
    }
}

Suggestion Reading::result() const
{
    Suggestion s;
    if (P->values == 0)
        return s;
    s.seen = true;
    const auto where = [](const Private::Seen &one)
    {
        return one.row > 0 ? tr("\"%1\" in row %2").arg(one.text).arg(one.row) : tr("\"%1\"").arg(one.text);
    };
    if (P->column.kind == Column::Number)
    {
        const QString currency = P->currencies.value(0);
        Transform point, comma;
        point.currency = comma.currency = currency;
        if (P->commas)
            point.thousands = QStringLiteral(",");
        comma.decimal = QLatin1Char(',');
        comma.thousands = QStringLiteral(".");
        // what is shown until the user has chosen: the reading most values take
        s.transform = P->onlyComma > P->onlyPoint ? comma : point;
        // A value neither way reads says nothing of the format: its row
        // fails the check. A column of nothing else has no format yet.
        if (P->neither == P->values)
        {
            s.ambiguous = true;
            s.note = tr("no value is a number with a point or with a comma as the decimal sign (%1): choose the format to check the file by").arg(where(P->aNeither));
        }
        else if (P->onlyPoint > 0 && P->onlyComma > 0)
        {
            s.ambiguous = true;
            s.note = tr("%1 has a point as the decimal sign and %2 a comma: choose the format to check the file by").arg(where(P->aPoint), where(P->aComma));
        }
        else if (P->currencies.size() > 1)
        {
            s.ambiguous = true;
            s.note = tr("the values carry more than one currency sign (%1): choose the format to check the file by").arg(P->currencies.join(QLatin1Char(' ')));
        }
        else if (P->onlyPoint == 0 && P->onlyComma == 0 && P->either > 0)
        {
            s.ambiguous = true;
            s.note = tr("%1 may be a thousand or a decimal (%2 or %3): choose the decimal sign").arg(where(P->anEither), P->anEither.point, P->anEither.comma);
        }
        else if (P->onlyComma > 0)
            s.note = tr("a comma taken as the decimal sign");
    }
    else
    {
        // the formats that read every value, those that read the same dates as one
        QList<int> whole;
        QList<size_t> kinds;
        int best = 0;
        for (int f = 0; f < P->formats.size(); ++f)
        {
            if (P->fits.at(f) > P->fits.at(best))
                best = f;
            if (P->alive.at(f) && !kinds.contains(P->read.at(f)))
            {
                kinds << P->read.at(f);
                whole << f;
            }
        }
        if (P->neither == P->values)
        {
            s.ambiguous = true;
            s.note = tr("no format of the list reads these dates (%1): type the format").arg(where(P->aNeither));
        }
        else if (whole.isEmpty())
        {
            s.transform.dateFormat = P->formats.at(best);
            s.ambiguous = true;
            s.note = tr("no format reads every date: %1 reads the most and not %2. Choose the format to check the file by").arg(P->formats.at(best), where(P->missed.at(best)));
        }
        else
        {
            s.transform.dateFormat = P->formats.at(whole.first());
            if (whole.size() > 1)
            {
                s.ambiguous = true;
                const auto dayFirst = [](const QString &f) { return f.startsWith(QLatin1String("DD")) && f.contains(QLatin1String("MM")); };
                const auto monthFirst = [](const QString &f) { return f.startsWith(QLatin1String("MM")); };
                bool day = false, month = false;
                for (int f : std::as_const(whole))
                {
                    day = day || dayFirst(P->formats.at(f));
                    month = month || monthFirst(P->formats.at(f));
                }
                s.note = day && month ? tr("day first and month first both read these dates: choose the format")
                         : tr("%1 and %2 both read every date, and not as the same days: choose the format").arg(P->formats.at(whole.at(0)), P->formats.at(whole.at(1)));
            }
        }
    }
    return s;
}

Suggestion suggest(const Column &column, const QList<toImportValue> &sample)
{
    Reading reading(column, Transform());
    for (const toImportValue &v : sample)
        reading.add(v, 0);
    return reading.result();
}

// ---------------------------------------------------------------- mapping

QString plainName(const QString &name)
{
    QString plain;
    for (QChar c : name)
        if (c.isLetterOrNumber())
            plain += c.toLower();
    return plain;
}

namespace
{
Mapping emptyMapping(const Table &table)
{
    Mapping m;
    for (const Column &c : table.columns)
    {
        m.sources << Source();
        m.transforms << Transform();
        m.keys << c.key;
    }
    return m;
}

bool takesValue(const Column &c)
{
    return !c.generated && c.kind != Column::Unsupported;
}
}

namespace
{
// What the headings say of each table column: the one file column that is
// it, or the ones it could not be chosen from. A name is looked for as it
// is first, and only a column that found nothing so for its looser form: a
// guess between two is never made, a wrong one loads the rows into the wrong
// columns without a word.
struct ByHeading
{
    QList<int> chosen;          // -1: none
    QList<QList<int>> doubt;    // the file columns that could each be it
};

ByHeading byHeading(const Table &table, const QStringList &headings)
{
    ByHeading result;
    result.chosen = QList<int>(table.columns.size(), -1);
    result.doubt = QList<QList<int>>(table.columns.size());
    QList<bool> used(headings.size(), false), settled(table.columns.size(), false);
    for (int i = 0; i < table.columns.size(); ++i)
        settled[i] = !takesValue(table.columns.at(i));
    const auto exact = [](const QString &name) { return name.trimmed().toLower(); };
    for (const bool loose : { false, true })
    {
        // the headings each open column could take, and the columns each heading could feed
        QList<QList<int>> could(table.columns.size());
        QList<int> wanted(headings.size(), 0);
        for (int i = 0; i < table.columns.size(); ++i)
        {
            if (settled.at(i))
                continue;
            const QString name = loose ? plainName(table.columns.at(i).name) : exact(table.columns.at(i).name);
            if (name.isEmpty())
                continue;
            for (int h = 0; h < headings.size(); ++h)
                if (!used.at(h) && (loose ? plainName(headings.at(h)) : exact(headings.at(h))) == name)
                {
                    could[i] << h;
                    ++wanted[h];
                }
        }
        for (int i = 0; i < table.columns.size(); ++i)
        {
            if (could.at(i).isEmpty())
                continue;
            settled[i] = true;
            if (could.at(i).size() == 1 && wanted.at(could.at(i).first()) == 1)
                result.chosen[i] = could.at(i).first();
            else
                result.doubt[i] = could.at(i);
        }
        // a heading that was looked at is not given out again for a looser reason
        for (const QList<int> &taken : std::as_const(could))
            for (int h : taken)
                used[h] = true;
    }
    return result;
}
}

Mapping mapByHeading(const Table &table, const QStringList &headings)
{
    Mapping m = emptyMapping(table);
    const ByHeading found = byHeading(table, headings);
    for (int i = 0; i < table.columns.size(); ++i)
        if (found.chosen.at(i) >= 0)
        {
            m.sources[i].kind = Source::File;
            m.sources[i].column = found.chosen.at(i);
        }
    return m;
}

QStringList undecided(const Table &table, const Mapping &mapping, const QStringList &headings)
{
    QStringList result;
    const ByHeading found = byHeading(table, headings);
    for (int i = 0; i < table.columns.size(); ++i)
    {
        QString says;
        if (!found.doubt.at(i).isEmpty() && mapping.sources.value(i).kind == Source::Nothing)
        {
            QStringList named;
            for (int h : found.doubt.at(i))
                named << tr("%1 (%2)").arg(h + 1).arg(headings.at(h));
            if (named.size() > 1)
                says = tr("file columns %1 could each be this one: none was taken, choose one").arg(named.join(QStringLiteral(", ")));
            else
                says = tr("file column %1 could be another column of the table as well: not taken, choose").arg(named.first());
        }
        result << says;
    }
    return result;
}

Mapping mapByPosition(const Table &table, int fileColumns)
{
    Mapping m = emptyMapping(table);
    int next = 0;
    for (int i = 0; i < table.columns.size() && next < fileColumns; ++i)
    {
        if (!takesValue(table.columns.at(i)))
            continue;
        m.sources[i].kind = Source::File;
        m.sources[i].column = next++;
    }
    return m;
}

Mapping mapOnto(const Table &before, const Mapping &mapping, const Table &now, const QStringList &headings, QStringList &gone)
{
    Mapping m = emptyMapping(now);
    // What the mapping had for a column that is in the table no more. A key
    // the user ticked is no key without one of its columns: the rest of it
    // finds other rows, so no column is a key until the user ticks one.
    bool keyGone = false;
    for (int was = 0; was < before.columns.size() && was < mapping.sources.size(); ++was)
    {
        if (now.indexOf(before.columns.at(was).name) >= 0)
            continue;
        const Source &source = mapping.sources.at(was);
        const bool ticked = mapping.keys.value(was) && !before.columns.at(was).key;
        keyGone = keyGone || ticked;
        const QString name = before.columns.at(was).name;
        const QString fedBy = source.kind == Source::File ? (headings.value(source.column).trimmed().isEmpty()
                                                             ? tr("file column %1").arg(source.column + 1)
                                                             : tr("the file column \"%1\"").arg(headings.value(source.column).trimmed()))
                              : QString();
        if (ticked)
            gone << (fedBy.isEmpty() ? tr("The column %1, which was ticked as part of the key, is no longer in the table. No column is ticked "
                                          "as a key now: the rest of the key would find other rows.").arg(name)
                     : tr("The column %1, which was ticked as part of the key and fed by %2, is no longer in the table. No column is ticked "
                          "as a key now: the rest of the key would find other rows.").arg(name, fedBy));
        else if (source.kind == Source::File)
            gone << tr("The column %1 is no longer in the table: %2, which fed it, is loaded into no column.").arg(name, fedBy);
        else if (source.kind != Source::Nothing)
            gone << tr("The column %1 is no longer in the table: the value it was given is loaded into no column.").arg(name);
    }
    if (keyGone)
        m.keys.fill(false);
    QList<int> fed;
    for (int i = 0; i < now.columns.size(); ++i)
    {
        const int was = before.indexOf(now.columns.at(i).name);
        if (was < 0 || was >= mapping.sources.size())
            continue;
        m.sources[i] = mapping.sources.at(was);
        m.transforms[i] = mapping.transforms.value(was);
        if (!keyGone && mapping.keys.value(was) != before.columns.at(was).key)
            m.keys[i] = mapping.keys.value(was);
        if (m.sources.at(i).kind == Source::File)
            fed << m.sources.at(i).column;
    }
    const Mapping named = mapByHeading(now, headings);
    for (int i = 0; i < now.columns.size(); ++i)
        if (before.indexOf(now.columns.at(i).name) < 0 && named.sources.at(i).kind == Source::File && !fed.contains(named.sources.at(i).column))
            m.sources[i] = named.sources.at(i);
    return m;
}

Mapping mapAgain(const Table &table, const Mapping &mapping, const QStringList &before, const QStringList &now, QStringList &lost)
{
    const auto exact = [](const QString &name) { return name.trimmed().toLower(); };
    // where the heading is, when it is there once; else -1
    const auto only = [&](const QStringList &headings, const QString &name)
    {
        int found = -1;
        for (int h = 0; h < headings.size(); ++h)
            if (exact(headings.at(h)) == name)
            {
                if (found >= 0)
                    return -1;
                found = h;
            }
        return found;
    };
    const Mapping matched = before.join(QString()).isEmpty() ? mapByPosition(table, int(before.size())) : mapByHeading(table, before);
    const Mapping matches = mapByHeading(table, now);
    Mapping m = mapping;
    const QStringList waiting = lost;
    lost = QStringList(table.columns.size());
    for (int i = 0; i < table.columns.size() && i < m.sources.size(); ++i)
    {
        Source &s = m.sources[i];
        const Source &was = matched.sources.at(i);
        const bool byName = s.kind == was.kind && (s.kind != Source::File || s.column == was.column);
        if (s.kind == Source::Nothing && byName)
            s = matches.sources.at(i);
        if (s.kind == Source::Nothing)
            lost[i] = waiting.value(i);
        if (mapping.sources.at(i).kind != Source::File)
            continue;
        const QString heading = before.value(s.column).trimmed();
        const int again = heading.isEmpty() || only(before, exact(heading)) < 0 ? -1 : only(now, exact(heading));
        if (again >= 0)
            s.column = again;
        else if (byName && matches.sources.at(i).kind == Source::File)
            s = matches.sources.at(i);
        else
        {
            lost[i] = heading.isEmpty()
                      ? tr("it was fed by file column %1, which has no heading to find it by in the file as it was saved again").arg(s.column + 1)
                      : tr("it was fed by the file column \"%1\", which the file as it was saved again does not have, or has twice").arg(heading);
            s = Source();
        }
    }
    return m;
}

QStringList misfits(const Table &table, const Mapping &mapping, const QStringList &headings)
{
    QStringList result;
    for (int i = 0; i < table.columns.size() && i < mapping.sources.size(); ++i)
    {
        const Source &s = mapping.sources.at(i);
        if (s.kind != Source::File || s.column < 0 || s.column >= headings.size())
            continue;
        const QString heading = plainName(headings.at(s.column));
        if (heading.isEmpty() || heading == plainName(table.columns.at(i).name))
            continue;
        for (int other = 0; other < table.columns.size(); ++other)
            if (other != i && plainName(table.columns.at(other).name) == heading)
            {
                result << tr("the file column headed %1 feeds %2").arg(headings.at(s.column), table.columns.at(i).name);
                break;
            }
    }
    return result;
}

bool looksLikeHeadings(const Table &table, const QList<toImportRow> &rows)
{
    if (rows.isEmpty() || rows.first().values.isEmpty())
        return false;
    const toImportRow &first = rows.first();
    for (const toImportValue &v : first.values)
        if (v.kind != toImportValue::Text || v.text.trimmed().isEmpty())
            return false;
    // names of the table
    for (const toImportValue &v : first.values)
        for (const Column &c : table.columns)
            if (plainName(v.text) == plainName(c.name) && !plainName(c.name).isEmpty())
                return true;
    // a column of other things than texts under a text
    for (int r = 1; r < rows.size(); ++r)
        for (int i = 0; i < rows.at(r).values.size() && i < first.values.size(); ++i)
        {
            const toImportValue &v = rows.at(r).values.at(i);
            QString plain;
            const bool below = v.kind == toImportValue::Number || v.kind == toImportValue::Date || v.kind == toImportValue::DateTime
                               || v.kind == toImportValue::Boolean || (v.kind == toImportValue::Text && plainNumber(v.text, plain));
            if (below && !plainNumber(first.values.at(i).text, plain))
                return true;
        }
    return false;
}

QStringList mappingProblems(const Table &table, const Mapping &mapping, Mode mode)
{
    QStringList problems;
    if (!table.problem.isEmpty())
        problems << table.problem;
    bool anyKey = false, anyValue = false, anySource = false;
    for (int i = 0; i < table.columns.size() && i < mapping.sources.size(); ++i)
    {
        const Column &c = table.columns.at(i);
        const Source &s = mapping.sources.at(i);
        const bool key = mapping.keys.value(i);
        if (s.kind != Source::Nothing)
        {
            anySource = true;
            if (c.generated)
                problems << tr("%1 is filled by the database itself and takes no value").arg(c.name);
            else if (c.kind == Column::Unsupported)
                problems << tr("%1 has the type %2, which cannot be loaded from a file").arg(c.name, c.type);
        }
        if (s.kind == Source::Sequence)
        {
            if (table.dialect == MySql || table.dialect == MariaDb)
                problems << tr("%1: this database has no sequences to take values from").arg(c.name);
            else if (mode == Update || mode == Delete)
                problems << tr("%1: a sequence gives values to new rows only").arg(c.name);
            else if (s.text.isEmpty())
                problems << tr("%1: no sequence is chosen").arg(c.name);
        }
        if (s.kind == Source::Constant && c.kind != Column::Unsupported && !c.generated)
        {
            toImportValue v = toImportValue::ofText(s.text);
            const Converted converted = convert(table, c, mapping.transforms.value(i), v);
            if (converted.failed != Failure::None)
                problems << tr("%1: the constant \"%2\" is %3").arg(c.name, s.text, converted.reason);
        }
        if ((mode == Insert || mode == Merge) && c.required() && s.kind == Source::Nothing)
            problems << tr("%1 is required (NOT NULL without a default) and nothing feeds it").arg(c.name);
        if (mode != Insert && key)
        {
            anyKey = true;
            if (s.kind != Source::File && s.kind != Source::Constant)
                problems << tr("%1 is a key column: it needs a file column or a constant to find the rows by").arg(c.name);
        }
        if (!key && (s.kind == Source::File || s.kind == Source::Constant))
            anyValue = true;
    }
    if (mode != Insert && !anyKey)
        problems << tr("no key column is ticked: the rows to change cannot be found");
    if (mode == Update && !anyValue)
        problems << tr("no column besides the key has a source: there is nothing to update");
    if (mode == Insert && !anySource)
        problems << tr("no column has a source");
    return problems;
}

// ---------------------------------------------------------------- checker

Checker::Checker(const Table &table, const Mapping &mapping, Mode mode, int fileColumns)
    : T(table), M(mapping), Mode_(mode), FileColumns(fileColumns)
{
    for (int i = 0; i < T.columns.size(); ++i)
    {
        Converted constant;
        if (M.sources.value(i).kind == Source::Constant)
            constant = convert(T, T.columns.at(i), M.transforms.value(i), toImportValue::ofText(M.sources.at(i).text));
        Constants << constant;
        // rows are told apart by the ticked key; of an insert, by the
        // primary key when the file gives all of it
        if (M.keys.value(i))
            KeyColumns << i;
        const Column::Kind kind = T.columns.at(i).kind;
        if (M.sources.value(i).kind == Source::File && (kind == Column::Number || kind == Column::Date || kind == Column::DateTime))
            Readings.insert(i, Reading(T.columns.at(i), M.transforms.value(i)));
    }
    for (int i : std::as_const(KeyColumns))
        if (M.sources.value(i).kind != Source::File && M.sources.value(i).kind != Source::Constant)
        {
            KeyColumns.clear();     // a sequence or the database gives part of the key: nothing to compare
            break;
        }
}

RowResult Checker::check(const toImportRow &row)
{
    RowResult result;
    ++Rows;
    const auto fail = [&](Failure::Kind kind, int column, const QString &shownValue, const QString &reason)
    {
        Failure f;
        f.kind = kind;
        f.row = row.number;
        f.column = column;
        f.value = shownValue;
        f.reason = reason;
        result.failures << f;
        ++Counts[quint64(column + 1) * 64 + quint64(kind)];
    };
    result.values.resize(T.columns.size());
    if (!row.problem.isEmpty())
        fail(Failure::RowShape, -1, QString(), row.problem);
    else if (FileColumns >= 0 && row.values.size() != FileColumns)
        fail(Failure::RowShape, -1, QString(),
             tr("%1 fields, the file has %2 columns").arg(row.values.size()).arg(FileColumns));
    else
    {
        for (int i = 0; i < T.columns.size(); ++i)
        {
            const Source &s = M.sources.value(i);
            const bool key = M.keys.value(i);
            // a delete looks at the key only
            if (Mode_ == Delete && !key)
                continue;
            if (s.kind == Source::Constant)
                result.values[i] = Constants.at(i);
            else if (s.kind == Source::File)
            {
                const toImportValue v = s.column >= 0 && s.column < row.values.size() ? row.values.at(s.column) : toImportValue();
                if (const auto reading = Readings.find(i); reading != Readings.end())
                    reading->add(v, row.number);
                Converted c = convert(T, T.columns.at(i), M.transforms.value(i), v);
                if (c.failed != Failure::None)
                    fail(c.failed, i, shown(v), c.reason);
                else if (c.null && key && Mode_ != Insert)
                {
                    c.failed = Failure::KeyEmpty;
                    c.reason = tr("a key column, and the cell is empty");
                    fail(c.failed, i, QString(), c.reason);
                }
                result.values[i] = c;
            }
        }
        if (result.failures.isEmpty() && !KeyColumns.isEmpty())
        {
            QCryptographicHash hash(QCryptographicHash::Md5);
            bool whole = true;
            for (int i : std::as_const(KeyColumns))
            {
                const Converted &c = result.values.at(i);
                if (c.null)
                    whole = false;  // a key with a null in it is no key the database compares
                hash.addData(c.text.toUtf8());
                hash.addData(QByteArrayView("\x1f", 1));
            }
            if (whole)
            {
                const QByteArray digest = hash.result();
                std::pair<quint64, quint64> key;
                std::memcpy(&key.first, digest.constData(), 8);
                std::memcpy(&key.second, digest.constData() + 8, 8);
                if (Keys.contains(key))
                {
                    QStringList shownKey;
                    for (int i : std::as_const(KeyColumns))
                        shownKey << result.values.at(i).text;
                    fail(Failure::Duplicate, KeyColumns.first(), shownKey.join(QStringLiteral(", ")),
                         tr("the key is in the file a second time"));
                }
                else
                    Keys.insert(key);
            }
        }
    }
    if (!result.failures.isEmpty())
        ++FailingRows;
    return result;
}

QList<Suggestion> Checker::readings() const
{
    QList<Suggestion> all(T.columns.size());
    for (auto each = Readings.constBegin(); each != Readings.constEnd(); ++each)
        all[each.key()] = each.value().result();
    return all;
}

QList<Checker::Count> Checker::counts() const
{
    QList<Count> result;
    for (auto it = Counts.constBegin(); it != Counts.constEnd(); ++it)
        result << Count{ int(it.key() / 64) - 1, Failure::Kind(it.key() % 64), it.value() };
    std::sort(result.begin(), result.end(), [](const Count &a, const Count &b)
    {
        return a.column != b.column ? a.column < b.column : a.kind < b.kind;
    });
    return result;
}

QString kindName(Failure::Kind kind)
{
    switch (kind)
    {
        case Failure::Required: return tr("required and empty");
        case Failure::TooLong: return tr("too long");
        case Failure::NotNumber: return tr("not a number");
        case Failure::TooManyDigits: return tr("too many digits");
        case Failure::TooManyDecimals: return tr("too many decimals");
        case Failure::OutOfRange: return tr("out of range");
        case Failure::NotDate: return tr("not a date");
        case Failure::NotTime: return tr("not a time");
        case Failure::TimeLost: return tr("time the column does not keep");
        case Failure::NotBoolean: return tr("not true or false");
        case Failure::NotInList: return tr("not one of the values");
        case Failure::CellError: return tr("an error in the cell");
        case Failure::Duplicate: return tr("key twice in the file");
        case Failure::KeyEmpty: return tr("key empty");
        case Failure::RowShape: return tr("row not sound");
        case Failure::Unsupported: return tr("type not loadable");
        case Failure::DigitsLost: return tr("digits lost in the sheet");
        case Failure::None: break;
    }
    return QString();
}

}   // namespace toImport
