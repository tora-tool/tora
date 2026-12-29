// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Compare recipe measurements against expected.json. Verify that tests leave
// data intact and predict the applied result.
//
//   importstepstest <tests/import/assisted>

#include "core/toimportsteps.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int Failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++Failures;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
}

static QString text(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

static QJsonArray sorted(const QJsonArray &a, const QJsonArray &b = QJsonArray())
{
    QList<int> all;
    for (const QJsonValue &v : a)
        all << v.toInt();
    for (const QJsonValue &v : b)
        all << v.toInt();
    std::sort(all.begin(), all.end());
    QJsonArray out;
    for (int v : all)
        out << v;
    return out;
}

// the rows a list with ranges names
static QJsonArray spread(const QJsonArray &ranges)
{
    QJsonArray out;
    for (const QJsonValue &v : ranges)
    {
        if (v.isArray())
            for (int r = v.toArray().at(0).toInt(); r <= v.toArray().at(1).toInt(); ++r)
                out << r;
        else
            out << v.toInt();
    }
    return out;
}

static toImportRecipe::Step step(const QString &id, const QString &op, const QString &on, const QJsonObject &keys, const QJsonObject &where = QJsonObject())
{
    toImportRecipe::Step s;
    s.id = id;
    s.op = op;
    s.on = on;
    s.keys = keys;
    s.where = where;
    return s;
}

static bool addSource(toImportScratch &scratch, toImportRecipe &recipe, const QString &fixtures, const QString &id, const QString &file,
                      int header, int first)
{
    toXlsxReader reader;
    if (!reader.open(fixtures + "/" + file) || !reader.select(0))
        return false;
    const toImportScratch::Loaded loaded = scratch.loadSource(id, reader);
    if (!loaded.error.isEmpty())
        return false;
    toImportRecipe::Source source;
    source.id = id;
    source.kind = "xlsx";
    source.file = file;
    source.sha256 = QString(64, '0');
    source.sheet = "x";
    source.headerRow = header;
    source.firstRow = first;
    auto query = scratch.prepare(QString("SELECT * FROM src_%1 WHERE _row = %2").arg(id).arg(header));
    if (!query || !query->step())
        return false;
    for (int c = 1; c <= loaded.columns; ++c)
        source.columns << toImportRecipe::Column { QString("c%1").arg(c), c, query->text(2 * c - 1), "text" };
    recipe.sources << source;
    return true;
}

static QString one(toImportScratch &scratch, const QString &sql)
{
    auto query = scratch.prepare(sql);
    return query && query->step() ? (query->isNull(0) ? QString("<null>") : query->text(0)) : QString("<none>");
}

static void statics()
{
    QDate d;
    QTime t;
    bool has;
    check(toImportSteps::readDate("20260315", "YYYYMMDD", 0, d, t, has) && d == QDate(2026, 3, 15) && !has, "YYYYMMDD");
    check(!toImportSteps::readDate("2026315", "YYYYMMDD", 0, d, t, has), "a format without separators takes all its digits");
    check(!toImportSteps::readDate("03152026", "YYYYMMDD", 0, d, t, has), "a month that is none");
    check(toImportSteps::readDate("03152026", "MMDDYYYY", 0, d, t, has) && d == QDate(2026, 3, 15), "MMDDYYYY");
    check(!toImportSteps::readDate("03152026", "DDMMYYYY", 0, d, t, has), "a day over 12 reads one way only");
    check(toImportSteps::readDate("03052026", "DDMMYYYY", 0, d, t, has) && d == QDate(2026, 5, 3), "and one under 13 both ways");
    check(toImportSteps::readDate("5.3.2026", "DD.MM.YYYY", 0, d, t, has) && d == QDate(2026, 3, 5), "one digit before a separator");
    check(toImportSteps::readDate(" 05/03/2026 ", "DD/MM/YYYY", 0, d, t, has), "spaces at the ends");
    check(!toImportSteps::readDate("05/03/2026 x", "DD/MM/YYYY", 0, d, t, has), "the whole text");
    check(!toImportSteps::readDate("30.02.2026", "DD.MM.YYYY", 0, d, t, has), "a date that does not exist");
    check(toImportSteps::readDate("5 Mar 2026", "DD MON YYYY", 0, d, t, has) && d == QDate(2026, 3, 5), "MON");
    check(toImportSteps::readDate("March 5, 2026", "MONTH DD, YYYY", 0, d, t, has) && d == QDate(2026, 3, 5), "MONTH");
    check(toImportSteps::readDate("2026-03-05 14:07:09", "YYYY-MM-DD HH24:MI:SS", 0, d, t, has) && has && t == QTime(14, 7, 9), "a time");
    check(toImportSteps::readDate("03/05/2026 2:07 PM", "MM/DD/YYYY HH:MI AM", 0, d, t, has) && t == QTime(14, 7), "AM and PM");
    check(!toImportSteps::readDate("05.03.26", "DD.MM.YY", 0, d, t, has), "a two-digit year without its hundred years");
    check(toImportSteps::readDate("05.03.49", "DD.MM.YY", 1950, d, t, has) && d.year() == 2049, "49 from 1950");
    check(toImportSteps::readDate("05.03.50", "DD.MM.YY", 1950, d, t, has) && d.year() == 1950, "50 from 1950");
    check(toImportSteps::dayMonthExchanged("MM/DD/YYYY") == "DD/MM/YYYY" && toImportSteps::dayMonthExchanged("YYYY-MON-DD").isEmpty(), "exchanged");

    QString plain;
    QStringList forms;
    const QJsonObject us { { "decimal", "." }, { "thousands", "," }, { "currency", QJsonArray { "$", "USD" } }, { "parentheses", true },
                           { "trailing_minus", true }, { "percent", "fraction" } };
    const QJsonObject eu { { "decimal", "," }, { "thousands", "." } };
    check(toImportSteps::readNumber("1,250.50", us, plain, forms) && plain == "1250.5" && forms == QStringList({ "thousands" }), "thousands", plain);
    check(toImportSteps::readNumber("$ 1,250.00", us, plain, forms) && plain == "1250" && forms.contains("currency"), "currency", plain);
    check(toImportSteps::readNumber("(123.40)", us, plain, forms) && plain == "-123.4", "parentheses", plain);
    check(toImportSteps::readNumber("123-", us, plain, forms) && plain == "-123", "a minus behind", plain);
    check(toImportSteps::readNumber("12.5%", us, plain, forms) && plain == "0.125", "percent as a fraction", plain);
    check(toImportSteps::readNumber("5%", us, plain, forms) && plain == "0.05", "a small percent", plain);
    check(toImportSteps::readNumber("007", us, plain, forms) && plain == "7" && forms == QStringList({ "plain" }), "plain", plain);
    check(toImportSteps::readNumber("1.234,56", eu, plain, forms) && plain == "1234.56", "European", plain);
    check(!toImportSteps::readNumber("1.234,56", us, plain, forms), "European read the American way");
    check(!toImportSteps::readNumber("12,34.5", us, plain, forms), "a separator of thousands in the wrong place");
    // a lone 0 in front of the sign is a decimal: the rule of the import window's check
    check(!toImportSteps::readNumber("0,125", us, plain, forms), "0,125 is not 125");
    check(!toImportSteps::readNumber("-0,500", us, plain, forms), "-0,500 is not -500");
    check(!toImportSteps::readNumber("$0,750", us, plain, forms), "$0,750 is not 750");
    check(!toImportSteps::readNumber("0.125", eu, plain, forms), "0.125 is not 125 where the point is the thousands sign");
    check(toImportSteps::readNumber("0,125", eu, plain, forms) && plain == "0.125", "0,125 where the comma is the decimal sign", plain);
    check(toImportSteps::readNumber("10,500", us, plain, forms) && plain == "10500", "10,500 is a thousand still", plain);
    check(toImportSteps::readNumber("100,000.5", us, plain, forms) && plain == "100000.5", "100,000.5", plain);
    check(!toImportSteps::readNumber("1,2345", us, plain, forms), "four digits behind the sign");
    check(!toImportSteps::readNumber("N/A", us, plain, forms) && !toImportSteps::readNumber("", us, plain, forms)
          && !toImportSteps::readNumber("1e5", us, plain, forms) && !toImportSteps::readNumber("12 apples", us, plain, forms), "what is no number");
    check(toImportSteps::readNumber("1.234", us, plain, forms) && plain == "1.234" && toImportSteps::readNumber("1.234", eu, plain, forms) && plain == "1234",
          "1.234 reads both ways");

    check(toImportSteps::shapeOf("AB-12.x") == "AA-99.A", "shape");
    // for a reader who may see no value of the files: counts, shapes, and the names of columns
    {
        const QJsonObject evidence
        {
            { "rows_in", 12 }, { "earliest", "2026-01-05" }, { "smallest", "-50.00" }, { "keys", "not derived" },
            { "columns", QJsonArray { "Name", "Amount" } }, { "unmatched_distinct", QJsonArray { "Acme", "Bolt Ltd" } },
            { "samples", QJsonArray { QJsonObject { { "row", 4 }, { "column", "c2" }, { "before", "Acme " }, { "after", "ACME" } } } },
            { "conflicts", QJsonArray { QJsonObject { { "key", QJsonArray { "9001", "Acme" } }, { "rows", QJsonArray { 4, 5 } }, { "differ", QJsonArray { "c3" } } } } },
            { "pairs", QJsonArray { QJsonObject { { "before", "N/A" }, { "after", "" }, { "rows", 2 } } } },
            { "by_pair", QJsonArray { QJsonObject { { "from", "Acme" }, { "to", "ACME Inc" }, { "rows", 2 } } } },
            { "by_word", QJsonObject { { "N/A", 2 }, { "n/a", 1 }, { "none", 3 } } },
            { "by_format", QJsonObject { { "YYYYMMDD", 3 }, { "MMDDYYYY", 1 } } },
            { "found", QJsonObject { { "no-break space", QJsonObject { { "values", 1 } } } } }
        };
        const QJsonObject shapes = toImportSteps::shapesOnly(evidence);
        const QString all = text(shapes);
        check(!all.contains("Acme", Qt::CaseInsensitive) && !all.contains("Bolt") && !all.contains("2026") && !all.contains("50.00") && !all.contains("9001")
              && !all.contains("N/A", Qt::CaseInsensitive) && !all.contains("none"), "no value of the file is left in the evidence", all);
        check(shapes.value("rows_in").toInt() == 12 && shapes.value("earliest").toString() == "9999-99-99" && shapes.value("smallest").toString() == "-99.99"
              && shapes.value("unmatched_distinct").toArray() == QJsonArray { "AAAA", "AAAA AAA" }
              && shapes.value("samples").toArray().at(0).toObject() == QJsonObject { { "row", 4 }, { "column", "c2" }, { "before", "AAAA " }, { "after", "AAAA" } }
              && shapes.value("conflicts").toArray().at(0).toObject().value("key").toArray() == QJsonArray { "9999", "AAAA" }
              && shapes.value("conflicts").toArray().at(0).toObject().value("rows").toArray() == QJsonArray { 4, 5 }
              && shapes.value("by_pair").toArray().at(0).toObject() == QJsonObject { { "from", "AAAA" }, { "to", "AAAA AAA" }, { "rows", 2 } },
              "counts and shapes are given in their place", all);
        check(shapes.value("columns").toArray() == QJsonArray { "Name", "Amount" } && shapes.value("keys").toString() == "not derived"
              && shapes.value("conflicts").toArray().at(0).toObject().value("differ").toArray() == QJsonArray { "c3" }
              && shapes.value("by_format").toObject() == evidence.value("by_format").toObject() && shapes.value("found").toObject() == evidence.value("found").toObject()
              && shapes.value("by_word").toObject() == QJsonObject { { "A/A", 3 }, { "AAAA", 3 } },
              "the names of columns, formats and kinds stay, and words of one shape are counted together", all);
    }
    const QStringList how { "trim", "runs", "case", "invisible" };
    check(toImportSteps::compared(QString::fromUtf8("  Jon\xc2\xa0 Smith\xe2\x80\x8b LTD "), how) == toImportSteps::compared("jon smith ltd", how),
          "compared", toImportSteps::compared(QString::fromUtf8("  Jon\xc2\xa0 Smith\xe2\x80\x8b LTD "), how));
    check(toImportSteps::compared("Smith, Jon Ltd.", { "punctuation", "case" }) == "smith jon ltd", "punctuation",
          toImportSteps::compared("Smith, Jon Ltd.", { "punctuation", "case" }));
    check(toImportSteps::charactersIn(QString::fromUtf8("a\xc2\xa0" "b\xe2\x80\x9c")) == QStringList({ "nbsp", "curly_quotes" }), "characters named");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
    {
        printf("usage: importstepstest <tests/import/assisted>\n");
        return 2;
    }
    const QString fixtures = QString::fromLocal8Bit(argv[1]);
    statics();

    QFile truth(fixtures + "/expected.json");
    check(truth.open(QIODevice::ReadOnly), "expected.json");
    const QJsonObject expected = QJsonDocument::fromJson(truth.readAll()).object();
    const QJsonObject planted = expected.value("orders").toObject().value("planted_rows").toObject();

    QTemporaryDir temp;
    toImportScratch scratch;
    toImportRecipe recipe;
    check(scratch.create(temp.filePath("scratch")), "scratch", scratch.error());
    check(addSource(scratch, recipe, fixtures, "customers", "customers.xlsx", 4, 5) && addSource(scratch, recipe, fixtures, "orders", "orders.xlsx", 3, 4),
          "the sources");
    toImportSteps steps(scratch, recipe);
    check(steps.start().isEmpty(), "start");
    check(steps.rows("orders") == 309 && steps.rows("customers") == 40, "the rows of the blocks", QString::number(steps.rows("orders")));
    check(steps.columns("orders").size() == 8 && steps.columns("orders").at(2).heading == "Customer", "the columns with their headings");
    const int generation = steps.generation();

    // ---- a test changes nothing
    toImportRecipe::Step skip = step("s1", "skip_rows", "orders", { { "why", "subtotal" } },
                                     { { "column", "c2" }, { "matches", "^(Subtotal|Total)\\b" } });
    toImportSteps::Outcome out = steps.test(skip);
    check(out.ok() && out.cls == "judgment" && out.evidence.value("rows_matched").toInt() == 12 && out.evidence.value("rows_out").toInt() == 297
          && out.evidence.value("rows_in").toInt() == 309, "skip_rows measured", out.error + text(out.evidence));
    check(spread(out.evidence.value("rows").toArray()) == sorted(planted.value("subtotal_rows").toArray(), planted.value("total_row").toArray()),
          "the rows it would skip are the rows planted", text(out.evidence));
    check(steps.rows("orders") == 309 && steps.generation() == generation, "a test changes nothing");
    out = steps.apply(skip);
    check(out.ok() && steps.rows("orders") == 297 && steps.generation() == generation + 1 && out.evidence.value("rows_out").toInt() == 297,
          "applied, it does what the test said", out.error);
    check(one(scratch, "SELECT COUNT(*) FROM src_orders") == "311", "the source's own rows stay");

    // ---- dates: two formats in one column, some real dates, two unreadable
    toImportRecipe::Step dates = step("s2", "date_format", "orders", { { "column", "c1" }, { "from", QJsonArray { "YYYYMMDD", "MMDDYYYY" } },
                                                                       { "to", "YYYY-MM-DD" } });
    out = steps.test(dates);
    const QJsonObject by = out.evidence.value("by_format").toObject();
    check(out.ok() && by.value("YYYYMMDD").toInt() == planted.value("date_yyyymmdd_text").toArray().size()
          && by.value("MMDDYYYY").toInt() == planted.value("date_mmddyyyy_text").toArray().size()
          && out.evidence.value("dates_already").toInt() == planted.value("date_real_cells").toArray().size()
          && out.evidence.value("failed").toInt() == 2 && out.evidence.value("rows_failed").toInt() == 2, "date_format measured",
          out.error + text(out.evidence));
    check(out.evidence.value("ambiguous").toInt() == planted.value("date_mmddyyyy_also_reads_ddmmyyyy").toArray().size()
          && out.evidence.value("settled_by").toObject().value("MMDDYYYY").toInt()
          == planted.value("date_mmddyyyy_text").toArray().size() - planted.value("date_mmddyyyy_also_reads_ddmmyyyy").toArray().size()
          && out.cls == "mechanical", "the dates that read two ways are settled by the ones that read one way", text(out.evidence) + out.cls);
    {
        QJsonArray failed;
        for (const QJsonValue &sample : out.evidence.value("samples").toArray())
            if (!sample.toObject().contains("after"))
                failed << sample.toObject().value("row");
        check(failed == planted.value("date_unreadable").toArray(), "the failures come first in the samples, with their rows", text(out.evidence));
    }
    {
        // every date reads two ways and nothing settles it: a judgment
        toImportRecipe::Step few = dates;
        few.id = "s20";
        few.keys["from"] = QJsonArray { "MMDDYYYY" };
        QJsonArray rows;
        for (const QJsonValue &row : planted.value("date_mmddyyyy_also_reads_ddmmyyyy").toArray())
            rows << row;
        few.where = QJsonObject { { "rows", rows } };
        const toImportSteps::Outcome undecided = steps.test(few);
        check(undecided.ok() && undecided.cls == "judgment" && undecided.evidence.value("settled_by").toObject().value("MMDDYYYY").toInt() == 0
              && undecided.evidence.value("ambiguous_differ").toInt() > 0, "nothing settles them: a judgment", text(undecided.evidence) + undecided.cls);
    }
    check(steps.apply(dates).ok() && one(scratch, "SELECT COUNT(*) FROM w_orders WHERE k1 = 'd' AND c1 GLOB '20[0-9][0-9]-[0-9][0-9]-[0-9][0-9]'") == "295"
          && one(scratch, "SELECT COUNT(*) FROM w_orders WHERE k1 = 't'") == "2", "applied: 295 dates in one form, 2 left as they were");
    {
        toImportRecipe::Step two = step("s21", "date_format", "customers", { { "column", "c5" }, { "from", QJsonArray { "DD.MM.YY" } }, { "to", "YYYY-MM-DD" } });
        check(!steps.test(two).ok(), "a two-digit year without its hundred years is refused");
    }

    // ---- characters that cannot be seen, named and counted
    toImportRecipe::Step clean = step("s3", "clean_characters", "orders", { { "columns", QJsonArray { "c3", "c8" } }, { "to_space", QJsonArray { "nbsp", "line_break" } },
                                                                             { "remove", QJsonArray { "zero_width" } } });
    out = steps.test(clean);
    const QJsonObject found = out.evidence.value("found").toObject();
    check(out.ok() && out.cls == "mechanical" && found.value("nbsp").toObject().value("values").toInt() == planted.value("customer_nbsp").toArray().size()
          && found.value("line_break").toObject().value("values").toInt() == planted.value("notes_line_break").toArray().size(),
          "clean_characters measured", out.error + text(out.evidence));
    check(steps.apply(clean).ok() && one(scratch, QString::fromUtf8("SELECT COUNT(*) FROM w_orders WHERE c3 LIKE '%\xc2\xa0%'")) == "0", "applied");
    {
        toImportRecipe::Step look = step("s22", "clean_characters", "orders", { { "columns", QJsonArray { "c3" } }, { "to_plain", QJsonArray { "curly_quotes" } } });
        check(steps.test(look).cls == "judgment", "look-alikes are a judgment");
        look.keys = QJsonObject { { "columns", QJsonArray { "c3" } }, { "remove", QJsonArray { "curly_quotes" } } };
        check(!steps.test(look).ok(), "and are not removed");
    }
    toImportRecipe::Step trim = step("s4", "trim", "orders", { { "columns", QJsonArray { "c3" } }, { "what", "ends_and_runs" } });
    out = steps.apply(trim);
    check(out.ok() && out.cls == "mechanical" && out.evidence.value("rows_changed").toInt() >= planted.value("customer_trailing_space").toArray().size(),
          "trim", out.error + text(out.evidence));

    // ---- words that mean nothing, and numbers written as text
    toImportRecipe::Step words = step("s5", "empty_words", "orders", { { "columns", QJsonArray { "c4" } }, { "words", QJsonArray { "N/A", "n/a", "-", "TBD", "tbd" } } });
    out = steps.apply(words);
    check(out.ok() && out.evidence.value("rows_changed").toInt() == planted.value("qty_empty_words").toArray().size(), "empty_words",
          out.error + text(out.evidence));
    toImportRecipe::Step price = step("s6", "number_format", "orders", { { "column", "c5" }, { "decimal", "." }, { "thousands", "," },
                                                                         { "currency", QJsonArray { "$", "USD" } } });
    out = steps.test(price);
    check(out.ok() && out.evidence.value("by_form").toObject().value("currency").toInt() == planted.value("price_currency_text").toArray().size()
          && out.evidence.value("failed").toInt() == 0 && out.cls == "mechanical", "number_format measured", out.error + text(out.evidence) + out.cls);
    check(steps.apply(price).ok() && one(scratch, "SELECT COUNT(*) FROM w_orders WHERE k5 <> 'n'") == "0", "applied: every price a number");
    toImportRecipe::Step amount = step("s7", "number_format", "orders", { { "column", "c6" }, { "decimal", "." }, { "thousands", "," }, { "parentheses", true } });
    out = steps.apply(amount);
    check(out.ok() && out.evidence.value("by_form").toObject().value("parentheses").toInt() == planted.value("amount_parentheses").toArray().size(),
          "amounts in parentheses", out.error + text(out.evidence));
    // the sheet's own total line is the sum of what is left: a rehearsal checks against it
    check(one(scratch, "SELECT printf('%.2f', SUM(CAST(c6 AS REAL))) FROM w_orders")
          == QString::number(expected.value("orders").toObject().value("sum_of_order_rows").toDouble(), 'f', 2), "the amounts add up to the sheet's total",
          one(scratch, "SELECT printf('%.2f', SUM(CAST(c6 AS REAL))) FROM w_orders"));

    // ---- duplicates: two rows the same, two that disagree
    toImportRecipe::Step dup = step("s8", "drop_duplicates", "orders", { { "columns", QJsonArray { "c2" } }, { "keep", "first" } });
    out = steps.test(dup);
    const QJsonArray conflicts = out.evidence.value("conflicts").toArray();
    check(out.ok() && out.evidence.value("groups").toInt() == 2 && out.evidence.value("rows_dropped").toInt() == 2 && !out.evidence.value("exact").toBool()
          && out.cls == "judgment" && conflicts.size() == 1 && conflicts.at(0).toObject().value("rows").toArray() == planted.value("ref_conflicting_duplicate_rows").toArray(),
          "drop_duplicates: the rows that disagree are named, and it is a judgment", out.error + text(out.evidence));
    {
        toImportRecipe::Step whole = step("s23", "drop_duplicates", "orders", { { "columns", QJsonArray() }, { "keep", "first" } });
        const toImportSteps::Outcome same = steps.test(whole);
        check(same.ok() && same.evidence.value("exact").toBool() && same.cls == "mechanical" && same.evidence.value("rows_dropped").toInt() == 1,
              "whole rows that are the same: mechanical", same.error + text(same.evidence));
    }

    // ---- names to keys
    const QJsonArray compare { "trim", "runs", "case", "invisible" };
    toImportRecipe::Step lookup = step("s9", "lookup", "orders", { { "column", "c3" }, { "from", QJsonObject { { "source", "customers" }, { "key", QJsonArray { "c2" } },
                                                                                                                  { "take", QJsonArray { "c1" } } } },
                                                                   { "compare", compare }, { "unmatched", "keep_empty" } });
    out = steps.test(lookup);
    check(out.ok() && lookup.keys.value("makes").toArray() == QJsonArray { "c9" }, "the test names the column a lookup makes", out.error + text(lookup.keys));
    QJsonArray unmatched = out.evidence.value("unmatched_distinct").toArray();
    check(out.evidence.value("unmatched_rows").toInt() == 8 && unmatched.size() == 2 && unmatched.contains("Jon Smith Ltd") && unmatched.contains("Quince Trading")
          && out.evidence.value("matched_exact").toInt() == 289 && out.evidence.value("many").toArray().isEmpty() && !out.stopped && out.cls == "judgment",
          "lookup measured: the two names that match nothing", text(out.evidence));
    lookup.keys["matches"] = QJsonArray { QJsonObject { { "here", "Jon Smith Ltd" }, { "there", "Smith, Jon Ltd" } },
                                          QJsonObject { { "here", "Quince Trading" }, { "there", "Harbor Tools Inc" } } };
    out = steps.test(lookup);
    check(out.evidence.value("matched_by_item").toInt() == 8 && out.evidence.value("unmatched_rows").toInt() == 0
          && out.evidence.value("by_item").toArray().at(0).toObject().value("rows").toInt() == 4, "with the pairs proposed", text(out.evidence));
    // only the pair the user approved counts when it is applied
    out = steps.apply(lookup, [](const toImportRecipe::Step &, const QJsonObject &item) { return item.value("here").toString() == "Jon Smith Ltd"; });
    check(out.ok() && out.evidence.value("matched_by_item").toInt() == 4 && out.evidence.value("unmatched_rows").toInt() == 4
          && one(scratch, "SELECT COUNT(*) FROM w_orders WHERE c9 IS NULL") == "4"
          && one(scratch, "SELECT COUNT(DISTINCT c9) FROM w_orders WHERE c3 IN ('Jon Smith Ltd', 'Smith, Jon Ltd')") == "1"
          && steps.columns("orders").last().id == "c9" && steps.columns("orders").last().heading == "Cust No",
          "applied with one pair approved: the other name stays without a key", out.error + text(out.evidence));
    {
        // a key with several rows on the other side stops the step
        toImportRecipe::Step many = step("s24", "lookup", "orders", { { "column", "c3" }, { "from", QJsonObject { { "source", "customers" }, { "key", QJsonArray { "c3" } },
                                                                                                                     { "take", QJsonArray { "c1" } } } },
                                                                      { "compare", QJsonArray() }, { "unmatched", "keep_empty" } });
        toImportRecipe::Step country = step("s25", "rename_column", "orders", { { "column", "c3" }, { "heading", "Customer" } });
        check(steps.test(country).cls == "mechanical", "rename_column");
        // orders.c8 (notes) against customers.c3 (country): nothing matches; then a key every customer of a country shares
        many.keys["column"] = "c9";
        many.keys["from"] = QJsonObject { { "source", "customers" }, { "key", QJsonArray { "c7" } }, { "take", QJsonArray { "c1" } } };
        check(scratch.exec("UPDATE w_orders SET c9 = 'Y' WHERE _row < 20"), "a key many share");
        const toImportSteps::Outcome stopped = steps.test(many);
        check(stopped.ok() && stopped.stopped && stopped.evidence.value("many").toArray().contains("Y"), "a key with several rows stops the lookup",
              stopped.error + text(stopped.evidence));
        const int before = steps.generation();
        check(steps.apply(many).stopped && steps.generation() == before && steps.columns("orders").size() == 9, "and it is not applied");
    }

    // ---- combine: SQLite keeps it to reading, the rows keep their lineage
    toImportRecipe::Step combine = step("s10", "combine", QString(),
    {
        { "into", "both" }, { "reads", QJsonArray { "orders", "customers" } },
        { "sql", "SELECT o._from AS from_orders, c._from AS from_customers, o.c2 AS \"Order Ref\", c.c2 AS \"Customer Name\", o.c6 AS Amount "
                 "FROM w_orders o JOIN w_customers c ON c.c1 = o.c9 ORDER BY o._row" }
    });
    out = steps.test(combine);
    check(out.ok() && out.evidence.value("rows_out").toInt() > 250 && !steps.hasTable("both"), "combine tested, nothing made", out.error + text(out.evidence));
    out = steps.apply(combine);
    check(out.ok() && steps.hasTable("both") && steps.columns("both").size() == 3 && steps.columns("both").at(1).heading == "Customer Name"
          && one(scratch, "SELECT _from FROM w_both WHERE _row = 1").startsWith("orders:") && one(scratch, "SELECT _from FROM w_both WHERE _row = 1").contains("+customers:"),
          "applied: a table with headings and lineage", out.error + one(scratch, "SELECT _from FROM w_both WHERE _row = 1"));
    {
        toImportRecipe::Step bad = combine;
        bad.id = "s26";
        bad.keys["into"] = "other";
        bad.keys["sql"] = "SELECT o.c2 FROM w_orders o";
        check(!steps.test(bad).ok() && steps.test(bad).error.contains("from_orders"), "rows that cannot be traced are refused", steps.test(bad).error);
        bad.keys["sql"] = "SELECT min(o._from) AS from_orders, min(c._from) AS from_customers, o.c3 FROM w_orders o JOIN w_customers c ON c.c2 = o.c3 GROUP BY o.c3";
        check(!steps.test(bad).ok() && steps.test(bad).error.contains("GROUP BY"), "rows folded into one by GROUP BY are refused", steps.test(bad).error);
        bad.keys["sql"] = "SELECT DISTINCT o._from AS from_orders, c._from AS from_customers, o.c3 FROM w_orders o JOIN w_customers c ON c.c2 = o.c3";
        check(!steps.test(bad).ok() && steps.test(bad).error.contains("DISTINCT"), "and by DISTINCT", steps.test(bad).error);
        bad.keys["sql"] = "SELECT o._from AS from_orders, c._from AS from_customers, o.c3 AS \"group\", 'having' AS word FROM w_orders o JOIN w_customers c ON c.c2 = o.c3 -- group by\n";
        check(!steps.test(bad).error.contains("folds"), "the words in a name, a text or a comment are not the query's", steps.test(bad).error);
        bad.keys["sql"] = "SELECT 'orders:1' AS from_orders, 'customers:999' AS from_customers, o.c2 FROM w_orders o";
        check(!steps.test(bad).ok(), "lineage that is made up is refused", steps.test(bad).error);
        bad.keys["sql"] = "SELECT o._from AS from_orders, c._from AS from_customers, count(*) FROM w_orders o, w_customers c";
        check(!steps.test(bad).ok(), "an aggregate is refused", steps.test(bad).error);
        bad.keys["sql"] = "SELECT o._from AS from_orders, o._from AS from_customers, o.c1 FROM src_orders o";
        check(!steps.test(bad).ok(), "the sources' own tables are not read", steps.test(bad).error);
        bad.keys["sql"] = "DELETE FROM w_orders";
        check(!steps.test(bad).ok() && steps.rows("orders") == 297, "a statement that writes is refused");
    }

    // ---- columns
    toImportRecipe::Step joined = step("s11", "join_columns", "customers", { { "columns", QJsonArray { "c3", "c4" } }, { "separator", "-" }, { "heading", "Place" } });
    check(steps.test(joined).ok() && joined.keys.value("makes").toArray() == QJsonArray { "c9" } && steps.apply(joined).ok()
          && one(scratch, "SELECT COUNT(*) FROM w_customers WHERE c9 = c3 || '-' || c4") == "40", "join_columns");
    toImportRecipe::Step drop = step("s12", "drop_columns", "customers", { { "columns", QJsonArray { "c9", "c8" } } });
    check(steps.apply(drop).ok() && steps.columns("customers").size() == 7 && !scratch.columnIds("w_customers").contains("c9"), "drop_columns");
    recipe.steps << joined;
    toImportRecipe::Step constant = step("s13", "add_constant", "customers", { { "heading", "Source" }, { "value", "import" } });
    check(steps.test(constant).ok() && constant.keys.value("makes").toArray() == QJsonArray { "c10" }, "the id of a dropped column is not used again",
          text(constant.keys));
    toImportRecipe::Step unknown = step("s14", "trim", "customers", { { "columns", QJsonArray { "c77" } }, { "what", "ends" } });
    check(!steps.test(unknown).ok(), "a column the table does not have is refused");
    toImportRecipe::Step notYet = step("s15", "fill_down", "customers", { { "column", "c1" } });
    check(!steps.test(notYet).ok() && steps.test(notYet).error.contains("not built"), "what is not built yet says so");

    // ---- a map, by item
    toImportRecipe::Step map = step("s16", "map", "customers", { { "column", "c7" }, { "pairs", QJsonArray { QJsonObject { { "from", "yes" }, { "to", "Y" } },
                                                                                                             QJsonObject { { "from", "Yes" }, { "to", "Y" } },
                                                                                                             QJsonObject { { "from", "no " }, { "to", "N" } } } } });
    out = steps.test(map);
    check(out.ok() && out.cls == "judgment" && out.evidence.value("rows_changed").toInt() == 4 && out.evidence.value("by_pair").toArray().at(1).toObject().value("rows").toInt() == 2,
          "map measured", out.error + text(out.evidence));
    out = steps.apply(map, [](const toImportRecipe::Step &, const QJsonObject &item) { return item.value("from").toString() != "no "; });
    check(out.ok() && out.evidence.value("rows_changed").toInt() == 3 && one(scratch, "SELECT COUNT(*) FROM w_customers WHERE c7 = 'no '") == "1",
          "only the approved pairs are applied", text(out.evidence));

    // ---- taking it all back: the working tables are the sources again
    check(steps.start().isEmpty() && steps.rows("orders") == 309 && steps.rows("customers") == 40 && !steps.hasTable("both")
          && steps.columns("customers").size() == 8 && one(scratch, "SELECT COUNT(*) FROM w_orders WHERE k1 = 'd'") == "5", "started again from the sources");

    // ---- a sheet's day numbers: the midnight a fraction rounds up to is the next day's
    {
        QStringList rowIds;
        if (auto query = scratch.prepare("SELECT _row FROM w_customers ORDER BY _row"))
            while (query->step())
                rowIds << query->text(0);
        const auto plant = [&](const QStringList &values)
        {
            bool ok = rowIds.size() >= values.size() && scratch.exec("UPDATE w_customers SET c8 = NULL, k8 = 't'");
            for (int i = 0; ok && i < values.size(); ++i)
                ok = scratch.exec(QString("UPDATE w_customers SET c8 = '%1', k8 = 'n' WHERE _row = %2").arg(values.at(i), rowIds.at(i)));
            return ok;
        };
        const auto made = [&]()
        {
            QStringList all;
            if (auto query = scratch.prepare("SELECT k8 || ':' || c8 FROM w_customers WHERE c8 IS NOT NULL ORDER BY _row"))
                while (query->step())
                    all << query->text(0);
            return all.join(" | ");
        };
        const auto serial = [&](const QString &id, const QString &system, const QString &to)
        {
            return step(id, "serial_date", "customers", { { "column", "c8" }, { "system", system }, { "to", to } });
        };
        // every hour from 23:00, as "an hour later" leaves them in a file; then the calendar's edges
        check(plant({ "46022.9583333333", "46022.9999999999", "46023.0416666667", "46022.999995", "46023.00001", "1", "59", "60", "0.5", "2958465.9999999",
                      "-1", "1e4" }), "day numbers planted");
        out = steps.apply(serial("s30", "1900", "YYYY-MM-DD HH24:MI:SS"));
        check(out.ok() && out.cls == "mechanical" && out.evidence.value("parsed").toInt() == 7 && out.evidence.value("failed").toInt() == 5
              && out.evidence.value("earliest").toString() == "1900-01-01" && out.evidence.value("latest").toString() == "2026-01-01",
              "serial_date measured", out.error + text(out.evidence));
        check(made() == "m:2025-12-31 23:00:00 | m:2026-01-01 00:00:00 | m:2026-01-01 01:00:00 | m:2026-01-01 00:00:00 | m:2026-01-01 00:00:01 | m:1900-01-01 00:00:00"
              " | m:1900-02-28 00:00:00 | n:60 | n:0.5 | n:2958465.9999999 | n:-1 | n:1e4",
              "midnight is the next day's, to the second; the day that never was, a time alone and what is outside are left", made());
        check(plant({ "46022.9999999999", "46022.5", "46023", "0" }), "day numbers planted again");
        out = steps.apply(serial("s31", "1900", "YYYY-MM-DD"));
        check(out.ok() && made() == "d:2026-01-01 | n:46022.5 | d:2026-01-01 | n:0", "as days: a time of day is not dropped, a hair before midnight is the day", made() + text(out.evidence));
        check(plant({ "0", "44560.9999999999", "2957003.9999999" }), "day numbers of the other calendar planted");
        out = steps.apply(serial("s32", "1904", "YYYY-MM-DD HH24:MI:SS"));
        check(out.ok() && made() == "m:1904-01-01 00:00:00 | m:2026-01-01 00:00:00 | n:2957003.9999999", "the 1904 calendar the same", made() + text(out.evidence));
        // a time of day the target has no place for is counted and makes the step a judgment
        const auto planText = [&](const QStringList &values)
        {
            return plant(values) && scratch.exec("UPDATE w_customers SET k8 = 't'");
        };
        const QJsonArray dayAndTime { "DD.MM.YYYY HH24:MI:SS", "DD.MM.YYYY" };
        check(planText({ "31.12.2026 14:30:00", "30.12.2026 00:00:00", "29.12.2026" }), "dates with a time of day planted");
        toImportRecipe::Step keeps = step("s33", "date_format", "customers", { { "column", "c8" }, { "from", dayAndTime }, { "to", "YYYY-MM-DD HH24:MI:SS" } });
        out = steps.test(keeps);
        check(out.ok() && out.cls == "mechanical" && !out.evidence.contains("time_dropped") && out.evidence.value("parsed").toInt() == 3,
              "a target with a time keeps it", out.cls + text(out.evidence));
        out = steps.apply(step("s34", "date_format", "customers", { { "column", "c8" }, { "from", dayAndTime }, { "to", "YYYY-MM-DD" } }));
        check(out.ok() && out.cls == "judgment" && out.evidence.value("time_dropped").toInt() == 1 && made() == "d:2026-12-31 | d:2026-12-30 | d:2026-12-29",
              "a target without one says how many times of day it drops, and is a judgment; midnight is none", out.cls + made() + text(out.evidence));
        check(steps.start().isEmpty(), "started again");
    }

    // ---- a pattern that would hang
    toImportRecipe::Step slow = step("s17", "skip_rows", "orders", { { "why", "other" } }, { { "column", "c3" }, { "matches", "^(a+)+$" } });
    check(scratch.exec("UPDATE w_orders SET c3 = 'aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab' WHERE _row = 10"), "a value");
    out = steps.test(slow);
    check(!out.ok() && out.error.contains("too long"), "a pattern that takes too long is stopped", out.error);

    printf(Failures ? "%d failed\n" : "ok\n", Failures);
    return Failures ? 1 : 0;
}
