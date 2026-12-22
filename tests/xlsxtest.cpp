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
#include "core/toexportsettings.h"
#include "core/toqvalue.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include <QtCore/QTemporaryDir>
#include <QtGui/QStandardItemModel>
#include <QtCore/QRegularExpression>

#include <iostream>

#ifndef Q_OS_WIN
#include <csignal>
#include <sys/resource.h>
#endif

namespace
{
int failures = 0;

// a LOB as the grid holds one: its text, or a read that fails
class Lob : public toQValue::complexType
{
public:
    Lob(const QByteArray &holds, bool binary, bool fails) : Holds(holds), Binary(binary), Fails(fails) { }
    bool isBinary() const override { return Binary; }
    bool isLarge() const override { return true; }
    QString const &displayData() const throw() override { return Name; }
    QString editData() const throw() override { return QString("{could not be read: unavailable}"); }
    QString userData() const throw() override { return QString("{could not be read: unavailable}"); }
    QString const &tooltipData() const throw() override { return Name; }
    QString const &dataTypeName() const override { return Name; }
    QByteArray read(unsigned offset) const override
    {
        if (Fails && offset >= 4)
            throw QString("ORA-03113: end-of-file on communication channel");
        return Holds.mid(offset, 4);
    }
    void write(QByteArray const &) override { }
private:
    QByteArray Holds;
    bool Binary, Fails;
    QString Name = "LOB";
};

// a grid whose last column holds LOBs
class LobModel : public QStandardItemModel
{
public:
    using QStandardItemModel::QStandardItemModel;
    QHash<int, toQValue::complexType*> Lobs;    // by row
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role == Qt::UserRole && index.column() == columnCount() - 1 && Lobs.contains(index.row()))
            return QVariant::fromValue(Lobs.value(index.row()));
        if (role == Qt::UserRole)
            return QStandardItemModel::data(index, Qt::EditRole);
        return QStandardItemModel::data(index, role);
    }
};

QByteArray bytesOf(const QString &file)
{
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(no file)");
}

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

        // with the numbers of the rows: the grid's first column comes first
        toExportSettings numbered(toExportSettings::RowsAll, toExportSettings::ColumnsAll, 6, true, true, QString(), QString());
        const QString numberedFile = folder.path() + "/numbered.xlsx";
        check(toXlsxWriter::write(numberedFile, numbered, &model).isEmpty(), "a workbook with row numbers is written");
        QProcess count;
        count.start(unzip, { "-p", numberedFile, "xl/worksheets/sheet1.xml" });
        count.waitForFinished(10000);
        const QString numberedSheet = QString::fromUtf8(count.readAllStandardOutput());
        check(numberedSheet.contains("<c r=\"D1\"") && !sheet.contains("<c r=\"D1\"") && numberedSheet.contains("<c r=\"A4\"><v>3</v>"),
              "row numbers are a first column when asked for, and only then");

        // only what is selected: the rows and the columns of the chosen cells
        toExportSettings chosen(toExportSettings::RowsSelected, toExportSettings::ColumnsSelected, 6, false, true, QString(), QString());
        chosen.selected = { model.index(1, 1), model.index(1, 3) };
        const QString chosenFile = folder.path() + "/chosen.xlsx";
        check(toXlsxWriter::write(chosenFile, chosen, &model).isEmpty(), "a workbook of the selected cells is written");
        QProcess some;
        some.start(unzip, { "-p", chosenFile, "xl/worksheets/sheet1.xml", "xl/sharedStrings.xml" });
        some.waitForFinished(10000);
        const QString chosenTexts = QString::fromUtf8(some.readAllStandardOutput());
        check(chosenTexts.contains("4714448086") && chosenTexts.contains("<v>-3</v>") && !chosenTexts.contains("0012345678")
              && !chosenTexts.contains("NAME") && !chosenTexts.contains("<row r=\"3\""),
              "the selected rows and columns, and no other");

        // a row whose cells are all empty is still a row of the sheet, inside and at the end
        QStandardItemModel gaps(5, 2);
        gaps.setHorizontalHeaderLabels({ "#", "NOTE" });
        const QVariant notes[5] = { QString("one"), QVariant(), QString(""), QString("two"), QVariant() };
        for (int row = 0; row < 5; ++row)
        {
            gaps.setData(gaps.index(row, 0), QString::number(row + 1), Qt::EditRole);
            gaps.setData(gaps.index(row, 1), notes[row], Qt::EditRole);
        }
        for (bool exactly : { false, true })
        {
            const QString gapsFile = folder.path() + (exactly ? "/gaps-exact.xlsx" : "/gaps.xlsx");
            check(toXlsxWriter::write(gapsFile, whole, &gaps, QString(), nullptr, {}, exactly).isEmpty(), "a workbook with empty rows is written");
            QProcess rows;
            rows.start(unzip, { "-p", gapsFile, "xl/worksheets/sheet1.xml" });
            rows.waitForFinished(10000);
            const QString gapsSheet = QString::fromUtf8(rows.readAllStandardOutput());
            bool every = gapsSheet.count("<row ") == 6;
            for (int row = 1; row <= 6; ++row)
                every = every && gapsSheet.contains(QString("<row r=\"%1\"").arg(row));
            check(every && !gapsSheet.contains("<row r=\"7\""), exactly ? "every empty row is in the sheet (exact)" : "every empty row is in the sheet");
        }

        // a date or timestamp column in the ISO form is a moment of the sheet; the same text
        // in another column, a date before 1900, one with a zone or finer than a millisecond stays text
        QStandardItemModel days(6, 3);
        days.setHorizontalHeaderLabels({ "#", "CREATED", "NOTE" });
        days.setHeaderData(1, Qt::Horizontal, QString("DATETIME"), Qt::UserRole);
        days.setHeaderData(2, Qt::Horizontal, QString("VARCHAR"), Qt::UserRole);
        const char *created[6] = { "2026-12-01", "2026-12-01 13:30:00", "2026-12-01 13:30:00.250", "1850-01-01", "2026-12-01 13:30:00.123456", "01-DEC-26" };
        for (int row = 0; row < 6; ++row)
        {
            days.setData(days.index(row, 0), QString::number(row + 1), Qt::EditRole);
            days.setData(days.index(row, 1), QString(created[row]), Qt::EditRole);
            days.setData(days.index(row, 2), QString("2026-12-01"), Qt::EditRole);
        }
        const QString daysFile = folder.path() + "/days.xlsx";
        check(toXlsxWriter::write(daysFile, whole, &days, QString(), nullptr).isEmpty(), "a workbook with dates is written");
        QProcess dayRows;
        dayRows.start(unzip, { "-p", daysFile, "xl/worksheets/sheet1.xml" });
        dayRows.waitForFinished(10000);
        const QString daySheet = QString::fromUtf8(dayRows.readAllStandardOutput());
        const auto cell = [&](const QString &at) { return QRegularExpression("<c r=\"" + at + "\"[^>]*>(.*?)</c>").match(daySheet).captured(0); };
        check(cell("A2").contains("<v>46357</v>") && !cell("A2").contains("inlineStr") && cell("A2").contains(" s=\""), "a date is a day of the sheet, with a format");
        check(cell("A3").contains("<v>46357.5625</v>"), "a date with a time is that moment");
        check(cell("A4").contains("<v>46357.56250289") , "a millisecond is kept");
        check(cell("A5").contains("1850-01-01") && cell("A6").contains("13:30:00.123456") && cell("A7").contains("01-DEC-26"),
              "a date before 1900, one finer than a millisecond and one in another form stay text");
        check(cell("B2").contains("2026-12-01") && !cell("B2").contains("<v>46357"), "the same text in a text column stays text");
    }
    else
        std::cout << "(no unzip here: the content of the sheet was not looked at)\n";

    // what a cell of a sheet may not hold: control characters are left out, a text past
    // 32,767 characters is cut, without splitting a character outside the BMP
    {
        bool stripped = false, cut = false;
        check(toXlsxWriter::cellText(QString::fromUtf8("a\x01" "b\tc\nd\re\x1f"), &stripped, &cut) == QString::fromUtf8("ab\tc\nd\re") && stripped && !cut,
              "control characters are left out, tab and line ends kept");
        stripped = cut = false;
        check(toXlsxWriter::cellText("plain", &stripped, &cut) == "plain" && !stripped && !cut, "an ordinary text is kept as it is");
        const QString emoji = QString::fromUtf8("\xF0\x9F\x98\x80");   // two UTF-16 units
        const QString longText = QString(32766, 'x') + emoji + "tail";
        const QString kept = toXlsxWriter::cellText(longText, &stripped, &cut);
        check(cut && kept.size() <= 32767 && !kept.back().isHighSurrogate(), "a long text is cut to what a cell holds, not inside a character");

        QStandardItemModel odd(2, 2);
        odd.setHorizontalHeaderLabels({ "#", "NOTE" });
        odd.setData(odd.index(0, 1), QString::fromUtf8("bell\x07" "here"), Qt::EditRole);
        odd.setData(odd.index(1, 1), QString(40000, 'y'), Qt::EditRole);
        QString notes;
        check(toXlsxWriter::write(folder.path() + "/odd.xlsx", whole, &odd, QString(), &notes).isEmpty(), "a workbook with odd cells is written");
        check(notes.contains("control characters") && notes.contains("row 2") && notes.contains("32,767") && notes.contains("row 3"),
              "what was changed to fit a sheet is said, with the place");
        // binary data (what a Qt driver hands over as bytes, in the role the
        // grid keeps the value in) as hexadecimal, as the grid shows it
        QStandardItemModel bin(1, 2);
        bin.setHorizontalHeaderLabels({ "#", "B" });
        bin.setData(bin.index(0, 1), QByteArray("\x00\x01\xff", 3), Qt::UserRole);
        bin.setData(bin.index(0, 1), QString::fromLatin1("\x01\xff"), Qt::EditRole);
        QString binNotes;
        const QString binFile = folder.path() + "/bin.xlsx";
        check(toXlsxWriter::write(binFile, whole, &bin, QString(), &binNotes).isEmpty() && binNotes.isEmpty(), "binary data is written, nothing to say");
        if (!QStandardPaths::findExecutable("unzip").isEmpty())
        {
            QProcess look;
            look.start(QStandardPaths::findExecutable("unzip"), { "-p", binFile, "xl/worksheets/sheet1.xml", "xl/sharedStrings.xml" });
            look.waitForFinished(10000);
            check(QString::fromUtf8(look.readAllStandardOutput()).contains("0001FF"), "binary data as hexadecimal");
        }
        QString none;
        toXlsxWriter::write(folder.path() + "/plain.xlsx", whole, &model, QString(), &none);
        check(none.isEmpty(), "nothing is said when nothing was changed");
    }

    toExportSettings chosen(toExportSettings::RowsSelected, toExportSettings::ColumnsSelected, 6, false, false, QString(), QString());
    chosen.selected = { model.index(1, 2), model.index(1, 3) };
    check(toXlsxWriter::write(folder.path() + "/part.xlsx", chosen, &model).isEmpty() && QFile::exists(folder.path() + "/part.xlsx"),
          "a selection is written as well");
    check(!toXlsxWriter::write(folder.path() + "/no/such/folder/x.xlsx", whole, &model).isEmpty(), "what cannot be written says so");
    // a name beyond any one code page (Windows: not in the system's code page)
    const QString named = folder.path() + QString::fromUtf8("/R\xC3\xA9sum\xC3\xA9 \xC4\x9F \xE6\x97\xA5\xE6\x9C\xAC.xlsx");
    check(toXlsxWriter::write(named, whole, &model).isEmpty() && QFile::exists(named), "a file whose name has letters of several languages");

    // A workbook that is there stays until the new one is whole.
    {
        const QString kept = folder.path() + "/kept.xlsx";
        check(toXlsxWriter::write(kept, whole, &model).isEmpty(), "a workbook to keep is written");
        const QByteArray before = bytesOf(kept);
        const auto partsLeft = [&]() { return QDir(folder.path()).entryList({ "*.part", ".*.part" }, QDir::Files | QDir::Hidden).size(); };

        LobModel lobs(3, 3);
        lobs.setHorizontalHeaderLabels({ "#", "ID", "DOC" });
        for (int row = 0; row < 3; ++row)
        {
            lobs.setData(lobs.index(row, 0), row + 1, Qt::EditRole);
            lobs.setData(lobs.index(row, 1), row + 10, Qt::EditRole);
        }
        Lob good("a text of the LOB", false, false), bad("a text of the LOB", false, true), badBytes("0123456789", true, true), goodBytes("\x01\x02", true, false);
        // a text that reads like an error's is data all the same
        lobs.setData(lobs.index(0, 2), QString("{could not be read: unavailable}"), Qt::EditRole);
        lobs.Lobs.insert(1, &good);
        lobs.Lobs.insert(2, &goodBytes);
        const QString readable = folder.path() + "/lobs.xlsx";
        check(toXlsxWriter::write(readable, whole, &lobs).isEmpty() && bytesOf(readable).startsWith("PK"), "LOBs that can be read are written");
        if (!unzip.isEmpty())
        {
            QProcess look;
            look.start(unzip, { "-p", readable, "xl/worksheets/sheet1.xml", "xl/sharedStrings.xml" });
            look.waitForFinished(10000);
            const QString texts = QString::fromUtf8(look.readAllStandardOutput());
            check(texts.contains("a text of the LOB") && texts.contains("0102") && texts.contains("{could not be read: unavailable}"),
                  "the LOB's whole text, the bytes as hexadecimal, and a text that only reads like an error");
        }
        // one that cannot: after a row that was written
        lobs.Lobs.insert(2, &bad);
        QString said = toXlsxWriter::write(kept, whole, &lobs);
        check(said.contains("could not be read") && said.contains("ORA-03113") && said.contains("row 4") && bytesOf(kept) == before && partsLeft() == 0,
              "a CLOB that cannot be read ends the export, says where, and leaves the workbook that was there");
        lobs.Lobs.insert(2, &badBytes);
        said = toXlsxWriter::write(kept, whole, &lobs);
        check(said.contains("could not be read") && bytesOf(kept) == before && partsLeft() == 0,
              "a BLOB that cannot be read does the same");
        said = toXlsxWriter::write(folder.path() + "/new.xlsx", whole, &lobs);
        check(!said.isEmpty() && !QFile::exists(folder.path() + "/new.xlsx") && partsLeft() == 0, "and no new file is made for it");

#ifndef Q_OS_WIN
        // The file cannot grow past a size, as on a disk that fills: at any
        // point of the writing the old workbook stays and the failure is said.
        struct rlimit was;
        getrlimit(RLIMIT_FSIZE, &was);
        std::signal(SIGXFSZ, SIG_IGN);
        for (const rlim_t most : { rlim_t(100), rlim_t(2048), rlim_t(4096), rlim_t(before.size() - 200), rlim_t(before.size() - 1) })
        {
            struct rlimit tight = was;
            tight.rlim_cur = most;
            setrlimit(RLIMIT_FSIZE, &tight);
            const QString full = toXlsxWriter::write(kept, whole, &model);
            setrlimit(RLIMIT_FSIZE, &was);
            const bool held = !full.isEmpty() && bytesOf(kept) == before && partsLeft() == 0;
            if (!held)
                std::cout << "  with files held to " << most << " bytes: said [" << qPrintable(full) << "], the workbook "
                          << (bytesOf(kept) == before ? "stayed" : "was replaced") << ", staged files left: " << partsLeft() << "\n";
            check(held, "a workbook that cannot be written whole is not put in the old one's place, and that is said");
        }
        std::signal(SIGXFSZ, SIG_DFL);
#endif
        // and one that can replaces it
        lobs.Lobs.insert(2, &goodBytes);
        check(toXlsxWriter::write(kept, whole, &lobs).isEmpty() && bytesOf(kept) != before && bytesOf(kept).startsWith("PK") && partsLeft() == 0,
              "a workbook written whole takes the old one's place");
    }

    std::cout << (failures ? "xlsx: failed\n" : "xlsx: ok\n");
    return failures ? 1 : 0;
}
