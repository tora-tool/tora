// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the Excel workbook TOra writes for a grid of results: that it is
// one, and what is in its sheet. Built only where libxlsxwriter is.
#include "core/toxlsxwriter.h"
#include "core/tolistviewformatter.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtGui/QStandardItemModel>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    check(toXlsxWriter::available(), "this build writes workbooks");

    // as a grid of results: the first column is the number of the row
    QStandardItemModel model(3, 4);
    model.setHorizontalHeaderLabels({ "#", "ACCOUNT_ID", "NAME", "BALANCE" });
    const char *cells[3][4] = { { "1", "0012345678", "O'Brien & Sons", "1250.75" }, { "2", "4714448086", "", "-3" }, { "3", "9", "Line one", "12345678901234567890" } };
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 4; ++column)
            model.setData(model.index(row, column), QString::fromLatin1(cells[row][column]), Qt::EditRole);

    QTemporaryDir folder;
    const QString file = folder.path() + "/result.xlsx";
    toExportSettings whole(toExportSettings::RowsAll, toExportSettings::ColumnsAll, 6, false, true, QString(), QString());
    const QString problem = toXlsxWriter::write(file, whole, &model, "ACCOUNTS: the [first] rows");
    check(problem.isEmpty(), "the workbook is written");
    QFile written(file);
    check(written.open(QIODevice::ReadOnly) && written.read(2) == "PK" && written.size() > 1500, "it is a zipped package");

    // what is in the sheet, where there is an unzip to look with
    const QString unzip = QStandardPaths::findExecutable("unzip");
    if (!unzip.isEmpty())
    {
        const auto part = [&](const QString &name)
        {
            QProcess process;
            process.start(unzip, { "-p", file, name });
            process.waitForFinished(10000);
            return QString::fromUtf8(process.readAllStandardOutput());
        };
        const QString sheet = part("xl/worksheets/sheet1.xml"), book = part("xl/workbook.xml"), strings = part("xl/sharedStrings.xml");
        const QString texts = sheet + strings;   // texts are in the sheet or in the table of strings, as the library chooses
        check(book.contains("ACCOUNTS_ the _first_ rows"), "the sheet has its name, without what a name may not hold");
        check(texts.contains("ACCOUNT_ID") && texts.contains("BALANCE") && !texts.contains(">#<"), "the headings, without the column of row numbers");
        check(texts.contains("0012345678") && texts.contains("O'Brien &amp; Sons"), "an account number with leading zeros is a text; a text is escaped");
        check(sheet.contains("<v>1250.75</v>") && sheet.contains("<v>-3</v>") && sheet.contains("<v>9</v>"), "numbers are numbers");
        check(texts.contains("12345678901234567890") && !sheet.contains("<v>12345678901234567890</v>") && !sheet.contains("<v>1.2345678901234567e"),
              "a number of more digits than a cell keeps is a text");
        check(sheet.contains("<pane") && sheet.contains("ySplit=\"1\""), "the headings stay in sight");

        // a column the grid hides (a key of the Data tab) is left out, as by the other formats
        toExportSettings shown(toExportSettings::RowsAll, toExportSettings::ColumnsAll, 6, false, true, QString(), QString());
        shown.hiddenColumns = { 2 };
        const QString hiddenFile = folder.path() + "/hidden.xlsx";
        check(toXlsxWriter::write(hiddenFile, shown, &model).isEmpty(), "a workbook without a hidden column is written");
        QProcess hidden;
        hidden.start(unzip, { "-p", hiddenFile, "xl/worksheets/sheet1.xml", "xl/sharedStrings.xml" });
        hidden.waitForFinished(10000);
        const QString hiddenTexts = QString::fromUtf8(hidden.readAllStandardOutput());
        check(hiddenTexts.contains("ACCOUNT_ID") && hiddenTexts.contains("BALANCE") && !hiddenTexts.contains("NAME") && !hiddenTexts.contains("O'Brien"),
              "a hidden column is left out");

        // without headings: the first row of the sheet is the first row of data, nothing frozen
        toExportSettings bare(toExportSettings::RowsAll, toExportSettings::ColumnsAll, 6, false, false, QString(), QString());
        const QString bareFile = folder.path() + "/bare.xlsx";
        check(toXlsxWriter::write(bareFile, bare, &model).isEmpty(), "a workbook without headings is written");
        QProcess plain;
        plain.start(unzip, { "-p", bareFile, "xl/worksheets/sheet1.xml", "xl/sharedStrings.xml" });
        plain.waitForFinished(10000);
        const QString bareTexts = QString::fromUtf8(plain.readAllStandardOutput());
        check(!bareTexts.contains("ACCOUNT_ID") && !bareTexts.contains("BALANCE") && !bareTexts.contains("<pane")
              && bareTexts.contains("0012345678") && bareTexts.contains("<c r=\"C1\"") && bareTexts.contains("<v>1250.75</v>"),
              "without headings the data starts in the first row");
    }
    else
        std::cout << "(no unzip here: the content of the sheet was not looked at)\n";

    toExportSettings chosen(toExportSettings::RowsSelected, toExportSettings::ColumnsSelected, 6, false, false, QString(), QString());
    chosen.selected = { model.index(1, 2), model.index(1, 3) };
    check(toXlsxWriter::write(folder.path() + "/part.xlsx", chosen, &model).isEmpty() && QFile::exists(folder.path() + "/part.xlsx"),
          "a selection is written as well");
    check(!toXlsxWriter::write(folder.path() + "/no/such/folder/x.xlsx", whole, &model).isEmpty(), "what cannot be written says so");

    std::cout << (failures ? "xlsx: failed\n" : "xlsx: ok\n");
    return failures ? 1 : 0;
}
