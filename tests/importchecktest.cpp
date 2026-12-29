// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks what the import of table data does between the file and the
// database: columns from dictionary rows, values converted and refused,
// formats suggested, mappings. No database: the dictionary rows are data.
#include "core/toimportcheck.h"

#include <QtCore/QCoreApplication>

#include <iostream>

using namespace toImport;

namespace
{
int failures = 0;

void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << qPrintable(what) << "\n";
        ++failures;
    }
}

toImportValue text(const QString &t) { return toImportValue::ofText(t); }
toImportValue num(const QString &t) { toImportValue v; v.kind = toImportValue::Number; v.text = t; return v; }
toImportValue day(int y, int m, int d) { toImportValue v; v.kind = toImportValue::Date; v.date = QDate(y, m, d); return v; }
toImportValue stamp(int y, int m, int d, int h, int mi, int s, int ms = 0)
{
    toImportValue v; v.kind = toImportValue::DateTime; v.date = QDate(y, m, d); v.time = QTime(h, mi, s, ms); return v;
}
toImportValue truth(bool b) { toImportValue v; v.kind = toImportValue::Boolean; v.truth = b; return v; }

// "=text", "NULL", or "!kind"
QString out(const Table &t, const Column &c, const toImportValue &v, const Transform &tr = Transform())
{
    const Converted r = convert(t, c, tr, v);
    if (r.failed != Failure::None)
        return "!" + QString::number(int(r.failed));
    return r.null ? QString("NULL") : "=" + r.text;
}
QString bad(Failure::Kind k) { return "!" + QString::number(int(k)); }

void expect(const QString &got, const QString &want, const QString &what)
{
    check(got == want, what + ": got " + got + ", wanted " + want);
}

void oracle()
{
    Table t;
    t.dialect = Oracle;
    const Column v20c = oracleColumn("NAME", "VARCHAR2", 80, 20, "C", "", "", "Y", false, "", "NO");
    check(v20c.kind == Column::Text && v20c.length == 20 && !v20c.bytes && v20c.type == "VARCHAR2(20 CHAR)", "VARCHAR2(20 CHAR)");
    const Column v5b = oracleColumn("CODE", "VARCHAR2", 5, 5, "B", "", "", "N", false, "", "NO");
    check(v5b.bytes && v5b.length == 5 && v5b.required() && v5b.type == "VARCHAR2(5 BYTE)", "VARCHAR2(5 BYTE) NOT NULL");
    const Column n82 = oracleColumn("SALARY", "NUMBER", 22, 0, "", "8", "2", "Y", false, "", "NO");
    check(n82.kind == Column::Number && n82.precision == 8 && n82.scale == 2 && n82.type == "NUMBER(8,2)", "NUMBER(8,2)");
    const Column n = oracleColumn("N", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO");
    const Column n6 = oracleColumn("ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO");
    const Column nneg = oracleColumn("H", "NUMBER", 22, 0, "", "5", "-2", "Y", false, "", "NO");
    const Column date = oracleColumn("HIRED", "DATE", 7, 0, "", "", "", "Y", false, "", "NO");
    check(date.kind == Column::DateTime && date.fraction == 0, "Oracle DATE keeps a time to the second");
    const Column ts3 = oracleColumn("AT", "TIMESTAMP(3)", 11, 0, "", "", "3", "Y", false, "", "NO");
    check(ts3.kind == Column::DateTime && ts3.fraction == 3, "TIMESTAMP(3)");
    const Column tstz = oracleColumn("AT", "TIMESTAMP(6) WITH TIME ZONE", 13, 0, "", "", "6", "Y", false, "", "NO");
    check(tstz.kind == Column::DateTime && tstz.fraction == 6, "TIMESTAMP(6) WITH TIME ZONE");
    const Column clob = oracleColumn("NOTE", "CLOB", 4000, 0, "", "", "", "Y", false, "", "NO");
    check(clob.kind == Column::Text && clob.length == -1, "CLOB has no limit");
    check(oracleColumn("B", "BLOB", 4000, 0, "", "", "", "Y", false, "", "NO").kind == Column::Unsupported, "BLOB is not loadable");
    check(oracleColumn("R", "RAW", 16, 0, "", "", "", "Y", false, "", "NO").kind == Column::Unsupported, "RAW is not loadable");
    check(oracleColumn("I", "NUMBER", 22, 0, "", "", "", "N", false, "ALWAYS", "NO").generated, "identity ALWAYS is generated");
    const Column byDefault = oracleColumn("I", "NUMBER", 22, 0, "", "", "", "N", false, "BY DEFAULT", "NO");
    check(!byDefault.generated && byDefault.hasDefault && !byDefault.required(), "identity BY DEFAULT has a default");
    check(oracleColumn("V", "NUMBER", 22, 0, "", "", "", "Y", true, "", "YES").generated, "a virtual column is generated");
    check(oracleColumn("F", "BINARY_DOUBLE", 8, 0, "", "", "", "Y", false, "", "NO").floating, "BINARY_DOUBLE floats");
    check(oracleByteCount("AL32UTF8") == Utf8 && oracleByteCount("WE8MSWIN1252") == OneByte && oracleByteCount("US7ASCII") == OneByte
          && oracleByteCount("JA16SJIS") == Utf8, "byte counts of character sets");

    // texts
    expect(out(t, v20c, text("abc")), "=abc", "a text");
    expect(out(t, v20c, text("  abc ")), "=  abc ", "spaces are data");
    Transform trim; trim.trim = true;
    expect(out(t, v20c, text("  abc "), trim), "=abc", "trim");
    expect(out(t, v20c, text("")), "NULL", "an empty text is NULL");
    Transform keep; keep.emptyIsNull = false;
    expect(out(t, v20c, text(""), keep), "NULL", "Oracle: an empty text is NULL whatever is chosen");
    expect(out(t, v20c, text(QString(21, 'x'))), bad(Failure::TooLong), "21 characters into 20");
    expect(out(t, v20c, text(QString(20, QChar(0xE9)))), "=" + QString(20, QChar(0xE9)), "20 accented characters into 20 CHAR");
    expect(out(t, v5b, text(QString(3, QChar(0xE9)))), bad(Failure::TooLong), "3 two-byte characters into 5 BYTE");
    Table oneByte = t; oneByte.byteCount = OneByte;
    expect(out(oneByte, v5b, text(QString(5, QChar(0xE9)))), "=" + QString(5, QChar(0xE9)), "5 characters into 5 BYTE of a one-byte set");
    Transform cutIt; cutIt.cutToFit = true;
    expect(out(t, v5b, text(QString(4, QChar(0xE9))), cutIt), "=" + QString(2, QChar(0xE9)), "cut to fit by bytes keeps whole characters");
    expect(out(t, v20c, text(QString::fromUtf8("\xF0\x9F\x98\x80").repeated(20))), "=" + QString::fromUtf8("\xF0\x9F\x98\x80").repeated(20), "20 characters beyond the basic plane are 20");
    expect(out(t, v5b, text("")), bad(Failure::Required), "required and empty");
    Transform word; word.nullWord = true;
    expect(out(t, v20c, text("null"), word), "NULL", "the word NULL");
    expect(out(t, v20c, text("null")), "=null", "the word NULL kept unless asked");
    Transform upper; upper.letters = Transform::Upper;
    expect(out(t, v20c, text("abc"), upper), "=ABC", "upper case");
    expect(out(t, v20c, num("1250.7500000000002")), "=1250.75", "a spreadsheet number into a text");
    expect(out(t, v20c, day(2024, 2, 29)), "=2024-02-29", "a date into a text");
    // ---- a CHECK that lists a column's values, as each database writes it
    {
        Table checked = t;
        Column flag = v5b;
        flag.name = "ACTIVE";
        checked.columns = { flag };
        expect(takeCheck(checked, "ACTIVE in ('Y','N')") ? checked.columns.at(0).allowed.join("|") : "no", "Y|N", "Oracle's condition");
        expect(out(checked, checked.columns.at(0), text("Y")), "=Y", "a value the check lets in");
        expect(out(checked, checked.columns.at(0), num("1")), bad(Failure::NotInList), "a value the check refuses fails here, not in the database");
        Table pg = checked;
        pg.dialect = PostgreSql;
        pg.columns[0].allowed.clear();
        pg.columns[0].name = "active";
        expect(takeCheck(pg, "((active = ANY (ARRAY['Y'::bpchar, 'N'::bpchar])))") ? pg.columns.at(0).allowed.join("|") : "no", "Y|N", "PostgreSQL's");
        pg.columns[0].allowed.clear();
        expect(takeCheck(pg, "(((active)::text = ANY ((ARRAY['Y'::character varying, 'it''s'::character varying])::text[])))") ? pg.columns.at(0).allowed.join("|") : "no",
               "Y|it's", "PostgreSQL's of a varchar, a quote in a value");
        Table my = checked;
        my.dialect = MySql;
        my.columns[0].allowed.clear();
        expect(takeCheck(my, "(`active` in (_utf8mb4'Y',_utf8mb4'N'))") ? my.columns.at(0).allowed.join("|") : "no", "Y|N", "MySQL's");
        my.columns[0].allowed.clear();
        expect(takeCheck(my, "(`ACTIVE` in (_latin1\\'Y\\',_latin1\\'N\\'))") ? my.columns.at(0).allowed.join("|") : "no", "Y|N", "MySQL's as its dictionary writes it");
        my.columns[0].allowed.clear();
        expect(takeCheck(my, "`ACTIVE` in ('Y','N')") ? my.columns.at(0).allowed.join("|") : "no", "Y|N", "MariaDB's");
        Table other = checked;
        other.columns[0].allowed.clear();
        expect(takeCheck(other, "ACTIVE in ('Y','N') or AMOUNT > 0") || takeCheck(other, "\"ACTIVE\" IS NOT NULL") || takeCheck(other, "length(ACTIVE) in (1, 2)")
               || takeCheck(other, "ACTIVE in (select x from y)") ? "taken" : "left", "left", "any other condition is left to the database");
    }
    // a number the sheet cut to 15 digits is never loaded as if its zeros were real
    expect(out(t, v20c, num("955504976602581000")), bad(Failure::DigitsLost), "an 18-digit number of a sheet, its last digits zeros: digits lost");
    expect(out(t, v20c, num("123456789012345")), "=123456789012345", "15 digits are whole");
    expect(out(t, v20c, num("759314808819773100")), bad(Failure::DigitsLost), "the same from a writer that kept the floating point number's own digits");
    expect(out(t, v20c, num("9007199254740993")), bad(Failure::DigitsLost), "16 digits above what a cell holds exactly");
    expect(out(t, v20c, num("1234567890123456")), "=1234567890123456", "16 digits a cell holds exactly are whole");
    expect(out(t, v20c, text("955504976602581000")), "=955504976602581000", "the same as a text is what the file says");
    // a fraction behind more than 15 digits: no sheet keeps both, and no digit of it is dropped on the way
    expect(out(t, n, num("1234567890123456.5")), bad(Failure::DigitsLost), "16 digits and a fraction: digits lost");
    expect(out(t, v20c, num("1234567890123456.5")), bad(Failure::DigitsLost), "the same into a column of characters");
    expect(out(t, n, num("12345678901234567.25")), bad(Failure::DigitsLost), "17 digits and a fraction");
    expect(out(t, n, num("123456789012345.5")), "=123456789012346", "15 digits and a fraction are rounded to 15");
    expect(out(t, n, num("999999999999999.5")), "=1000000000000000", "and carried");
    expect(out(t, n, num("0.1234567890123456")), "=0.123456789012346", "a fraction of 16 digits is rounded to 15");
    expect(shown(num("1234567890123456.5")), "1234567890123456.5", "shown as the file has it");
    toImportValue error = toImportValue::ofError("#N/A");
    expect(out(t, v20c, error), bad(Failure::CellError), "an error cell");

    // numbers
    expect(out(t, n82, text("1250.75")), "=1250.75", "a number");
    expect(out(t, n82, text(" 1250.750 ")), "=1250.75", "spaces and trailing zeros");
    expect(out(t, n82, text("1250.755")), bad(Failure::TooManyDecimals), "three decimals into two");
    expect(out(t, n82, text("1234567.5")), bad(Failure::TooManyDigits), "seven digits before the point into six");
    expect(out(t, n82, text("123456.78")), "=123456.78", "the widest that fits");
    expect(out(t, n82, text("-0.5")), "=-0.5", "negative");
    expect(out(t, n82, text("1E+3")), "=1000", "an exponent");
    expect(out(t, n82, text("1.5e-1")), "=0.15", "a negative exponent");
    expect(out(t, n82, text("abc")), bad(Failure::NotNumber), "not a number");
    expect(out(t, n82, text("1,250.75")), bad(Failure::NotNumber), "a thousands sign nobody named");
    Transform us; us.thousands = ","; us.currency = "$";
    expect(out(t, n82, text("$1,250.75"), us), "=1250.75", "currency and thousands");
    expect(out(t, n82, text("($1,250.75)"), us), "=-1250.75", "brackets are negative");
    Transform eu; eu.decimal = ','; eu.thousands = ".";
    expect(out(t, n82, text("1.250,75"), eu), "=1250.75", "comma as the decimal sign");
    // a thousands sign counts only where one stands: three digits behind it, none behind the decimal sign
    expect(out(t, n82, text("1250.75"), eu), bad(Failure::NotNumber), "a point with two digits behind it is no thousands sign");
    expect(out(t, n82, text("10.50"), eu), bad(Failure::NotNumber), "10.50 is not 1050");
    expect(out(t, n82, text("0.99"), eu), bad(Failure::NotNumber), "0.99 is not 99");
    expect(out(t, n82, text("1.234"), eu), "=1234", "a point with three digits behind it");
    expect(out(t, n82, text("1.234,5"), eu), "=1234.5", "thousands, then one decimal");
    expect(out(t, n82, text("1,234.5"), eu), bad(Failure::NotNumber), "a thousands sign behind the decimal sign");
    Transform plainUs; plainUs.thousands = ",";
    expect(out(t, n82, text("1,50"), plainUs), bad(Failure::NotNumber), "1,50 is not 150");
    expect(out(t, n82, text("12,5"), plainUs), bad(Failure::NotNumber), "12,5 is not 125");
    expect(out(t, n82, text("1,2,3"), plainUs), bad(Failure::NotNumber), "1,2,3 is not 123");
    expect(out(t, n82, text(",,5"), plainUs), bad(Failure::NotNumber), ",,5 is not 5");
    expect(out(t, n82, text("1234,567"), plainUs), bad(Failure::NotNumber), "four digits before the first sign");
    expect(out(t, n82, text("-12,345.5"), plainUs), "=-12345.5", "a sign before the groups");
    expect(out(t, n82, text("123,456"), plainUs), "=123456", "two groups of three");
    expect(out(t, n82, text("1,23,456"), plainUs), "=123456", "groups of two before the last three");
    expect(out(t, n82, text("1,23,45"), plainUs), bad(Failure::NotNumber), "groups of two need three digits at the end");
    check(convert(t, n82, plainUs, text("1,50")).reason.contains("thousands"), "the failure names the thousands sign");
    // a lone 0 in front of the sign is a decimal: nobody writes a thousands sign behind it
    expect(out(t, n82, text("0,125"), plainUs), bad(Failure::NotNumber), "0,125 is not 125");
    expect(out(t, n82, text("-0,125"), plainUs), bad(Failure::NotNumber), "-0,125 is not -125");
    expect(out(t, n82, text("$0,750"), us), bad(Failure::NotNumber), "$0,750 is not 750");
    expect(out(t, n82, text("(0,500)"), us), bad(Failure::NotNumber), "(0,500) is not -500");
    expect(out(t, n82, text("0.125"), eu), bad(Failure::NotNumber), "0.125 is not 125 where the point is the thousands sign");
    expect(out(t, n82, text("00,125"), plainUs), bad(Failure::NotNumber), "00,125 is not 125");
    expect(out(t, n82, text("012,500"), plainUs), bad(Failure::NotNumber), "012,500 is not 12500");
    expect(out(t, n82, text("0,125,000"), plainUs), bad(Failure::NotNumber), "0,125,000 is not 125000");
    check(convert(t, n82, plainUs, text("0,125")).reason.contains("thousands"), "the failure of 0,125 names the thousands sign");
    expect(out(t, n82, text("10,500"), plainUs), "=10500", "10,500 is a thousand still");
    expect(out(t, n82, text("100,000"), plainUs), "=100000", "100,000 is a thousand still");
    expect(out(t, n82, text("0.12"), plainUs), "=0.12", "0.12 where the point is the decimal sign");
    expect(out(t, n82, text("0,12"), eu), "=0.12", "0,12 where the comma is the decimal sign");
    expect(out(t, n82, text("0"), plainUs), "=0", "a 0 alone");
    Transform comma; comma.decimal = ',';
    expect(out(t, n82, text("1250.75"), comma), bad(Failure::NotNumber), "a point where the comma is the decimal sign");
    expect(out(t, n82, num("1250.7500000000002")), "=1250.75", "the noise of a binary double is rounded away");
    expect(out(t, n82, num("0.30000000000000004")), "=0.3", "0.1 + 0.2");
    expect(out(t, n6, num("999999")), "=999999", "a whole number");
    expect(out(t, n6, text("1.5")), bad(Failure::TooManyDecimals), "decimals into a whole number");
    expect(out(t, n6, num("1000000")), bad(Failure::TooManyDigits), "seven digits into six");
    expect(out(t, n, text("12345678901234567890123456789012345678")), "=12345678901234567890123456789012345678", "38 digits");
    expect(out(t, n, text("123456789012345678901234567890123456789")), bad(Failure::TooManyDigits), "39 digits");
    expect(out(t, nneg, text("1200")), "=1200", "NUMBER(5,-2) takes hundreds");
    expect(out(t, nneg, text("1250")), bad(Failure::TooManyDecimals), "NUMBER(5,-2) would round 1250");
    expect(out(t, n82, truth(true)), "=1", "true is 1");
    expect(out(t, n82, day(2024, 1, 1)), bad(Failure::NotNumber), "a date is no number");
    expect(out(t, n82, text("-0")), "=0", "no minus zero");

    // dates
    expect(out(t, date, day(2024, 2, 29)), "=2024-02-29 00:00:00", "a date into DATE");
    expect(out(t, date, stamp(2024, 2, 29, 13, 5, 9)), "=2024-02-29 13:05:09", "date and time into DATE");
    expect(out(t, date, stamp(2024, 2, 29, 13, 5, 9, 250)), bad(Failure::TimeLost), "milliseconds into DATE");
    expect(out(t, ts3, stamp(2024, 2, 29, 13, 5, 9, 250)), "=2024-02-29 13:05:09.250", "milliseconds into TIMESTAMP(3)");
    expect(out(t, date, text("2024-02-29")), "=2024-02-29 00:00:00", "ISO text");
    expect(out(t, date, text("2024-02-29 13:05:09")), "=2024-02-29 13:05:09", "ISO text with a time");
    expect(out(t, date, text("2024-02-29T13:05:09")), "=2024-02-29 13:05:09", "ISO text with T");
    expect(out(t, tstz, text("2024-02-29 13:05:09.123456")), "=2024-02-29 13:05:09.123456", "microseconds");
    expect(out(t, ts3, text("2024-02-29 13:05:09.123456")), bad(Failure::TimeLost), "microseconds into TIMESTAMP(3)");
    // a time with a zone: the import carries none, so the time is refused and not loaded as if it had none
    expect(out(t, tstz, text("2026-07-01T10:00:00Z")), bad(Failure::NotDate), "Z is a zone, and is not dropped");
    expect(out(t, tstz, text("2026-07-01 10:00:00.5 z")), bad(Failure::NotDate), "a small z behind a fraction");
    expect(out(t, date, text("2026-07-01 10:00Z")), bad(Failure::NotDate), "Z behind hours and minutes");
    expect(out(t, tstz, text("2026-07-01T10:00:00+02:00")), bad(Failure::NotDate), "an offset");
    check(convert(t, tstz, Transform(), text("2026-07-01T10:00:00Z")).reason.contains("zone \"Z\""), "the failure names Z as a zone");
    check(convert(t, tstz, Transform(), text("2026-07-01T10:00:00+02:00")).reason.contains("zone \"+02:00\""), "the failure names the offset");
    check(convert(t, tstz, Transform(), text("2026-07-01 10:00:00 -0500")).reason.contains("zone \"-0500\""), "an offset without its colon");
    check(convert(t, tstz, Transform(), text("2026-07-01 10:00:00 UTC")).reason.contains("zone \"UTC\""), "UTC written out");
    check(!convert(t, date, Transform(), text("2023-02-29 10:00:00Z")).reason.contains("zone"), "a date that is none is not blamed on its zone");
    check(!convert(t, date, Transform(), text("2023-02-29")).reason.contains("zone"), "nor is one without a zone");
    expect(out(t, date, text("2023-02-29")), bad(Failure::NotDate), "29 February of a common year");
    expect(out(t, date, text("29/02/2024")), bad(Failure::NotDate), "day first without the format");
    Transform dmy; dmy.dateFormat = "DD/MM/YYYY";
    expect(out(t, date, text("29/02/2024"), dmy), "=2024-02-29 00:00:00", "DD/MM/YYYY");
    expect(out(t, date, text("9/2/2024"), dmy), "=2024-02-09 00:00:00", "no leading zeros");
    expect(out(t, date, text("29/02/2024 1:05 pm"), dmy), "=2024-02-29 13:05:00", "a time behind a date whose format names none");
    expect(out(t, date, text("02/29/2024"), dmy), bad(Failure::NotDate), "month 29");
    expect(out(t, date, text("29/02/24"), dmy), bad(Failure::NotDate), "two digits for YYYY");
    Transform mon; mon.dateFormat = "DD-MON-YYYY";
    expect(out(t, date, text("29-feb-2024"), mon), "=2024-02-29 00:00:00", "DD-MON-YYYY");
    expect(out(t, date, text("29-September-2024"), mon), "=2024-09-29 00:00:00", "MON takes the whole name");
    Transform yy; yy.dateFormat = "DD-MON-YY";
    expect(out(t, date, text("01-JAN-49"), yy), "=2049-01-01 00:00:00", "YY 49");
    expect(out(t, date, text("01-JAN-50"), yy), "=1950-01-01 00:00:00", "YY 50");
    expect(out(t, date, text("01-JAN-2024"), yy), bad(Failure::NotDate), "four digits for YY");
    Transform full; full.dateFormat = "MM/DD/YYYY HH:MI:SS AM";
    expect(out(t, date, text("02/29/2024 12:00:00 AM"), full), "=2024-02-29 00:00:00", "12 AM is midnight");
    expect(out(t, date, text("02/29/2024 12:30:00 PM"), full), "=2024-02-29 12:30:00", "12 PM is noon");
    expect(out(t, date, text("02/29/2024"), full), "=2024-02-29 00:00:00", "the time may be left off");
    Transform compact; compact.dateFormat = "YYYYMMDD";
    expect(out(t, date, text("20240229"), compact), "=2024-02-29 00:00:00", "YYYYMMDD");
    expect(out(t, date, num("45351")), bad(Failure::NotDate), "a bare number is no date");
    expect(out(t, date, text("N"), dmy), bad(Failure::NotDate), "N is no date");
}

void mysql()
{
    Table t;
    t.dialect = MySql;
    const Column tiny = mysqlColumn("flag", "tinyint(1)", "", "3", "0", "", "YES", false, "", "");
    expect(out(t, tiny, text("127")), "=127", "tinyint 127");
    expect(out(t, tiny, text("128")), bad(Failure::OutOfRange), "tinyint 128");
    const Column utiny = mysqlColumn("n", "tinyint unsigned", "", "3", "0", "", "YES", false, "", "");
    expect(out(t, utiny, text("255")), "=255", "tinyint unsigned 255");
    expect(out(t, utiny, text("-1")), bad(Failure::OutOfRange), "tinyint unsigned -1");
    const Column big = mysqlColumn("n", "bigint", "", "19", "0", "", "NO", false, "auto_increment", "PRI");
    check(big.key && big.hasDefault && !big.required(), "auto_increment primary key");
    expect(out(t, big, text("9223372036854775807")), "=9223372036854775807", "bigint max");
    expect(out(t, big, text("9223372036854775808")), bad(Failure::OutOfRange), "bigint max + 1");
    // BIT is a whole number of as many bits
    const Column bit8 = mysqlColumn("flags", "bit(8)", "", "8", "", "", "YES", false, "", "");
    expect(out(t, bit8, text("255")), "=255", "bit(8) 255");
    expect(out(t, bit8, text("256")), bad(Failure::OutOfRange), "bit(8) 256");
    expect(out(t, bit8, text("-1")), bad(Failure::OutOfRange), "bit(8) -1");
    expect(out(t, bit8, text("b'101'")), bad(Failure::NotNumber), "bit(8), a bit literal as text");
    const Column bit1 = mysqlColumn("flag", "bit(1)", "", "1", "", "", "YES", false, "", "");
    expect(out(t, bit1, text("1")), "=1", "bit(1) 1");
    expect(out(t, bit1, text("2")), bad(Failure::OutOfRange), "bit(1) 2");
    const Column bit64 = mysqlColumn("mask", "bit(64)", "", "64", "", "", "YES", false, "", "");
    expect(out(t, bit64, text("18446744073709551615")), "=18446744073709551615", "bit(64) at its largest");
    expect(out(t, bit64, text("18446744073709551616")), bad(Failure::OutOfRange), "bit(64) one more");
    // a year has four digits: fewer are read as the server reads them
    const Column year = mysqlColumn("y", "year", "", "4", "0", "", "YES", false, "", "");
    for (const auto &each : QList<QPair<QString, QString>> { { "98", "=1998" }, { "00", "=2000" }, { "0", "=2000" }, { "01", "=2001" }, { "0000", "=0000" }, { " 69 ", "=2069" },
        { "2026", "=2026" } })
        expect(out(t, year, text(each.first)), each.second, qPrintable("year " + each.first));
    expect(out(t, year, text("2156")), bad(Failure::OutOfRange), "year 2156");
    expect(out(t, year, text("abc")), bad(Failure::NotNumber), "year abc");
    const Column dec = mysqlColumn("amount", "decimal(8,2) unsigned", "", "8", "2", "", "YES", false, "", "");
    expect(out(t, dec, text("-1.5")), bad(Failure::OutOfRange), "unsigned decimal");
    const Column vc = mysqlColumn("name", "varchar(40)", "40", "", "", "", "NO", false, "", "");
    Transform keep; keep.emptyIsNull = false;
    expect(out(t, vc, text(""), keep), "=", "MySQL keeps a text of no length when asked");
    expect(out(t, vc, text("")), bad(Failure::Required), "an empty cell into NOT NULL");
    const Column tinytext = mysqlColumn("t", "tinytext", "255", "", "", "", "YES", false, "", "");
    expect(out(t, tinytext, text(QString(128, QChar(0xE9)))), bad(Failure::TooLong), "tinytext counts bytes");
    const Column en = mysqlColumn("size", "enum('small','medium','it''s big')", "9", "", "", "", "YES", false, "", "");
    check(en.kind == Column::Enum && en.values == QStringList({ "small", "medium", "it's big" }), "enum values");
    expect(out(t, en, text("Medium")), "=medium", "enum in another case");
    expect(out(t, en, text("huge")), bad(Failure::NotInList), "not in the enum");
    const Column set = mysqlColumn("tags", "set('a','b','c')", "5", "", "", "", "YES", false, "", "");
    expect(out(t, set, text("a,c")), "=a,c", "set values");
    expect(out(t, set, text("a,d")), bad(Failure::NotInList), "not in the set");
    const Column d = mysqlColumn("d", "date", "", "", "", "", "YES", false, "", "");
    expect(out(t, d, stamp(2024, 2, 29, 0, 0, 0)), "=2024-02-29", "midnight into a date");
    expect(out(t, d, stamp(2024, 2, 29, 13, 0, 0)), bad(Failure::TimeLost), "a time into a date");
    const Column dt6 = mysqlColumn("at", "datetime(6)", "", "", "", "6", "YES", false, "", "");
    expect(out(t, dt6, text("2024-02-29 13:05:09.5")), "=2024-02-29 13:05:09.500000", "datetime(6)");
    const Column tm = mysqlColumn("t", "time", "", "", "", "0", "YES", false, "", "");
    expect(out(t, tm, text("13:05")), "=13:05:00", "a time");
    expect(out(t, tm, text("1:05:09 PM")), "=13:05:09", "a time with PM");
    expect(out(t, tm, text("25:00")), bad(Failure::NotTime), "25 o'clock");
    check(mysqlColumn("b", "blob", "65535", "", "", "", "YES", false, "", "").kind == Column::Unsupported, "blob");
    check(mysqlColumn("g", "int", "", "10", "0", "", "YES", false, "VIRTUAL GENERATED", "").generated, "generated column");
    check(mysqlColumn("j", "json", "", "", "", "", "YES", false, "", "").kind == Column::Other, "json is unchecked");
}

void postgres()
{
    Table t;
    t.dialect = PostgreSql;
    const Column vc = postgresColumn("name", "character varying(20)", "b", true, false, "", "", {});
    check(vc.kind == Column::Text && vc.length == 20 && vc.required(), "character varying(20) not null");
    Transform keep; keep.emptyIsNull = false;
    expect(out(t, vc, text(""), keep), "=", "PostgreSQL keeps a text of no length when asked");
    check(postgresColumn("t", "text", "b", false, false, "", "", {}).length == -1, "text has no limit");
    check(postgresColumn("c", "character", "b", false, false, "", "", {}).length == 1, "character is one");
    const Column i4 = postgresColumn("n", "integer", "b", false, false, "", "", {});
    expect(out(t, i4, text("2147483648")), bad(Failure::OutOfRange), "integer max + 1");
    expect(out(t, i4, text("-2147483648")), "=-2147483648", "integer min");
    const Column num82 = postgresColumn("n", "numeric(8,2)", "b", false, false, "", "", {});
    check(num82.precision == 8 && num82.scale == 2, "numeric(8,2)");
    const Column anyNum = postgresColumn("n", "numeric", "b", false, false, "", "", {});
    expect(out(t, anyNum, text("123456789012345678901234567890123456789012.5")), "=123456789012345678901234567890123456789012.5", "numeric without limits");
    const Column ts = postgresColumn("at", "timestamp(3) without time zone", "b", false, false, "", "", {});
    check(ts.kind == Column::DateTime && ts.fraction == 3, "timestamp(3)");
    check(postgresColumn("at", "timestamp with time zone", "b", false, false, "", "", {}).fraction == 6, "timestamptz keeps six digits");
    const Column tm = postgresColumn("t", "time without time zone", "b", false, false, "", "", {});
    check(tm.kind == Column::Time && tm.fraction == 6, "time");
    expect(out(t, tm, text("10:00:00")), "=10:00:00.000000", "a time of day");
    expect(out(t, tm, text("10:00:00Z")), bad(Failure::NotTime), "a time of day with Z");
    check(convert(t, tm, Transform(), text("10:00:00+02")).reason.contains("zone \"+02\""), "a time of day with an offset says so");
    const Column b = postgresColumn("ok", "boolean", "b", false, false, "", "", {});
    expect(out(t, b, text("Yes")), "=true", "yes");
    expect(out(t, b, text("f")), "=false", "f");
    expect(out(t, b, num("1")), "=true", "1");
    expect(out(t, b, truth(false)), "=false", "a boolean cell");
    expect(out(t, b, text("maybe")), bad(Failure::NotBoolean), "maybe");
    const Column mood = postgresColumn("mood", "mood", "e", false, false, "", "", { "sad", "ok", "happy" });
    expect(out(t, mood, text("ok")), "=ok", "an enum label");
    expect(out(t, mood, text("OK")), bad(Failure::NotInList), "PostgreSQL labels are as written");
    check(postgresColumn("id", "integer", "b", true, false, "a", "", {}).generated, "identity always");
    check(!postgresColumn("id", "integer", "b", true, false, "d", "", {}).required(), "identity by default");
    check(postgresColumn("g", "integer", "b", false, false, "", "s", {}).generated, "generated stored");
    check(postgresColumn("u", "uuid", "b", false, false, "", "", {}).kind == Column::Other, "uuid is unchecked");
    check(postgresColumn("a", "integer[]", "b", false, false, "", "", {}).kind == Column::Other, "an array is unchecked");
    check(postgresColumn("b", "bytea", "b", false, false, "", "", {}).kind == Column::Unsupported, "bytea");
}

void suggestions()
{
    const Column date = oracleColumn("D", "DATE", 7, 0, "", "", "", "Y", false, "", "NO");
    Suggestion s = suggest(date, { text("29/02/2024"), text("01/03/2024") });
    check(s.transform.dateFormat == "DD/MM/YYYY" && !s.ambiguous, "day first seen from a day over 12: " + s.transform.dateFormat);
    s = suggest(date, { text("02/29/2024"), text("03/01/2024") });
    check(s.transform.dateFormat == "MM/DD/YYYY" && !s.ambiguous, "month first: " + s.transform.dateFormat);
    s = suggest(date, { text("01/02/2024"), text("03/04/2024") });
    check(s.ambiguous, "no day over 12: ambiguous");
    s = suggest(date, { text("2024-02-29"), text("2024-03-01 10:00:00") });
    check(s.transform.dateFormat == "YYYY-MM-DD" && !s.ambiguous, "ISO: " + s.transform.dateFormat);
    s = suggest(date, { text("29-FEB-2024") });
    check(s.transform.dateFormat == "DD-MON-YYYY", "DD-MON-YYYY: " + s.transform.dateFormat);
    s = suggest(date, { text("29.02.2024") });
    check(s.transform.dateFormat == "DD.MM.YYYY", "DD.MM.YYYY: " + s.transform.dateFormat);

    const Column n = oracleColumn("N", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO");
    s = suggest(n, { text("1.250,75"), text("3,5") });
    check(s.transform.decimal == ',' && s.transform.thousands == ".", "comma decimal");
    s = suggest(n, { text("$1,250.75"), text("3.5") });
    check(s.transform.decimal == '.' && s.transform.thousands == "," && s.transform.currency == "$", "dollars with thousands");
    s = suggest(n, { text("1250.75"), text("3") });
    check(s.transform.decimal == '.' && s.transform.thousands.isEmpty() && !s.ambiguous, "plain numbers");
    s = suggest(n, { text("1,234"), text("5,678") });
    check(s.ambiguous, "1,234 is ambiguous");
    // a lone 0 in front of the sign settles what the sign is
    s = suggest(n, { text("0,125"), text("0,250"), text("12,500") });
    check(s.transform.decimal == ',' && !s.ambiguous, "0,125 makes the comma the decimal sign");
    s = suggest(n, { text("0.125"), text("0.250"), text("12.500") });
    check(s.transform.decimal == '.' && s.transform.thousands.isEmpty() && !s.ambiguous, "0.125 makes the point the decimal sign");
    s = suggest(n, { text("-0,125"), text("12,500") });
    check(s.transform.decimal == ',' && !s.ambiguous, "-0,125 makes the comma the decimal sign");
    // one value written the other way: no one format reads the column, and the note names both
    s = suggest(n, { text("1,234.50"), text("2,345.75"), text("0,125") });
    check(s.ambiguous && s.note.contains("1,234.50") && s.note.contains("0,125"), "amounts like 1,234.50 with a 0,125: in doubt, both named: " + s.note);
    s = suggest(n, { text("1.234,56"), text("2.345,67"), text("0.125") });
    check(s.ambiguous && s.note.contains("1.234,56") && s.note.contains("0.125"), "amounts like 1.234,56 with a 0.125: in doubt, both named: " + s.note);
    s = suggest(n, { text("10,234"), text("0") });
    check(s.ambiguous, "10,234 and a 0 alone are ambiguous still");
    s = suggest(n, { text("100,125"), text("20,500") });
    check(s.ambiguous, "a 0 behind other digits settles nothing");

    // Every value counts, wherever it stands and whatever its shape: the
    // format is settled only when one reading takes them all
    const auto many = [](int count, const QStringList &last)
    {
        QList<toImportValue> values;
        for (int i = 0; i < count; ++i)
            values << text(QString::number(100 + i % 800));
        for (const QString &one : last)
            values << text(one);
        return values;
    };
    s = suggest(n, { text("1.234"), text("12.500"), text("3.000-"), text("250") });
    check(s.ambiguous, "whole amounts with points, one of them negative behind: in doubt: " + s.note);
    s = suggest(n, { text("1.234"), text("12.500"), text("(3.000)"), text("250") });
    check(s.ambiguous, "the same with the negative in brackets: in doubt: " + s.note);
    s = suggest(n, { text("-3.000"), text("1.234") });
    check(s.ambiguous, "and with the minus in front: in doubt: " + s.note);
    s = suggest(n, many(1500, { "1.234", "12.500", "3.000" }));
    check(s.ambiguous && s.note.contains("1.234"), "1,500 amounts below a thousand, then 1.234: in doubt, the value named: " + s.note);
    s = suggest(n, many(1500, { "1.234", "12.500", "1.234.567" }));
    check(!s.ambiguous && s.transform.decimal == ',' && s.transform.thousands == ".", "1.234.567 can only be read with the point between thousands: settled: " + s.note);
    s = suggest(n, many(1500, { "1,234", "1,234,567.5" }));
    check(!s.ambiguous && s.transform.decimal == '.' && s.transform.thousands == ",", "1,234,567.5 settles the other way: " + s.note);
    s = suggest(n, { text("1.234"), text("12.500"), text("3.000"), text("n.a.") });
    check(s.ambiguous && s.note.contains("1.234") && !s.note.contains("n.a."), "a value that is no number says nothing: the others stay in doubt: " + s.note);
    s = suggest(n, many(200, { "n.a." }));
    check(!s.ambiguous && s.seen, "plain numbers and one that is none: nothing to choose, its row fails the check: " + s.note);
    s = suggest(n, { text("1,234.50"), text("x"), text("2,500") });
    check(!s.ambiguous && s.transform.decimal == '.' && s.transform.thousands == ",", "a format the other values settle stays settled: " + s.note);
    s = suggest(n, { text("n.a."), text("x") });
    check(s.ambiguous && s.note.contains("n.a."), "a column of nothing that is a number: in doubt, the first named: " + s.note);
    s = suggest(n, { text("1.234,5"), text("1,234.5") });
    check(s.ambiguous, "one value each way: in doubt: " + s.note);
    s = suggest(n, { text("$5"), text("€6") });
    check(s.ambiguous, "two currency signs: in doubt: " + s.note);
    s = suggest(n, many(50, {}));
    check(!s.ambiguous && s.seen && s.transform.decimal == '.' && s.transform.thousands.isEmpty(), "plain whole numbers: nothing to choose");
    s = suggest(n, { toImportValue(), text("  ") });
    check(!s.ambiguous && !s.seen, "no value: nothing said");
    s = suggest(oracleColumn("NAME", "VARCHAR2", 80, 20, "C", "", "", "Y", false, "", "NO"), { text("1.234"), text("01/02/2026") });
    check(!s.ambiguous && !s.seen, "a text column: nothing said, whatever it holds");
    // the word NULL is no value where the column's option says so
    {
        Transform words;
        words.nullWord = true;
        Reading reading(n, words);
        reading.add(text("12,5"), 2);
        reading.add(text("NULL"), 3);
        check(!reading.result().ambiguous && reading.result().transform.decimal == ',', "the word NULL says nothing of the format: " + reading.result().note);
        Reading plain(n, Transform());
        plain.add(text("12,5"), 2);
        plain.add(text("NULL"), 3);
        check(!plain.result().ambiguous && plain.result().transform.decimal == ',', "without the option it is a value that is no number, which says nothing either: " + plain.result().note);
        Reading both(n, Transform());
        both.add(text("12,5"), 2);
        both.add(text("12.5"), 3);
        check(both.result().ambiguous && both.result().note.contains("row 2") && both.result().note.contains("row 3"), "values are named with their rows: " + both.result().note);
    }

    s = suggest(date, { text("13/02/2026"), text("01/02/2026") });
    check(!s.ambiguous && s.transform.dateFormat == "DD/MM/YYYY", "a day over 12 anywhere settles day first: " + s.transform.dateFormat + " " + s.note);
    s = suggest(date, { text("01/02/2026"), text("03/04/2026"), text("n/a") });
    check(s.ambiguous && s.note.contains("day first") && !s.note.contains("n/a"), "dates and one that is none: it says nothing, day or month first stays in doubt: " + s.note);
    s = suggest(date, { text("13/02/2026"), text("n/a") });
    check(!s.ambiguous && s.transform.dateFormat == "DD/MM/YYYY", "a format the other dates settle stays settled: " + s.note);
    s = suggest(date, { text("2026-02-13"), text("13/02/2026") });
    check(s.ambiguous && s.note.contains("no format reads every date"), "dates no one format reads: in doubt: " + s.note);
    s = suggest(date, { text("n/a"), text("soon") });
    check(s.ambiguous && s.note.contains("n/a"), "a column of nothing that is a date: in doubt, the first named: " + s.note);
    s = suggest(date, { text("01/02/2026"), text("00/00/0000") });
    check(s.ambiguous, "a date of zeros: in doubt: " + s.note);
    s = suggest(date, { text("13/02/2026"), text("02/13/2026") });
    check(s.ambiguous, "one date each way: in doubt: " + s.note);
    s = suggest(date, { text("2026-02-13"), text("2026-02-14 10:30:00") });
    check(!s.ambiguous && s.transform.dateFormat == "YYYY-MM-DD", "two formats that read the same dates are one: " + s.transform.dateFormat);
}

void mappings()
{
    Table t;
    t.dialect = Oracle;
    t.columns << oracleColumn("EMPLOYEE_ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO")
              << oracleColumn("FIRST_NAME", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO")
              << oracleColumn("LAST_NAME", "VARCHAR2", 25, 25, "B", "", "", "N", false, "", "NO")
              << oracleColumn("HIRE_DATE", "DATE", 7, 0, "", "", "", "Y", false, "", "NO")
              << oracleColumn("FULL_NAME", "VARCHAR2", 46, 46, "B", "", "", "Y", true, "", "YES")
              << oracleColumn("PHOTO", "BLOB", 4000, 0, "", "", "", "Y", false, "", "NO");
    t.columns[0].key = true;

    Mapping m = mapByHeading(t, { "Last Name", "employee id", "Hire_Date", "Other" });
    check(m.sources.at(0).kind == Source::File && m.sources.at(0).column == 1 && m.sources.at(1).kind == Source::Nothing
          && m.sources.at(2).column == 0 && m.sources.at(3).column == 2 && m.keys.at(0) && !m.keys.at(1), "by heading");
    check(mappingProblems(t, m, Insert).isEmpty(), "that mapping can be loaded: " + mappingProblems(t, m, Insert).join("; "));

    m = mapByPosition(t, 6);
    check(m.sources.at(3).column == 3 && m.sources.at(4).kind == Source::Nothing && m.sources.at(5).kind == Source::Nothing,
          "by position skips what takes no value");

    // Toad's trap: the file lacks FIRST_NAME, mapped by position everything slides
    const QStringList headings = { "EMPLOYEE_ID", "LAST_NAME", "HIRE_DATE" };
    m = mapByPosition(t, 3);
    const QStringList off = misfits(t, m, headings);
    check(off.size() == 2 && off.first().contains("LAST_NAME") && off.first().contains("FIRST_NAME"), "the slide is seen: " + off.join("; "));
    check(misfits(t, mapByHeading(t, headings), headings).isEmpty(), "by heading nothing slides");

    m = mapByHeading(t, { "FIRST_NAME" });
    QStringList problems = mappingProblems(t, m, Insert);
    check(problems.size() == 2 && problems.at(0).contains("EMPLOYEE_ID") && problems.at(1).contains("LAST_NAME"), "required columns fed by nothing: " + problems.join("; "));
    m = mapByHeading(t, headings);
    m.sources[4].kind = Source::File;
    m.sources[4].column = 0;
    check(mappingProblems(t, m, Insert).size() == 1, "a generated column takes no source");
    m = mapByHeading(t, headings);
    m.sources[0].kind = Source::Sequence;
    m.sources[0].text = "HR.EMPLOYEES_SEQ";
    check(mappingProblems(t, m, Insert).isEmpty(), "a sequence feeds the key of an insert");
    check(!mappingProblems(t, m, Update).isEmpty(), "but finds no row to update");
    m = mapByHeading(t, headings);
    m.keys[0] = false;
    check(!mappingProblems(t, m, Delete).isEmpty(), "a delete needs a key");
    m = mapByHeading(t, headings);
    m.sources[1].kind = Source::Constant;
    m.sources[1].text = QString(21, 'x');
    check(mappingProblems(t, m, Insert).size() == 1, "a constant too long is said before any row");

    // a heading that is the name comes before one that only looks like it,
    // and where two could be meant none is taken
    {
        Table two;
        two.dialect = Oracle;
        two.columns << oracleColumn("A_B", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO")
                    << oracleColumn("AB", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO");
        const auto fed = [](const Mapping &given) {
            QStringList columns;
            for (const Source &s : given.sources)
                columns << (s.kind == Source::File ? QString::number(s.column) : QString("-"));
            return columns.join(",");
        };
        const auto said = [&](const QStringList &heads) { return undecided(two, mapByHeading(two, heads), heads).join("|"); };
        expect(fed(mapByHeading(two, { "AB", "A_B" })), "1,0", "each column gets the heading that is its name");
        expect(said({ "AB", "A_B" }), "|", "and nothing is in doubt");
        expect(fed(mapByHeading(two, { "ab", " a_b " })), "1,0", "case and spaces around it aside");
        expect(fed(mapByHeading(two, { "A B", "X" })), "-,-", "one heading that could be either column feeds neither");
        check(said({ "A B", "X" }).count("A B") == 2, "and both columns say so: " + said({ "A B", "X" }));
        Table one;
        one.dialect = Oracle;
        one.columns << oracleColumn("UNIT_PRICE", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO")
                    << oracleColumn("ID", "NUMBER", 22, 0, "", "", "", "Y", false, "", "NO");
        const QStringList both = { "Unit Price", "UnitPrice", "ID" };
        Mapping doubt = mapByHeading(one, both);
        expect(fed(doubt), "-,2", "two headings that could be one column: it gets neither");
        QStringList says = undecided(one, doubt, both);
        check(says.size() == 2 && says.at(0).contains("Unit Price") && says.at(0).contains("UnitPrice") && says.at(1).isEmpty(), "and it says so: " + says.join("|"));
        doubt.sources[0].kind = Source::File;
        doubt.sources[0].column = 1;
        check(undecided(one, doubt, both).join("").isEmpty(), "until the user has chosen one");
        expect(fed(mapByHeading(one, { "unit_price", "Unit Price", "id" })), "0,2", "the name itself wins over a look-alike");
        expect(fed(mapByHeading(one, { "ID", "ID", "UNIT_PRICE" })), "2,-", "the same heading twice feeds nothing");
        check(undecided(one, mapByHeading(one, { "ID", "ID", "UNIT_PRICE" }), { "ID", "ID", "UNIT_PRICE" }).at(1).contains("ID"), "and that is said");
    }

    // a file saved again with other columns: a source goes with its heading
    {
        Table people;
        people.dialect = Oracle;
        for (const char *name : { "ID", "FIRST_NAME", "LAST_NAME", "CITY" })
            people.columns << oracleColumn(name, "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO");
        const auto fed = [](const Mapping &given) {
            QStringList columns;
            for (const Source &s : given.sources)
                columns << (s.kind == Source::File ? QString::number(s.column) : s.kind == Source::Constant ? "=" + s.text : QString("-"));
            return columns.join(",");
        };
        const QStringList before = { "id", "first_name", "last_name", "city" };
        const Mapping byName = mapByHeading(people, before);
        QStringList lost;
        const auto again = [&](const Table &table, const Mapping &mapping, const QStringList &then, const QStringList &now)
        {
            lost.clear();
            return mapAgain(table, mapping, then, now, lost);
        };
        expect(fed(again(people, byName, before, { "id", "last_name", "first_name", "city" })), "0,2,1,3", "two columns changed places");
        check(lost.size() == 4 && lost.join("").isEmpty(), "and nothing is lost");
        expect(fed(again(people, byName, before, { "First Name", "title", "ID", "last_name", "city" })), "2,0,3,4", "matched by name again, spaces and all");
        expect(fed(again(people, byName, before, { "id", "vorname", "last_name", "city" })), "0,-,2,3", "a heading that is gone feeds nothing");
        check(lost.at(1).contains("first_name") && lost.at(0).isEmpty() && lost.at(2).isEmpty(), "and is named: " + lost.join("|"));
        {
            // saved once more before the user has chosen
            Mapping open = byName;
            open.sources[1] = Source();
            const QStringList without = { "id", "vorname", "last_name", "city" };
            QStringList waiting = lost;
            expect(fed(mapAgain(people, open, without, { "vorname", "id", "last_name", "city" }, waiting)), "1,-,2,3", "it still feeds nothing after another saving");
            check(waiting.at(1) == lost.at(1) && waiting.at(0).isEmpty(), "and still waits for the user");
            expect(fed(mapAgain(people, open, without, before, waiting)), "0,1,2,3", "until its heading is back");
            check(waiting.join("").isEmpty(), "then nothing waits");
        }
        expect(fed(again(people, byName, before, { "id", "first_name", "first_name", "last_name", "city" })), "0,-,3,4", "nor does one that is there twice");
        check(lost.at(1).contains("first_name"), "which is said too");
        Mapping own = mapByHeading(people, { "id", "given", "last_name", "town", "note" });
        own.sources[1].kind = Source::File;
        own.sources[1].column = 1;
        own.sources[3].kind = Source::Constant;
        own.sources[3].text = "Oslo";
        own.keys[0] = true;
        own.transforms[1].trim = true;
        const Mapping kept = again(people, own, { "id", "given", "last_name", "town", "note" }, { "note", "city", "last_name", "given", "id" });
        expect(fed(kept), "4,3,2,=Oslo", "the user's own choice goes with its heading, a constant stays");
        check(kept.keys.value(0) && kept.transforms.value(1).trim && lost.join("").isEmpty(), "with the key and the options");
        Mapping without = byName;
        without.sources[3] = Source();
        expect(fed(again(people, without, before, { "city", "id", "first_name", "last_name" })), "1,2,3,-", "a column the user left out stays out");
        expect(fed(again(people, mapByHeading(people, { "id", "first_name" }), { "id", "first_name" }, before)), "0,1,2,3", "one that had no heading is fed by the new one");
        const Mapping byPlace = mapByPosition(people, 3);
        expect(fed(again(people, byPlace, QStringList(3), QStringList())), "-,-,-,-", "without headings no place is taken for the same column");
        check(!lost.at(0).isEmpty() && !lost.at(2).isEmpty() && lost.at(3).isEmpty(), "and that is said of each that was fed");
        expect(fed(again(people, byPlace, QStringList(3), before)), "0,1,2,3", "headings put above the rows: by them");
    }

    // the table's columns changed since they were read: the mapping goes over by their names
    {
        Table was;
        was.dialect = Oracle;
        was.columns << oracleColumn("ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO")
                    << oracleColumn("CODE", "NUMBER", 22, 0, "", "6", "0", "Y", false, "", "NO")
                    << oracleColumn("NAME", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO");
        was.columns[0].key = true;
        Table now = was;
        check(now.sameAs(was), "a table read twice is the same");
        now.sequences << "HR.SOME_SEQ";
        check(now.sameAs(was), "whatever sequences the schema has by then");
        now.columns[1] = oracleColumn("CODE", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO");
        check(!now.sameAs(was), "a column of another type is another table to load into");
        now.columns[1].key = true;
        now.columns.insert(2, oracleColumn("CITY", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO"));
        const auto fed = [](const Mapping &given) {
            QStringList columns;
            for (int i = 0; i < given.sources.size(); ++i)
            {
                const Source &s = given.sources.at(i);
                columns << (s.kind == Source::File ? QString::number(s.column) : s.kind == Source::Constant ? "=" + s.text : QString("-"))
                           + (given.keys.value(i) ? "k" : "") + (given.transforms.value(i).trim ? "t" : "");
            }
            return columns.join(",");
        };
        const QStringList headings = { "id", "code", "name", "city" };
        QStringList gone;
        Mapping mine = mapByHeading(was, headings);
        mine.transforms[1].trim = true;
        expect(fed(mapOnto(was, mine, now, headings, gone)), "0k,1kt,3,2", "sources and options stay with their columns, a new column gets its heading, a new key is a key");
        mine.keys[0] = false;
        mine.sources[2].kind = Source::Constant;
        mine.sources[2].text = "x";
        expect(fed(mapOnto(was, mine, now, headings, gone)), "0,1kt,3,=x", "a key the user unticked stays unticked, a constant stays");
        mine.sources[2].kind = Source::File;
        mine.sources[2].column = 3;
        expect(fed(mapOnto(was, mine, now, headings, gone)), "0,1kt,-,3", "a new column does not take the file column another one is fed by");
        Table fewer = was;
        fewer.columns.removeAt(1);
        check(gone.isEmpty(), "with every column still there nothing is said to be gone");
        expect(fed(mapOnto(was, mapByHeading(was, headings), fewer, headings, gone)), "0k,2", "a column that is gone takes its source with it");
        check(gone.size() == 1 && gone.at(0).contains("CODE") && gone.at(0).contains("\"code\"") && gone.at(0).contains("into no column"),
              "and what fed it is said to be loaded into no column");
        // a key the user ticked, one column of it gone: the rest is no key
        Mapping ticked = mapByHeading(was, headings);
        ticked.keys[0] = false;
        ticked.keys[1] = ticked.keys[2] = true;
        gone.clear();
        expect(fed(mapOnto(was, ticked, fewer, headings, gone)), "0,2", "a ticked key that lost a column leaves no column a key");
        check(gone.size() == 1 && gone.at(0).contains("CODE") && gone.at(0).contains("part of the key"), "and the key column is said to be gone");
        Table renamed = was;
        renamed.columns[2] = oracleColumn("TITLE", "VARCHAR2", 20, 20, "B", "", "", "Y", false, "", "NO");
        gone.clear();
        expect(fed(mapOnto(was, ticked, renamed, headings, gone)), "0,1,-", "a renamed key column: no key, and the new name is fed by nothing");
        check(gone.size() == 1 && gone.at(0).contains("NAME"), "the old name is the one said to be gone");
        // a column without a source or a tick leaves quietly, and the key stays
        ticked.keys[2] = false;
        ticked.sources[2].kind = Source::Nothing;
        gone.clear();
        expect(fed(mapOnto(was, ticked, renamed, headings, gone)), "0,1k,-", "a column that fed nothing and was no key takes nothing with it");
        check(gone.isEmpty(), "and nothing is said of it");
    }

    // headings
    toImportRow h, r;
    h.values << text("EMPLOYEE_ID") << text("LAST_NAME");
    r.values << num("1") << text("King");
    check(looksLikeHeadings(t, { h, r }), "names of the table are headings");
    toImportRow h2;
    h2.values << text("Number") << text("Who");
    check(looksLikeHeadings(t, { h2, r }), "a text over numbers is a heading");
    toImportRow r2;
    r2.values << text("x") << text("y");
    check(!looksLikeHeadings(t, { r2, r2 }), "texts over texts are data");
    check(!looksLikeHeadings(t, { r, r }), "a number in the first row is data");
}

void checker()
{
    Table t;
    t.dialect = Oracle;
    t.columns << oracleColumn("ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO")
              << oracleColumn("NAME", "VARCHAR2", 5, 5, "B", "", "", "N", false, "", "NO")
              << oracleColumn("KIND", "VARCHAR2", 1, 1, "B", "", "", "Y", false, "", "NO");
    t.columns[0].key = true;
    Mapping m = mapByHeading(t, { "ID", "NAME" });
    m.sources[2].kind = Source::Constant;
    m.sources[2].text = "A";
    Checker c(t, m, Insert, 2);
    const auto row = [](qint64 number, const QList<toImportValue> &values)
    {
        toImportRow r;
        r.number = number;
        r.values = values;
        return r;
    };
    RowResult r = c.check(row(2, { text("1"), text("one") }));
    check(r.failures.isEmpty() && r.values.at(0).text == "1" && r.values.at(1).text == "one" && r.values.at(2).text == "A", "a good row");
    r = c.check(row(3, { text("1"), text("uno") }));
    check(r.failures.size() == 1 && r.failures.first().kind == Failure::Duplicate && r.failures.first().row == 3, "the key a second time");
    r = c.check(row(4, { text("x"), text("too long") }));
    check(r.failures.size() == 2 && r.failures.at(0).column == 0 && r.failures.at(1).kind == Failure::TooLong && r.failures.at(1).value == "too long", "two failures of one row");
    r = c.check(row(5, { text("5") }));
    check(r.failures.size() == 1 && r.failures.first().kind == Failure::RowShape && r.failures.first().column == -1, "a field short");
    toImportRow broken = row(6, { text("6"), text("six") });
    broken.problem = "a quote never closed";
    check(c.check(broken).failures.first().reason == "a quote never closed", "the reader's own problem");
    check(c.rows() == 5 && c.failingRows() == 4, "rows counted");
    const QList<Checker::Count> counts = c.counts();
    check(counts.size() == 4 && counts.first().column == -1 && counts.first().count == 2, "failures counted per column and kind");

    // the check reads every row both ways for the format of a number column
    {
        Table amounts;
        amounts.dialect = Oracle;
        amounts.columns << oracleColumn("ID", "NUMBER", 22, 0, "", "6", "0", "N", false, "", "NO")
                        << oracleColumn("AMOUNT", "NUMBER", 22, 0, "", "12", "3", "Y", false, "", "NO")
                        << oracleColumn("NAME", "VARCHAR2", 5, 5, "B", "", "", "Y", false, "", "NO");
        const Mapping byName = mapByHeading(amounts, { "ID", "AMOUNT", "NAME" });
        Checker whole(amounts, byName, Insert, 3);
        for (int i = 1; i <= 300; ++i)
            whole.check(row(i + 1, { text(QString::number(i)), text(QString::number(i)), text("a") }));
        QList<Suggestion> readings = whole.readings();
        check(readings.size() == 3 && readings.at(1).seen && !readings.at(1).ambiguous && !readings.at(2).seen, "300 plain amounts: settled; a text column has no reading");
        whole.check(row(302, { text("301"), text("3.000-"), text("a") }));
        readings = whole.readings();
        check(readings.at(1).ambiguous && readings.at(1).note.contains("3.000-") && readings.at(1).note.contains("row 302") && !readings.at(0).ambiguous,
              "and one 3.000- in row 302: that column is in doubt, the value and its row named: " + readings.at(1).note);
        // a number of a workbook is no text: it says nothing of a format
        Checker sheetNumbers(amounts, byName, Insert, -1);
        sheetNumbers.check(row(2, { num("1"), num("1234.5"), text("a") }));
        check(!sheetNumbers.readings().at(1).seen, "a workbook's number gives no reading");
    }

    // a sheet: rows end at their last cell
    Checker sheet(t, m, Insert, -1);
    r = sheet.check(row(2, { text("7") }));
    check(r.failures.size() == 1 && r.failures.first().kind == Failure::Required, "a short row of a sheet is empty cells");

    // update: the key may not be empty; a delete looks at the key only
    Checker update(t, m, Update, 2);
    toImportValue empty;
    r = update.check(row(2, { empty, text("x") }));
    check(r.failures.size() == 1 && (r.failures.first().kind == Failure::Required || r.failures.first().kind == Failure::KeyEmpty), "an empty key");
    Checker del(t, m, Delete, 2);
    r = del.check(row(2, { text("8"), text("far too long") }));
    check(r.failures.isEmpty(), "a delete does not look at the other columns");
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QString plain;
    check(plainNumber("+01.50", plain) && plain == "1.5", "plain +01.50");
    check(plainNumber(".5", plain) && plain == "0.5", "plain .5");
    check(plainNumber("1E+20", plain) && plain == "100000000000000000000", "plain 1E+20");
    check(plainNumber("12.5e-3", plain) && plain == "0.0125", "plain 12.5e-3");
    check(!plainNumber("1e", plain) && !plainNumber("", plain) && !plainNumber("1.2.3", plain) && !plainNumber("0x10", plain), "no numbers");
    oracle();
    mysql();
    postgres();
    suggestions();
    mappings();
    checker();
    if (failures)
        std::cout << failures << " checks failed\n";
    return failures ? 1 : 0;
}
