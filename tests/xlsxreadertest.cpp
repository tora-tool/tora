// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Test valid and malformed workbook parts alongside LibreOffice and
// export-library fixtures.
#include "core/toxlsxreader.h"

#include "zipmaker.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QMap>
#include <QtCore/QTemporaryDir>

#ifdef TORA_HAVE_XLSXWRITER
#include <xlsxwriter.h>
#endif

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what, const QString &got = QString())
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        if (!got.isEmpty())
            std::cout << "  got: " << got.toStdString() << "\n";
        ++failures;
    }
}

const char *Main = "http://schemas.openxmlformats.org/spreadsheetml/2006/main";
const char *Rel = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";

// The parts of a small workbook, each to be changed by a test
QMap<QByteArray, QByteArray> book()
{
    QMap<QByteArray, QByteArray> parts;
    parts["[Content_Types].xml"] = "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"/>";
    parts["_rels/.rels"] = QByteArray("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                                      "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
                                      "<Relationship Id=\"rId1\" Type=\"")
                           + Rel + "/officeDocument\" Target=\"xl/workbook.xml\"/><Relationship Id=\"rId2\" Type=\"" + Rel
                           + "/extended-properties\" Target=\"docProps/app.xml\"/></Relationships>";
    // written by a program that calculates its formulas, as that program names itself
    parts["docProps/app.xml"] = "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">"
                                "<Application>Microsoft Excel</Application><AppVersion>16.0300</AppVersion></Properties>";
    parts["xl/workbook.xml"] = QByteArray("<workbook xmlns=\"") + Main + "\" xmlns:r=\"" + Rel
                               + "\"><workbookPr/><sheets>"
                                 "<sheet name=\"Accounts\" sheetId=\"1\" r:id=\"rId1\"/>"
                                 "<sheet name=\"Hidden &amp; more\" sheetId=\"2\" state=\"hidden\" r:id=\"rId2\"/>"
                                 "<sheet name=\"Chart\" sheetId=\"3\" r:id=\"rId5\"/>"
                                 "</sheets></workbook>";
    // Names no reader could guess: the sheets, styles and strings are where the relationships say
    parts["xl/_rels/workbook.xml.rels"] = QByteArray("<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">"
                                                     "<Relationship Id=\"rId1\" Type=\"")
                                          + Rel + "/worksheet\" Target=\"worksheets/data.xml\"/><Relationship Id=\"rId2\" Type=\"" + Rel
                                          + "/worksheet\" Target=\"/xl/elsewhere/second.xml\"/><Relationship Id=\"rId3\" Type=\"" + Rel
                                          + "/styles\" Target=\"look.xml\"/><Relationship Id=\"rId4\" Type=\"" + Rel
                                          + "/sharedStrings\" Target=\"texts/strings.xml\"/><Relationship Id=\"rId5\" Type=\"" + Rel
                                          + "/chartsheet\" Target=\"chartsheets/sheet1.xml\"/><Relationship Id=\"rId6\" Type=\"" + Rel
                                          + "/hyperlink\" Target=\"http://example.com/\" TargetMode=\"External\"/></Relationships>";
    // Cell styles: 0 none, 1 built-in date, 2 custom date, 3 custom number, 4 time passed, 5 custom date and time,
    // 6 built-in time, 7 built-in date and time, 8 text in quotes with date letters, 9 AM/PM
    parts["xl/look.xml"] = QByteArray("<styleSheet xmlns=\"") + Main
                           + "\"><numFmts count=\"6\">"
                             "<numFmt numFmtId=\"164\" formatCode=\"yyyy\\-mm\\-dd\"/>"
                             "<numFmt numFmtId=\"165\" formatCode=\"0.00\"/>"
                             "<numFmt numFmtId=\"166\" formatCode=\"[h]:mm:ss\"/>"
                             "<numFmt numFmtId=\"167\" formatCode=\"dd/mm/yyyy\\ hh:mm:ss\"/>"
                             "<numFmt numFmtId=\"168\" formatCode=\"&quot;Due in days: &quot;0.0\"/>"
                             "<numFmt numFmtId=\"169\" formatCode=\"h:mm\\ AM/PM\"/>"
                             "</numFmts>"
                             "<cellStyleXfs count=\"1\"><xf numFmtId=\"14\"/></cellStyleXfs>"
                             "<cellXfs count=\"10\"><xf numFmtId=\"0\"/><xf numFmtId=\"14\"/><xf numFmtId=\"164\"/><xf numFmtId=\"165\"/><xf numFmtId=\"166\"/>"
                             "<xf numFmtId=\"167\"/><xf numFmtId=\"20\"/><xf numFmtId=\"22\"/><xf numFmtId=\"168\"/><xf numFmtId=\"169\"/></cellXfs>"
                             "<dxfs count=\"1\"><dxf><numFmt numFmtId=\"165\" formatCode=\"yyyy\"/></dxf></dxfs></styleSheet>";
    // 0 plain, 1 spaces, 2 rich text, 3 phonetic, 4 escapes, 5 empty
    parts["xl/texts/strings.xml"] = QByteArray("<sst xmlns=\"") + Main
                                    + "\" count=\"6\" uniqueCount=\"6\">"
                                      "<si><t>plain</t></si>"
                                      "<si><t xml:space=\"preserve\">  spaces kept  </t></si>"
                                      "<si><r><rPr><b/><sz val=\"11\"/></rPr><t>bold</t></r><r><t xml:space=\"preserve\"> and plain</t></r></si>"
                                      "<si><t>\xe6\x9d\xb1\xe4\xba\xac</t><rPh sb=\"0\" eb=\"2\"><t>\xe3\x83\x88\xe3\x82\xa6\xe3\x82\xad\xe3\x83\xa7\xe3\x82\xa6</t></rPh><phoneticPr fontId=\"1\"/></si>"
                                      "<si><t>line_x000D__x000A_two and _x005F_x0041_ kept</t></si>"
                                      "<si><t/></si>"
                                      "</sst>";
    parts["xl/worksheets/data.xml"] =
        QByteArray("<worksheet xmlns=\"") + Main
        + "\"><dimension ref=\"A1:AA7\"/><sheetData>"
          "<row r=\"1\" spans=\"1:6\">"
          "<c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"B1\" t=\"s\"><v>1</v></c><c r=\"C1\" t=\"s\"><v>2</v></c>"
          "<c r=\"D1\" t=\"s\"><v>3</v></c><c r=\"E1\" t=\"s\"><v>4</v></c><c r=\"F1\" t=\"s\"><v>5</v></c></row>"
          "<row r=\"2\">"
          "<c r=\"A2\"><v>1250.75</v></c><c r=\"B2\"><v>12345678901234567890</v></c><c r=\"C2\" t=\"n\"><v>1E+20</v></c>"
          "<c r=\"D2\" t=\"b\"><v>1</v></c><c r=\"E2\" t=\"b\"><v>0</v></c><c r=\"F2\" t=\"e\"><v>#N/A</v></c>"
          "<c r=\"G2\" t=\"str\"><f>A1&amp;\"x\"</f><v>plainx</v></c><c r=\"H2\"><f>1+1</f><v>2</v></c>"
          "<c r=\"I2\" t=\"inlineStr\"><is><t>inline</t></is></c>"
          "<c r=\"J2\" t=\"inlineStr\"><is><r><t>in</t></r><r><t>runs</t></r></is></c></row>"
          // no row number, no cell references: each follows the one before
          "<row><c s=\"1\"><v>45000</v></c><c s=\"2\"><v>45000.5</v></c><c s=\"6\"><v>0.75</v></c><c s=\"7\"><v>45000.25</v></c>"
          "<c s=\"4\"><v>1.5</v></c><c s=\"3\"><v>45000</v></c><c s=\"8\"><v>3</v></c><c s=\"9\"><v>0.5</v></c><c s=\"5\"><v>45000.999999999</v></c></row>"
          // row 4 is not there; cells with gaps, one with a style and nothing in it
          "<row r=\"5\"><c r=\"C5\"><v>7</v></c><c r=\"F5\" s=\"1\"/><c r=\"AA5\" t=\"s\"><v>0</v></c></row>"
          "<row r=\"6\" s=\"1\" customFormat=\"1\"/>"
          "<row r=\"7\"><c r=\"A7\" s=\"1\"><v>1</v></c><c r=\"B7\" s=\"1\"><v>59</v></c><c r=\"C7\" s=\"1\"><v>60</v></c><c r=\"D7\" s=\"1\"><v>61</v></c>"
          "<c r=\"E7\" s=\"1\"><v>0</v></c><c r=\"F7\" t=\"d\"><v>2024-02-29</v></c><c r=\"G7\" t=\"d\"><v>2024-02-29T13:45:10</v></c>"
          "<c r=\"H7\" t=\"s\"><v>99</v></c><c r=\"I7\"><v>abc</v></c><c r=\"J7\" s=\"77\"><v>5</v></c>"
          "<c r=\"K7\" t=\"d\"><v>2026-10-15T10:30:00Z</v></c><c r=\"L7\" t=\"d\"><v>2026-10-15T10:30:00+02:00</v></c>"
          "<c r=\"M7\" t=\"d\"><v>2026-10-15T10:30:00.123</v></c></row>"
          "</sheetData><mergeCells count=\"1\"><mergeCell ref=\"A1:B1\"/></mergeCells></worksheet>";
    parts["xl/elsewhere/second.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"3\"><c r=\"B3\" t=\"s\"><v>0</v></c></row></sheetData></worksheet>";
    parts["xl/chartsheets/sheet1.xml"] = QByteArray("<chartsheet xmlns=\"") + Main + "\"/>";
    return parts;
}

QByteArray zipped(const QMap<QByteArray, QByteArray> &parts)
{
    ZipMaker maker;
    for (auto part = parts.constBegin(); part != parts.constEnd(); ++part)
        maker.add(part.key(), part.value());
    return maker.finish();
}

QString shownValue(const toImportValue &value)
{
    switch (value.kind)
    {
    case toImportValue::Empty: return "-";
    case toImportValue::Text: return "T:" + value.text;
    case toImportValue::Number: return "N:" + value.text;
    case toImportValue::Boolean: return value.truth ? "B:true" : "B:false";
    case toImportValue::Date: return "D:" + value.date.toString(Qt::ISODate);
    case toImportValue::Time: return "TM:" + value.time.toString("HH:mm:ss.zzz");
    case toImportValue::DateTime: return "DT:" + value.date.toString(Qt::ISODate) + " " + value.time.toString("HH:mm:ss.zzz");
    case toImportValue::Error: return "E:" + value.text;
    }
    return "?";
}

// The rows of a sheet as "number: value|value", one a line; with the error at the end, if any
QStringList rowsOf(toXlsxReader &reader, int sheet)
{
    QStringList lines;
    if (!reader.select(sheet))
        return { "select failed: " + reader.error() };
    toImportRow row;
    while (reader.next(row))
    {
        QStringList values;
        for (const toImportValue &value : std::as_const(row.values))
            values << shownValue(value);
        lines << QString::number(row.number) + ": " + values.join("|");
    }
    if (!reader.error().isEmpty())
        lines << "error: " + reader.error();
    return lines;
}

struct Opened
{
    QByteArray bytes;
    QBuffer buffer;
    toXlsxReader reader;
    bool ok = false;
    explicit Opened(const QByteArray &file, qint64 stringLimit = 0)
        : bytes(file)
    {
        buffer.setData(bytes);
        buffer.open(QIODevice::ReadOnly);
        if (stringLimit > 0)
            reader.setStringLimit(stringLimit);
        ok = reader.open(&buffer);
    }
    explicit Opened(const QMap<QByteArray, QByteArray> &parts)
        : Opened(zipped(parts))
    {
    }
};

// Whether a workbook with this part changed is refused, on opening or on reading its first sheet, with words of the reason
bool refused(const QMap<QByteArray, QByteArray> &parts, const char *reason, QString *said = nullptr)
{
    Opened file(parts);
    QString error = file.reader.error();
    if (file.ok)
    {
        const QStringList lines = rowsOf(file.reader, 0);
        error = lines.isEmpty() ? QString() : lines.last();
        if (!error.startsWith("error: ") && !error.startsWith("select failed: "))
            error.clear();
    }
    if (said)
        *said = error;
    return !error.isEmpty() && error.contains(QLatin1String(reason), Qt::CaseInsensitive);
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QString said;

    // The pieces
    check(toXlsxReader::columnOf(u"A1") == 0 && toXlsxReader::columnOf(u"Z9") == 25 && toXlsxReader::columnOf(u"AA5") == 26 && toXlsxReader::columnOf(u"XFD1048576") == 16383
              && toXlsxReader::columnOf(u"XFE1") == -1 && toXlsxReader::columnOf(u"12") == -1 && toXlsxReader::columnOf(u"ABCD1") == -1 && toXlsxReader::columnOf(u"bc12") == 54,
          "column letters");
    {
        const int D = toXlsxReader::HasDate, T = toXlsxReader::HasTime, N = toXlsxReader::NoDate;
        struct
        {
            const char *code;
            int kind;
        } formats[] = { { "General", N },          { "0.00", N },               { "#,##0.00;[Red]-#,##0.00", N },  { "0.00E+00", N },       { "0%", N },
                        { "@", N },                { "yyyy-mm-dd", D },         { "m/d/yy", D },                   { "d-mmm-yy", D },       { "mmm-yy", D },
                        { "h:mm", T },             { "h:mm:ss", T },            { "mm:ss", T },                    { "mm:ss.0", T },        { "h:mm AM/PM", T },
                        { "m/d/yy h:mm", D | T },  { "dd/mm/yyyy hh:mm:ss", D | T }, { "[h]:mm:ss", N },           { "[mm]:ss", N },        { "[$-409]mmmm d, yyyy;@", D },
                        { "[Red]0.00", N },        { "\"day \"0", N },          { "\"yyyy\"0", N },                { "0\\d", N },           { "yyyy\"年\"m\"月\"d\"日\"", D },
                        { "[$-F400]h:mm:ss AM/PM", T }, { "0.0_d", N },         { "ggge\"年\"", D },               { "", N } };
        for (const auto &each : formats)
            check(toXlsxReader::formatKind(QString::fromUtf8(each.code)) == each.kind, each.code, QString::number(toXlsxReader::formatKind(QString::fromUtf8(each.code))));
        bool builtin = true;
        for (int id = 0; id < 60; ++id)
        {
            const bool date = (id >= 14 && id <= 17) || id == 22 || (id >= 27 && id <= 31) || id == 36 || (id >= 50 && id <= 58);
            const bool time = (id >= 18 && id <= 22) || (id >= 32 && id <= 35) || id == 45 || id == 47;
            builtin = builtin && toXlsxReader::builtinKind(id) == ((date ? D : N) | (time ? T : N));
        }
        check(builtin, "the built-in formats that are dates and times");

        // Both calendars, and the day Excel made up
        check(shownValue(toXlsxReader::fromSerial("45000", D, false)) == "D:2023-03-15" && shownValue(toXlsxReader::fromSerial("43538", D, true)) == "D:2023-03-15", "a day in the 1900 and the 1904 calendar");
        check(shownValue(toXlsxReader::fromSerial("0", D, true)) == "D:1904-01-01" && shownValue(toXlsxReader::fromSerial("1", D, false)) == "D:1900-01-01", "the first days of both");
        check(shownValue(toXlsxReader::fromSerial("2958465", D, false)) == "D:9999-12-31" && toXlsxReader::fromSerial("2958466", D, false).kind == toImportValue::Error
                  && toXlsxReader::fromSerial("-1", D, false).kind == toImportValue::Error,
              "the last day, and what is outside");
        check(shownValue(toXlsxReader::fromSerial("2957003", D, true)) == "D:9999-12-31" && toXlsxReader::fromSerial("2957004", D, true).kind == toImportValue::Error
              && toXlsxReader::fromSerial("2958465.999999999", D | T, false).kind == toImportValue::Error,
              "the last day is the same in both calendars, and no fraction rounds past it", shownValue(toXlsxReader::fromSerial("2957004", D, true)));
        check(shownValue(toXlsxReader::fromSerial("0.5", T, false)) == "TM:12:00:00.000" && shownValue(toXlsxReader::fromSerial("0.354166666666667", T, false)) == "TM:08:30:00.000"
                  && shownValue(toXlsxReader::fromSerial("0.999999999", T, false)) == "TM:23:59:59.999" && shownValue(toXlsxReader::fromSerial("0.00001157407", T, false)) == "TM:00:00:01.000",
              "times to the millisecond", shownValue(toXlsxReader::fromSerial("0.999999999", T, false)));
        check(shownValue(toXlsxReader::fromSerial("45351.5730324074", D | T, false)) == "DT:2024-02-29 13:45:10.000", "a date with its time");
    }

    // The workbook of every case
    {
        Opened file(book());
        check(file.ok, "the workbook opens", file.reader.error());
        const QList<toImportReader::Sheet> sheets = file.reader.sheets();
        check(sheets.size() == 2 && sheets.at(0).name == "Accounts" && !sheets.at(0).hidden && sheets.at(1).name == "Hidden & more" && sheets.at(1).hidden,
              "its two sheets of cells in order, the hidden one marked, the chart sheet left out");
        const QStringList rows = rowsOf(file.reader, 0);
        const QStringList expected = {
            QString::fromUtf8("1: T:plain|T:  spaces kept  |T:bold and plain|T:\xe6\x9d\xb1\xe4\xba\xac|T:line\r\ntwo and _x0041_ kept|T:"),
            "2: N:1250.75|N:12345678901234567890|N:1E+20|B:true|B:false|E:#N/A|T:plainx|N:2|T:inline|T:inruns",
            "3: D:2023-03-15|DT:2023-03-15 12:00:00.000|TM:18:00:00.000|DT:2023-03-15 06:00:00.000|N:1.5|N:45000|N:3|TM:12:00:00.000|D:2023-03-16",
            "5: -|-|N:7|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|-|T:plain",
            "6: ",
        };
        for (int index = 0; index < expected.size(); ++index)
            check(rows.value(index) == expected.at(index), qPrintable("row as expected: " + expected.at(index).left(40)), rows.value(index));
        const QString last = rows.value(5);
        check(rows.size() == 6 && last.startsWith("7: D:1900-01-01|D:1900-02-28|E:") && last.contains("|D:1900-03-01|E:") && last.contains("|D:2024-02-29|DT:2024-02-29 13:45:10.000|E:")
                  && last.contains("|E:\"abc\" is not a number.|N:5"),
              "the days around Excel's 29 February 1900, day 0, dates written out, a text that is not there, a number that is none, a style that is not there", rows.join("\n"));
        // a time written out with a zone offset: the offset has nowhere to go, so the cell is not read as a time without one
        check(last.contains("|N:5|E:") && last.count("zone offset") == 2 && last.endsWith("|DT:2026-10-15 10:30:00.123") && !last.contains("10:30:00.000"),
              "a time written out with Z or an offset is refused, one without is read", last);

        check(rowsOf(file.reader, 1) == QStringList{ "3: -|T:plain" }, "the second sheet, placed by an absolute target");
        check(rowsOf(file.reader, 0).size() == 6, "a sheet is read again from its first row");
        check(!file.reader.select(2) && !file.reader.error().isEmpty(), "a sheet that is not there");
        check(!file.reader.date1904(), "dates count from 1900");
    }

    // A formula whose result the writing program left out: the cell is not empty, and is not read as empty
    {
        QMap<QByteArray, QByteArray> parts = book();
        parts["xl/worksheets/data.xml"] =
            QByteArray("<worksheet xmlns=\"") + Main
            + "\"><sheetData><row r=\"1\">"
              "<c r=\"A1\"><f>1+1</f></c><c r=\"B1\"><f>SUM(A1)</f><v></v></c><c r=\"C1\" t=\"str\"><f>\"\"</f><v></v></c>"
              "<c r=\"D1\"><f>2*3</f><v>6</v></c><c r=\"E1\" t=\"str\"><f>A1&amp;\"x\"</f></c><c r=\"F1\" s=\"1\"><f t=\"shared\" si=\"0\"/></c>"
              "</row></sheetData></worksheet>";
        Opened file(parts);
        const QString row = rowsOf(file.reader, 0).value(0);
        const QStringList cells = row.mid(3).split('|');
        check(file.ok && cells.size() == 6 && cells.at(0).startsWith("E:") && cells.at(0).contains("formula") && cells.at(1) == cells.at(0)
                  && cells.at(2) == "T:" && cells.at(3) == "N:6" && cells.at(4) == cells.at(0) && cells.at(5) == cells.at(0),
              "a formula without its result is an error in the cell, one with a result or an empty text is read", row);
    }

    // A workbook marked to have its formulas calculated when it is opened: the program that wrote it calculated none,
    // and what stands in place of a result (a 0, as a rule) is not read as one. Cells without a formula are read.
    {
        const QByteArray cells = "<c r=\"A1\"><v>10</v></c><c r=\"B1\"><f>A1*3</f><v>0</v></c><c r=\"C1\" t=\"str\"><f>A1&amp;\"x\"</f><v>text</v></c>"
                                 "<c r=\"D1\"><f>2*3</f><v>6</v></c><c r=\"E1\" t=\"b\"><f>TRUE()</f><v>1</v></c>"
                                 "<c r=\"F1\" t=\"inlineStr\"><is><t>plain</t></is></c>";
        const auto rowWith = [&](const QByteArray &mark)
        {
            QMap<QByteArray, QByteArray> parts = book();
            parts["xl/workbook.xml"].replace("</sheets>", "</sheets>" + mark);
            parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"1\">" + cells + "</row></sheetData></worksheet>";
            Opened file(parts);
            return file.ok ? rowsOf(file.reader, 0).value(0).mid(3) : QString("not opened");
        };
        for (const QByteArray &mark : { QByteArray("<calcPr calcId=\"124519\" fullCalcOnLoad=\"1\"/>"), QByteArray("<calcPr fullCalcOnLoad=\"true\"/>") })
        {
            const QString row = rowWith(mark);
            const QStringList got = row.split('|');
            check(got.size() == 6 && got.at(0) == "N:10" && got.at(1).startsWith("E:") && got.at(1).contains("not calculated") && got.at(2) == got.at(1)
                      && got.at(3) == got.at(1) && got.at(4) == got.at(1) && got.at(5) == "T:plain",
                  "marked for calculation when opened: a formula's stored result is an error in the cell, a 0 and any other", row);
        }
        for (const QByteArray &mark : { QByteArray(), QByteArray("<calcPr calcId=\"191029\"/>"), QByteArray("<calcPr fullCalcOnLoad=\"0\"/>"),
                                        QByteArray("<calcPr fullCalcOnLoad=\"false\" forceFullCalc=\"1\"/>") })
        {
            const QString row = rowWith(mark);
            check(row == "N:10|N:0|T:text|N:6|B:true|T:plain", "not marked: the stored results are read", QString::fromLatin1(mark) + " " + row);
        }
        // The same of a workbook that says its last calculation was not completed
        for (const QByteArray &mark : { QByteArray("<calcPr calcId=\"191029\" calcCompleted=\"0\"/>"), QByteArray("<calcPr calcMode=\"manual\" calcCompleted=\"false\"/>") })
        {
            const QString row = rowWith(mark);
            const QStringList got = row.split('|');
            check(got.size() == 6 && got.at(0) == "N:10" && got.at(1).startsWith("E:") && got.at(1).contains("not completed") && got.at(2) == got.at(1)
                      && got.at(3) == got.at(1) && got.at(4) == got.at(1) && got.at(5) == "T:plain",
                  "calculation not completed: a formula's stored result is an error in the cell", QString::fromLatin1(mark) + " " + row);
        }
        for (const QByteArray &mark : { QByteArray("<calcPr calcCompleted=\"1\"/>"), QByteArray("<calcPr calcCompleted=\"true\"/>"), QByteArray("<calcPr calcMode=\"manual\"/>") })
        {
            const QString row = rowWith(mark);
            check(row == "N:10|N:0|T:text|N:6|B:true|T:plain", "calculation completed: the stored results are read", QString::fromLatin1(mark) + " " + row);
        }
        // What is not confirmed is counted by column with the first values as they would be loaded, and is taken
        // only on the user's word
        for (const QByteArray &mark : { QByteArray("<calcPr fullCalcOnLoad=\"1\"/>"), QByteArray("<calcPr calcCompleted=\"0\"/>") })
            for (const bool take : { false, true })
            {
                QMap<QByteArray, QByteArray> parts = book();
                parts["xl/workbook.xml"].replace("</sheets>", "</sheets>" + mark);
                parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"1\">" + cells + "</row><row r=\"2\">"
                                                  + QByteArray(cells).replace("1\"", "2\"").replace("<v>0</v>", "<v>7</v>") + "</row></sheetData></worksheet>";
                Opened file(parts);
                file.reader.setTakeUnconfirmed(take);
                const QStringList rows = file.ok ? rowsOf(file.reader, 0) : QStringList();
                const toImportUnconfirmed doubted = file.reader.unconfirmed();
                QStringList first;
                for (const toImportUnconfirmed::Cell &cell : doubted.first)
                    first << QString("%1.%2=%3").arg(cell.column).arg(cell.row).arg(cell.shown);
                const QString values = rows.value(0).mid(3);
                check(rows.size() == 2 && (take ? values == "N:10|N:0|T:text|N:6|B:true|T:plain" : values.count("E:") == 4)
                          && doubted.counts.size() == 4 && doubted.count({ 1, 2, 3, 4 }) == 8 && doubted.count({ 0, 5 }) == 0 && doubted.count({ 1 }) == 2
                          && first.join(' ') == "1.1=0 2.1=\"text\" 3.1=6 4.1=TRUE 1.2=7 2.2=\"text\" 3.2=6 4.2=TRUE" && !doubted.why.isEmpty(),
                      take ? "results not confirmed, taken on the user's word: read as values, and still counted" : "results not confirmed: errors, counted, the first shown",
                      QString::fromLatin1(mark) + " " + values + " / " + first.join(' ') + " / " + doubted.why);
            }
        {
            QMap<QByteArray, QByteArray> parts = book();
            parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"1\">" + cells + "</row></sheetData></worksheet>";
            Opened file(parts);
            const QStringList rows = file.ok ? rowsOf(file.reader, 0) : QStringList();
            check(rows.size() == 1 && file.reader.unconfirmed().counts.isEmpty() && file.reader.unconfirmed().why.isEmpty(),
                  "a workbook that confirms its results: nothing is counted as unconfirmed", rows.value(0));
        }
    }

    // A formula's stored result is taken only from a workbook whose writer is known to calculate: the workbook names it.
    // Any other writer, none named, or a part that cannot be read: the result is an error in the cell. Cells without a
    // formula are read whoever wrote them.
    {
        const QByteArray cells = "<c r=\"A1\"><v>10</v></c><c r=\"B1\"><f>A1*3</f><v>30</v></c><c r=\"C1\" t=\"str\"><f>A1&amp;\"x\"</f><v>10x</v></c>"
                                 "<c r=\"D1\" t=\"inlineStr\"><is><t>plain</t></is></c>";
        const QByteArray open = "<Properties xmlns=\"http://schemas.openxmlformats.org/officeDocument/2006/extended-properties\">";
        // app: the part as it stands; empty: no such part; "-": the part is there and the package does not name it
        const auto rowBy = [&](const QByteArray &app)
        {
            QMap<QByteArray, QByteArray> parts = book();
            parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"1\">" + cells + "</row></sheetData></worksheet>";
            if (app.isEmpty())
                parts.remove("docProps/app.xml");
            else if (app == "-")
                parts["_rels/.rels"].replace("/extended-properties", "/other-properties");
            else
                parts["docProps/app.xml"] = app;
            Opened file(parts);
            return file.ok ? rowsOf(file.reader, 0).value(0).mid(3) : QString("not opened: " + file.reader.error());
        };
        for (const QByteArray &name : { QByteArray("Microsoft Excel"), QByteArray("Microsoft Macintosh Excel"), QByteArray("  Microsoft Excel\n"),
                                        QByteArray("LibreOffice/26.8.4.1$Linux_X86_64 LibreOffice_project/680$Build-1") })
        {
            const QString row = rowBy(open + "<Application>" + name + "</Application></Properties>");
            check(row == "N:10|N:30|T:10x|T:plain", "a writer that calculates: the stored results are read", QString::fromLatin1(name) + " " + row);
        }
        for (const QByteArray &name : { QByteArray("Apache POI"), QByteArray("Microsoft Excel Compatible / Openpyxl 3.1.5"), QByteArray("SheetJS"), QByteArray("LibreOffice"),
                                        QByteArray("Not Microsoft Excel"), QByteArray("microsoft excel") })
        {
            const QString row = rowBy(open + "<Application>" + name + "</Application></Properties>");
            const QStringList got = row.split('|');
            check(got.size() == 4 && got.at(0) == "N:10" && got.at(1).startsWith("E:") && got.at(1).contains("not known to calculate") && got.at(1).contains("cannot be confirmed")
                      && got.at(2) == got.at(1) && got.at(3) == "T:plain",
                  "another writer: a formula's stored result is an error in the cell that names the writer", QString::fromLatin1(name) + " " + row);
        }
        for (const QByteArray &app : { QByteArray(), QByteArray("-"), open + "</Properties>", open + "<Application></Application></Properties>",
                                       open + "<Application>Microsoft Excel", QByteArray("<!DOCTYPE x [<!ENTITY e \"Microsoft Excel\">]>") + open
                                       + "<Application>&e;</Application></Properties>" })
        {
            const QString row = rowBy(app);
            const QStringList got = row.split('|');
            check(got.size() == 4 && got.at(0) == "N:10" && got.at(1).startsWith("E:") && got.at(1).contains("does not name the program") && got.at(2) == got.at(1)
                      && got.at(3) == "T:plain",
                  "no writer named, or the part cannot be read: the workbook opens, and a formula's stored result is an error in the cell", QString::fromLatin1(app.left(60)) + " " + row);
        }
        // the name comes from the file and goes into a message: its signs do not
        const QString row = rowBy(open + "<Application>&lt;b&gt;Sheet &amp; \"Co\" 9.1_x-y&lt;/b&gt;</Application></Properties>");
        check(row.contains("written by bSheet  Co 9.1_x-y/b,"), "of the writer's name only letters, digits and a few signs are shown", row);
    }

    // An array formula stands in the first cell of its range; the other cells of the range hold its results as plain
    // numbers. They count as results of a formula: taken from a writer that calculates, an error in the cell otherwise.
    {
        // column C: C2 holds the formula for C2:C4, C5 is outside; D2:E3 is a range two columns wide; B is never in a range
        const QByteArray sheet = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData>"
                                 "<row r=\"1\"><c r=\"B1\"><v>1</v></c><c r=\"C1\"><v>5</v></c></row>"
                                 "<row r=\"2\"><c r=\"B2\"><v>10</v></c><c r=\"C2\"><f t=\"array\" ref=\"C2:C4\">B2:B4*3</f><v>30</v></c>"
                                 "<c r=\"D2\"><f t=\"array\" ref=\"$D$2:$E$3\">B2:C3*2</f><v>20</v></c><c r=\"E2\"><v>60</v></c><c r=\"F2\"><v>7</v></c></row>"
                                 "<row r=\"3\"><c r=\"B3\"><v>20</v></c><c r=\"C3\"><v>60</v></c><c r=\"D3\"><v>40</v></c><c r=\"E3\"><v>120</v></c><c r=\"F3\"><v>8</v></c></row>"
                                 "<row r=\"4\"><c r=\"B4\"><v>30</v></c><c r=\"C4\"><v>90</v></c><c r=\"D4\"><v>4</v></c><c r=\"E4\"><v>5</v></c></row>"
                                 "<row r=\"5\"><c r=\"B5\"><v>40</v></c><c r=\"C5\"><v>9</v></c><c r=\"D5\"><f t=\"array\" ref=\"D5\">1+1</f><v>2</v></c><c r=\"E5\"><v>6</v></c></row>"
                                 "</sheetData></worksheet>";
        const auto rowsBy = [&](bool marked, bool known)
        {
            QMap<QByteArray, QByteArray> parts = book();
            parts["xl/worksheets/data.xml"] = sheet;
            if (marked)
                parts["xl/workbook.xml"].replace("</sheets>", "</sheets><calcPr fullCalcOnLoad=\"1\"/>");
            if (!known)
                parts["docProps/app.xml"].replace("Microsoft Excel", "Apache POI");
            Opened file(parts);
            // E for a cell that is refused, with a for one that says it is a result of an array formula
            QStringList lines;
            for (const QString &line : rowsOf(file.reader, 0))
            {
                QStringList cells;
                for (const QString &cell : line.section(": ", 1).split('|'))
                    cells << (cell.startsWith("E:") ? (cell.contains("array formula") ? "Ea" : "E") : cell);
                lines << cells.join('|');
            }
            // the second sheet starts with no range open
            const QStringList second = rowsOf(file.reader, 1);
            return lines.join(" / ") + " // " + second.join(" / ");
        };
        const QString read = "-|N:1|N:5 / -|N:10|N:30|N:20|N:60|N:7 / -|N:20|N:60|N:40|N:120|N:8 / -|N:30|N:90|N:4|N:5 / -|N:40|N:9|N:2|N:6 // 3: -|T:plain";
        const QString refused = "-|N:1|N:5 / -|N:10|E|E|Ea|N:7 / -|N:20|Ea|Ea|Ea|N:8 / -|N:30|Ea|N:4|N:5 / -|N:40|N:9|E|N:6 // 3: -|T:plain";
        check(rowsBy(false, true) == read, "an array formula of a writer that calculates: every cell of its range is read", rowsBy(false, true));
        check(rowsBy(true, true) == refused, "marked for calculation: the cells of the range are errors, the first and the others; cells outside it are read", rowsBy(true, true));
        check(rowsBy(false, false) == refused, "another writer: the same", rowsBy(false, false));
        // a range that cannot be read: nothing below it in the sheet is taken for a plain value
        QMap<QByteArray, QByteArray> parts = book();
        parts["xl/worksheets/data.xml"] = sheet;
        parts["xl/worksheets/data.xml"].replace("ref=\"C2:C4\"", "ref=\"C2:4C\"");
        parts["docProps/app.xml"].replace("Microsoft Excel", "Apache POI");
        Opened file(parts);
        const QStringList lines = rowsOf(file.reader, 0);
        check(lines.size() == 5 && lines.at(0) == "1: -|N:1|N:5" && lines.at(1).startsWith("2: -|N:10|E:") && !lines.at(4).contains("N:"),
              "a range that cannot be read: every cell behind it is an error", lines.join(" / "));
    }

    // The 1904 calendar
    {
        QMap<QByteArray, QByteArray> parts = book();
        parts["xl/workbook.xml"].replace("<workbookPr/>", "<workbookPr date1904=\"1\"/>");
        parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row r=\"1\"><c r=\"A1\" s=\"1\"><v>43538</v></c><c r=\"B1\" s=\"1\"><v>0</v></c><c r=\"C1\" s=\"7\"><v>60.5</v></c></row></sheetData></worksheet>";
        Opened file(parts);
        check(file.ok && file.reader.date1904() && rowsOf(file.reader, 0) == QStringList{ "1: D:2023-03-15|D:1904-01-01|DT:1904-03-01 12:00:00.000" }, "a workbook counting from 1904", rowsOf(file.reader, 0).join("\n"));
    }

    // Saved as "Strict Open XML": other namespaces throughout
    {
        QMap<QByteArray, QByteArray> parts = book();
        for (auto part = parts.begin(); part != parts.end(); ++part)
        {
            part.value().replace(Main, "http://purl.oclc.org/ooxml/spreadsheetml/main");
            part.value().replace(Rel, "http://purl.oclc.org/ooxml/officeDocument/relationships");
        }
        Opened file(parts);
        check(file.ok && rowsOf(file.reader, 0).size() == 6 && rowsOf(file.reader, 0).value(2).startsWith("3: D:2023-03-15|"), "a strict workbook reads the same", file.reader.error());
    }

    // No styles and no strings at all: numbers and inline texts
    {
        QMap<QByteArray, QByteArray> parts = book();
        parts.remove("xl/look.xml");
        parts.remove("xl/texts/strings.xml");
        parts["xl/_rels/workbook.xml.rels"].replace("/styles\"", "/gone\"").replace("/sharedStrings\"", "/gone\"");
        parts["xl/worksheets/data.xml"] = QByteArray("<worksheet xmlns=\"") + Main + "\"><sheetData><row><c><v>45000</v></c><c t=\"inlineStr\"><is><t>x</t></is></c></row></sheetData></worksheet>";
        Opened file(parts);
        check(file.ok && rowsOf(file.reader, 0) == QStringList{ "1: N:45000|T:x" }, "a workbook without styles and shared strings", file.reader.error());
    }

    // Refused, each with its reason
    {
        QMap<QByteArray, QByteArray> parts = book();
        parts["xl/worksheets/data.xml"].prepend("<!DOCTYPE worksheet [<!ENTITY a \"aaaaaaaaaa\"><!ENTITY b \"&a;&a;&a;&a;&a;&a;&a;&a;\">]>");
        check(refused(parts, "document type", &said), "a sheet with a DOCTYPE", said);
        parts = book();
        parts["xl/texts/strings.xml"].prepend("<!DOCTYPE sst SYSTEM \"file:///etc/passwd\">");
        check(refused(parts, "document type", &said), "shared strings with a DOCTYPE", said);
        parts = book();
        parts["xl/workbook.xml"].prepend("<!DOCTYPE workbook>");
        check(refused(parts, "document type", &said), "a workbook part with a DOCTYPE", said);

        parts = book();
        parts.remove("_rels/.rels");
        check(refused(parts, "not an Excel workbook", &said), "a zip that is no workbook", said);
        parts = book();
        parts["_rels/.rels"].replace("xl/workbook.xml", "xl/workbook.bin");
        check(refused(parts, ".xlsb", &said), "a binary workbook", said);
        parts = book();
        parts.remove("xl/worksheets/data.xml");
        check(refused(parts, "data.xml", &said), "a sheet that is listed and not there", said);
        parts = book();
        parts["xl/_rels/workbook.xml.rels"].replace("/worksheet\"", "/macrosheet\"");
        check(refused(parts, "no sheet", &said), "a workbook without a sheet of cells", said);

        parts = book();
        parts["xl/worksheets/data.xml"].replace("<c r=\"B1\"", "<c r=\"A1\"");
        check(refused(parts, "out of place", &said), "a cell before the one it follows", said);
        parts = book();
        parts["xl/worksheets/data.xml"].replace("<c r=\"B1\"", "<c r=\"XFE1\"");
        check(refused(parts, "out of place", &said), "a cell past the last column", said);
        parts = book();
        parts["xl/worksheets/data.xml"].replace("<row r=\"5\">", "<row r=\"2\">");
        check(refused(parts, "after row", &said), "a row before the one it follows", said);
        parts = book();
        parts["xl/worksheets/data.xml"].replace("<row r=\"7\">", "<row r=\"1048577\">");
        check(refused(parts, "after row", &said), "a row past the last", said);

        parts = book();
        parts["xl/worksheets/data.xml"].truncate(parts["xl/worksheets/data.xml"].indexOf("<row r=\"7\">") + 30);
        check(refused(parts, "damaged", &said), "a sheet whose XML stops in the middle", said);
        parts = book();
        parts["xl/texts/strings.xml"].replace("</sst>", "");
        check(refused(parts, "damaged", &said), "shared strings whose XML stops in the middle", said);

        Opened limited(zipped(book()), 20);
        check(!limited.ok && limited.reader.error().contains("CSV"), "texts over the limit held in memory, with what to do instead", limited.reader.error());

        // The sheet's data damaged in the zip: said when the reading gets there
        QByteArray file = zipped(book());
        const qsizetype name = file.indexOf("xl/worksheets/data.xml");
        for (qsizetype at = name + 60; at < name + 90; ++at)
            file[at] = char(file.at(at) ^ 0x33);
        Opened damaged(file);
        const QStringList rows = damaged.ok ? rowsOf(damaged.reader, 0) : QStringList{ "error: " + damaged.reader.error() };
        check(!rows.isEmpty() && rows.last().startsWith("error: "), "a sheet damaged in the zip ends in an error, not in fewer rows", rows.join("\n"));
    }

    // Files spoiled at random, the same ones each run: whatever is in them,
    // the reader ends with rows or a reason, and never reads outside its buffers
    // (the sanitizer build is where that shows)
    {
        quint32 seed = 20261210;
        auto random = [&seed](quint32 below) {
            seed = seed * 1664525u + 1013904223u;
            return (seed >> 8) % below;
        };
        auto readAll = [](const QByteArray &file) {
            Opened opened(file);
            if (!opened.ok)
                return !opened.reader.error().isEmpty();
            bool sound = true;
            for (int sheet = 0; sheet < opened.reader.sheets().size(); ++sheet)
            {
                const bool selected = opened.reader.select(sheet);
                toImportRow row;
                qint64 rows = 0;
                while (selected && opened.reader.next(row))
                    ++rows;
                sound = sound && (selected || !opened.reader.error().isEmpty()) && rows <= 1048576;
            }
            return sound;
        };
        bool sound = true;
        // Bytes of the zip itself: its directory, headers and packed data
        const QByteArray whole = zipped(book());
        for (int round = 0; round < 1500 && sound; ++round)
        {
            QByteArray file = whole;
            for (int change = 1 + int(random(4)); change > 0; --change)
                file[qsizetype(random(quint32(file.size())))] = char(random(256));
            if (random(8) == 0)
                file.truncate(qsizetype(random(quint32(file.size()))));
            sound = readAll(file);
        }
        check(sound, "1,500 workbooks with bytes of the zip changed are read or refused");
        // Bytes of the XML inside, zipped soundly
        const QMap<QByteArray, QByteArray> parts = book();
        const QList<QByteArray> names = parts.keys();
        for (int round = 0; round < 1500 && sound; ++round)
        {
            QMap<QByteArray, QByteArray> changed = parts;
            QByteArray &part = changed[names.at(int(random(quint32(names.size()))))];
            for (int change = 1 + int(random(3)); change > 0 && !part.isEmpty(); --change)
            {
                const qsizetype at = qsizetype(random(quint32(part.size())));
                switch (random(4))
                {
                case 0: part[at] = char(random(256)); break;
                case 1: part.remove(at, 1 + qsizetype(random(20))); break;
                case 2: part.insert(at, part.mid(qsizetype(random(quint32(part.size()))), 1 + qsizetype(random(40)))); break;
                default: part.insert(at, QByteArray::number(qlonglong(random(0x7fffffff)) * (random(2) ? 1 : -4096))); break;
                }
            }
            sound = readAll(zipped(changed));
        }
        check(sound, "1,500 workbooks with their XML changed are read or refused");
    }

    // A workbook LibreOffice wrote
    if (argc > 1)
    {
        toXlsxReader reader;
        const QString file = QString::fromLocal8Bit(argv[1]) + "/libreoffice.xlsx";
        check(reader.open(file), "the LibreOffice workbook opens", reader.error());
        check(reader.sheets().size() == 2 && reader.sheets().at(0).name == "Data" && reader.sheets().at(1).name == "Second", "its sheets");
        const QStringList rows = rowsOf(reader, 0);
        const QStringList expected = { "1: T:NAME|T:AMOUNT|T:DAY|T:STAMP|T:AT|T:ACTIVE|T:TWICE",
                                       "2: T: O'Brien & Sons |N:12.5|D:2024-02-29|DT:2024-02-29 13:45:10.000|TM:08:30:00.000|N:1|N:25",
                                       QString::fromUtf8("3: T:Zo\xc3\xab|-|-|-|-|N:0|N:12345678901234") };
        check(rows == expected, "its rows: texts with their spaces, a date, a date with time, a time, a formula's value", rows.join("\n"));
        check(rowsOf(reader, 1) == QStringList{ "1: T:only" }, "its second sheet");

        // One Excel itself saved, when it is there
        if (QFile::exists(QString::fromLocal8Bit(argv[1]) + "/excel.xlsx"))
        {
            toXlsxReader excel;
            check(excel.open(QString::fromLocal8Bit(argv[1]) + "/excel.xlsx"), "the Excel workbook opens", excel.error());
            const QStringList excelRows = rowsOf(excel, 0);
            check(!excelRows.isEmpty() && !excelRows.last().startsWith("error: "), "and its first sheet is read to the end", excelRows.join("\n"));
        }
    }

#ifdef TORA_HAVE_XLSXWRITER
    // What the export's library writes, in both of its modes: the second writes texts inline
    for (int constant = 0; constant < 2; ++constant)
    {
        QTemporaryDir folder;
        const QByteArray name = QFile::encodeName(folder.path() + "/written.xlsx");
        lxw_workbook_options options = {};
        options.constant_memory = constant ? LXW_TRUE : LXW_FALSE;
        lxw_workbook *workbook = workbook_new_opt(name.constData(), &options);
        lxw_worksheet *sheet = workbook_add_worksheet(workbook, "Written");
        lxw_worksheet *hidden = workbook_add_worksheet(workbook, "Aside");
        worksheet_hide(hidden);
        lxw_format *date = workbook_add_format(workbook);
        format_set_num_format(date, "yyyy-mm-dd hh:mm:ss");
        worksheet_write_string(sheet, 0, 0, "NAME", nullptr);
        worksheet_write_string(sheet, 0, 1, " kept ", nullptr);
        worksheet_write_number(sheet, 1, 0, 1250.75, nullptr);
        worksheet_write_boolean(sheet, 1, 1, 1, nullptr);
        lxw_datetime when = { 2024, 2, 29, 13, 45, 10.0 };
        worksheet_write_datetime(sheet, 1, 2, &when, date);
        worksheet_write_formula_num(sheet, 1, 4, "=A2*2", nullptr, 2501.5);
        worksheet_write_string(hidden, 0, 0, "aside", nullptr);
        check(workbook_close(workbook) == LXW_NO_ERROR, "libxlsxwriter writes a workbook");

        toXlsxReader reader;
        check(reader.open(QFile::decodeName(name)), "which opens", reader.error());
        check(reader.sheets().size() == 2 && reader.sheets().at(0).name == "Written" && reader.sheets().at(1).hidden, "with its sheets, the hidden one marked");
        const QStringList rows = rowsOf(reader, 0);
        // (the library marks every workbook to be calculated when it is opened: the result it was given for the formula is not read)
        check(rows.size() == 2 && rows.at(0) == "1: T:NAME|T: kept " && rows.at(1).startsWith("2: N:1250.75|B:true|DT:2024-02-29 13:45:10.000|-|E:")
                  && rows.at(1).contains("not calculated"),
              constant ? "and reads back, written in constant memory" : "and reads back", rows.join("\n"));
    }
#endif

    if (failures == 0)
        std::cout << "ok\n";
    return failures == 0 ? 0 : 1;
}
