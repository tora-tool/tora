// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportsteps.h"
#include "core/toimportnumber.h"
#include "core/toxlsxreader.h"

#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>
#include <QtCore/QTimeZone>

#include <algorithm>
#include <memory>
#include <random>

typedef toImportScratch::Value Value;

namespace
{
const int MaxSamples = 20;
const int MaxListed = 200;

QString working(const QString &id)
{
    return QStringLiteral("w_") + id;
}

// ---------------------------------------------------------------- characters

struct Named
{
    const char *name;
    bool lookAlike;
    bool (*is)(char32_t);
};

const Named Names[] =
{
    { "nbsp", false, [](char32_t c) { return c == 0xa0; } },
    { "narrow_nbsp", false, [](char32_t c) { return c == 0x202f; } },
    { "unicode_space", false, [](char32_t c) { return (c >= 0x2000 && c <= 0x200a) || c == 0x3000 || c == 0x1680 || c == 0x205f; } },
    { "zero_width", false, [](char32_t c) { return (c >= 0x200b && c <= 0x200d) || c == 0x2060; } },
    { "bom", false, [](char32_t c) { return c == 0xfeff; } },
    { "soft_hyphen", false, [](char32_t c) { return c == 0xad; } },
    { "line_break", false, [](char32_t c) { return c == '\r' || c == '\n' || c == 0x2028 || c == 0x2029; } },
    { "tab", false, [](char32_t c) { return c == '\t'; } },
    { "control", false, [](char32_t c) { return (c < 0x20 && c != '\t' && c != '\r' && c != '\n') || (c >= 0x7f && c <= 0x9f); } },
    { "curly_quotes", true, [](char32_t c) { return c >= 0x2018 && c <= 0x201f; } },
    { "dashes", true, [](char32_t c) { return c >= 0x2010 && c <= 0x2015; } },
    { "unicode_minus", true, [](char32_t c) { return c == 0x2212; } },
    { "fullwidth", true, [](char32_t c) { return c >= 0xff01 && c <= 0xff5e; } },
};

const Named *named(const QString &name)
{
    for (const Named &one : Names)
        if (name == QLatin1String(one.name))
            return &one;
    return nullptr;
}

char32_t plainForm(char32_t c)
{
    if (c >= 0x2018 && c <= 0x201b)
        return '\'';
    if (c >= 0x201c && c <= 0x201f)
        return '"';
    if ((c >= 0x2010 && c <= 0x2015) || c == 0x2212)
        return '-';
    if (c >= 0xff01 && c <= 0xff5e)
        return c - 0xfee0;
    return c;
}

bool plainSpace(QChar c)
{
    return c == QLatin1Char(' ') || c == QLatin1Char('\t');
}

QString trimmedPlain(const QString &text)
{
    qsizetype from = 0, to = text.size();
    while (from < to && plainSpace(text.at(from)))
        ++from;
    while (to > from && plainSpace(text.at(to - 1)))
        --to;
    return text.mid(from, to - from);
}

// --------------------------------------------------------------------- dates

struct Token
{
    enum Kind { Year4, Year2, Month, Day, MonthShort, MonthLong, Hour24, Hour12, Minute, Second, Fraction, AmPm, Literal } kind;
    QString text;   // Literal
};

bool tokens(const QString &format, QList<Token> &out)
{
    static const struct { const char *word; Token::Kind kind; } words[] =
    {
        { "YYYY", Token::Year4 }, { "MONTH", Token::MonthLong }, { "HH24", Token::Hour24 }, { "MON", Token::MonthShort },
        { "YY", Token::Year2 }, { "MM", Token::Month }, { "DD", Token::Day }, { "HH", Token::Hour12 }, { "MI", Token::Minute },
        { "SS", Token::Second }, { "FF", Token::Fraction }, { "AM", Token::AmPm },
    };
    out.clear();
    const QString upper = format.toUpper();
    for (qsizetype at = 0; at < format.size();)
    {
        bool found = false;
        for (const auto &word : words)
            if (upper.mid(at).startsWith(QLatin1String(word.word)))
            {
                out << Token { word.kind, QString() };
                at += qstrlen(word.word);
                found = true;
                break;
            }
        if (found)
            continue;
        if (!out.isEmpty() && out.last().kind == Token::Literal)
            out.last().text += format.at(at);
        else
            out << Token { Token::Literal, QString(format.at(at)) };
        ++at;
    }
    return !out.isEmpty();
}

bool digits(const QString &text, qsizetype &at, int least, int most, int &value)
{
    qsizetype end = at;
    while (end < text.size() && end - at < most && text.at(end) >= QLatin1Char('0') && text.at(end) <= QLatin1Char('9'))
        ++end;
    if (end - at < least)
        return false;
    value = text.mid(at, end - at).toInt();
    at = end;
    return true;
}

const char *const MonthNames[] = { "january", "february", "march", "april", "may", "june", "july", "august", "september", "october",
                                   "november", "december" };

// ------------------------------------------------------------------- `where`

struct Cell
{
    Value value;
    QChar kind;
};

struct Row
{
    qint64 number = 0;
    QString from;
    QList<Cell> cells;      // in the order of the table's columns
};

class Condition
{
    public:
        // false: `error` says why (a column the table does not have)
        bool compile(const QJsonObject &where, const QStringList &ids, QString &error)
        {
            if (where.contains("all") || where.contains("any"))
            {
                Kind = where.contains("all") ? All : Any;
                for (const QJsonValue &one : where.value(Kind == All ? "all" : "any").toArray())
                {
                    Inner.emplace_back(new Condition);
                    if (!Inner.back()->compile(one.toObject(), ids, error))
                        return false;
                }
                return true;
            }
            if (where.contains("not"))
            {
                Kind = Not;
                Inner.emplace_back(new Condition);
                return Inner.back()->compile(where.value("not").toObject(), ids, error);
            }
            if (where.contains("rows"))
            {
                Kind = Rows;
                for (const QJsonValue &one : where.value("rows").toArray())
                {
                    if (one.isArray())
                        Ranges << qMakePair(qint64(one.toArray().at(0).toDouble()), qint64(one.toArray().at(1).toDouble()));
                    else
                        Ranges << qMakePair(qint64(one.toDouble()), qint64(one.toDouble()));
                }
                return true;
            }
            Index = int(ids.indexOf(where.value("column").toString()));
            if (Index < 0)
            {
                error = QStringLiteral("there is no column %1").arg(where.value("column").toString());
                return false;
            }
            if (where.contains("is"))
                Kind = where.value("is").toString() == QLatin1String("empty") ? Empty : NotEmpty;
            else if (where.contains("equals"))
            {
                Kind = In;
                Texts << where.value("equals").toString();
            }
            else if (where.contains("in"))
            {
                Kind = In;
                for (const QJsonValue &one : where.value("in").toArray())
                    Texts << one.toString();
            }
            else if (where.contains("format"))
            {
                Kind = Format;
                Text = where.value("format").toString();
            }
            else if (where.contains("shape"))
            {
                Kind = Shape;
                Text = where.value("shape").toString();
            }
            else if (where.contains("was"))
            {
                Kind = Was;
                Text = where.value("was").toString();
            }
            else
            {
                Kind = Matches;
                // PCRE2 gives up on a value after so many steps: a pattern cannot hang the import
                Expression.setPattern(QStringLiteral("(*LIMIT_MATCH=200000)") + where.value("matches").toString());
                Expression.setPatternOptions(QRegularExpression::UseUnicodePropertiesOption);
            }
            return true;
        }
        bool test(const Row &row, bool &gaveUp) const
        {
            switch (Kind)
            {
                case All:
                    for (const auto &one : Inner)
                        if (!one->test(row, gaveUp))
                            return false;
                    return true;
                case Any:
                    for (const auto &one : Inner)
                        if (one->test(row, gaveUp))
                            return true;
                    return false;
                case Not:
                    return !Inner.front()->test(row, gaveUp);
                case Rows:
                    for (const auto &range : Ranges)
                        if (row.number >= range.first && row.number <= range.second)
                            return true;
                    return false;
                default:
                    break;
            }
            const Cell &cell = row.cells.at(Index);
            if (Kind == Empty)
                return !cell.value;
            if (Kind == NotEmpty)
                return bool(cell.value);
            if (!cell.value)
                return false;
            switch (Kind)
            {
                case In:
                    return Texts.contains(*cell.value);
                case Format:
                {
                    QDate date;
                    QTime time;
                    bool hasTime;
                    return toImportSteps::readDate(*cell.value, Text, 1950, date, time, hasTime);
                }
                case Shape:
                    return toImportSteps::shapeOf(*cell.value) == Text;
                case Was:
                    return QString(cell.kind) == Text;
                case Matches:
                {
                    const QRegularExpressionMatch match = Expression.match(*cell.value);
                    if (!match.isValid())
                        gaveUp = true;
                    return match.hasMatch();
                }
                default:
                    return false;
            }
        }
    private:
        enum { All, Any, Not, Rows, Empty, NotEmpty, In, Format, Shape, Was, Matches } Kind = All;
        std::vector<std::unique_ptr<Condition>> Inner;
        QList<QPair<qint64, qint64>> Ranges;
        int Index = -1;
        QSet<QString> Texts;
        QString Text;
        QRegularExpression Expression;
};

QJsonArray ranges(QList<qint64> rows)
{
    std::sort(rows.begin(), rows.end());
    QJsonArray out;
    for (qsizetype i = 0; i < rows.size();)
    {
        qsizetype j = i;
        while (j + 1 < rows.size() && rows.at(j + 1) == rows.at(j) + 1)
            ++j;
        if (j == i)
            out << rows.at(i);
        else
            out << QJsonArray { rows.at(i), rows.at(j) };
        i = j + 1;
    }
    return out;
}

QJsonValue shown(const Value &value)
{
    return value ? QJsonValue(*value) : QJsonValue();
}

long double numberOf(const QString &plain)
{
    return std::strtold(plain.toLatin1().constData(), nullptr);
}
}

// ============================================================ the statics

bool toImportSteps::readDate(const QString &given, const QString &format, int baseYear, QDate &date, QTime &time, bool &hasTime)
{
    QList<Token> parts;
    if (!tokens(format, parts))
        return false;
    const QString text = trimmedPlain(given);
    int year = -1, month = -1, day = -1, hour = -1, minute = 0, second = 0, milli = 0;
    bool pm = false, halves = false;
    qsizetype at = 0;
    for (qsizetype i = 0; i < parts.size(); ++i)
    {
        const Token &token = parts.at(i);
        // a number takes all its digits when the next thing is a number too: no separator to end it
        const bool tight = i + 1 >= parts.size() ? false : parts.at(i + 1).kind != Token::Literal;
        const bool numbersOnly = std::none_of(parts.begin(), parts.end(), [](const Token &t) { return t.kind == Token::Literal; });
        const int least = tight || numbersOnly ? 2 : 1;
        switch (token.kind)
        {
            case Token::Year4:
                if (!digits(text, at, 4, 4, year))
                    return false;
                break;
            case Token::Year2:
            {
                int two;
                if (baseYear <= 0 || !digits(text, at, 2, 2, two))
                    return false;
                year = baseYear - baseYear % 100 + two;
                if (year < baseYear)
                    year += 100;
                break;
            }
            case Token::Month:
                if (!digits(text, at, least, 2, month))
                    return false;
                break;
            case Token::Day:
                if (!digits(text, at, least, 2, day))
                    return false;
                break;
            case Token::MonthShort:
            case Token::MonthLong:
            {
                const QString rest = text.mid(at).toLower();
                month = -1;
                for (int m = 0; m < 12; ++m)
                {
                    const QString name = token.kind == Token::MonthLong ? QLatin1String(MonthNames[m]) : QLatin1String(MonthNames[m]).left(3);
                    if (rest.startsWith(name))
                    {
                        month = m + 1;
                        at += name.size();
                        break;
                    }
                }
                if (month < 0)
                    return false;
                break;
            }
            case Token::Hour24:
            case Token::Hour12:
                if (!digits(text, at, least, 2, hour))
                    return false;
                halves = halves || token.kind == Token::Hour12;
                break;
            case Token::Minute:
                if (!digits(text, at, 2, 2, minute))
                    return false;
                break;
            case Token::Second:
                if (!digits(text, at, 2, 2, second))
                    return false;
                break;
            case Token::Fraction:
            {
                const qsizetype begin = at;
                int unused;
                if (!digits(text, at, 1, 9, unused))
                    return false;
                milli = text.mid(begin, at - begin).leftJustified(3, QLatin1Char('0')).left(3).toInt();
                break;
            }
            case Token::AmPm:
            {
                const QString rest = text.mid(at, 2).toUpper();
                if (rest != QLatin1String("AM") && rest != QLatin1String("PM"))
                    return false;
                pm = rest == QLatin1String("PM");
                halves = true;
                at += 2;
                break;
            }
            case Token::Literal:
                if (text.mid(at, token.text.size()).compare(token.text, Qt::CaseInsensitive) != 0)
                    return false;
                at += token.text.size();
                break;
        }
    }
    if (at != text.size() || year < 0 || month < 0 || day < 0)
        return false;
    date = QDate(year, month, day);
    if (!date.isValid() || year < 1)
        return false;
    hasTime = hour >= 0;
    if (hasTime)
    {
        if (halves)
        {
            if (hour < 1 || hour > 12)
                return false;
            hour = hour % 12 + (pm ? 12 : 0);
        }
        time = QTime(hour, minute, second, milli);
        if (!time.isValid())
            return false;
    }
    else
        time = QTime();
    return true;
}

QString toImportSteps::dayMonthExchanged(const QString &format)
{
    QList<Token> parts;
    tokens(format, parts);
    bool day = false, month = false, yearFirst = false;
    for (const Token &token : parts)
    {
        // a year in front is the order of ISO: nobody writes year, day, month
        yearFirst = yearFirst || ((token.kind == Token::Year4 || token.kind == Token::Year2) && !day && !month);
        day = day || token.kind == Token::Day;
        month = month || token.kind == Token::Month;
    }
    if (!day || !month || yearFirst)
        return QString();
    QString out;
    for (const Token &token : parts)
    {
        switch (token.kind)
        {
            case Token::Year4: out += QLatin1String("YYYY"); break;
            case Token::Year2: out += QLatin1String("YY"); break;
            case Token::Month: out += QLatin1String("DD"); break;
            case Token::Day: out += QLatin1String("MM"); break;
            case Token::MonthShort: out += QLatin1String("MON"); break;
            case Token::MonthLong: out += QLatin1String("MONTH"); break;
            case Token::Hour24: out += QLatin1String("HH24"); break;
            case Token::Hour12: out += QLatin1String("HH"); break;
            case Token::Minute: out += QLatin1String("MI"); break;
            case Token::Second: out += QLatin1String("SS"); break;
            case Token::Fraction: out += QLatin1String("FF"); break;
            case Token::AmPm: out += QLatin1String("AM"); break;
            case Token::Literal: out += token.text; break;
        }
    }
    return out;
}

bool toImportSteps::readNumber(const QString &given, const QJsonObject &keys, QString &plain, QStringList &forms)
{
    forms.clear();
    QString text = given.trimmed();
    if (text.isEmpty())
        return false;
    const QString decimal = keys.value("decimal").toString(QStringLiteral("."));
    const QString thousands = keys.value("thousands").toString();
    bool negative = false;
    for (const QJsonValue &sign : keys.value("currency").toArray())
    {
        const QString s = sign.toString();
        if (!s.isEmpty() && text.contains(s))
        {
            text.remove(s);
            text = text.trimmed();
            if (!forms.contains(QStringLiteral("currency")))
                forms << QStringLiteral("currency");
        }
    }
    if (keys.value("parentheses").toBool() && text.size() > 2 && text.startsWith(QLatin1Char('(')) && text.endsWith(QLatin1Char(')')))
    {
        text = text.mid(1, text.size() - 2).trimmed();
        negative = true;
        forms << QStringLiteral("parentheses");
    }
    if (keys.value("trailing_minus").toBool() && text.size() > 1 && text.endsWith(QLatin1Char('-')))
    {
        text.chop(1);
        text = text.trimmed();
        negative = !negative;
        forms << QStringLiteral("trailing_minus");
    }
    bool percent = false;
    if (keys.contains("percent") && text.size() > 1 && text.endsWith(QLatin1Char('%')))
    {
        text.chop(1);
        text = text.trimmed();
        percent = true;
        forms << QStringLiteral("percent");
    }
    if (text.startsWith(QLatin1Char('-')) || text.startsWith(QLatin1Char('+')))
    {
        negative = negative != text.startsWith(QLatin1Char('-'));
        text = text.mid(1).trimmed();
    }
    if (!thousands.isEmpty() && text.contains(thousands))
    {
        // where a separator of thousands stands, and nowhere else: the rule of the import window's check
        if (!toImportNumber::groupedBy(text, thousands, decimal.isEmpty() ? QChar(QLatin1Char('.')) : decimal.at(0)))
            return false;
        text.remove(thousands);
        forms << QStringLiteral("thousands");
    }
    if (decimal != QLatin1String("."))
    {
        if (text.contains(QLatin1Char('.')))
            return false;
        text.replace(decimal, QStringLiteral("."));
    }
    static const QRegularExpression number(QStringLiteral("^([0-9]+)(?:\\.([0-9]*))?$|^\\.([0-9]+)$"));
    const QRegularExpressionMatch match = number.match(text);
    if (!match.hasMatch())
        return false;
    QString whole = match.captured(1), fraction = match.captured(2) + match.captured(3);
    if (percent && keys.value("percent").toString() == QLatin1String("fraction"))
    {
        // two places to the left, in digits: no arithmetic on the user's numbers
        whole = whole.rightJustified(3, QLatin1Char('0'));
        fraction = whole.right(2) + fraction;
        whole.chop(2);
    }
    while (whole.size() > 1 && whole.startsWith(QLatin1Char('0')))
        whole.remove(0, 1);
    while (fraction.endsWith(QLatin1Char('0')))
        fraction.chop(1);
    if (whole.isEmpty())
        whole = QStringLiteral("0");
    plain = whole + (fraction.isEmpty() ? QString() : QLatin1Char('.') + fraction);
    if (negative && plain != QLatin1String("0"))
        plain.prepend(QLatin1Char('-'));
    if (forms.isEmpty())
        forms << QStringLiteral("plain");
    return true;
}

QString toImportSteps::compared(const QString &given, const QStringList &how)
{
    QString text = given;
    if (how.contains(QLatin1String("nfc")))
        text = text.normalized(QString::NormalizationForm_C);
    if (how.contains(QLatin1String("invisible")))
    {
        QString out;
        for (const QChar ch : std::as_const(text))
        {
            const char32_t c = ch.unicode();
            if (Names[0].is(c) || Names[1].is(c) || Names[2].is(c) || Names[6].is(c) || Names[7].is(c))
                out += QLatin1Char(' ');    // the ones that stand for a space
            else if (!(Names[3].is(c) || Names[4].is(c) || Names[5].is(c) || Names[8].is(c)))
                out += ch;
        }
        text = out;
    }
    if (how.contains(QLatin1String("punctuation")))
    {
        QString out;
        for (const QChar ch : std::as_const(text))
            out += ch.isPunct() || ch.isSymbol() ? QChar(QLatin1Char(' ')) : ch;
        text = out;
    }
    if (how.contains(QLatin1String("runs")) || how.contains(QLatin1String("punctuation")))
    {
        static const QRegularExpression spaces(QStringLiteral(" {2,}"));
        text.replace(spaces, QStringLiteral(" "));
    }
    if (how.contains(QLatin1String("trim")) || how.contains(QLatin1String("punctuation")))
        text = trimmedPlain(text);
    if (how.contains(QLatin1String("case")))
        text = text.toCaseFolded();
    return text;
}

QStringList toImportSteps::charactersIn(const QString &text)
{
    QStringList found;
    const QList<uint> points = text.toUcs4();
    for (const Named &one : Names)
        for (const uint c : points)
            if (one.is(c))
            {
                found << QLatin1String(one.name);
                break;
            }
    return found;
}

QString toImportSteps::shapeOf(const QString &text)
{
    QString shape;
    shape.reserve(text.size());
    for (const QChar c : text)
        shape += c.isDigit() ? QChar(QLatin1Char('9')) : c.isLetter() ? QChar(QLatin1Char('A')) : c;
    return shape;
}

// What a text of the evidence is to one who may see no value of the files
static QJsonValue shapedValue(const QJsonValue &value, const QString &key)
{
    // names of columns, which the profile gives as well; every other text may be a value
    static const QSet<QString> named { QStringLiteral("column"), QStringLiteral("columns"), QStringLiteral("differ"), QStringLiteral("keys") };
    // lists by a word of the file or of the step, where the other lists are by a format, a kind or a length
    static const QSet<QString> byValue { QStringLiteral("by_word"), QStringLiteral("by_why") };
    if (value.isString())
        return named.contains(key) ? value : QJsonValue(toImportSteps::shapeOf(value.toString()));
    if (value.isArray())
    {
        QJsonArray out;
        for (const QJsonValue &one : value.toArray())
            out << shapedValue(one, key);
        return out;
    }
    if (!value.isObject())
        return value;
    QJsonObject out;
    const QJsonObject in = value.toObject();
    for (auto it = in.begin(); it != in.end(); ++it)
    {
        if (!byValue.contains(key))
        {
            out.insert(it.key(), shapedValue(it.value(), it.key()));
            continue;
        }
        // two words of one shape are counted together
        const QString shape = toImportSteps::shapeOf(it.key());
        out.insert(shape, out.value(shape).toDouble() + it.value().toDouble());
    }
    return out;
}

QJsonObject toImportSteps::shapesOnly(const QJsonObject &evidence)
{
    return shapedValue(evidence, QString()).toObject();
}

// ================================================================ the engine

toImportSteps::toImportSteps(toImportScratch &scratch, toImportRecipe &recipe)
    : Scratch(scratch), Recipe(recipe)
{
}

QString toImportSteps::start()
{
    if (!Scratch.begin())
        return Scratch.error();
    const auto fail = [&]()
    {
        const QString error = Scratch.error();
        Scratch.rollback();
        return error;
    };
    if (!Scratch.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS tora_columns (tbl TEXT, id TEXT, heading TEXT, ord INTEGER)"))
            || !Scratch.exec(QStringLiteral("DELETE FROM tora_columns")))
        return fail();
    // what steps made
    {
        QStringList made;
        auto query = Scratch.prepare(QStringLiteral("SELECT name FROM sqlite_master WHERE type = 'table' AND name LIKE 'w\\_%' ESCAPE '\\'"));
        while (query && query->step())
            made << query->text(0);
        query.reset();
        for (const QString &table : std::as_const(made))
            if (!Scratch.exec(QStringLiteral("DROP TABLE \"%1\"").arg(table)))
                return fail();
    }
    for (const toImportRecipe::Source &source : std::as_const(Recipe.sources))
    {
        if (!Scratch.hasTable(QStringLiteral("src_") + source.id))
        {
            Scratch.rollback();
            return tr("The source %1 is not read yet").arg(source.id);
        }
        if (!Scratch.resetWorking(source.id, source.headerRow, source.firstRow, source.lastRow))
            return fail();
        auto insert = Scratch.prepare(QStringLiteral("INSERT INTO tora_columns VALUES (?, ?, ?, ?)"));
        if (!insert)
            return fail();
        const QStringList physical = Scratch.columnIds(working(source.id));
        int order = 0;
        for (const QString &id : physical)
        {
            QString heading;
            for (const toImportRecipe::Column &column : source.columns)
                if (column.id == id)
                    heading = column.heading;
            insert->bind(1, working(source.id));
            insert->bind(2, id);
            insert->bind(3, heading);
            insert->bind(4, qint64(++order));
            if (!insert->run())
            {
                Scratch.rollback();
                return insert->error();
            }
        }
    }
    if (!Scratch.commit())
        return fail();
    ++Generation;
    return QString();
}

QList<toImportSteps::Column> toImportSteps::columns(const QString &table)
{
    QList<Column> out;
    auto query = Scratch.prepare(QStringLiteral("SELECT id, heading FROM tora_columns WHERE tbl = ? ORDER BY ord"));
    if (!query)
        return out;
    query->bind(1, working(table));
    while (query->step())
        out << Column { query->text(0), query->text(1) };
    return out;
}

bool toImportSteps::hasTable(const QString &table)
{
    return toImportScratch::validId(table) && Scratch.hasTable(working(table));
}

qint64 toImportSteps::rows(const QString &table)
{
    return Scratch.rowCount(working(table));
}

QString toImportSteps::nextColumn(const QString &table, int offset)
{
    // never an id the table has had: of its source, of any step's "makes", of the table as it is
    qint64 highest = 0;
    if (const toImportRecipe::Source *source = Recipe.source(table))
        for (const toImportRecipe::Column &column : source->columns)
            highest = qMax(highest, column.id.mid(1).toLongLong());
    for (const toImportRecipe::Step &step : std::as_const(Recipe.steps))
        if (step.on == table)
            for (const QJsonValue &one : step.keys.value("makes").toArray())
                highest = qMax(highest, one.toString().mid(1).toLongLong());
    const QStringList physical = Scratch.columnIds(working(table));
    for (const QString &id : physical)
        highest = qMax(highest, id.mid(1).toLongLong());
    return QStringLiteral("c%1").arg(highest + 1 + offset);
}

toImportSteps::Outcome toImportSteps::test(toImportRecipe::Step &step)
{
    // the ids of the columns it makes are TOra's to give
    static const QSet<QString> makers { "add_constant", "join_columns", "lookup" };
    if (makers.contains(step.op) && !step.keys.contains("makes") && hasTable(step.on))
    {
        int count = 1;
        if (step.op == QLatin1String("lookup"))
            count = int(step.keys.value("from").toObject().value("take").toArray().size());
        QJsonArray makes;
        for (int i = 0; i < count; ++i)
            makes << nextColumn(step.on, i);
        step.keys["makes"] = makes;
    }
    return run(step, false, nullptr);
}

toImportSteps::Outcome toImportSteps::apply(const toImportRecipe::Step &step, const Items &items)
{
    return run(step, true, items);
}

// Everything one run of a step has in hand
struct toImportSteps::Run
{
    const toImportRecipe::Step &step;
    Items items;
    Outcome out;
    QString table;              // w_<on>
    QStringList ids;            // its columns
    Condition where;
    bool hasWhere = false;
    qint64 rowsIn = 0, matched = 0, changed = 0, sameText = 0, failed = 0;
    QJsonArray failures, samples;   // failures first
    qint64 sampled = 0;
    std::mt19937 dice { 20261210 };

    bool uses(const QJsonObject &item) const { return !items || items(step, item); }
    int index(const QString &id)
    {
        const int at = int(ids.indexOf(id));
        if (at < 0 && out.error.isEmpty())
            out.error = toImportSteps::tr("The table %1 has no column %2").arg(step.on, id);
        return at;
    }
    QList<int> indexes(const QJsonValue &list)
    {
        QList<int> out;
        for (const QJsonValue &one : list.toArray())
            out << index(one.toString());
        return out;
    }
    void fail(qint64 row, const QString &column, const Value &before)
    {
        if (failures.size() < MaxSamples)
            failures << QJsonObject { { "row", row }, { "column", column }, { "before", shown(before) } };
    }
    // spread over the file, the same ones every time
    void sample(qint64 row, const QString &column, const Value &before, const Value &after)
    {
        const QJsonObject one { { "row", row }, { "column", column }, { "before", shown(before) }, { "after", shown(after) } };
        ++sampled;
        if (samples.size() < MaxSamples)
            samples << one;
        else
        {
            const qint64 slot = std::uniform_int_distribution<qint64>(0, sampled - 1)(dice);
            if (slot < MaxSamples)
                samples[int(slot)] = one;
        }
    }
};

// GROUP BY, HAVING or DISTINCT among the words of a query, outside its
// texts, quoted names and comments; nothing when it has none
static QString foldingWord(const QString &sql)
{
    QString word;
    const auto judged = [&]() -> QString
    {
        const QString upper = word.toUpper();
        word.clear();
        return upper == QLatin1String("GROUP") ? QStringLiteral("GROUP BY") : upper == QLatin1String("HAVING") || upper == QLatin1String("DISTINCT") ? upper : QString();
    };
    for (qsizetype i = 0; i <= sql.size(); ++i)
    {
        const QChar c = i < sql.size() ? sql.at(i) : QChar(u' ');
        if (c.isLetterOrNumber() || c == QLatin1Char('_'))
        {
            word += c;
            continue;
        }
        const QString found = judged();
        if (!found.isEmpty())
            return found;
        const QChar close = c == QLatin1Char('\'') || c == QLatin1Char('"') || c == QLatin1Char('`') ? c : c == QLatin1Char('[') ? QChar(u']') : QChar();
        if (!close.isNull())
        {
            for (++i; i < sql.size() && sql.at(i) != close; ++i) {}
        }
        else if (c == QLatin1Char('-') && i + 1 < sql.size() && sql.at(i + 1) == QLatin1Char('-'))
        {
            while (i < sql.size() && sql.at(i) != QLatin1Char('\n'))
                ++i;
        }
        else if (c == QLatin1Char('/') && i + 1 < sql.size() && sql.at(i + 1) == QLatin1Char('*'))
        {
            const qsizetype end = sql.indexOf(QLatin1String("*/"), i + 2);
            i = end < 0 ? sql.size() : end + 1;
        }
    }
    return QString();
}

toImportSteps::Outcome toImportSteps::run(const toImportRecipe::Step &step, bool keep, const Items &items)
{
    Run run { step, items, Outcome(), QString(), QStringList(), Condition() };
    // said before the keys are judged: nobody should have to get the keys of a step right to hear it cannot run
    static const QSet<QString> later { "split_column", "fill_down", "stack" };
    if (later.contains(step.op))
    {
        run.out.error = tr("%1 is not built into this version of TOra yet").arg(step.op);
        return run.out;
    }
    const QString problem = toImportRecipe::stepProblem(step);
    if (!problem.isEmpty())
    {
        run.out.error = problem;
        return run.out;
    }
    if (!step.on.isEmpty())
    {
        if (!hasTable(step.on))
        {
            run.out.error = tr("There is no table %1").arg(step.on);
            return run.out;
        }
        run.table = working(step.on);
        for (const Column &column : columns(step.on))
            run.ids << column.id;
        run.rowsIn = Scratch.rowCount(run.table);
        if (!step.where.isEmpty())
        {
            QString error;
            if (!run.where.compile(step.where, run.ids, error))
            {
                run.out.error = tr("The table %1: %2").arg(step.on, error);
                return run.out;
            }
            run.hasWhere = true;
        }
    }
    if (!Scratch.begin())
    {
        run.out.error = Scratch.error();
        return run.out;
    }
    perform(run);
    if (run.out.error.isEmpty() && !step.on.isEmpty())
    {
        QJsonObject common;
        common["rows_in"] = run.rowsIn;
        if (run.hasWhere)
            common["rows_matched"] = run.matched;
        common["rows_changed"] = run.changed;
        if (run.sameText)
            common["rows_read_and_left_as_written"] = run.sameText;
        common["rows_failed"] = run.failed;
        common["rows_out"] = Scratch.rowCount(run.table);
        QJsonArray samples = run.failures;
        // by row, after the failures
        QList<QJsonObject> rest;
        for (const QJsonValue &one : std::as_const(run.samples))
            rest << one.toObject();
        std::sort(rest.begin(), rest.end(), [](const QJsonObject &a, const QJsonObject &b) { return a.value("row").toDouble() < b.value("row").toDouble(); });
        for (const QJsonObject &one : std::as_const(rest))
            if (samples.size() < MaxSamples)
                samples << one;
        if (!samples.isEmpty())
            common["samples"] = samples;
        for (auto it = run.out.evidence.begin(); it != run.out.evidence.end(); ++it)
            common.insert(it.key(), it.value());
        run.out.evidence = common;
    }
    if (!run.out.error.isEmpty() || !keep || run.out.stopped)
        Scratch.rollback();
    else if (!Scratch.commit())
    {
        run.out.error = Scratch.error();
        Scratch.rollback();
    }
    else
        ++Generation;
    return run.out;
}

void toImportSteps::perform(Run &run)
{
    const toImportRecipe::Step &step = run.step;
    const QString &op = step.op;
    Outcome &out = run.out;
    out.cls = QStringLiteral("judgment");
    const auto sqlFailed = [&]()
    {
        if (out.error.isEmpty())
            out.error = Scratch.error();
    };
    // Every row of the table, with what `where` says of it
    const auto each = [&](const std::function<void(const Row &, bool chosen)> &visit)
    {
        QStringList list { QStringLiteral("_row"), QStringLiteral("_from") };
        for (const QString &id : std::as_const(run.ids))
            list << id << QLatin1Char('k') + id.mid(1);
        auto query = Scratch.prepare(QStringLiteral("SELECT %1 FROM %2 ORDER BY _row").arg(list.join(QLatin1Char(',')), run.table));
        if (!query)
            return sqlFailed();
        Row row;
        bool gaveUp = false;
        while (out.error.isEmpty() && query->step())
        {
            row.number = query->integer(0);
            row.from = query->text(1);
            row.cells.resize(run.ids.size());
            for (qsizetype c = 0; c < run.ids.size(); ++c)
            {
                row.cells[c].value = query->value(int(2 + 2 * c));
                const QString kind = query->text(int(3 + 2 * c));
                row.cells[c].kind = kind.isEmpty() ? QChar(QLatin1Char('t')) : kind.at(0);
            }
            const bool chosen = !run.hasWhere || run.where.test(row, gaveUp);
            if (gaveUp)
                out.error = tr("The pattern takes too long on the value of row %1").arg(row.number);
            else
            {
                if (chosen && run.hasWhere)
                    ++run.matched;
                visit(row, chosen);
            }
        }
        if (out.error.isEmpty() && !query->error().isEmpty())
            out.error = query->error();
    };
    // The changes of a pass are written beside the table and brought in
    // after it: the table is not changed while it is read
    std::unique_ptr<toImportScratch::Query> note;
    const auto changesBegin = [&]()
    {
        if (!Scratch.exec(QStringLiteral("DROP TABLE IF EXISTS tora_changes"))
                || !Scratch.exec(QStringLiteral("CREATE TABLE tora_changes (r INTEGER, c TEXT, v TEXT, k TEXT)")))
            return sqlFailed();
        note = Scratch.prepare(QStringLiteral("INSERT INTO tora_changes VALUES (?, ?, ?, ?)"));
        if (!note)
            sqlFailed();
    };
    const auto change = [&](qint64 row, const QString &id, const Value &value, QChar kind)
    {
        if (!note)
            return;
        note->bind(1, row);
        note->bind(2, id);
        note->bind(3, value);
        if (value)
            note->bind(4, QString(kind));
        else
            note->bindNull(4);
        if (!note->run() && out.error.isEmpty())
            out.error = note->error();
    };
    const auto changesEnd = [&](const QStringList &ids)
    {
        note.reset();
        if (!out.error.isEmpty())
            return;
        if (!Scratch.exec(QStringLiteral("CREATE INDEX tora_changes_i ON tora_changes (c, r)")))
            return sqlFailed();
        for (const QString &id : ids)
            if (!Scratch.exec(QStringLiteral("UPDATE %1 SET %2 = x.v, k%3 = x.k FROM tora_changes x WHERE x.c = '%2' AND x.r = %1._row")
                              .arg(run.table, id, id.mid(1))))
                return sqlFailed();
        if (!Scratch.exec(QStringLiteral("DROP TABLE tora_changes")))
            sqlFailed();
    };
    const auto deleteRows = [&](const QList<qint64> &rows)
    {
        auto remove = Scratch.prepare(QStringLiteral("DELETE FROM %1 WHERE _row = ?").arg(run.table));
        if (!remove)
            return sqlFailed();
        for (const qint64 row : rows)
        {
            remove->bind(1, row);
            if (!remove->run())
            {
                out.error = remove->error();
                return;
            }
        }
    };
    // One new value for one cell: what most operations are
    struct Made
    {
        enum { Same, Changed, Failed } what = Same;
        Value value;
        QChar kind = QLatin1Char('t');
    };
    const auto cells = [&](const QList<int> &columns, const std::function<Made(const Cell &)> &make)
    {
        if (!out.error.isEmpty())
            return;
        changesBegin();
        QStringList touched;
        for (const int c : columns)
            touched << run.ids.at(c);
        each([&](const Row &row, bool chosen)
        {
            if (!chosen)
                return;
            bool rowChanged = false, rowFailed = false, rowRead = false;
            for (const int c : columns)
            {
                const Cell &cell = row.cells.at(c);
                const Made made = make(cell);
                if (made.what == Made::Failed)
                {
                    rowFailed = true;
                    run.fail(row.number, run.ids.at(c), cell.value);
                }
                else if (made.what == Made::Changed)
                {
                    change(row.number, run.ids.at(c), made.value, made.kind);
                    // read as a date or a number and written as it was: its kind is new, its text is not
                    if (made.value == cell.value)
                    {
                        rowRead = true;
                        continue;
                    }
                    rowChanged = true;
                    run.sample(row.number, run.ids.at(c), cell.value, made.value);
                }
            }
            run.changed += rowChanged;
            run.sameText += rowRead && !rowChanged;
            run.failed += rowFailed;
        });
        changesEnd(touched);
    };
    const auto addColumn = [&](const QString &id, const QString &heading)
    {
        if (run.ids.contains(id) || Scratch.columnIds(run.table).contains(id))
        {
            out.error = tr("The table %1 has a column %2 already").arg(step.on, id);
            return false;
        }
        auto insert = Scratch.prepare(QStringLiteral("INSERT INTO tora_columns SELECT ?, ?, ?, COALESCE(MAX(ord), 0) + 1 FROM tora_columns WHERE tbl = ?"));
        if (!Scratch.addColumn(run.table, id) || !insert)
        {
            sqlFailed();
            return false;
        }
        insert->bind(1, run.table);
        insert->bind(2, id);
        insert->bind(3, heading);
        insert->bind(4, run.table);
        if (!insert->run())
        {
            out.error = insert->error();
            return false;
        }
        return true;
    };

    // ---------------------------------------------------------------- rows
    if (op == QLatin1String("skip_rows"))
    {
        QList<qint64> rows;
        each([&](const Row &row, bool chosen)
        {
            if (!chosen)
                return;
            rows << row.number;
            for (qsizetype c = 0; c < row.cells.size(); ++c)
                if (row.cells.at(c).value)
                {
                    run.sample(row.number, run.ids.at(c), row.cells.at(c).value, Value());
                    break;
                }
        });
        if (!out.error.isEmpty())
            return;
        deleteRows(rows);
        run.changed = rows.size();
        out.evidence["rows"] = ranges(rows);
        out.evidence["by_why"] = QJsonObject { { step.keys.value("why").toString(), rows.size() } };
        return;
    }
    if (op == QLatin1String("drop_duplicates"))
    {
        QList<int> key = run.indexes(step.keys.value("columns"));
        if (!out.error.isEmpty())
            return;
        if (key.isEmpty())
            for (int c = 0; c < run.ids.size(); ++c)
                key << c;
        const bool last = step.keys.value("keep").toString() == QLatin1String("last");
        if (!last && step.keys.value("keep").toString() != QLatin1String("first"))
        {
            out.error = tr("\"keep\" is first or last");
            return;
        }
        // the rows of each key, and whether they are the same in every column
        struct Group
        {
            QList<qint64> rows;
            QString whole;      // of the first row
            QSet<QString> differ;
            QStringList key;
        };
        QHash<QString, Group> groups;
        QStringList order;
        const auto text = [](const Row &row, const QList<int> &columns)
        {
            QString out;
            for (const int c : columns)
                out += (row.cells.at(c).value ? QLatin1Char('=') + *row.cells.at(c).value : QStringLiteral("0")) + QChar(0x1f);
            return out;
        };
        QList<int> all;
        for (int c = 0; c < run.ids.size(); ++c)
            all << c;
        QHash<QString, QList<Value>> firsts;
        each([&](const Row &row, bool chosen)
        {
            if (!chosen)
                return;
            bool any = false;
            for (const int c : std::as_const(key))
                any = any || row.cells.at(c).value;
            if (!any)
                return;     // rows without a key are no duplicates of each other
            const QString k = text(row, key);
            Group &group = groups[k];
            if (group.rows.isEmpty())
            {
                order << k;
                group.whole = text(row, all);
                for (const int c : std::as_const(key))
                    group.key << (row.cells.at(c).value ? *row.cells.at(c).value : QString());
                QList<Value> values;
                for (const Cell &cell : row.cells)
                    values << cell.value;
                firsts.insert(k, values);
            }
            else if (text(row, all) != group.whole)
            {
                const QList<Value> &first = firsts[k];
                for (int c = 0; c < run.ids.size(); ++c)
                    if (first.at(c) != row.cells.at(c).value)
                        group.differ << run.ids.at(c);
            }
            group.rows << row.number;
        });
        if (!out.error.isEmpty())
            return;
        QList<qint64> drop;
        qint64 count = 0;
        bool exact = true;
        QJsonArray conflicts;
        for (const QString &k : std::as_const(order))
        {
            const Group &group = groups[k];
            if (group.rows.size() < 2)
                continue;
            ++count;
            for (qsizetype i = 0; i < group.rows.size(); ++i)
                if (i != (last ? group.rows.size() - 1 : 0))
                    drop << group.rows.at(i);
            if (!group.differ.isEmpty())
            {
                exact = false;
                if (conflicts.size() < MaxListed)
                {
                    QStringList differ = group.differ.values();
                    differ.sort();
                    QJsonArray rows;
                    for (const qint64 row : group.rows)
                        rows << row;
                    conflicts << QJsonObject { { "key", QJsonArray::fromStringList(group.key) }, { "rows", rows },
                                               { "differ", QJsonArray::fromStringList(differ) } };
                }
            }
            if (run.samples.size() < MaxSamples)
                run.sample(group.rows.at(last ? 0 : 1), run.ids.at(key.first()), group.key.first(), Value());
        }
        deleteRows(drop);
        run.changed = drop.size();
        out.evidence["groups"] = count;
        out.evidence["rows_dropped"] = drop.size();
        out.evidence["exact"] = exact;
        if (!conflicts.isEmpty())
            out.evidence["conflicts"] = conflicts;
        out.cls = exact ? QStringLiteral("mechanical") : QStringLiteral("judgment");
        return;
    }

    // ------------------------------------------------------------- columns
    if (op == QLatin1String("keep_columns") || op == QLatin1String("drop_columns"))
    {
        const QList<int> named = run.indexes(step.keys.value("columns"));
        if (!out.error.isEmpty())
            return;
        const bool keeping = op == QLatin1String("keep_columns");
        for (int c = 0; c < run.ids.size(); ++c)
            if (named.contains(c) != keeping)
            {
                const QString id = run.ids.at(c);
                auto remove = Scratch.prepare(QStringLiteral("DELETE FROM tora_columns WHERE tbl = ? AND id = ?"));
                if (!remove || !Scratch.exec(QStringLiteral("ALTER TABLE %1 DROP COLUMN %2").arg(run.table, id))
                        || !Scratch.exec(QStringLiteral("ALTER TABLE %1 DROP COLUMN k%2").arg(run.table, id.mid(1))))
                    return sqlFailed();
                remove->bind(1, run.table);
                remove->bind(2, id);
                remove->run();
            }
        out.cls = QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("rename_column"))
    {
        if (run.index(step.keys.value("column").toString()) < 0)
            return;
        auto update = Scratch.prepare(QStringLiteral("UPDATE tora_columns SET heading = ? WHERE tbl = ? AND id = ?"));
        if (!update)
            return sqlFailed();
        update->bind(1, step.keys.value("heading").toString());
        update->bind(2, run.table);
        update->bind(3, step.keys.value("column").toString());
        if (!update->run())
            out.error = update->error();
        out.cls = QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("add_constant") || op == QLatin1String("join_columns"))
    {
        const QJsonArray makes = step.keys.value("makes").toArray();
        if (makes.size() != 1)
        {
            out.error = tr("%1 makes one column: test the step first, which names it").arg(op);
            return;
        }
        const QString id = makes.at(0).toString();
        const bool join = op == QLatin1String("join_columns");
        const QList<int> parts = join ? run.indexes(step.keys.value("columns")) : QList<int>();
        if (!out.error.isEmpty() || !addColumn(id, step.keys.value("heading").toString()))
            return;
        changesBegin();
        const QString separator = step.keys.value("separator").toString();
        each([&](const Row &row, bool chosen)
        {
            if (!chosen)
                return;
            Value value;
            if (join)
            {
                QStringList texts;
                for (const int c : parts)
                    if (row.cells.at(c).value)
                        texts << *row.cells.at(c).value;
                if (!texts.isEmpty())
                    value = texts.join(separator);
            }
            else
                value = step.keys.value("value").toString();
            if (value)
            {
                change(row.number, id, value, QLatin1Char('t'));
                ++run.changed;
                run.sample(row.number, id, Value(), value);
            }
        });
        changesEnd(QStringList(id));
        out.cls = join ? QStringLiteral("mechanical") : QStringLiteral("judgment");
        return;
    }

    // ---------------------------------------------------------------- text
    if (op == QLatin1String("trim"))
    {
        const QString what = step.keys.value("what").toString();
        if (what != QLatin1String("ends") && what != QLatin1String("ends_and_runs"))
        {
            out.error = tr("\"what\" is ends or ends_and_runs");
            return;
        }
        static const QRegularExpression runs(QStringLiteral("[ \\t]{2,}"));
        cells(run.indexes(step.keys.value("columns")), [&](const Cell &cell)
        {
            Made made;
            if (!cell.value || cell.kind != QLatin1Char('t'))
                return made;
            QString text = trimmedPlain(*cell.value);
            if (what == QLatin1String("ends_and_runs"))
                text.replace(runs, QStringLiteral(" "));
            if (text != *cell.value)
            {
                made.what = Made::Changed;
                made.value = text;
            }
            return made;
        });
        out.cls = QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("clean_characters"))
    {
        QList<const Named*> remove, toSpace, toPlain;
        bool lookAlike = false;
        const auto read = [&](const char *key, QList<const Named*> &into, bool plainOnly)
        {
            for (const QJsonValue &one : step.keys.value(QLatin1String(key)).toArray())
            {
                const Named *n = named(one.toString());
                if (!n)
                    out.error = tr("\"%1\" is not the name of a kind of character").arg(one.toString());
                else if (n->lookAlike != plainOnly)
                    out.error = plainOnly ? tr("\"%1\" is no look-alike: it goes under remove or to_space").arg(one.toString())
                                : tr("\"%1\" is a look-alike: it goes under to_plain").arg(one.toString());
                else
                    into << n;
                lookAlike = lookAlike || (n && n->lookAlike);
            }
        };
        read("remove", remove, false);
        read("to_space", toSpace, false);
        read("to_plain", toPlain, true);
        if (out.error.isEmpty() && remove.isEmpty() && toSpace.isEmpty() && toPlain.isEmpty())
            out.error = tr("clean_characters names no characters");
        if (!out.error.isEmpty())
            return;
        QHash<QString, qint64> values;
        cells(run.indexes(step.keys.value("columns")), [&](const Cell &cell)
        {
            Made made;
            if (!cell.value || cell.kind != QLatin1Char('t'))
                return made;
            const QList<uint> points = cell.value->toUcs4();
            QList<char32_t> kept;
            QSet<const Named*> seen;
            for (const uint c : points)
            {
                const Named *hit = nullptr;
                int how = 0;
                for (const Named *n : std::as_const(remove))
                    if (!hit && n->is(c)) { hit = n; how = 1; }
                for (const Named *n : std::as_const(toSpace))
                    if (!hit && n->is(c)) { hit = n; how = 2; }
                for (const Named *n : std::as_const(toPlain))
                    if (!hit && n->is(c)) { hit = n; how = 3; }
                if (hit)
                    seen << hit;
                if (how == 0)
                    kept << c;
                else if (how == 2)
                    kept << U' ';
                else if (how == 3)
                    kept << plainForm(c);
            }
            if (seen.isEmpty())
                return made;
            for (const Named *n : std::as_const(seen))
                ++values[QLatin1String(n->name)];
            made.what = Made::Changed;
            made.value = QString::fromUcs4(kept.constData(), kept.size());
            return made;
        });
        QJsonObject found;
        for (auto it = values.begin(); it != values.end(); ++it)
            found.insert(it.key(), QJsonObject { { "values", it.value() } });
        out.evidence["found"] = found;
        out.cls = lookAlike ? QStringLiteral("judgment") : QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("normalize") || op == QLatin1String("change_case"))
    {
        const bool normalize = op == QLatin1String("normalize");
        const QString how = step.keys.value(normalize ? "form" : "to").toString();
        if (normalize ? how != QLatin1String("NFC") : how != QLatin1String("upper") && how != QLatin1String("lower"))
        {
            out.error = normalize ? tr("\"form\" is NFC") : tr("\"to\" is upper or lower");
            return;
        }
        cells(run.indexes(step.keys.value("columns")), [&](const Cell &cell)
        {
            Made made;
            if (!cell.value || cell.kind != QLatin1Char('t'))
                return made;
            const QString text = normalize ? cell.value->normalized(QString::NormalizationForm_C)
                                 : how == QLatin1String("upper") ? cell.value->toUpper() : cell.value->toLower();
            if (text != *cell.value)
            {
                made.what = Made::Changed;
                made.value = text;
            }
            return made;
        });
        out.cls = normalize ? QStringLiteral("mechanical") : QStringLiteral("judgment");
        return;
    }
    if (op == QLatin1String("replace_pattern"))
    {
        const QString pattern = step.keys.value("pattern").toString();
        const QRegularExpression expression(QStringLiteral("(*LIMIT_MATCH=200000)") + pattern, QRegularExpression::UseUnicodePropertiesOption);
        if (pattern.isEmpty() || pattern.size() > 500 || !expression.isValid())
        {
            out.error = tr("The pattern is not sound: %1").arg(expression.errorString());
            return;
        }
        const QString with = step.keys.value("with").toString();
        QHash<QString, qint64> pairs;
        QHash<QString, QPair<QString, QString>> texts;
        qint64 more = 0;
        bool gaveUp = false;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value)
                return made;
            if (!expression.match(*cell.value).isValid())
            {
                gaveUp = true;
                made.what = Made::Failed;
                return made;
            }
            QString text = *cell.value;
            text.replace(expression, with);
            if (text == *cell.value)
                return made;
            const QString pair = *cell.value + QChar(0x1f) + text;
            if (pairs.contains(pair) || pairs.size() < MaxListed)
            {
                ++pairs[pair];
                texts.insert(pair, qMakePair(*cell.value, text));
            }
            else
                ++more;
            made.what = Made::Changed;
            made.value = text;
            made.kind = cell.kind;
            return made;
        });
        if (gaveUp && out.error.isEmpty())
            out.error = tr("The pattern takes too long on some values and cannot be used");
        QJsonArray list;
        QStringList keys = pairs.keys();
        keys.sort();
        for (const QString &key : std::as_const(keys))
            list << QJsonObject { { "before", texts[key].first }, { "after", texts[key].second }, { "rows", pairs[key] } };
        out.evidence["pairs"] = list;
        if (more)
            out.evidence["more_pairs"] = more;
        return;
    }

    // -------------------------------------------------------------- values
    if (op == QLatin1String("date_format"))
    {
        QStringList formats;
        for (const QJsonValue &one : step.keys.value("from").toArray())
            formats << one.toString();
        const QString to = step.keys.value("to").toString();
        const bool withTime = to == QLatin1String("YYYY-MM-DD HH24:MI:SS");
        if (formats.isEmpty() || (!withTime && to != QLatin1String("YYYY-MM-DD")))
        {
            out.error = tr("date_format reads \"from\" a list of formats \"to\" YYYY-MM-DD or YYYY-MM-DD HH24:MI:SS");
            return;
        }
        const int base = step.keys.value("two_digit_year").toInt(0);
        for (const QString &format : std::as_const(formats))
        {
            QList<Token> parts;
            tokens(format, parts);
            bool year = false, year2 = false;
            for (const Token &token : std::as_const(parts))
            {
                year = year || token.kind == Token::Year4 || token.kind == Token::Year2;
                year2 = year2 || token.kind == Token::Year2;
            }
            if (!year || (year2 && base <= 0))
            {
                out.error = year2 ? tr("The format %1 has a two-digit year: the step has to say which hundred years (two_digit_year)").arg(format)
                            : tr("The format %1 names no year").arg(format);
                return;
            }
        }
        qint64 parsed = 0, already = 0, ambiguous = 0, differ = 0, timeDropped = 0;
        QHash<QString, qint64> byFormat, settled, differBy;
        QDate earliest, latest;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value)
                return made;
            if (cell.kind == QLatin1Char('d') || cell.kind == QLatin1Char('m'))
            {
                // a date of the workbook, or made by an earlier step: it is in its fixed form
                ++already;
                const QDate date = QDate::fromString(cell.value->left(10), Qt::ISODate);
                if (date.isValid())
                {
                    earliest = earliest.isValid() ? qMin(earliest, date) : date;
                    latest = latest.isValid() ? qMax(latest, date) : date;
                }
                return made;
            }
            QDate date;
            QTime time;
            bool hasTime = false;
            QString used;
            for (const QString &format : std::as_const(formats))
                if (readDate(*cell.value, format, base, date, time, hasTime))
                {
                    used = format;
                    break;
                }
            if (used.isEmpty())
            {
                made.what = Made::Failed;
                return made;
            }
            ++parsed;
            ++byFormat[used];
            timeDropped += !withTime && hasTime && time != QTime(0, 0);
            earliest = earliest.isValid() ? qMin(earliest, date) : date;
            latest = latest.isValid() ? qMax(latest, date) : date;
            // could it be read another way: by another format of the list, or with day and month exchanged
            bool other = false, otherDate = false, exchangedReads = false;
            QStringList others;
            for (const QString &format : std::as_const(formats))
                if (format != used)
                    others << format;
            const QString exchanged = dayMonthExchanged(used);
            if (!exchanged.isEmpty() && !formats.contains(exchanged))
                others << exchanged;
            for (const QString &format : std::as_const(others))
            {
                QDate d;
                QTime t;
                bool h;
                if (readDate(*cell.value, format, base, d, t, h))
                {
                    other = true;
                    otherDate = otherDate || d != date;
                    exchangedReads = exchangedReads || format == exchanged;
                }
            }
            ambiguous += other;
            if (otherDate)
            {
                ++differ;
                ++differBy[used];
            }
            if (!exchanged.isEmpty() && !exchangedReads)
                ++settled[used];    // a day over 12: this one says which is the day
            made.what = Made::Changed;
            made.kind = withTime ? QLatin1Char('m') : QLatin1Char('d');
            made.value = withTime ? date.toString(Qt::ISODate) + QLatin1Char(' ') + (hasTime ? time : QTime(0, 0)).toString(QStringLiteral("HH:mm:ss"))
                         : date.toString(Qt::ISODate);
            return made;
        });
        QJsonObject by, settledBy;
        bool undecided = false;
        for (const QString &format : std::as_const(formats))
        {
            if (byFormat.value(format))
                by.insert(format, byFormat.value(format));
            if (differBy.value(format))
            {
                settledBy.insert(format, settled.value(format));
                undecided = undecided || settled.value(format) == 0;
            }
        }
        out.evidence["parsed"] = parsed;
        out.evidence["failed"] = run.failed;
        if (already)
            out.evidence["dates_already"] = already;
        if (earliest.isValid())
        {
            out.evidence["earliest"] = earliest.toString(Qt::ISODate);
            out.evidence["latest"] = latest.toString(Qt::ISODate);
        }
        out.evidence["by_format"] = by;
        out.evidence["ambiguous"] = ambiguous;
        out.evidence["ambiguous_differ"] = differ;
        out.evidence["settled_by"] = settledBy;
        if (timeDropped)
            out.evidence["time_dropped"] = timeDropped;
        // a time of day the target has no place for is lost with the step: that is for the user to say
        out.cls = undecided || timeDropped ? QStringLiteral("judgment") : QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("serial_date"))
    {
        const QString system = step.keys.value("system").toString(), to = step.keys.value("to").toString();
        const bool withTime = to == QLatin1String("YYYY-MM-DD HH24:MI:SS");
        if ((system != QLatin1String("1900") && system != QLatin1String("1904")) || (!withTime && to != QLatin1String("YYYY-MM-DD")))
        {
            out.error = tr("serial_date reads the \"system\" 1900 or 1904 \"to\" YYYY-MM-DD or YYYY-MM-DD HH24:MI:SS");
            return;
        }
        const bool date1904 = system == QLatin1String("1904");
        qint64 parsed = 0;
        QDate earliest, latest;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value || cell.kind == QLatin1Char('d') || cell.kind == QLatin1Char('m'))
                return made;
            static const QRegularExpression serial(QStringLiteral("^[0-9]{1,7}(\\.[0-9]+)?$"));
            const QString text = cell.value->trimmed();
            made.what = Made::Failed;
            if (!serial.match(text).hasMatch())
                return made;
            // a sheet's day numbers have one rule, the workbook reader's: both calendars, the day that
            // never was, a time without a day, and the fraction that reaches the next midnight
            const toImportValue read = toXlsxReader::fromSerial(text, toXlsxReader::HasDate | (withTime ? toXlsxReader::HasTime : 0), date1904);
            if (read.kind != toImportValue::Date && (read.kind != toImportValue::DateTime || !withTime))
                return made;    // no day, or a time of day the target has no place for
            QDateTime moment(read.date, read.kind == toImportValue::DateTime ? read.time : QTime(0, 0), QTimeZone::utc());
            if (moment.time().msec() >= 500)
                moment = moment.addSecs(1);    // the target has whole seconds; the day follows
            const QDate date = moment.date();
            if (date.year() > 9999)
                return made;
            ++parsed;
            earliest = earliest.isValid() ? qMin(earliest, date) : date;
            latest = latest.isValid() ? qMax(latest, date) : date;
            made.what = Made::Changed;
            made.kind = withTime ? QLatin1Char('m') : QLatin1Char('d');
            made.value = date.toString(Qt::ISODate);
            if (withTime)
                *made.value += QLatin1Char(' ') + moment.time().toString(QStringLiteral("HH:mm:ss"));
            return made;
        });
        out.evidence["parsed"] = parsed;
        out.evidence["failed"] = run.failed;
        if (earliest.isValid())
        {
            out.evidence["earliest"] = earliest.toString(Qt::ISODate);
            out.evidence["latest"] = latest.toString(Qt::ISODate);
        }
        out.cls = QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("number_format"))
    {
        const QString decimal = step.keys.value("decimal").toString(), thousands = step.keys.value("thousands").toString();
        const QString percent = step.keys.value("percent").toString();
        if ((decimal != QLatin1String(".") && decimal != QLatin1String(",")) || thousands == decimal
                || (step.keys.contains("percent") && percent != QLatin1String("keep") && percent != QLatin1String("fraction")))
        {
            out.error = tr("number_format: \"decimal\" is . or , and \"thousands\" another sign; \"percent\" is keep or fraction");
            return;
        }
        // the same keys with the two signs exchanged: what the other reading would be
        QJsonObject other = step.keys;
        const QString otherSign = decimal == QLatin1String(".") ? QStringLiteral(",") : QStringLiteral(".");
        other["decimal"] = otherSign;
        other["thousands"] = decimal;
        qint64 parsed = 0, either = 0, numbers = 0, zeros = 0;
        QHash<QString, qint64> byForm;
        QString smallest, largest;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value)
                return made;
            QString plain;
            QStringList forms;
            if (cell.kind == QLatin1Char('n'))
            {
                ++numbers;      // a number of the workbook: it is one already
                return made;
            }
            if (!readNumber(*cell.value, step.keys, plain, forms))
            {
                made.what = Made::Failed;
                return made;
            }
            ++parsed;
            // "42.10" becomes the number 42.1: the same amount, other text
            const QString written = cell.value->trimmed();
            const qsizetype sign = written.lastIndexOf(decimal);
            if (sign >= 0 && written.endsWith(QLatin1Char('0')) && !plain.endsWith(written.mid(sign + 1)))
                ++zeros;
            for (const QString &form : std::as_const(forms))
                ++byForm[form];
            // one sign before exactly three digits ("1.234", "1,234") reads both ways, as another number
            QString otherPlain;
            QStringList otherForms;
            if ((cell.value->contains(decimal) || (!thousands.isEmpty() && cell.value->contains(thousands)) || cell.value->contains(otherSign))
                    && readNumber(*cell.value, other, otherPlain, otherForms) && otherPlain != plain)
                ++either;
            if (smallest.isEmpty() || numberOf(plain) < numberOf(smallest))
                smallest = plain;
            if (largest.isEmpty() || numberOf(plain) > numberOf(largest))
                largest = plain;
            made.kind = QLatin1Char('n');
            made.value = plain;
            made.what = Made::Changed;
            return made;
        });
        QJsonObject by;
        for (auto it = byForm.begin(); it != byForm.end(); ++it)
            by.insert(it.key(), it.value());
        out.evidence["parsed"] = parsed;
        out.evidence["failed"] = run.failed;
        if (numbers)
            out.evidence["numbers_already"] = numbers;
        out.evidence["by_form"] = by;
        out.evidence["could_be_either"] = either;
        if (zeros)
            out.evidence["closing_zeros_not_kept"] = zeros;
        if (!smallest.isEmpty())
        {
            out.evidence["smallest"] = smallest;
            out.evidence["largest"] = largest;
        }
        out.cls = either ? QStringLiteral("judgment") : QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("empty_words"))
    {
        QSet<QString> words;
        for (const QJsonValue &one : step.keys.value("words").toArray())
            words << one.toString();
        QHash<QString, qint64> byWord;
        cells(run.indexes(step.keys.value("columns")), [&](const Cell &cell)
        {
            Made made;
            // the error value of a cell (#N/A) is a word too, when the step names it
            if (!cell.value || !words.contains(trimmedPlain(*cell.value)))
                return made;
            ++byWord[trimmedPlain(*cell.value)];
            made.what = Made::Changed;
            return made;
        });
        QJsonObject by;
        for (auto it = byWord.begin(); it != byWord.end(); ++it)
            by.insert(it.key(), it.value());
        out.evidence["by_word"] = by;
        out.cls = QStringLiteral("mechanical");
        return;
    }
    if (op == QLatin1String("map"))
    {
        QHash<QString, QString> to;
        QSet<QString> named;
        const QJsonArray pairs = step.keys.value("pairs").toArray();
        for (const QJsonValue &one : pairs)
        {
            const QJsonObject pair = one.toObject();
            if (!pair.value("from").isString() || !pair.value("to").isString())
            {
                out.error = tr("A pair of a map has a \"from\" and a \"to\"");
                return;
            }
            if (named.contains(pair.value("from").toString()))
            {
                out.error = tr("The map names \"%1\" twice").arg(pair.value("from").toString());
                return;
            }
            named << pair.value("from").toString() << pair.value("to").toString();
            if (run.uses(pair))
                to.insert(pair.value("from").toString(), pair.value("to").toString());
        }
        QHash<QString, qint64> byPair;
        QSet<QString> unmapped;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value)
                return made;
            const auto it = to.constFind(*cell.value);
            if (it == to.constEnd())
            {
                if (!named.contains(*cell.value) && unmapped.size() <= MaxListed)
                    unmapped << *cell.value;
                return made;
            }
            ++byPair[*cell.value];
            if (it.value() == *cell.value)
                return made;
            made.what = Made::Changed;
            made.value = it.value();
            return made;
        });
        QJsonArray by;
        for (const QJsonValue &one : pairs)
            by << QJsonObject { { "from", one.toObject().value("from") }, { "to", one.toObject().value("to") },
                                { "rows", byPair.value(one.toObject().value("from").toString()) } };
        out.evidence["by_pair"] = by;
        out.evidence["unmapped_distinct"] = unmapped.size();
        return;
    }
    if (op == QLatin1String("pad"))
    {
        const int width = step.keys.value("width").toInt();
        const QString with = step.keys.value("with").toString();
        if (width < 1 || width > 100 || with.size() != 1 || step.keys.value("side").toString() != QLatin1String("left"))
        {
            out.error = tr("pad: \"width\" is 1 to 100, \"with\" one character, \"side\" left");
            return;
        }
        QMap<int, qint64> byLength;
        cells(QList<int> { run.index(step.keys.value("column").toString()) }, [&](const Cell &cell)
        {
            Made made;
            if (!cell.value)
                return made;
            ++byLength[int(cell.value->size())];
            if (cell.value->size() >= width)
                return made;
            made.what = Made::Changed;
            made.value = cell.value->rightJustified(width, with.at(0));
            return made;
        });
        QJsonObject by;
        for (auto it = byLength.begin(); it != byLength.end(); ++it)
            by.insert(QString::number(it.key()), it.value());
        out.evidence["by_length"] = by;
        return;
    }

    // -------------------------------------------------------------- tables
    if (op == QLatin1String("lookup"))
    {
        const QJsonObject from = step.keys.value("from").toObject();
        const QString there = from.value("source").toString();
        QStringList compare;
        for (const QJsonValue &one : step.keys.value("compare").toArray())
            compare << one.toString();
        static const QSet<QString> ways { "trim", "runs", "case", "invisible", "nfc", "punctuation" };
        for (const QString &one : std::as_const(compare))
            if (!ways.contains(one))
                out.error = tr("\"%1\" is no way to compare").arg(one);
        const QString unmatched = step.keys.value("unmatched").toString();
        if (unmatched != QLatin1String("keep_empty") && unmatched != QLatin1String("drop"))
            out.error = tr("\"unmatched\" is keep_empty or drop");
        if (!hasTable(there))
            out.error = tr("There is no table %1").arg(there);
        if (there == step.on)
            out.error = tr("A lookup reads another table than the one it is on");
        if (!out.error.isEmpty())
            return;
        QStringList thereIds;
        const QList<Column> thereColumns = columns(there);
        for (const Column &column : thereColumns)
            thereIds << column.id;
        QStringList keyThere, take;
        for (const QJsonValue &one : from.value("key").toArray())
            keyThere << one.toString();
        for (const QJsonValue &one : from.value("take").toArray())
            take << one.toString();
        const QList<int> keyHere = step.keys.contains("column") ? QList<int> { run.index(step.keys.value("column").toString()) }
                                   : run.indexes(step.keys.value("columns"));
        for (const QString &id : keyThere + take)
            if (!thereIds.contains(id))
                out.error = tr("The table %1 has no column %2").arg(there, id);
        const QJsonArray makes = step.keys.value("makes").toArray();
        if (out.error.isEmpty() && (keyThere.isEmpty() || take.isEmpty() || keyThere.size() != keyHere.size()))
            out.error = tr("A lookup compares as many columns here as \"key\" names there, and takes at least one");
        if (out.error.isEmpty() && makes.size() != take.size())
            out.error = tr("lookup makes a column for each it takes: test the step first, which names them");
        if (!out.error.isEmpty())
            return;
        // the other side, by its compared key
        struct There
        {
            QList<QList<Cell>> rows;    // what is taken, of each row with this key
            QString first;              // its lineage
            bool used = false;
        };
        QHash<QString, There> index;
        {
            QStringList list;
            for (const QString &id : keyThere + take)
                list << id << QLatin1Char('k') + id.mid(1);
            auto query = Scratch.prepare(QStringLiteral("SELECT _from, %1 FROM %2 ORDER BY _row").arg(list.join(QLatin1Char(',')), working(there)));
            if (!query)
                return sqlFailed();
            while (query->step())
            {
                QString key;
                bool any = false;
                for (qsizetype i = 0; i < keyThere.size(); ++i)
                {
                    any = any || !query->isNull(int(1 + 2 * i));
                    key += compared(query->text(int(1 + 2 * i)), compare) + QChar(0x1f);
                }
                if (!any)
                    continue;
                There &entry = index[key];
                QList<Cell> taken;
                for (qsizetype i = 0; i < take.size(); ++i)
                {
                    const int at = int(1 + 2 * (keyThere.size() + i));
                    const QString kind = query->text(at + 1);
                    taken << Cell { query->value(at), kind.isEmpty() ? QChar(QLatin1Char('t')) : kind.at(0) };
                }
                if (entry.rows.isEmpty())
                    entry.first = query->text(0);
                // rows that give the same values are one answer, not several
                bool same = false;
                for (const QList<Cell> &row : std::as_const(entry.rows))
                {
                    bool equal = true;
                    for (qsizetype i = 0; i < row.size(); ++i)
                        equal = equal && row.at(i).value == taken.at(i).value;
                    same = same || equal;
                }
                if (!same)
                    entry.rows << taken;
            }
        }
        // the pairs proposed for keys that match nothing by themselves
        QHash<QString, QString> pairs;
        const QJsonArray matches = step.keys.value("matches").toArray();
        for (const QJsonValue &one : matches)
        {
            const QJsonObject item = one.toObject();
            if (!item.value("here").isString() || !item.value("there").isString())
            {
                out.error = tr("A match of a lookup has a \"here\" and a \"there\"");
                return;
            }
            if (keyHere.size() != 1)
            {
                out.error = tr("Matches are for a lookup by one column");
                return;
            }
            if (run.uses(item))
                pairs.insert(compared(item.value("here").toString(), compare) + QChar(0x1f),
                             compared(item.value("there").toString(), compare) + QChar(0x1f));
        }
        QStringList made;
        for (qsizetype i = 0; i < take.size(); ++i)
        {
            QString heading;
            for (const Column &column : thereColumns)
                if (column.id == take.at(i))
                    heading = column.heading;
            if (!addColumn(makes.at(i).toString(), heading))
                return;
            made << makes.at(i).toString();
        }
        changesBegin();
        qint64 exact = 0, byItem = 0, unmatchedRows = 0;
        QHash<QString, qint64> byPair;
        QStringList unmatchedValues, many;
        QSet<QString> unmatchedSeen, manySeen;
        QList<qint64> drop;
        each([&](const Row &row, bool chosen)
        {
            if (!chosen)
                return;
            QString key, raw;
            bool any = false;
            for (const int c : keyHere)
            {
                any = any || row.cells.at(c).value;
                const QString text = row.cells.at(c).value ? *row.cells.at(c).value : QString();
                key += compared(text, compare) + QChar(0x1f);
                raw += (raw.isEmpty() ? QString() : QStringLiteral(" | ")) + text;
            }
            if (!any)
                return;     // nothing to look up
            auto it = index.find(key);
            bool item = false;
            if (it == index.end() && pairs.contains(key))
            {
                it = index.find(pairs.value(key));
                item = it != index.end();
            }
            if (it == index.end())
            {
                ++unmatchedRows;
                if (!unmatchedSeen.contains(raw) && unmatchedValues.size() < MaxListed)
                    unmatchedValues << raw;
                unmatchedSeen << raw;
                run.fail(row.number, run.ids.at(keyHere.first()), row.cells.at(keyHere.first()).value);
                if (unmatched == QLatin1String("drop"))
                    drop << row.number;
                return;
            }
            if (it->rows.size() > 1)
            {
                if (!manySeen.contains(raw) && many.size() < MaxListed)
                    many << raw;
                manySeen << raw;
                return;
            }
            it->used = true;
            exact += !item;
            byItem += item;
            if (item)
                ++byPair[key];
            for (qsizetype i = 0; i < made.size(); ++i)
                change(row.number, made.at(i), it->rows.first().at(i).value, it->rows.first().at(i).kind);
            ++run.changed;
            run.sample(row.number, made.first(), row.cells.at(keyHere.first()).value, it->rows.first().first().value);
        });
        changesEnd(made);
        if (!out.error.isEmpty())
            return;
        deleteRows(drop);
        run.failed = unmatchedRows;
        qint64 unused = 0;
        for (auto it = index.begin(); it != index.end(); ++it)
            unused += !it->used;
        QJsonArray items;
        for (const QJsonValue &one : matches)
        {
            QJsonObject item = one.toObject();
            item.remove("approved");
            item["rows"] = byPair.value(compared(item.value("here").toString(), compare) + QChar(0x1f));
            items << item;
        }
        out.evidence["matched_exact"] = exact;
        out.evidence["matched_by_item"] = byItem;
        if (!items.isEmpty())
            out.evidence["by_item"] = items;
        out.evidence["unmatched_rows"] = unmatchedRows;
        out.evidence["unmatched_distinct"] = QJsonArray::fromStringList(unmatchedValues);
        if (unmatchedSeen.size() > unmatchedValues.size())
            out.evidence["more_unmatched"] = unmatchedSeen.size() - unmatchedValues.size();
        out.evidence["many"] = QJsonArray::fromStringList(many);
        out.evidence["unused_there"] = unused;
        out.stopped = !many.isEmpty();
        out.cls = byItem == 0 && unmatchedRows == 0 && matches.isEmpty() && many.isEmpty() ? QStringLiteral("mechanical") : QStringLiteral("judgment");
        return;
    }
    if (op == QLatin1String("combine"))
    {
        const QString into = step.keys.value("into").toString();
        QStringList reads, tables;
        for (const QJsonValue &one : step.keys.value("reads").toArray())
        {
            reads << one.toString();
            tables << working(one.toString());
            if (!hasTable(one.toString()))
                out.error = tr("There is no table %1").arg(one.toString());
        }
        if (reads.isEmpty())
            out.error = tr("combine reads at least one table");
        if (hasTable(into))
            out.error = tr("There is a table %1 already").arg(into);
        if (!out.error.isEmpty())
            return;
        // Rows folded into one cannot be traced to the row each came from: refused in this version.
        // (What the query may do at all is SQLite's to enforce; this is about what a combine means.)
        const QString folds = foldingWord(step.keys.value("sql").toString());
        if (!folds.isEmpty())
        {
            out.error = tr("A combine keeps every row traceable to the rows it came from: %1 folds rows into one and is not allowed in it. "
                           "Join or stack the rows here; totals are checked with import_query").arg(folds);
            return;
        }
        // The query runs on a connection of its own that can only read, so
        // it sees what is committed: a combine is tested between steps,
        // never inside one. Its rows are kept here and written after.
        QStringList names;
        QList<QList<Value>> result;
        const QString problem = Scratch.selectRestricted(step.keys.value("sql").toString(), tables, toImportScratch::Limits(),
                                [&](const QStringList &columns, const QList<Value> &row)
        {
            if (names.isEmpty())
                names = columns;
            result << row;
            return true;
        });
        if (!problem.isEmpty())
        {
            out.error = problem;
            return;
        }
        if (names.isEmpty())
        {
            // no row: the names are not known, and there is nothing to make
            out.error = tr("The query gives no rows");
            return;
        }
        // Every row says which rows it was made of: a column from_<table>
        // for each table read, holding that table's _from. TOra does not
        // read the query's text to find that out; it checks what came back.
        QList<int> lineage;
        for (const QString &read : std::as_const(reads))
        {
            const int at = int(names.indexOf(QStringLiteral("from_") + read));
            if (at < 0)
            {
                out.error = tr("The rows cannot be traced: the query has to give the column \"from_%1\", holding %1's _from").arg(read);
                return;
            }
            lineage << at;
        }
        QList<int> values;
        QStringList headings;
        for (int c = 0; c < names.size(); ++c)
            if (!lineage.contains(c))
            {
                if (names.at(c).startsWith(QLatin1Char('_')) || names.at(c).startsWith(QLatin1String("from_")))
                {
                    out.error = tr("The column \"%1\" of the query has a name that is TOra's").arg(names.at(c));
                    return;
                }
                values << c;
                headings << names.at(c);
            }
        if (values.isEmpty())
        {
            out.error = tr("The query gives no columns of values");
            return;
        }
        const QString table = working(into);
        QStringList create { QStringLiteral("_row INTEGER PRIMARY KEY"), QStringLiteral("_from TEXT") }, marks { QStringLiteral("?"), QStringLiteral("?") };
        for (int c = 1; c <= values.size(); ++c)
        {
            create << QStringLiteral("c%1 TEXT").arg(c) << QStringLiteral("k%1 TEXT").arg(c);
            marks << QStringLiteral("?") << QStringLiteral("?");
        }
        auto column = Scratch.prepare(QStringLiteral("INSERT INTO tora_columns VALUES (?, ?, ?, ?)"));
        if (!Scratch.exec(QStringLiteral("CREATE TABLE %1 (%2)").arg(table, create.join(QLatin1Char(',')))) || !column)
            return sqlFailed();
        for (int c = 0; c < values.size(); ++c)
        {
            column->bind(1, table);
            column->bind(2, QStringLiteral("c%1").arg(c + 1));
            column->bind(3, headings.at(c));
            column->bind(4, qint64(c + 1));
            if (!column->run())
            {
                out.error = column->error();
                return;
            }
        }
        // the lineage a table really has
        QList<QSet<QString>> real, used;
        for (const QString &read : std::as_const(reads))
        {
            QSet<QString> rows;
            auto query = Scratch.prepare(QStringLiteral("SELECT _from FROM %1").arg(working(read)));
            while (query && query->step())
                rows << query->text(0);
            real << rows;
            used << QSet<QString>();
        }
        auto insert = Scratch.prepare(QStringLiteral("INSERT INTO %1 VALUES (%2)").arg(table, marks.join(QLatin1Char(','))));
        if (!insert)
            return sqlFailed();
        qint64 number = 0;
        for (const QList<Value> &row : std::as_const(result))
        {
            QStringList from;
            for (qsizetype i = 0; i < lineage.size(); ++i)
            {
                const Value &one = row.at(lineage.at(i));
                if (!one)
                    continue;   // an outer join: no row of that table
                if (!real.at(i).contains(*one))
                {
                    out.error = tr("The rows cannot be traced: \"%1\" is no row of %2").arg(*one, reads.at(i));
                    return;
                }
                used[i] << *one;
                from << *one;
            }
            if (from.isEmpty())
            {
                out.error = tr("The rows cannot be traced: row %1 of the result names no row it was made of").arg(number + 1);
                return;
            }
            insert->bind(1, ++number);
            insert->bind(2, from.join(QLatin1Char('+')));
            for (int c = 0; c < values.size(); ++c)
            {
                const Value &value = row.at(values.at(c));
                insert->bind(3 + 2 * c, value);
                if (value)
                    insert->bind(4 + 2 * c, QStringLiteral("t"));
                else
                    insert->bindNull(4 + 2 * c);
            }
            if (!insert->run())
            {
                out.error = insert->error();
                return;
            }
        }
        if (!Scratch.exec(QStringLiteral("CREATE INDEX %1_row ON %1 (_row)").arg(table)))
            return sqlFailed();
        QJsonObject bySource;
        for (qsizetype i = 0; i < reads.size(); ++i)
            bySource.insert(reads.at(i), QJsonObject { { "rows", real.at(i).size() }, { "rows_used", used.at(i).size() } });
        out.evidence["rows_by_source"] = bySource;
        out.evidence["rows_out"] = number;
        out.evidence["columns"] = QJsonArray::fromStringList(headings);
        out.evidence["keys"] = QStringLiteral("not derived");
        return;
    }
    out.error = tr("\"%1\" is not an operation").arg(op);
}
