// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportprofile.h"

#include "core/toimportsteps.h"

#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include <algorithm>

namespace toImportProfile
{
namespace
{
// the formats a column of texts is tried against, the usual ones first
const char *const DateFormats[] =
{
    "YYYY-MM-DD", "YYYYMMDD", "MMDDYYYY", "DDMMYYYY", "MM/DD/YYYY", "DD/MM/YYYY", "DD.MM.YYYY", "MM-DD-YYYY", "DD-MM-YYYY", "YYYY/MM/DD",
    "DD MON YYYY", "DD-MON-YYYY", "MON DD, YYYY", "MONTH DD, YYYY", "YYYY-MM-DD HH24:MI:SS", "MM/DD/YYYY HH24:MI", "DD/MM/YYYY HH24:MI",
    "DD.MM.YYYY HH24:MI",
};

// words people write where there is nothing
const QSet<QString> &emptyWords()
{
    static const QSet<QString> words { "n/a", "na", "n.a.", "none", "null", "nil", "-", "--", "?", "tbd", "tba", "unknown", "#n/a", "(blank)", "x" };
    return words;
}

const QSet<QString> &booleanWords()
{
    static const QSet<QString> words { "y", "n", "yes", "no", "true", "false", "t", "f", "1", "0", "on", "off" };
    return words;
}

QJsonArray ranges(const QList<qint64> &rows, int most, qint64 &more)
{
    QJsonArray out;
    more = 0;
    for (qsizetype i = 0; i < rows.size();)
    {
        qsizetype j = i;
        while (j + 1 < rows.size() && rows.at(j + 1) == rows.at(j) + 1)
            ++j;
        if (out.size() >= most)
        {
            more += j - i + 1;
        }
        else if (j == i)
            out << rows.at(i);
        else
            out << QJsonArray { rows.at(i), rows.at(j) };
        i = j + 1;
    }
    return out;
}

struct Finding
{
    qint64 count = 0;
    QList<qint64> rows;
    QHash<QString, qint64> detail;      // by form, by word, by name
    QStringList examples;
    void add(qint64 row, const QString &example = QString(), const QString &what = QString())
    {
        ++count;
        if (rows.size() < 5000)
            rows << row;
        if (!example.isNull() && examples.size() < 5 && !examples.contains(example))
            examples << example;
        if (!what.isEmpty())
            ++detail[what];
    }
};

// ownNames: what the finding is counted by are names of TOra's (a format, a form, a character), not values of the file
QJsonObject shownFinding(const QString &what, const Finding &finding, const Options &options, const QString &note = QString(), bool ownNames = false)
{
    QJsonObject out;
    out["what"] = what;
    out["count"] = finding.count;
    qint64 more = 0;
    out["rows"] = ranges(finding.rows, options.rowsListed, more);
    if (more || finding.count > finding.rows.size())
        out["rows_more"] = more + finding.count - finding.rows.size();
    if (!finding.detail.isEmpty())
    {
        QJsonObject by;
        for (auto it = finding.detail.begin(); it != finding.detail.end(); ++it)
            {
            const QString key = options.values || ownNames ? it.key() : toImportSteps::shapeOf(it.key());
            by.insert(key, by.value(key).toInteger() + it.value());
        }
        out["by"] = by;
    }
    if (!finding.examples.isEmpty())
    {
        QJsonArray examples;
        for (const QString &one : finding.examples)
            examples << (options.values ? one : toImportSteps::shapeOf(one));
        out[options.values ? "examples" : "example_shapes"] = examples;
    }
    if (!note.isEmpty())
        out["note"] = note;
    return out;
}

// the characters of a text made visible: [NBSP], [ZWSP]...
QString visible(const QString &text)
{
    QString out;
    for (const QChar ch : text)
    {
        const char16_t c = ch.unicode();
        if (c == 0xa0)
            out += QLatin1String("[NBSP]");
        else if (c == 0x202f)
            out += QLatin1String("[NNBSP]");
        else if (c >= 0x200b && c <= 0x200d)
            out += QLatin1String("[ZW]");
        else if (c == 0xfeff)
            out += QLatin1String("[BOM]");
        else if (c == 0xad)
            out += QLatin1String("[SHY]");
        else if (c == '\n')
            out += QLatin1String("[LF]");
        else if (c == '\r')
            out += QLatin1String("[CR]");
        else if (c == '\t')
            out += QLatin1String("[TAB]");
        else if (c < 0x20 || (c >= 0x7f && c <= 0x9f) || (c >= 0x2000 && c <= 0x200a) || c == 0x3000)
            out += QStringLiteral("[U+%1]").arg(uint(c), 4, 16, QLatin1Char('0')).toUpper();
        else
            out += ch;
    }
    return out;
}
}

QStringList dateFormatsOf(const QString &text)
{
    QStringList formats;
    QDate date;
    QTime time;
    bool hasTime;
    for (const char *format : DateFormats)
        if (toImportSteps::readDate(text, QLatin1String(format), 0, date, time, hasTime) && date.year() >= 1800 && date.year() <= 2200)
            formats << QLatin1String(format);
    return formats;
}

QJsonObject table(toImportScratch &scratch, const QString &name, const QHash<QString, QString> &headings, const Options &options, QString &error)
{
    QJsonObject out;
    error.clear();
    const QStringList ids = scratch.columnIds(name);
    if (ids.isEmpty() || !scratch.hasTable(name))
    {
        error = QStringLiteral("There is no table %1").arg(name);
        return out;
    }
    QStringList list { QStringLiteral("_row") };
    for (const QString &id : ids)
        list << id << QLatin1Char('k') + id.mid(1);
    auto query = scratch.prepare(QStringLiteral("SELECT %1 FROM \"%2\" ORDER BY _row").arg(list.join(QLatin1Char(',')), name));
    if (!query)
    {
        error = scratch.error();
        return out;
    }
    struct Column
    {
        qint64 filled = 0, empty = 0;
        QHash<QString, qint64> kinds, shapes, values, dateFormats;
        bool manyValues = false;
        int shortest = -1, longest = 0;
        Finding ends, runs, characters, emptyWords, numberText, cutId, errors, dateTexts, unreadDates, leadingZero, booleans, caseOnly;
        qint64 texts = 0, numberCells = 0, dateCells = 0, numberLike = 0, dateLike = 0;
        QHash<QString, QString> folded;     // a value without case and spaces -> its first spelling
        QHash<int, Finding> digitLengths;   // of values that are all digits
        Finding notNumber, notDate;
        qint64 ambiguousDates = 0;
    };
    QList<Column> columns(ids.size());
    QList<qint64> sparse, titleLike;
    QHash<QString, QList<qint64>> wholeRows;
    qint64 rows = 0;
    static const QJsonObject loose { { "decimal", "." }, { "thousands", "," }, { "currency", QJsonArray { "$", "USD", "EUR", "GBP", QString(QChar(0x20ac)), QString(QChar(0xa3)) } },
                                     { "parentheses", true }, { "trailing_minus", true }, { "percent", "keep" } };
    static const QRegularExpression scientific(QStringLiteral("^[0-9](\\.[0-9]+)?[eE]\\+?[0-9]+$"));
    static const QRegularExpression allDigits(QStringLiteral("^[0-9]+$"));
    static const QRegularExpression totalWord(QStringLiteral("^\\s*(sub)?-?\\s*totals?\\b|^\\s*(grand total|sum|summe|gesamt)\\b"), QRegularExpression::CaseInsensitiveOption);
    while (query->step())
    {
        ++rows;
        const qint64 row = query->integer(0);
        int filled = 0;
        QString whole;
        bool total = false;
        for (qsizetype c = 0; c < ids.size(); ++c)
        {
            Column &column = columns[c];
            const int at = int(1 + 2 * c);
            if (query->isNull(at))
            {
                ++column.empty;
                whole += QChar(0x1f);
                continue;
            }
            ++filled;
            ++column.filled;
            const QString text = query->text(at);
            const QString kind = query->text(at + 1);
            whole += text + QChar(0x1f);
            ++column.kinds[kind];
            column.shortest = column.shortest < 0 ? int(text.size()) : qMin(column.shortest, int(text.size()));
            column.longest = qMax(column.longest, int(text.size()));
            if (column.values.size() < 20000 || column.values.contains(text))
                ++column.values[text];
            else
                column.manyValues = true;
            if (kind == QLatin1String("e"))
            {
                column.errors.add(row, text, text);
                continue;
            }
            if (kind == QLatin1String("n"))
            {
                ++column.numberCells;
                // a long number the sheet holds as 1.23457E+17 has lost its last digits
                if (scientific.match(text).hasMatch())
                    column.cutId.add(row, text);
                else if (allDigits.match(text).hasMatch())
                    column.digitLengths[int(text.size())].add(row, text);
                continue;
            }
            if (kind == QLatin1String("d") || kind == QLatin1String("m"))
            {
                ++column.dateCells;
                continue;
            }
            if (kind != QLatin1String("t"))
                continue;
            ++column.texts;
            if (column.shapes.size() < 2000 || column.shapes.contains(toImportSteps::shapeOf(text)))
                ++column.shapes[toImportSteps::shapeOf(text)];
            const QString trimmed = text.trimmed();
            if (totalWord.match(text).hasMatch())
                total = true;
            if (!text.isEmpty() && (text.at(0) == QLatin1Char(' ') || text.at(text.size() - 1) == QLatin1Char(' ')))
                column.ends.add(row, visible(text).replace(QLatin1Char(' '), QChar(0xb7)));
            if (trimmed.contains(QLatin1String("  ")))
                column.runs.add(row, text);
            const QStringList named = toImportSteps::charactersIn(text);
            for (const QString &one : named)
                column.characters.add(row, visible(text), one);
            if (emptyWords().contains(trimmed.toLower()))
            {
                column.emptyWords.add(row, trimmed, trimmed);
                continue;
            }
            if (booleanWords().contains(trimmed.toLower()))
                column.booleans.add(row, QString(), trimmed);
            QString plain;
            QStringList forms;
            if (toImportSteps::readNumber(text, loose, plain, forms))
            {
                ++column.numberLike;
                if (forms != QStringList(QStringLiteral("plain")))
                    for (const QString &form : std::as_const(forms))
                        column.numberText.add(row, text, form);
                if (allDigits.match(trimmed).hasMatch())
                {
                    column.digitLengths[int(trimmed.size())].add(row, trimmed);
                    if (trimmed.size() > 1 && trimmed.startsWith(QLatin1Char('0')))
                        column.leadingZero.add(row, trimmed);
                }
            }
            else
                column.notNumber.add(row, text);
            const QStringList formats = dateFormatsOf(text);
            if (formats.isEmpty())
                column.notDate.add(row, text);
            else
            {
                ++column.dateLike;
                // the first format it reads in is counted; reading in two that give other dates is the ambiguity
                ++column.dateFormats[formats.first()];
                column.dateTexts.add(row, text, formats.first());
                const QString exchanged = toImportSteps::dayMonthExchanged(formats.first());
                if (!exchanged.isEmpty() && formats.contains(exchanged))
                    ++column.ambiguousDates;
            }
            const QString folded = toImportSteps::compared(text, { QStringLiteral("trim"), QStringLiteral("runs"), QStringLiteral("case"), QStringLiteral("invisible") });
            const auto it = column.folded.constFind(folded);
            if (it == column.folded.constEnd())
            {
                if (column.folded.size() < 20000)
                    column.folded.insert(folded, text);
            }
            else if (it.value() != text)
                column.caseOnly.add(row, visible(text) + QStringLiteral(" / ") + visible(it.value()));
        }
        if (total)
            titleLike << row;
        else if (ids.size() >= 3 && filled * 3 <= ids.size())
            sparse << row;
        if (wholeRows.size() < 200000 || wholeRows.contains(whole))
            wholeRows[whole] << row;
    }
    if (!query->error().isEmpty())
    {
        error = query->error();
        return out;
    }
    query.reset();

    out["table"] = name;
    out["rows"] = rows;
    QJsonArray shownColumns;
    for (qsizetype c = 0; c < ids.size(); ++c)
    {
        Column &column = columns[c];
        QJsonObject one;
        one["id"] = ids.at(c);
        one["heading"] = headings.value(ids.at(c));
        one["filled"] = column.filled;
        one["empty"] = column.empty;
        if (!column.manyValues)
            one["distinct"] = column.values.size();
        else
            one["distinct_over"] = column.values.size();
        static const QHash<QString, QString> kindNames { { "t", "text" }, { "n", "number" }, { "d", "date" }, { "m", "datetime" }, { "i", "time" },
                                                         { "b", "boolean" }, { "e", "error" } };
        QJsonObject kinds;
        for (auto it = column.kinds.begin(); it != column.kinds.end(); ++it)
            kinds.insert(kindNames.value(it.key(), it.key()), it.value());
        one["cells"] = kinds;
        if (column.filled)
            one["length"] = QJsonArray { column.shortest, column.longest };
        // the shapes of its texts, most frequent first
        const auto top = [&](const QHash<QString, qint64> &counts, bool asShapes)
        {
            QList<QPair<qint64, QString>> sorted;
            for (auto it = counts.begin(); it != counts.end(); ++it)
                sorted << qMakePair(-it.value(), it.key());
            std::sort(sorted.begin(), sorted.end());
            QJsonArray list;
            for (qsizetype i = 0; i < sorted.size() && i < options.top; ++i)
                list << QJsonObject { { asShapes ? "shape" : "value", asShapes ? sorted.at(i).second : visible(sorted.at(i).second) }, { "count", -sorted.at(i).first } };
            return list;
        };
        if (!column.shapes.isEmpty())
        {
            one["shapes"] = top(column.shapes, true);
            one["shapes_distinct"] = column.shapes.size();
        }
        if (options.values && !column.values.isEmpty())
            one["top"] = top(column.values, false);

        // what it mostly is, by what its values read as
        QString reads = QStringLiteral("text");
        const qint64 numbers = column.numberCells + column.numberLike, dates = column.dateCells + column.dateLike;
        if (column.filled == 0)
            reads = QStringLiteral("empty");
        else if (dates * 10 >= column.filled * 8 && dates >= numbers / 2)
            reads = QStringLiteral("date");
        else if (numbers * 10 >= column.filled * 8)
            reads = QStringLiteral("number");
        else if (column.booleans.count * 10 >= column.filled * 9 && column.values.size() <= 12)
            reads = QStringLiteral("boolean");
        one["reads_as"] = reads;

        QJsonArray findings;
        if (column.ends.count)
            findings << shownFinding("spaces at the ends", column.ends, options);
        if (column.runs.count)
            findings << shownFinding("runs of spaces inside", column.runs, options);
        if (column.characters.count)
            findings << shownFinding("characters that cannot be seen or look like others", column.characters, options,
                                     QStringLiteral("by their names in clean_characters; shown in brackets in the examples"), true);
        if (column.emptyWords.count)
            findings << shownFinding("words that may mean nothing", column.emptyWords, options);
        if (column.errors.count)
            findings << shownFinding("error values of the sheet", column.errors, options, QStringLiteral("the value is lost in the file; it can only be flagged"));
        if (column.cutId.count)
            findings << shownFinding("numbers the sheet cut", column.cutId, options,
                                     QStringLiteral("the sheet holds 15 digits of a number; the digits after them are gone from the file and cannot be recovered from it"));
        if (reads == QLatin1String("number") && column.numberText.count)
            findings << shownFinding("numbers written as text", column.numberText, options, QStringLiteral("by form: see number_format"), true);
        if (reads == QLatin1String("number") && column.notNumber.count)
            findings << shownFinding("texts that are no number", column.notNumber, options);
        if (reads == QLatin1String("date"))
        {
            if (column.dateTexts.count)
            {
                QJsonObject finding = shownFinding("dates written as text", column.dateTexts, options, QStringLiteral("by the first format each reads in: see date_format, which measures the ambiguity"), true);
                finding["read_two_ways"] = column.ambiguousDates;
                findings << finding;
            }
            if (column.dateCells && column.dateTexts.count)
                findings << QJsonObject { { "what", "real dates and texts mixed" }, { "count", column.dateCells } };
            if (column.notDate.count)
                findings << shownFinding("texts that are no date", column.notDate, options);
        }
        if (reads != QLatin1String("date") && column.digitLengths.size() >= 2)
        {
            // all digits, nearly all of one length, a few shorter: zeros in front may be lost
            int common = 0;
            qint64 most = 0, all = 0;
            for (auto it = column.digitLengths.begin(); it != column.digitLengths.end(); ++it)
            {
                all += it.value().count;
                if (it.value().count > most)
                {
                    most = it.value().count;
                    common = it.key();
                }
            }
            Finding lost;
            for (int length = common - 2; length < common; ++length)
            {
                const Finding part = column.digitLengths.value(length);
                lost.count += part.count;
                lost.rows += part.rows;
                for (const QString &example : part.examples)
                    if (lost.examples.size() < 5)
                        lost.examples << example;
            }
            std::sort(lost.rows.begin(), lost.rows.end());
            if (common >= 4 && most * 10 >= all * 7 && lost.count > 0 && most + lost.count == all)
            {
                QJsonObject finding = shownFinding("shorter than the rest: zeros in front may be lost", lost, options,
                                                   QStringLiteral("only a guess from the lengths; pad only with a width the user confirms"));
                finding["usual_length"] = common;
                finding["written_with_a_zero_in_front"] = column.leadingZero.count;
                findings << finding;
            }
        }
        if (reads == QLatin1String("boolean") && column.booleans.detail.size() > 2)
            findings << shownFinding("yes and no written several ways", column.booleans, options);
        if (column.caseOnly.count && reads == QLatin1String("text"))
            findings << shownFinding("the same value in several spellings (case, spaces)", column.caseOnly, options);
        if (!findings.isEmpty())
            one["findings"] = findings;
        shownColumns << one;
    }
    out["columns"] = shownColumns;

    QJsonArray rowsLike;
    qint64 more = 0;
    if (!titleLike.isEmpty())
        rowsLike << QJsonObject { { "what", "a total or subtotal line" }, { "count", titleLike.size() }, { "rows", ranges(titleLike, options.rowsListed, more) } };
    if (!sparse.isEmpty() && sparse.size() * 5 < rows)
        rowsLike << QJsonObject { { "what", "nearly empty: a title, a note or a line between blocks" }, { "count", sparse.size() },
                                  { "rows", ranges(sparse, options.rowsListed, more) } };
    if (!rowsLike.isEmpty())
        out["rows_like"] = rowsLike;
    QJsonArray same;
    qint64 groups = 0;
    for (auto it = wholeRows.begin(); it != wholeRows.end(); ++it)
        if (it.value().size() > 1)
        {
            ++groups;
            if (same.size() < options.rowsListed)
            {
                QJsonArray rows;
                for (const qint64 row : it.value())
                    rows << row;
                same << rows;
            }
        }
    if (groups)
        out["rows_the_same"] = QJsonObject { { "groups", groups }, { "rows", same } };
    return out;
}

QJsonObject layout(toImportScratch &scratch, const QString &sourceId, int rows, const Options &options, QString &error)
{
    QJsonObject out;
    error.clear();
    const QString name = QStringLiteral("src_") + sourceId;
    const QStringList ids = scratch.columnIds(name);
    if (!toImportScratch::validId(sourceId) || ids.isEmpty())
    {
        error = QStringLiteral("There is no source %1").arg(sourceId);
        return out;
    }
    QStringList list { QStringLiteral("_row") };
    for (const QString &id : ids)
        list << id << QLatin1Char('k') + id.mid(1);
    auto query = scratch.prepare(QStringLiteral("SELECT %1 FROM %2 ORDER BY _row LIMIT %3").arg(list.join(QLatin1Char(',')), name).arg(qBound(1, rows, 200)));
    if (!query)
    {
        error = scratch.error();
        return out;
    }
    QJsonArray shown;
    while (query->step())
    {
        QJsonArray cells;
        int filled = 0;
        QString kinds;
        for (qsizetype c = 0; c < ids.size(); ++c)
        {
            const int at = int(1 + 2 * c);
            if (query->isNull(at))
            {
                cells << QJsonValue();
                kinds += QLatin1Char('.');
                continue;
            }
            ++filled;
            kinds += query->text(at + 1);
            const QString text = query->text(at).left(60);
            cells << (options.values ? visible(text) : toImportSteps::shapeOf(text));
        }
        shown << QJsonObject { { "row", query->integer(0) }, { "filled", filled }, { "kinds", kinds }, { options.values ? "cells" : "cell_shapes", cells } };
    }
    out["source"] = sourceId;
    out["columns"] = ids.size();
    out["rows_of_the_sheet"] = scratch.rowCount(name);
    out["first_rows"] = shown;
    out["kinds"] = QStringLiteral("one letter a cell: t text, n number, d date, m date and time, i time, b boolean, e error, . empty");
    return out;
}
}
