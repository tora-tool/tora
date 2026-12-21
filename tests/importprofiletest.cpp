// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The profile of the fixture files: every count it gives is compared with
// what make.py planted (expected.json), and with values switched off no
// value of the user's leaves it.
//
//   importprofiletest <tests/import/assisted>

#include "core/toimportprofile.h"
#include "core/tocsvreader.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>

#include <cstdio>

static int Failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++Failures;
        printf("FAIL %s %s\n", what, qPrintable(detail.left(1500)));
    }
}

static QString text(const QJsonValue &value)
{
    return QString::fromUtf8(value.isArray() ? QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact)
                             : QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact));
}

static QJsonObject finding(const QJsonObject &column, const QString &what)
{
    for (const QJsonValue &one : column.value("findings").toArray())
        if (one.toObject().value("what").toString().startsWith(what))
            return one.toObject();
    return QJsonObject();
}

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

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
    {
        printf("usage: importprofiletest <tests/import/assisted>\n");
        return 2;
    }
    const QString fixtures = QString::fromLocal8Bit(argv[1]);
    QFile truth(fixtures + "/expected.json");
    check(truth.open(QIODevice::ReadOnly), "expected.json");
    const QJsonObject expected = QJsonDocument::fromJson(truth.readAll()).object();
    const QJsonObject orders = expected.value("orders").toObject().value("planted_rows").toObject();
    const QJsonObject customers = expected.value("customers").toObject().value("planted_rows").toObject();

    QTemporaryDir temp;
    toImportScratch scratch;
    check(scratch.create(temp.filePath("scratch")), "scratch");
    for (const char *name : { "customers", "orders" })
    {
        toXlsxReader reader;
        check(reader.open(fixtures + "/" + name + ".xlsx") && reader.select(0) && scratch.loadSource(name, reader).error.isEmpty(), "a source");
    }
    check(scratch.resetWorking("orders", 3, 4, 0) && scratch.resetWorking("customers", 4, 5, 0), "working tables");
    toImportProfile::Options options;
    options.rowsListed = 400;
    QString error;

    // ---- where the data begins
    const QJsonObject layout = toImportProfile::layout(scratch, "customers", 6, options, error);
    const QJsonArray first = layout.value("first_rows").toArray();
    check(error.isEmpty() && first.size() == 6 && first.at(0).toObject().value("filled").toInt() == 1 && first.at(2).toObject().value("row").toInt() == 4
          && first.at(2).toObject().value("kinds").toString() == "tttttttt" && first.at(2).toObject().value("cells").toArray().at(1).toString() == "Customer Name",
          "the layout shows the title rows and the row of headings", text(layout));
    // row 3 is empty: not counted, so the last row's number is higher than the count
    check(layout.value("last_row_of_the_sheet").toInteger() > layout.value("rows_of_the_sheet").toInteger()
          && layout.value("rows_of_the_sheet").toInteger() > 0,
          "the layout gives the last row's number beside the count of rows that hold something", text(layout));

    // ---- orders
    const QJsonObject profile = toImportProfile::table(scratch, "w_orders", { { "c1", "Ord. date" }, { "c3", "Customer" } }, options, error);
    const QJsonArray columns = profile.value("columns").toArray();
    check(error.isEmpty() && profile.value("rows").toInt() == 309 && columns.size() == 8 && columns.at(0).toObject().value("heading").toString() == "Ord. date",
          "the table", error);
    const QJsonObject totals = profile.value("rows_like").toArray().at(0).toObject();
    {
        QList<int> planted;
        for (const QJsonValue &v : orders.value("subtotal_rows").toArray())
            planted << v.toInt();
        planted << orders.value("total_row").toArray().at(0).toInt();
        std::sort(planted.begin(), planted.end());
        QJsonArray rows;
        for (int v : planted)
            rows << v;
        check(totals.value("count").toInt() == 12 && spread(totals.value("rows").toArray()) == rows, "the total and subtotal lines, by their rows", text(profile.value("rows_like")));
    }
    const QJsonObject date = columns.at(0).toObject();
    const QJsonObject dateTexts = finding(date, "dates written as text");
    check(date.value("reads_as").toString() == "date" && date.value("cells").toObject().value("date").toInt() == orders.value("date_real_cells").toArray().size()
          && dateTexts.value("by").toObject().value("YYYYMMDD").toInt() == orders.value("date_yyyymmdd_text").toArray().size()
          && dateTexts.value("by").toObject().value("MMDDYYYY").toInt() == orders.value("date_mmddyyyy_text").toArray().size()
          && dateTexts.value("read_two_ways").toInt() == orders.value("date_mmddyyyy_also_reads_ddmmyyyy").toArray().size()
          && finding(date, "texts that are no date").value("count").toInt() == orders.value("date_unreadable").toArray().size()
          && !finding(date, "real dates and texts mixed").isEmpty(), "the dates: two formats, the ones that read two ways, the unreadable", text(date));
    const QJsonObject customer = columns.at(2).toObject();
    const QJsonObject characters = finding(customer, "characters that cannot be seen");
    check(characters.value("by").toObject().value("nbsp").toInt() == orders.value("customer_nbsp").toArray().size()
          && spread(characters.value("rows").toArray()) == orders.value("customer_nbsp").toArray()
          && characters.value("examples").toArray().at(0).toString().contains("[NBSP]"), "characters that cannot be seen: named, counted, shown, with their rows",
          text(customer));
    check(finding(customer, "spaces at the ends").value("count").toInt() >= orders.value("customer_trailing_space").toArray().size()
          && finding(customer, "the same value in several spellings").value("count").toInt() >= orders.value("customer_case").toArray().size(),
          "spaces at the ends and other spellings", text(customer));
    const QJsonObject quantity = columns.at(3).toObject();
    check(quantity.value("reads_as").toString() == "number"
          && finding(quantity, "words that may mean nothing").value("count").toInt() == orders.value("qty_empty_words").toArray().size(), "words that mean nothing",
          text(quantity));
    const QJsonObject price = columns.at(4).toObject();
    check(finding(price, "numbers written as text").value("by").toObject().value("currency").toInt() == orders.value("price_currency_text").toArray().size(),
          "prices with a currency sign", text(price));
    const QJsonObject amount = columns.at(5).toObject();
    check(finding(amount, "numbers written as text").value("by").toObject().value("parentheses").toInt() == orders.value("amount_parentheses").toArray().size(),
          "amounts in parentheses", text(amount));
    const QJsonObject tracking = columns.at(6).toObject();
    const QJsonObject cut = finding(tracking, "numbers the sheet cut");
    check(cut.value("count").toInt() == 3 && spread(cut.value("rows").toArray()) == orders.value("tracking_cut_by_excel").toArray()
          && cut.value("note").toString().contains("cannot be recovered"), "ids the sheet cut: found, with their rows, and said to be beyond recovery", text(tracking));
    check(tracking.value("empty").toInt() >= orders.value("tracking_empty").toArray().size(), "empty cells counted");
    const QJsonObject notes = columns.at(7).toObject();
    check(finding(notes, "characters that cannot be seen").value("by").toObject().value("line_break").toInt() == orders.value("notes_line_break").toArray().size(),
          "line breaks inside cells", text(notes));
    check(profile.value("rows_the_same").toObject().value("groups").toInt() == 1
          && profile.value("rows_the_same").toObject().value("rows").toArray().at(0).toArray() == orders.value("ref_exact_duplicate_rows").toArray(),
          "rows that are the same in every column", text(profile.value("rows_the_same")));

    const auto like = [&](const QJsonObject &of, const QString &what)
    {
        for (const QJsonValue &v : of.value("rows_like").toArray())
            if (v.toObject().value("what").toString().startsWith(what))
                return v.toObject();
        return QJsonObject();
    };
    check(spread(like(profile, "rows of the sheet that are not in this table").value("rows").toArray()) == orders.value("blank_rows").toArray(),
          "the empty rows of the sheet are named, not dropped in silence", text(profile.value("rows_like")));
    {
        const QJsonObject twice = finding(columns.at(1).toObject(), "values that come twice");
        QJsonArray differing;
        for (const QJsonValue &v : twice.value("values").toArray())
            if (v.toObject().value("the_rows").toString().startsWith("differ"))
                differing = v.toObject().value("rows").toArray();
        check(twice.value("count").toInt() == 2 && twice.value("rows_that_differ").toInt() == 1 && differing == orders.value("ref_conflicting_duplicate_rows").toArray(),
              "an order number written twice with other values: found, with its rows", text(columns.at(1)));
        const QJsonObject price = columns.at(4).toObject();
        check(finding(price, "numbers written as text").value("count").toInt() == finding(price, "numbers written as text").value("rows").toArray().size()
              || spread(finding(price, "numbers written as text").value("rows").toArray()).size() == finding(price, "numbers written as text").value("count").toInt(),
              "numbers written as text are counted by cells, each once", text(price));
    }

    // ---- customers
    const QJsonObject other = toImportProfile::table(scratch, "w_customers", {}, options, error);
    const QJsonArray c = other.value("columns").toArray();
    check(finding(c.at(7).toObject(), "numbers the sheet cut").value("count").toInt() == customers.value("account_id_cut_by_excel").toArray().size()
          && finding(c.at(5).toObject(), "error values of the sheet").value("count").toInt() == customers.value("limit_error_cell").toArray().size()
          && finding(c.at(5).toObject(), "words that may mean nothing").value("count").toInt() == customers.value("limit_empty_words").toArray().size(),
          "customers: cut ids, an error value, words for nothing", text(c.at(5)) + text(c.at(7)));
    check(finding(c.at(3).toObject(), "shorter than the rest").value("count").toInt() == customers.value("postal_lost_leading_zero").toArray().size(),
          "postal codes that may have lost a zero in front: flagged as a guess", text(c.at(3)));
    check(c.at(6).toObject().value("reads_as").toString() == "boolean" && !finding(c.at(6).toObject(), "yes and no written several ways").isEmpty(),
          "yes and no in several spellings", text(c.at(6)));
    check(spread(finding(c.at(6).toObject(), "yes and no written several ways").value("rows").toArray()) == customers.value("active_variants").toArray(),
          "the cells not written the usual way, real true or false and the number 1 among them", text(c.at(6)));
    {
        const QJsonArray near = finding(c.at(1).toObject(), "values that differ by a letter or two").value("pairs").toArray();
        const QJsonArray planted = expected.value("customers").toObject().value("near_duplicate_names").toArray().at(0).toArray();
        bool found = false;
        for (const QJsonValue &pair : near)
            found = found || (text(pair).contains(planted.at(0).toString()) && text(pair).contains(planted.at(1).toString()));
        check(found, "two names that differ by a letter and a dot are put before the user", text(c.at(1)));
    }

    // ---- the branch's file: semicolons, numbers with a decimal comma, days first
    {
        toCsvReader west;
        check(west.open(fixtures + "/orders-west.csv") && scratch.loadSource("west", west).error.isEmpty() && scratch.resetWorking("west", 1, 2, 0), "the csv file");
        QHash<QString, QString> heads;
        const QStringList ids = scratch.columnIds("w_west");
        const QJsonObject planted = expected.value("orders_west").toObject().value("planted_rows").toObject();
        const QJsonObject layoutWest = toImportProfile::layout(scratch, "west", 1, options, error);
        const QJsonArray cells = layoutWest.value("first_rows").toArray().at(0).toObject().value("cells").toArray();
        for (qsizetype i = 0; i < ids.size() && i < cells.size(); ++i)
            heads.insert(ids.at(i), cells.at(i).toString());
        const QJsonObject westProfile = toImportProfile::table(scratch, "w_west", heads, options, error);
        check(spread(like(westProfile, "the heading row again").value("rows").toArray()) == planted.value("repeated_heading").toArray()
              && like(westProfile, "a total or subtotal line").value("rows").toArray() != like(westProfile, "the heading row again").value("rows").toArray(),
              "the heading row written again is called that, not a total", text(westProfile.value("rows_like")));
        bool comma = false, days = false;
        for (const QJsonValue &v : westProfile.value("columns").toArray())
        {
            const QJsonObject commas = finding(v.toObject(), "numbers written with a decimal comma");
            comma = comma || commas.value("count").toInt() >= planted.value("european_thousands").toArray().size();
            const QJsonObject by = finding(v.toObject(), "dates written as text").value("by").toObject();
            days = days || (by.size() == 1 && by.begin().value().toInt() == expected.value("orders_west").toObject().value("order_rows").toInt());
        }
        check(comma, "numbers with a decimal comma are a finding", text(westProfile));
        check(days, "dates that all fit day first are counted as day first: the rows that read one way settle the others", text(westProfile));
    }
    // ---- a column of numbers with one word that means nothing and one that is no number
    {
        toCsvReader mixed;
        const bool opened = mixed.open(fixtures + "/mixed-amounts.csv");
        const QString loaded = opened ? scratch.loadSource("mixed", mixed).error : QStringLiteral("not opened");
        check(loaded.isEmpty() && scratch.resetWorking("mixed", 1, 2, 0), "the mixed file", loaded + scratch.error());
        const QJsonObject amount = toImportProfile::table(scratch, "w_mixed", {}, options, error).value("columns").toArray().at(2).toObject();
        check(amount.value("reads_as").toString() == "number" && finding(amount, "texts that are no number").value("count").toInt() == 1
              && finding(amount, "numbers written as text").value("count").toInt() >= 1 && finding(amount, "words that may mean nothing").value("count").toInt() == 1,
              "a word that means nothing does not stop a column of numbers from being read as one", text(amount));
    }
    check(finding(c.at(1).toObject(), "characters that cannot be seen").value("by").toObject().value("zero_width").toInt()
          == customers.value("name_zero_width").toArray().size(), "a character of no width in a name", text(c.at(1)));

    // ---- values switched off: shapes and counts, nothing of the user's
    options.values = false;
    const QString hidden = text(toImportProfile::table(scratch, "w_customers", {}, options, error)) + text(toImportProfile::layout(scratch, "customers", 10, options, error));
    check(!hidden.contains("Harbor") && !hidden.contains("Smith") && !hidden.contains("\"top\"") && !hidden.contains("\"examples\"")
          && hidden.contains("\"shapes\"") && hidden.contains("example_shapes") && hidden.contains("cell_shapes") && hidden.contains("zero_width"),
          "with values off, only shapes and counts are given", hidden);

    check(toImportProfile::dateFormatsOf("03152026") == QStringList({ "MMDDYYYY" }) && toImportProfile::dateFormatsOf("03052026").size() == 2
          && toImportProfile::dateFormatsOf("pending").isEmpty(), "the formats a text reads in");
    check(toImportProfile::table(scratch, "w_nothing", {}, options, error).isEmpty() && !error.isEmpty(), "a table that is not there");

    printf(Failures ? "%d failed\n" : "ok\n", Failures);
    return Failures ? 1 : 0;
}
