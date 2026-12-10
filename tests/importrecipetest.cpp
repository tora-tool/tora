// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The recipe file: what is refused, that the same recipe is always the
// same bytes, what an approval's digest covers, and which names of files
// stay inside the recipe's folder.

#include "core/toimportrecipe.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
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

static const char Hash[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

static QByteArray example()
{
    QByteArray text = R"({
  "tora_recipe": 1,
  "name": "Orders, monthly",
  "written_by": "4.0.0",
  "created": "2026-12-10T13:40:00-05:00",
  "modified": "2026-12-10T14:05:31-05:00",
  "sources": [
    {
      "id": "customers",
      "kind": "xlsx",
      "file": "customers.xlsx",
      "sha256": "HASH",
      "size": 18432,
      "sheet": "Customers",
      "header_row": 4,
      "first_row": 5,
      "last_row": 0,
      "columns": [
        {
          "id": "c1",
          "position": 1,
          "heading": "Cust No",
          "kind": "number"
        },
        {
          "id": "c2",
          "position": 2,
          "heading": "Customer Name",
          "kind": "text"
        }
      ]
    },
    {
      "id": "west",
      "kind": "csv",
      "file": "branch/orders-west.csv",
      "sha256": "HASH",
      "size": 2210,
      "csv": {
        "delimiter": ";",
        "encoding": "UTF-8",
        "quote": "\""
      },
      "header_row": 1,
      "first_row": 2,
      "last_row": 0,
      "columns": [
        {
          "id": "c1",
          "position": 1,
          "heading": "Kunde",
          "kind": "text"
        }
      ]
    }
  ],
  "steps": [
    {
      "id": "s1",
      "op": "skip_rows",
      "on": "customers",
      "why": "subtotal",
      "where": {
        "any": [
          {
            "column": "c2",
            "matches": "^(Subtotal|Total)\\b"
          },
          {
            "rows": [ 31, 58, [ 311, 312 ] ]
          }
        ]
      },
      "note": "The lines that add up a month",
      "class": "judgment",
      "evidence": {
        "test": "t3",
        "rows_in": 312,
        "rows_matched": 13,
        "rows_out": 299,
        "rows": [ 31, 58, [ 311, 312 ] ]
      },
      "approved": {
        "at": "2026-12-10T14:02:11-05:00",
        "how": "one",
        "digest": "HASH",
        "sources": {
          "customers": "HASH"
        }
      }
    },
    {
      "id": "s2",
      "op": "map",
      "on": "customers",
      "column": "c2",
      "pairs": [
        {
          "from": "Jon\u00a0Smith",
          "to": "Smith, John"
        }
      ]
    },
    {
      "id": "s3",
      "op": "combine",
      "into": "both",
      "sql": "SELECT a.c1 FROM w_customers a JOIN w_west b ON a.c2 = b.c1",
      "reads": [ "customers", "west" ]
    },
    {
      "id": "s4",
      "op": "trim",
      "on": "both",
      "columns": [ "c1" ],
      "what": "ends"
    }
  ],
  "load": [
    {
      "id": "l1",
      "from": "customers",
      "table": {
        "schema": "",
        "name": "TORA_DEMO_CUSTOMERS"
      },
      "mode": "insert",
      "keys": [ "CUSTOMER_ID" ],
      "columns": {
        "CREATED_BY": {
          "constant": "import"
        },
        "CUSTOMER_ID": {
          "column": "c1"
        }
      }
    }
  ],
  "outputs": [
    {
      "id": "o1",
      "kind": "corrected",
      "from": "customers",
      "file": "customers.corrected.xlsx"
    }
  ]
}
)";
    text.replace("HASH", Hash);
    return text;
}

// the example with one thing changed; what was replaced must be there
static QByteArray with(const char *from, const char *to)
{
    QByteArray text = example();
    if (!text.contains(from))
    {
        ++Failures;
        printf("FAIL the test itself: no \"%s\" in the example\n", from);
    }
    const qsizetype at = text.indexOf(from);
    return text.left(at) + to + text.mid(at + qstrlen(from));
}

static void refused(const QByteArray &text, const char *what, const char *naming = nullptr)
{
    toImportRecipe recipe;
    QString error;
    const bool ok = recipe.read(text, error);
    check(!ok && !error.isEmpty() && (!naming || error.contains(QLatin1String(naming))), what, ok ? QString("it was read") : error);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // ---- read, and written again the same
    toImportRecipe recipe;
    QString error;
    check(recipe.read(example(), error), "the example is read", error);
    check(recipe.sources.size() == 2 && recipe.steps.size() == 4 && recipe.loads.size() == 1 && recipe.outputs.size() == 1, "its parts");
    const QByteArray written = recipe.write();
    check(written == example(), "written as it was read");
    if (written != example())
    {
        const QList<QByteArray> a = written.split('\n'), b = example().split('\n');
        for (qsizetype i = 0; i < qMin(a.size(), b.size()); ++i)
            if (a.at(i) != b.at(i))
            {
                printf("  line %d\n  wrote: %s\n  was:   %s\n", int(i + 1), a.at(i).constData(), b.at(i).constData());
                break;
            }
    }
    toImportRecipe second;
    check(second.read(written, error) && second.write() == written, "and the same again", error);
    check(written.contains("Jon\\u00a0Smith") && !written.contains("\xc2\xa0"), "a space that cannot be seen is written as an escape");
    check(recipe.steps.at(1).keys.value("pairs").toArray().at(0).toObject().value("from").toString() == QString::fromUtf8("Jon\xc2\xa0Smith"),
          "and read back as the character");
    {
        toImportRecipe wide = recipe;
        wide.name = QString::fromUtf8("Bestellungen \xc3\xa4\xc3\xb6 \xf0\x9f\x93\x8a \xe2\x80\x8b");
        toImportRecipe back;
        check(back.read(wide.write(), error) && back.name == wide.name && wide.write().contains("\xc3\xa4") && wide.write().contains("\\u200b"),
              "other characters stay themselves", error);
    }
    check(recipe.nextStepId() == "s5" && recipe.tablesBefore() == QStringList({ "customers", "west", "both" })
          && recipe.tablesBefore(2) == QStringList({ "customers", "west" }), "ids and tables");
    check(recipe.reads(recipe.steps.at(0)) == QStringList({ "customers" }) && recipe.reads(recipe.steps.at(3)) == QStringList({ "customers", "west" }),
          "what a step reads, through the tables steps make", recipe.reads(recipe.steps.at(3)).join(","));

    // ---- strictness
    refused(with("\"tora_recipe\": 1", "\"tora_recipe\": 2"), "a later version", "version 2");
    refused(with("\"tora_recipe\": 1,", ""), "no version");
    refused(with("\"name\": \"Orders, monthly\",", ""), "a missing key", "name");
    refused(with("\"written_by\"", "\"writen_by\""), "a key with a typo");
    refused(with("\"size\": 18432", "\"size\": 18432.5"), "a number with a fraction", "fraction");
    refused(with("\"size\": 18432", "\"size\": \"18432\""), "a wrong type", "size");
    refused(with("\"sheet\": \"Customers\",", "\"sheet\": \"Customers\", \"shet\": \"x\","), "an unknown key of a source", "shet");
    refused(with("\"what\": \"ends\"", "\"what\": \"ends\", \"also\": 1"), "an unknown key of a step", "also");
    refused(with("\"why\": \"subtotal\",", ""), "a missing key of a step", "why");
    refused(with("\"op\": \"trim\"", "\"op\": \"set_cell\""), "an operation that is not one", "set_cell");
    refused(with("\"columns\": [ \"c1\" ],\n      \"what\"", "\"columns\": [ \"Name\" ],\n      \"what\""), "a column named by heading", "Name");
    refused(with("\"on\": \"both\"", "\"on\": \"nowhere\""), "a step on a table nobody makes", "nowhere");
    refused(with("\"reads\": [ \"customers\", \"west\" ]", "\"reads\": [ \"customers\", \"other\" ]"), "a step that reads a table nobody makes", "other");
    refused(with("\"into\": \"both\"", "\"into\": \"west\""), "a table made twice", "west");
    refused(with("\"id\": \"s2\"", "\"id\": \"s1\""), "an id of a step used twice", "s1");
    refused(with("\"id\": \"west\"", "\"id\": \"customers\""), "an id of a source used twice");
    refused(with("\"how\": \"one\"", "\"how\": \"because\""), "an approval given another way");
    refused(with("\"mode\": \"insert\"", "\"mode\": \"truncate\""), "a mode that is none", "truncate");
    refused(with("\"kind\": \"corrected\"", "\"kind\": \"script\""), "an output that is none", "script");
    refused(with("\"column\": \"c2\",\n            \"matches\"", "\"column\": \"c2\",\n            \"expression\": \"1=1\",\n            \"matches\""),
            "a condition with two tests");
    refused(with("\"rows\": [ 31, 58, [ 311, 312 ] ]\n          }", "\"rows\": [ 31, [ 9, 3 ] ]\n          }"), "a range of rows backwards");
    refused(with("^(Subtotal|Total)\\\\b", "^(Subtotal"), "a pattern that is not sound");
    refused("\xef\xbb\xbf" + example(), "a byte order mark");
    refused("[1, 2]", "not an object");
    refused("{ \"tora_recipe\": 1", "not JSON");
    {
        toImportRecipe kept;
        kept.name = "kept";
        check(!kept.read(with("\"mode\": \"insert\"", "\"mode\": \"x\""), error) && kept.name == "kept", "a recipe that is refused changes nothing");
    }

    // ---- names of files: rule one begins in the format
    refused(with("\"file\": \"customers.xlsx\"", "\"file\": \"/etc/passwd\""), "an absolute path", "/etc/passwd");
    refused(with("\"file\": \"customers.xlsx\"", "\"file\": \"../other/customers.xlsx\""), "a path with ..");
    refused(with("\"file\": \"branch/orders-west.csv\"", "\"file\": \"branch/../../orders-west.csv\""), "a path with .. inside");
    refused(with("\"file\": \"customers.xlsx\"", "\"file\": \"C:\\\\data\\\\customers.xlsx\""), "a path with a drive");
    refused(with("\"file\": \"customers.corrected.xlsx\"", "\"file\": \"../customers.corrected.xlsx\""), "an output outside the folder");
    refused(with("\"file\": \"customers.corrected.xlsx\"", "\"file\": \"customers.xlsx\""), "an output over a source", "source file");
    refused(with("\"file\": \"customers.corrected.xlsx\"", "\"file\": \"Customers.XLSX\""), "an output over a source in another case", "source file");
    check(toImportRecipe::validFile("a.xlsx") && toImportRecipe::validFile("in/a b.csv") && !toImportRecipe::validFile("")
          && !toImportRecipe::validFile("a//b") && !toImportRecipe::validFile("./a") && !toImportRecipe::validFile("a/..")
          && !toImportRecipe::validFile("\\\\server\\share\\a") && !toImportRecipe::validFile("a/ b"), "names of files");
    {
        QTemporaryDir temp;
        QDir dir(temp.path());
        dir.mkpath("recipes/in");
        dir.mkpath("outside");
        QFile inside(dir.filePath("recipes/in/a.csv"));
        check(inside.open(QIODevice::WriteOnly), "a file");
        inside.close();
        QFile secret(dir.filePath("outside/secret.csv"));
        check(secret.open(QIODevice::WriteOnly), "a file");
        secret.close();
        const QString folder = dir.filePath("recipes");
        check(!toImportRecipe::resolve(folder, "in/a.csv", error).isEmpty() && error.isEmpty(), "a file inside is found", error);
        check(!toImportRecipe::resolve(folder, "in/new.xlsx", error).isEmpty(), "a file to be made inside too", error);
        check(toImportRecipe::resolve(folder, "../outside/secret.csv", error).isEmpty(), "not one outside");
#ifndef Q_OS_WIN
        check(QFile::link(dir.filePath("outside/secret.csv"), dir.filePath("recipes/link.csv"))
              && QFile::link(dir.filePath("outside"), dir.filePath("recipes/away")), "links");
        check(toImportRecipe::resolve(folder, "link.csv", error).isEmpty() && error.contains("out of"), "a link to a file outside is refused", error);
        check(toImportRecipe::resolve(folder, "away/secret.csv", error).isEmpty(), "a folder that is a link out is refused");
        check(toImportRecipe::resolve(folder, "away/new.xlsx", error).isEmpty(), "also for a file not yet there");
#endif
    }

    // ---- the digest of an approval
    const toImportRecipe::Step first = recipe.steps.at(0);
    const QString digest = toImportRecipe::digest(first);
    check(digest.size() == 64, "a digest");
    {
        toImportRecipe::Step step = first;
        step.note = "Other words";
        step.evidence = QJsonObject { { "rows_in", 1 } };
        step.approved = toImportRecipe::Approval();
        check(toImportRecipe::digest(step) == digest, "note, evidence and approval are not part of it");
        step = first;
        step.keys["why"] = "total";
        check(toImportRecipe::digest(step) != digest, "a key of the operation is");
        step = first;
        step.where = QJsonObject { { "rows", QJsonArray { 31 } } };
        check(toImportRecipe::digest(step) != digest, "the rows it chooses are");
        step = first;
        step.on = "west";
        check(toImportRecipe::digest(step) != digest, "what it is on is");
        step = first;
        step.cls = "mechanical";
        check(toImportRecipe::digest(step) != digest, "its class is");
        step = first;
        step.id = "s9";
        check(toImportRecipe::digest(step) != digest, "its id is");
    }
    {
        // a judgment step with items: approving an item does not unapprove the step
        toImportRecipe::Step map = recipe.steps.at(1);
        const QString before = toImportRecipe::digest(map);
        QJsonArray pairs = map.keys.value("pairs").toArray();
        QJsonObject pair = pairs.at(0).toObject();
        const QString item = toImportRecipe::itemDigest(map, pair);
        pair["rows"] = 4;
        pair["approved"] = QJsonObject { { "at", "x" }, { "how", "one" }, { "digest", item }, { "sources", QJsonObject() } };
        check(toImportRecipe::itemDigest(map, pair) == item, "an item's digest leaves out its approval and count");
        pairs[0] = pair;
        map.keys["pairs"] = pairs;
        check(toImportRecipe::digest(map) == before, "an item's approval is not part of the step's digest");
        pair["to"] = "Smith, Jon";
        check(toImportRecipe::itemDigest(map, pair) != item, "what an item maps to is part of its digest");
        pairs[0] = pair;
        map.keys["pairs"] = pairs;
        check(toImportRecipe::digest(map) != before, "and of the step's");
        toImportRecipe::Step other = map;
        other.id = "s7";
        check(toImportRecipe::itemDigest(other, pair) != toImportRecipe::itemDigest(map, pair), "an item belongs to its step");
    }
    {
        toImportRecipe::Load load = recipe.loads.at(0);
        const QString before = toImportRecipe::digest(load);
        load.evidence = QJsonObject { { "x", 1 } };
        check(toImportRecipe::digest(load) == before, "a load's digest leaves out its evidence");
        load.mode = "merge";
        check(toImportRecipe::digest(load) != before, "and holds its mode");
    }

    // ---- every operation of the format is known, and nothing else
    const QStringList expected { "skip_rows", "drop_duplicates", "keep_columns", "drop_columns", "rename_column", "add_constant", "split_column",
                                 "join_columns", "fill_down", "trim", "clean_characters", "normalize", "change_case", "replace_pattern",
                                 "date_format", "serial_date", "number_format", "empty_words", "map", "pad", "stack", "lookup", "combine" };
    check(toImportRecipe::operations() == expected, "the closed list of operations", toImportRecipe::operations().join(" "));
    {
        toImportRecipe::Step lookup;
        lookup.id = "s1";
        lookup.op = "lookup";
        lookup.on = "orders";
        lookup.keys = QJsonObject { { "from", QJsonObject() }, { "compare", QJsonArray() }, { "unmatched", "keep_empty" } };
        check(!toImportRecipe::stepProblem(lookup).isEmpty(), "lookup without a column");
        lookup.keys["column"] = "c2";
        check(toImportRecipe::stepProblem(lookup).isEmpty(), "lookup with one", toImportRecipe::stepProblem(lookup));
        lookup.keys["columns"] = QJsonArray { "c2" };
        check(!toImportRecipe::stepProblem(lookup).isEmpty(), "lookup with both");
        toImportRecipe::Step skip;
        skip.id = "s1";
        skip.op = "skip_rows";
        skip.on = "orders";
        skip.keys = QJsonObject { { "why", "blank" } };
        check(!toImportRecipe::stepProblem(skip).isEmpty(), "skip_rows without a where");
        toImportRecipe::Step combine;
        combine.id = "s1";
        combine.op = "combine";
        combine.on = "orders";
        combine.keys = QJsonObject { { "into", "x" }, { "sql", "select 1" }, { "reads", QJsonArray() } };
        check(!toImportRecipe::stepProblem(combine).isEmpty(), "combine is on no table");
    }

    printf(Failures ? "%d failed\n" : "ok\n", Failures);
    return Failures ? 1 : 0;
}
