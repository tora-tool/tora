// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Read workbook XML parts from the ZIP archive (ECMA-376).
//
// Follow package relationships from _rels/.rels to the workbook and its parts.
// The workbook defines sheet order, visibility and the date epoch. Styles
// distinguish date serials from ordinary numbers.
// Stream one row per next() and keep a bounded table of shared strings for
// indexed lookups.
//
// Reject DOCTYPE declarations and out-of-range rows or columns. The ZIP reader
// limits decompressed part sizes.
//
// Elements are known by their local names, so a workbook saved as "Strict
// Open XML" (other namespaces) reads the same.

#include "core/toxlsxreader.h"

#include "core/tozipreader.h"

#include <QtCore/QDir>
#include <QtCore/QHash>
#include <QtCore/QXmlStreamReader>

#include <algorithm>
#include <cmath>

namespace
{
const int MaxColumns = 16384;      // XFD
const qint64 MaxRows = 1048576;
const int MaxStyles = 1000000;
const qint64 DefaultStringLimit = 256LL * 1024 * 1024;
// Inflated bytes: the small parts, the shared strings, a sheet
const quint64 SmallPart = 256ULL * 1024 * 1024;
const quint64 StringsPart = 8ULL * 1024 * 1024 * 1024;
const quint64 SheetPart = 64ULL * 1024 * 1024 * 1024;
// Array formulas whose ranges are open at one row
const qsizetype MaxRanges = 4096;

struct Relation
{
    QString type;
    QString target;
    bool external = false;
};

// The next token; a DOCTYPE ends the reading
QXmlStreamReader::TokenType step(QXmlStreamReader &xml)
{
    const QXmlStreamReader::TokenType token = xml.readNext();
    if (token == QXmlStreamReader::DTD)
        xml.raiseError(QStringLiteral("DOCTYPE"));
    return token;
}

// An attribute by its local name, whatever its namespace (r:id)
QString attribute(const QXmlStreamAttributes &attributes, QLatin1String name, bool qualified)
{
    for (const QXmlStreamAttribute &each : attributes)
        if (each.name() == name && (!qualified || !each.namespaceUri().isEmpty()))
            return each.value().toString();
    return QString();
}

// Excel writes a character XML cannot hold as _xHHHH_, and an underscore
// before such a group as _x005F_
QString unescaped(const QString &text)
{
    qsizetype at = text.indexOf(QLatin1String("_x"));
    if (at < 0)
        return text;
    QString out;
    out.reserve(text.size());
    qsizetype from = 0;
    auto hex = [](QChar c) { return (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || (c.toLower() >= QLatin1Char('a') && c.toLower() <= QLatin1Char('f')); };
    while (at >= 0)
    {
        if (at + 7 <= text.size() && text.at(at + 6) == QLatin1Char('_') && hex(text.at(at + 2)) && hex(text.at(at + 3)) && hex(text.at(at + 4))
            && hex(text.at(at + 5)))
        {
            out += QStringView(text).mid(from, at - from);
            out += QChar(text.mid(at + 2, 4).toUShort(nullptr, 16));
            from = at + 7;
            at = text.indexOf(QLatin1String("_x"), from);
        }
        else
            at = text.indexOf(QLatin1String("_x"), at + 2);
    }
    out += QStringView(text).mid(from);
    return out;
}

// The text of a string item, <si> or <is>, the reader standing on its start:
// the runs joined, the phonetic ones (how a name is read aloud) left out
QString stringItem(QXmlStreamReader &xml)
{
    QString text;
    int depth = 1;
    while (depth > 0 && !xml.atEnd())
    {
        const QXmlStreamReader::TokenType token = step(xml);
        if (token == QXmlStreamReader::StartElement)
        {
            if (xml.name() == QLatin1String("t"))
                text += xml.readElementText(QXmlStreamReader::IncludeChildElements);
            else if (xml.name() == QLatin1String("r"))
                ++depth;
            else
                xml.skipCurrentElement();  // rPh, rPr, phoneticPr
        }
        else if (token == QXmlStreamReader::EndElement)
            --depth;
    }
    return unescaped(text);
}

QString folderOf(const QString &part)
{
    const qsizetype slash = part.lastIndexOf(QLatin1Char('/'));
    return slash < 0 ? QString() : part.left(slash);
}

// A relationship's target as the name of a part
QString resolved(const QString &folder, const QString &target)
{
    if (target.startsWith(QLatin1Char('/')))
        return target.mid(1);
    return QDir::cleanPath(folder.isEmpty() ? target : folder + QLatin1Char('/') + target);
}

QString relationsOf(const QString &part)
{
    const qsizetype slash = part.lastIndexOf(QLatin1Char('/'));
    return part.left(slash + 1) + QLatin1String("_rels/") + part.mid(slash + 1) + QLatin1String(".rels");
}
}

struct toXlsxReader::Private
{
    struct SheetPlace
    {
        Sheet sheet;
        QString part;
    };

    toZipReader zip;
    QList<SheetPlace> sheets;
    QStringList strings;
    QList<quint8> styles;  // FormatKind of each cell style
    bool date1904 = false;
    // The workbook asks for every formula to be calculated when it is opened
    // (calcPr fullCalcOnLoad): the program that wrote it calculated none, and
    // the results in the file are whatever it put there, a 0 as a rule.
    bool resultsNotCalculated = false;
    // The workbook says that its last calculation was not completed (calcPr
    // calcCompleted): results in it may be of an earlier state of the cells.
    bool calcNotCompleted = false;
    // The user took the results the workbook does not confirm
    bool takeUnconfirmed = false;
    toImportUnconfirmed doubted;
    // The program that wrote the workbook, as the workbook names it, and
    // whether it is one that calculates its formulas: only of such a one
    // is a formula's stored result taken for the result.
    QString writer;
    bool writerCalculates = false;
    qint64 stringLimit = DefaultStringLimit;
    QString error;

    // The sheet being read
    std::unique_ptr<toZipPart> part;
    std::unique_ptr<QXmlStreamReader> xml;
    QString partName;
    qint64 lastRow = 0;
    // The ranges of the array formulas met in that sheet which reach below
    // the row being read. Only the first cell of a range holds the formula;
    // the others hold what it gave, and count as results of a formula too.
    struct Range
    {
        qint64 lastRow = 0;
        int firstColumn = 0, lastColumn = 0;
    };
    QList<Range> ranges;
    bool rangesLost = false;    // more of them than are kept: every later cell counts as a result

    // "C4:D9", as the first cell of an array formula names its range
    void noteRange(QStringView reference)
    {
        const qsizetype colon = reference.indexOf(QLatin1Char(':'));
        if (colon < 0)
            return;     // one cell: the one that holds the formula
        const auto corner = [](QStringView text, qint64 &line, int &at)
        {
            QString letters, digits;
            for (QChar each : text)
                if (each == QLatin1Char('$'))
                    continue;
                else if (each.isDigit())
                    digits += each;
                else if (digits.isEmpty())
                    letters += each;
                else
                    return false;
            bool ok = false;
            line = digits.toLongLong(&ok);
            at = toXlsxReader::columnOf(letters);
            return ok && at >= 0;
        };
        qint64 firstRow = 0, lastOf = 0;
        int firstColumn = 0, lastColumn = 0;
        // a range that cannot be read, or too many of them: nothing below is taken for a plain value
        if (!corner(reference.left(colon), firstRow, firstColumn) || !corner(reference.mid(colon + 1), lastOf, lastColumn) || ranges.size() >= MaxRanges)
        {
            rangesLost = true;
            return;
        }
        ranges.append({ qMax(firstRow, lastOf), qMin(firstColumn, lastColumn), qMax(firstColumn, lastColumn) });
    }

    bool inRange(qint64 row, int column) const
    {
        if (rangesLost)
            return true;
        for (const Range &each : ranges)
            if (row <= each.lastRow && column >= each.firstColumn && column <= each.lastColumn)
                return true;
        return false;
    }

    // Why the workbook does not confirm the results of its formulas, in one sentence; nothing when it does
    QString whyNotConfirmed() const
    {
        if (resultsNotCalculated)
            return toXlsxReader::tr("The workbook says that its formulas were not calculated yet: the results in the file may be placeholders.");
        if (calcNotCompleted)
            return toXlsxReader::tr("The workbook says that its last calculation was not completed: the results in the file may be old ones.");
        if (writerCalculates)
            return QString();
        // the name comes from the file: letters, digits and a few signs of it
        QString name;
        for (QChar each : writer.left(60))
            if (each.isLetterOrNumber() || QStringLiteral(" ./_-").contains(each))
                name += each;
        name = name.trimmed();
        return name.isEmpty() ? toXlsxReader::tr("The workbook does not name the program that wrote it: that its formulas were calculated cannot be confirmed.")
                              : toXlsxReader::tr("The workbook was written by %1, which is not known to calculate formulas: "
                                                 "that they were calculated cannot be confirmed.").arg(name);
    }

    // What the cell of a formula's result says when the result is not taken
    toImportValue notConfirmed(bool hasFormula) const
    {
        const QString cell = hasFormula ? toXlsxReader::tr("The cell holds a formula.") : toXlsxReader::tr("The cell holds a result of an array formula.");
        return toImportValue::ofError(toXlsxReader::tr("%1 %2 Such a result is not taken as it stands. "
                                                       "Open the workbook in Microsoft Excel or LibreOffice and save it, and the results are in it.")
                                      .arg(cell, whyNotConfirmed()));
    }

    // The value as it would be loaded, for the user to look at
    static QString shown(const toImportValue &value)
    {
        switch (value.kind)
        {
            case toImportValue::Text:
                return QLatin1Char('"') + (value.text.size() > 40 ? value.text.left(40) + QStringLiteral("...") : value.text) + QLatin1Char('"');
            case toImportValue::Number:
                return value.text;
            case toImportValue::Boolean:
                return value.truth ? QStringLiteral("TRUE") : QStringLiteral("FALSE");
            case toImportValue::Date:
                return value.date.toString(Qt::ISODate);
            case toImportValue::Time:
                return value.time.toString(Qt::ISODateWithMs);
            case toImportValue::DateTime:
                return value.date.toString(Qt::ISODate) + QLatin1Char(' ') + value.time.toString(Qt::ISODateWithMs);
            default:
                return value.text;
        }
    }

    void noteDoubted(int column, qint64 row, const toImportValue &value)
    {
        qint64 &count = doubted.counts[column];
        if (++count <= 5)
            doubted.first.append({ column, row, shown(value) });
    }

    bool fail(const QString &why)
    {
        error = why;
        xml.reset();
        part.reset();
        return false;
    }

    // Why the reading of a part stopped
    QString problemOf(const QString &name, const QXmlStreamReader &reader, const toZipPart *from) const
    {
        if (from && from->failed())
            return from->errorString();
        if (reader.errorString() == QLatin1String("DOCTYPE"))
            return toXlsxReader::tr("The workbook is refused: %1 carries a document type declaration, which a workbook never does.").arg(name);
        return toXlsxReader::tr("The workbook is damaged: %1, line %2: %3").arg(name).arg(reader.lineNumber()).arg(reader.errorString());
    }

    // Reads a part whole with the function given; false with error set
    template <class Function> bool read(const QString &name, quint64 limit, Function function)
    {
        const toZipReader::Entry *entry = zip.find(name);
        if (!entry)
            return fail(toXlsxReader::tr("This is not a workbook, or it is damaged: it has no %1.").arg(name));
        QString problem;
        std::unique_ptr<toZipPart> from = zip.part(*entry, limit, &problem);
        if (!from)
            return fail(problem);
        QXmlStreamReader reader(from.get());
        function(reader);
        if (!error.isEmpty())
            return false;
        if (reader.hasError() || from->failed())
            return fail(problemOf(name, reader, from.get()));
        return true;
    }

    bool relations(const QString &name, QHash<QString, Relation> &into)
    {
        return read(name, SmallPart, [&](QXmlStreamReader &xml) {
            while (!xml.atEnd())
                if (step(xml) == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Relationship"))
                {
                    const QXmlStreamAttributes attributes = xml.attributes();
                    Relation relation;
                    relation.type = attributes.value(QLatin1String("Type")).toString();
                    relation.target = attributes.value(QLatin1String("Target")).toString();
                    relation.external = attributes.value(QLatin1String("TargetMode")) == QLatin1String("External");
                    into.insert(attributes.value(QLatin1String("Id")).toString(), relation);
                }
        });
    }

    bool load();
    bool loadStyles(const QString &name);
    bool loadStrings(const QString &name);
    bool row(toImportRow &row);
    toImportValue value(const QString &type, const QString &style, bool hasValue, const QString &stored, bool hasInline, const QString &inlined) const;
};

bool toXlsxReader::Private::load()
{
    // The workbook, through the package's relationships
    QHash<QString, Relation> package;
    if (!zip.find(QStringLiteral("_rels/.rels")))
        return fail(toXlsxReader::tr("This is a zip file, but not an Excel workbook."));
    if (!relations(QStringLiteral("_rels/.rels"), package))
        return false;
    QString workbook;
    for (const Relation &relation : std::as_const(package))
        if (relation.type.endsWith(QLatin1String("/officeDocument")) && !relation.external)
            workbook = resolved(QString(), relation.target);
    // Who wrote it. A workbook without this part, or with one that cannot
    // be read, names nobody.
    for (const Relation &relation : std::as_const(package))
        if (relation.type.endsWith(QLatin1String("/extended-properties")) && !relation.external)
        {
            const QString properties = resolved(QString(), relation.target);
            QString named;
            if (zip.find(properties) && read(properties, SmallPart, [&](QXmlStreamReader &xml) {
                    while (!xml.atEnd())
                        if (step(xml) == QXmlStreamReader::StartElement && xml.name() == QLatin1String("Application"))
                            named = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
                }))
                writer = named;
            error.clear();
        }
    // As these programs name themselves. Libraries that calculate nothing
    // take the first name as well, which is why the mark in the workbook
    // (resultsNotCalculated) counts beside it.
    writerCalculates = writer == QLatin1String("Microsoft Excel") || writer == QLatin1String("Microsoft Macintosh Excel")
                       || writer.startsWith(QLatin1String("LibreOffice/"));
    if (workbook.isEmpty())
        return fail(toXlsxReader::tr("This is a zip file, but not an Excel workbook."));
    if (workbook.endsWith(QLatin1String(".bin"), Qt::CaseInsensitive))
        return fail(toXlsxReader::tr("This is a binary workbook (.xlsb), which is not read: save it as .xlsx."));

    QHash<QString, Relation> related;
    if (!relations(relationsOf(workbook), related))
        return false;
    const QString folder = folderOf(workbook);

    struct Listed
    {
        QString name, id, state;
    };
    QList<Listed> listed;
    if (!read(workbook, SmallPart, [&](QXmlStreamReader &xml) {
            while (!xml.atEnd())
            {
                if (step(xml) != QXmlStreamReader::StartElement)
                    continue;
                const QXmlStreamAttributes attributes = xml.attributes();
                if (xml.name() == QLatin1String("sheet"))
                    listed.append({ attributes.value(QLatin1String("name")).toString(), attribute(attributes, QLatin1String("id"), true),
                                    attributes.value(QLatin1String("state")).toString() });
                else if (xml.name() == QLatin1String("workbookPr"))
                {
                    const QStringView from1904 = attributes.value(QLatin1String("date1904"));
                    date1904 = from1904 == QLatin1String("1") || from1904 == QLatin1String("true");
                }
                else if (xml.name() == QLatin1String("calcPr"))
                {
                    const QStringView onLoad = attributes.value(QLatin1String("fullCalcOnLoad"));
                    resultsNotCalculated = onLoad == QLatin1String("1") || onLoad == QLatin1String("true");
                    const QStringView completed = attributes.value(QLatin1String("calcCompleted"));
                    calcNotCompleted = completed == QLatin1String("0") || completed == QLatin1String("false");
                }
            }
        }))
        return false;

    for (const Listed &each : std::as_const(listed))
    {
        const auto relation = related.constFind(each.id);
        // Chart sheets and macro sheets hold no rows
        if (relation == related.constEnd() || relation->external || !relation->type.endsWith(QLatin1String("/worksheet")))
            continue;
        SheetPlace place;
        place.sheet.name = each.name;
        place.sheet.hidden = !each.state.isEmpty() && each.state != QLatin1String("visible");
        place.part = resolved(folder, relation->target);
        sheets.append(place);
    }
    if (sheets.isEmpty())
        return fail(toXlsxReader::tr("The workbook has no sheet of cells."));

    for (const Relation &relation : std::as_const(related))
    {
        if (relation.external)
            continue;
        if (relation.type.endsWith(QLatin1String("/styles")) && !loadStyles(resolved(folder, relation.target)))
            return false;
        if (relation.type.endsWith(QLatin1String("/sharedStrings")) && !loadStrings(resolved(folder, relation.target)))
            return false;
    }
    return true;
}

bool toXlsxReader::Private::loadStyles(const QString &name)
{
    QHash<int, QString> custom;
    QList<int> formats;
    const bool ok = read(name, SmallPart, [&](QXmlStreamReader &xml) {
        QStringList path;
        while (!xml.atEnd())
        {
            const QXmlStreamReader::TokenType token = step(xml);
            if (token == QXmlStreamReader::StartElement)
            {
                path.append(xml.name().toString());
                // Only the workbook's own lists: differential styles have such elements too
                if (path.size() == 3 && path.at(1) == QLatin1String("numFmts") && path.at(2) == QLatin1String("numFmt"))
                    custom.insert(xml.attributes().value(QLatin1String("numFmtId")).toInt(), xml.attributes().value(QLatin1String("formatCode")).toString());
                else if (path.size() == 3 && path.at(1) == QLatin1String("cellXfs") && path.at(2) == QLatin1String("xf"))
                {
                    if (formats.size() >= MaxStyles)
                    {
                        error = toXlsxReader::tr("The workbook has over %L1 cell styles: refused.").arg(MaxStyles);
                        return;
                    }
                    formats.append(xml.attributes().value(QLatin1String("numFmtId")).toInt());
                }
            }
            else if (token == QXmlStreamReader::EndElement && !path.isEmpty())
                path.removeLast();
        }
    });
    if (!ok)
        return fail(error);
    styles.clear();
    styles.reserve(formats.size());
    QHash<int, int> known;
    for (int id : std::as_const(formats))
    {
        auto kind = known.constFind(id);
        if (kind == known.constEnd())
            kind = known.insert(id, custom.contains(id) ? toXlsxReader::formatKind(custom.value(id)) : toXlsxReader::builtinKind(id));
        styles.append(quint8(*kind));
    }
    return true;
}

bool toXlsxReader::Private::loadStrings(const QString &name)
{
    qint64 held = 0;
    const bool ok = read(name, StringsPart, [&](QXmlStreamReader &xml) {
        while (!xml.atEnd())
            if (step(xml) == QXmlStreamReader::StartElement && xml.name() == QLatin1String("si"))
            {
                const QString text = stringItem(xml);
                held += text.size();
                if (held > stringLimit)
                {
                    error = toXlsxReader::tr("The texts of this workbook come to over %L1 characters, more than is read into memory at once. "
                                             "Save the sheet as CSV and import that: a CSV file is read without holding it.")
                                .arg(stringLimit);
                    return;
                }
                strings.append(text);
            }
    });
    return ok || fail(error);
}

toXlsxReader::toXlsxReader()
    : d(std::make_unique<Private>())
{
}

toXlsxReader::~toXlsxReader() = default;

void toXlsxReader::setStringLimit(qint64 characters)
{
    d->stringLimit = characters;
}

void toXlsxReader::setTakeUnconfirmed(bool take)
{
    d->takeUnconfirmed = take;
}

toImportUnconfirmed toXlsxReader::unconfirmed() const
{
    return d->doubted;
}

bool toXlsxReader::open(const QString &file)
{
    d->error.clear();
    if (!d->zip.open(file))
        return d->fail(d->zip.error());
    return d->load();
}

bool toXlsxReader::open(QIODevice *device)
{
    d->error.clear();
    if (!d->zip.open(device))
        return d->fail(d->zip.error());
    return d->load();
}

QList<toImportReader::Sheet> toXlsxReader::sheets() const
{
    QList<Sheet> list;
    for (const Private::SheetPlace &place : std::as_const(d->sheets))
        list.append(place.sheet);
    return list;
}

QString toXlsxReader::error() const
{
    return d->error;
}

bool toXlsxReader::date1904() const
{
    return d->date1904;
}

bool toXlsxReader::select(int sheet)
{
    d->xml.reset();
    d->part.reset();
    d->error.clear();
    if (sheet < 0 || sheet >= d->sheets.size())
        return d->fail(tr("The workbook has no sheet %1.").arg(sheet + 1));
    d->partName = d->sheets.at(sheet).part;
    const toZipReader::Entry *entry = d->zip.find(d->partName);
    if (!entry)
        return d->fail(tr("The workbook is damaged: it has no %1.").arg(d->partName));
    QString problem;
    d->part = d->zip.part(*entry, SheetPart, &problem);
    if (!d->part)
        return d->fail(problem);
    d->xml = std::make_unique<QXmlStreamReader>(d->part.get());
    d->lastRow = 0;
    d->ranges.clear();
    d->rangesLost = false;
    d->doubted = toImportUnconfirmed();
    d->doubted.why = d->whyNotConfirmed();
    return true;
}

bool toXlsxReader::next(toImportRow &row)
{
    if (!d->xml)
        return false;
    QXmlStreamReader &xml = *d->xml;
    while (!xml.atEnd())
    {
        if (step(xml) != QXmlStreamReader::StartElement || xml.name() != QLatin1String("row"))
            continue;
        if (!d->row(row))
        {
            if (d->error.isEmpty())
                break;  // the XML ended in the row
            return false;
        }
        return true;
    }
    // Read to its end, so a part cut short or damaged is seen and said
    if (xml.hasError() || d->part->failed())
        return d->fail(d->problemOf(d->partName, xml, d->part.get()));
    d->xml.reset();
    d->part.reset();
    return false;
}

// One <row>, the reader standing on its start. false with no error set: the XML failed.
bool toXlsxReader::Private::row(toImportRow &row)
{
    QXmlStreamReader &reader = *xml;
    row.values.clear();
    row.problem.clear();
    // The number is optional: a row without one follows the row before it
    const QStringView given = reader.attributes().value(QLatin1String("r"));
    bool ok = true;
    const qint64 number = given.isEmpty() ? lastRow + 1 : given.toLongLong(&ok);
    if (!ok || number <= lastRow || number > MaxRows)
        return fail(toXlsxReader::tr("The workbook is damaged: %1 has row \"%2\" after row %3.").arg(partName, given.toString()).arg(lastRow));
    lastRow = number;
    row.number = number;
    ranges.removeIf([number](const Range &each) { return each.lastRow < number; });

    int nextColumn = 0;
    while (!reader.atEnd())
    {
        const QXmlStreamReader::TokenType token = step(reader);
        if (token == QXmlStreamReader::EndElement)
            return true;  // of the row: every element inside is read to its own end below
        if (token != QXmlStreamReader::StartElement)
            continue;
        if (reader.name() != QLatin1String("c"))
        {
            reader.skipCurrentElement();
            continue;
        }
        const QXmlStreamAttributes attributes = reader.attributes();
        const QStringView reference = attributes.value(QLatin1String("r"));
        // Optional as well: a cell without one is the next to the right
        const int column = reference.isEmpty() ? nextColumn : toXlsxReader::columnOf(reference);
        if (column < 0 || column >= MaxColumns || column < nextColumn)
            return fail(toXlsxReader::tr("The workbook is damaged: %1, row %2 has cell \"%3\" out of place.").arg(partName).arg(number).arg(reference.toString()));
        nextColumn = column + 1;
        const QString type = attributes.value(QLatin1String("t")).toString();
        const QString style = attributes.value(QLatin1String("s")).toString();

        bool hasValue = false, hasInline = false, hasFormula = false;
        QString stored, inlined;
        while (!reader.atEnd())
        {
            const QXmlStreamReader::TokenType inner = step(reader);
            if (inner == QXmlStreamReader::EndElement)
                break;  // of the cell
            if (inner != QXmlStreamReader::StartElement)
                continue;
            if (reader.name() == QLatin1String("v"))
            {
                stored = reader.readElementText(QXmlStreamReader::IncludeChildElements);
                hasValue = true;
            }
            else if (reader.name() == QLatin1String("is"))
            {
                inlined = stringItem(reader);
                hasInline = true;
            }
            else
            {
                if (reader.name() == QLatin1String("f"))
                {
                    hasFormula = true;
                    // an array formula or a data table fills a range with its results
                    const QStringView kind = reader.attributes().value(QLatin1String("t"));
                    if (kind == QLatin1String("array") || kind == QLatin1String("dataTable"))
                        noteRange(reader.attributes().value(QLatin1String("ref")));
                }
                reader.skipCurrentElement();  // the formula: its value is what Excel stored
            }
        }
        // a result of a formula: the cell's own, or of an array formula whose range the cell is in
        const bool aResult = hasFormula || inRange(number, column);
        // A program that writes workbooks may leave the result out. The cell is not empty then: its value is not in the file.
        const bool noResult = hasFormula && type != QLatin1String("inlineStr") && (!hasValue || (stored.isEmpty() && type != QLatin1String("str")));
        toImportValue cell = noResult ? toImportValue::ofError(toXlsxReader::tr("The cell holds a formula and the workbook does not hold its result. "
                                                                              "Open the workbook in a spreadsheet program and save it."))
                             : value(type, style, hasValue, stored, hasInline, inlined);
        // A result the workbook does not confirm is the user's to take: they are shown the first ones
        if (aResult && !noResult && (resultsNotCalculated || calcNotCompleted || !writerCalculates) && cell.kind != toImportValue::Empty
                && cell.kind != toImportValue::Error)
        {
            noteDoubted(column, number, cell);
            if (!takeUnconfirmed)
                cell = notConfirmed(hasFormula);
        }
        if (cell.kind == toImportValue::Empty)
            continue;  // a cell with only a style
        while (row.values.size() < column)
            row.values.append(toImportValue());
        row.values.append(cell);
    }
    return false;
}

toImportValue toXlsxReader::Private::value(const QString &type, const QString &style, bool hasValue, const QString &stored, bool hasInline,
                                           const QString &inlined) const
{
    if (type == QLatin1String("inlineStr"))
        return hasInline ? toImportValue::ofText(inlined) : toImportValue();
    if (!hasValue)
        return toImportValue();
    if (type == QLatin1String("s"))
    {
        bool ok = false;
        const qlonglong index = stored.trimmed().toLongLong(&ok);
        if (!ok || index < 0 || index >= strings.size())
            return toImportValue::ofError(toXlsxReader::tr("The workbook is damaged here: the cell names text %1, and there are %L2.").arg(stored).arg(strings.size()));
        return toImportValue::ofText(strings.at(index));
    }
    if (type == QLatin1String("str"))
        return toImportValue::ofText(unescaped(stored));  // the text a formula gave
    if (type == QLatin1String("e"))
        return toImportValue::ofError(stored);
    if (type == QLatin1String("b"))
    {
        toImportValue cell;
        cell.kind = toImportValue::Boolean;
        cell.truth = stored.trimmed() == QLatin1String("1") || stored.trimmed().compare(QLatin1String("true"), Qt::CaseInsensitive) == 0;
        return cell;
    }
    if (type == QLatin1String("d"))
    {
        // A date written out (ISO 8601): rare, but in the standard
        const QString text = stored.trimmed();
        toImportValue cell;
        const QDateTime both = QDateTime::fromString(text, Qt::ISODateWithMs);
        const QDate day = QDate::fromString(text, Qt::ISODate);
        const QTime clock = QTime::fromString(text, Qt::ISODateWithMs);
        if (day.isValid() && !text.contains(QLatin1Char('T')))
        {
            cell.kind = toImportValue::Date;
            cell.date = day;
        }
        else if (both.isValid() && both.timeSpec() != Qt::LocalTime)
            // read as its clock time alone it would be another moment, and a value has no place for the offset
            return toImportValue::ofError(toXlsxReader::tr("\"%1\" is a time with a zone offset, which cannot be kept.").arg(text));
        else if (both.isValid())
        {
            cell.kind = toImportValue::DateTime;
            cell.date = both.date();
            cell.time = both.time();
        }
        else if (clock.isValid())
        {
            cell.kind = toImportValue::Time;
            cell.time = clock;
        }
        else
            return toImportValue::ofError(toXlsxReader::tr("\"%1\" is not a date.").arg(text));
        return cell;
    }

    // A number, which is a date when its style says so
    const QString number = stored.trimmed();
    if (number.isEmpty())
        return toImportValue();
    bool ok = false;
    const int styleIndex = style.isEmpty() ? -1 : style.toInt(&ok);
    const int kind = ok && styleIndex >= 0 && styleIndex < styles.size() ? styles.at(styleIndex) : int(toXlsxReader::NoDate);
    if (kind != toXlsxReader::NoDate)
        return toXlsxReader::fromSerial(number, kind, date1904);
    const double parsed = number.toDouble(&ok);
    if (!ok || !std::isfinite(parsed))
        return toImportValue::ofError(toXlsxReader::tr("\"%1\" is not a number.").arg(number));
    toImportValue cell;
    cell.kind = toImportValue::Number;
    cell.text = number;
    return cell;
}

int toXlsxReader::columnOf(QStringView reference)
{
    int column = 0, letters = 0;
    for (QChar each : reference)
    {
        const char16_t c = each.toUpper().unicode();
        if (c < u'A' || c > u'Z')
            break;
        column = column * 26 + (c - u'A' + 1);
        if (++letters > 3)
            return -1;
    }
    return letters == 0 || column > MaxColumns ? -1 : column - 1;
}

int toXlsxReader::builtinKind(int id)
{
    // ECMA-376 part 1, 18.8.30, and the ids Excel keeps for East Asian dates
    if ((id >= 14 && id <= 17) || (id >= 27 && id <= 31) || id == 36 || (id >= 50 && id <= 58))
        return HasDate;
    if ((id >= 18 && id <= 21) || (id >= 32 && id <= 35) || id == 45 || id == 47)
        return HasTime;
    if (id == 22)
        return HasDate | HasTime;
    return NoDate;  // 46 is [h]:mm:ss, time passed and not a time of day
}

int toXlsxReader::formatKind(const QString &code)
{
    // The letters of the format outside quotes, escapes and brackets, runs
    // of one letter as one: y, d, h, s say what they are; m is minutes
    // beside hours or seconds, and months otherwise
    QString letters;
    bool clock = false;  // AM/PM
    for (qsizetype at = 0; at < code.size(); ++at)
    {
        const QChar c = code.at(at);
        if (c == QLatin1Char('"'))
        {
            const qsizetype close = code.indexOf(QLatin1Char('"'), at + 1);
            at = close < 0 ? code.size() : close;
        }
        else if (c == QLatin1Char('\\') || c == QLatin1Char('_') || c == QLatin1Char('*'))
            ++at;  // the next character is literal, or a width, or a filler
        else if (c == QLatin1Char('['))
        {
            const qsizetype close = code.indexOf(QLatin1Char(']'), at + 1);
            const QString inner = code.mid(at + 1, close < 0 ? -1 : close - at - 1).toLower();
            // [h], [mm], [ss]: time passed, which may run past a day. A number, not a time of day.
            if (!inner.isEmpty() && std::all_of(inner.begin(), inner.end(), [](QChar each) { return each == QLatin1Char('h') || each == QLatin1Char('m') || each == QLatin1Char('s'); }))
                return NoDate;
            at = close < 0 ? code.size() : close;  // a color, a locale, a condition
        }
        else
        {
            const QChar letter = c.toLower();
            if (letter == QLatin1Char('g') && QStringView(code).mid(at, 7).compare(QLatin1String("general"), Qt::CaseInsensitive) == 0)
                at += 6;
            else if (letter == QLatin1Char('a') && QStringView(code).mid(at, 5).compare(QLatin1String("am/pm"), Qt::CaseInsensitive) == 0)
            {
                clock = true;
                at += 4;
            }
            else if (letter == QLatin1Char('a') && QStringView(code).mid(at, 3).compare(QLatin1String("a/p"), Qt::CaseInsensitive) == 0)
            {
                clock = true;
                at += 2;
            }
            else if (letter == QLatin1Char('e') && at + 1 < code.size() && (code.at(at + 1) == QLatin1Char('+') || code.at(at + 1) == QLatin1Char('-')))
                ++at;  // 0.00E+00
            else if (QStringLiteral("ydhsmeg").contains(letter) && (letters.isEmpty() || letters.back() != letter))
                letters += letter;  // e and g: the year and the era of some calendars
        }
    }
    int kind = clock ? int(HasTime) : int(NoDate);
    for (qsizetype at = 0; at < letters.size(); ++at)
    {
        const QChar letter = letters.at(at);
        if (letter == QLatin1Char('h') || letter == QLatin1Char('s'))
            kind |= HasTime;
        else if (letter == QLatin1Char('m'))
        {
            const bool minutes = (at > 0 && letters.at(at - 1) == QLatin1Char('h')) || (at + 1 < letters.size() && letters.at(at + 1) == QLatin1Char('s'));
            kind |= minutes ? HasTime : HasDate;
        }
        else
            kind |= HasDate;
    }
    return kind;
}

toImportValue toXlsxReader::fromSerial(const QString &stored, int kind, bool date1904)
{
    // Days since the start of the calendar, the time of day as the fraction
    bool ok = false;
    const double serial = stored.toDouble(&ok);
    if (!ok || !std::isfinite(serial))
        return toImportValue::ofError(tr("\"%1\" is not a number.").arg(stored));
    if (serial < 0 || serial >= 2958466)  // past the year 9999
        return toImportValue::ofError(tr("%1 is outside the dates a sheet can hold.").arg(stored));
    double whole = std::floor(serial);
    qint64 milliseconds = std::llround((serial - whole) * 86400000.0);
    if (milliseconds >= 86400000)
    {
        // Within half a millisecond of midnight: the next day, but for a
        // time of day, which has no next day and stays the last moment of its own
        if (whole == 0 && !(kind & HasDate))
            milliseconds = 86400000 - 1;
        else
        {
            whole += 1;
            milliseconds = 0;
        }
    }
    const qint64 days = qint64(whole);
    const QTime time = QTime::fromMSecsSinceStartOfDay(int(milliseconds));

    toImportValue cell;
    if (days == 0 && !date1904)
    {
        // Day 0 is no day: such a number is a time of day, whatever the format shows around it
        if (milliseconds == 0 && (kind & HasDate))
            return toImportValue::ofError(tr("0 is not a date."));
        cell.kind = toImportValue::Time;
        cell.time = time;
        return cell;
    }
    if (days == 0 && !(kind & HasDate))
    {
        cell.kind = toImportValue::Time;
        cell.time = time;
        return cell;
    }
    if (date1904)
        cell.date = QDate(1904, 1, 1).addDays(days);
    else if (days == 60)
        // Excel counts a 29 February 1900, as Lotus 1-2-3 did; there was none
        return toImportValue::ofError(tr("29 February 1900: a day Excel counts, which did not exist."));
    else
        cell.date = QDate(1899, 12, days < 60 ? 31 : 30).addDays(days);
    if (cell.date.year() > 9999)  // by the 1904 calendar's later start, or by a last moment that rounds up
        return toImportValue::ofError(tr("%1 is outside the dates a sheet can hold.").arg(stored));
    if (milliseconds == 0 && (kind & HasDate))
        cell.kind = toImportValue::Date;
    else
    {
        // A date with a time keeps it, also where the format shows only the day
        cell.kind = toImportValue::DateTime;
        cell.time = time;
    }
    return cell;
}
