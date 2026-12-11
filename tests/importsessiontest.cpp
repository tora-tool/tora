// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The two rules of the assisted import, where they are enforced:
// 1. the originals are never changed, and a file that changed stops
//    everything;
// 2. nothing is applied that the user did not approve in TOra: not a
//    proposal, not a step whose file says "approved", not a step changed
//    after its approval, not an item of a judgment nobody ticked.
//
//   importsessiontest <tests/import/assisted>

#include "core/toimportsession.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QTemporaryDir>

#include <cstdio>

// the hand of the user, for this test
struct toImportUserForTests
{
    static toImportUser make() { return toImportUser(); }
};

static int Failures = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++Failures;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
}

static QByteArray bytes(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("<unreadable>");
}

static toImportRecipe::Step step(const QString &op, const QString &on, const QJsonObject &keys, const QJsonObject &where = QJsonObject())
{
    toImportRecipe::Step s;
    s.op = op;
    s.on = on;
    s.keys = keys;
    s.where = where;
    return s;
}

static QString one(toImportSession &session, const QString &sql)
{
    auto query = session.scratch().prepare(sql);
    return query && query->step() ? (query->isNull(0) ? QString("<null>") : query->text(0)) : QString("<none>");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2)
    {
        printf("usage: importsessiontest <tests/import/assisted>\n");
        return 2;
    }
    const QString fixtures = QString::fromLocal8Bit(argv[1]);
    const toImportUser user = toImportUserForTests::make();
    QTemporaryDir temp;
    const QString folder = temp.filePath("work"), scratch = temp.filePath("scratch");
    QDir().mkpath(folder);
    for (const char *name : { "customers.xlsx", "orders.xlsx", "orders-west.csv" })
        check(QFile::copy(fixtures + "/" + name, folder + "/" + name), "the files of the user", name);
    const QByteArray customersBefore = bytes(folder + "/customers.xlsx"), ordersBefore = bytes(folder + "/orders.xlsx");

    QStringList logged;
    toImportApprovalsMemory store;
    {
        toImportSession session(folder, scratch, store);
        session.log = [&](const QString &line) { logged << line; };
        check(session.addSource("orders", "orders.xlsx", "Orders", 3, 4, 0).isEmpty(), "a sheet is read");
        check(session.addSource("customers", "customers.xlsx", QString(), 4, 5, 0).isEmpty(), "and another");
        check(session.addSource("west", "orders-west.csv", QString(), 1, 2, 0).isEmpty(), "and a text file");
        check(!session.addSource("x", "../orders.xlsx", QString(), 1, 2, 0).isEmpty() && !session.addSource("x", "/etc/hostname", QString(), 0, 1, 0).isEmpty()
              && !session.addSource("orders", "orders.xlsx", QString(), 3, 4, 0).isEmpty() && !session.addSource("y", "nothing.xlsx", QString(), 1, 2, 0).isEmpty()
              && !session.addSource("z", "orders.xlsx", "No such sheet", 1, 2, 0).isEmpty(), "what is no source is refused");
        const toImportRecipe::Source *orders = session.recipe().source("orders");
        check(orders && orders->sha256 == QString::fromLatin1(QCryptographicHash::hash(ordersBefore, QCryptographicHash::Sha256).toHex())
              && orders->size == ordersBefore.size() && orders->columns.size() == 8 && orders->columns.at(2).heading == "Customer"
              && orders->columns.at(3).kind == "number" && orders->columns.at(0).kind == "text", "the source as first seen: hash, size, columns");
        const toImportRecipe::Source *west = session.recipe().source("west");
        check(west && west->kind == "csv" && west->csv.value("delimiter").toString() == ";" && session.steps().rows("west") == 41, "the text file as detected",
              QString::number(session.steps().rows("west")));
        check(session.steps().rows("orders") == 309, "the working table");

        // ---- test, propose: a proposal changes nothing
        QString test, id;
        toImportSteps::Outcome out;
        toImportRecipe::Step skip = step("skip_rows", "orders", { { "why", "subtotal" } }, { { "column", "c2" }, { "matches", "^(Subtotal|Total)\\b" } });
        // what a proposer might send along counts for nothing
        skip.cls = "mechanical";
        skip.evidence = QJsonObject { { "rows_matched", 0 } };
        skip.approved.digest = QString(64, 'a');
        skip.approved.how = "one";
        check(session.test(skip, test, out).isEmpty() && test == "t1" && out.evidence.value("rows_matched").toInt() == 12, "a test");
        check(session.propose("t9", QString(), id) != QString(), "a test that never was cannot be proposed");
        check(session.propose(test, "The lines that add up a month", id).isEmpty() && id == "s1", "proposed");
        const toImportRecipe::Step *s1 = session.recipe().step("s1");
        check(s1 && s1->cls == "judgment" && s1->evidence.value("rows_matched").toInt() == 12 && !s1->approved.given()
              && session.state(*s1) == toImportSession::Pending, "the class and the evidence are TOra's, and it is pending");
        QList<toImportSession::Result> results;
        check(session.apply(results).isEmpty() && results.isEmpty() && session.steps().rows("orders") == 309, "applying applies nothing that is pending");

        // ---- an approval written by another hand
        {
            toImportRecipe::Step *forged = session.recipe().step("s1");
            forged->approved.at = "2026-12-10T12:00:00-05:00";
            forged->approved.how = "one";
            forged->approved.digest = toImportRecipe::digest(*forged);
            forged->approved.sources.insert("orders", session.recipe().source("orders")->sha256);
            check(session.state(*forged) == toImportSession::ApprovedElsewhere, "an approval TOra has no record of is seen as such");
            check(session.apply(results).isEmpty() && results.isEmpty() && session.steps().rows("orders") == 309, "and is not applied");
            forged->approved = toImportRecipe::Approval();
        }

        // ---- the user approves
        check(!session.approve(user, { "s7" }).isEmpty(), "a step that is not there");
        check(session.approve(user, { "s1" }).isEmpty() && session.state(*session.recipe().step("s1")) == toImportSession::Approved, "approved by the user");
        check(session.apply(results).isEmpty() && results.size() == 1 && !results.at(0).differsFromTest && session.steps().rows("orders") == 297
              && session.state(*session.recipe().step("s1")) == toImportSession::Applied, "now it is applied, as its test said");
        check(logged.join("\n").contains("Approved by the user: step s1"), "the approval is logged", logged.join(" | "));

        // ---- a step changed after its approval is pending again
        {
            toImportRecipe::Step *changed = session.recipe().step("s1");
            const QJsonObject where = changed->where;
            changed->where = QJsonObject { { "column", "c2" }, { "matches", "." } };     // every row
            check(session.state(*changed) == toImportSession::Pending, "a changed step has lost its approval");
            check(session.apply(results).isEmpty() && session.steps().rows("orders") == 309, "and is not applied");
            changed->where = where;
            check(session.apply(results).isEmpty() && session.steps().rows("orders") == 297, "as approved, it is");
        }

        // ---- a test made before the rows changed cannot be proposed
        toImportRecipe::Step dates = step("date_format", "orders", { { "column", "c1" }, { "from", QJsonArray { "YYYYMMDD", "MMDDYYYY" } }, { "to", "YYYY-MM-DD" } });
        QString datesTest;
        check(session.test(dates, datesTest, out).isEmpty() && out.cls == "mechanical", "a mechanical step tested");
        toImportRecipe::Step clean = step("clean_characters", "orders", { { "columns", QJsonArray { "c3" } }, { "to_space", QJsonArray { "nbsp" } } });
        QString cleanTest, cleanId, datesId;
        check(session.test(clean, cleanTest, out).isEmpty() && session.propose(cleanTest, QString(), cleanId).isEmpty(), "another");
        check(session.propose(datesTest, QString(), datesId).isEmpty(), "both pending");
        // judgment and mechanical together: refused; the two mechanical ones as a group: fine
        toImportRecipe::Step words = step("skip_rows", "west", { { "why", "repeat_heading" } }, { { "column", "c1" }, { "equals", "Reference" } });
        QString wordsTest, wordsId;
        check(session.test(words, wordsTest, out).isEmpty() && session.propose(wordsTest, QString(), wordsId).isEmpty(), "a judgment on the text file",
              session.test(words, wordsTest, out));
        check(!session.approve(user, { cleanId, wordsId }).isEmpty() && session.state(*session.recipe().step(cleanId)) == toImportSession::Pending,
              "a judgment is not approved in a group, and then none of the group is");
        check(session.approve(user, { cleanId, datesId }).isEmpty() && session.recipe().step(datesId)->approved.how == "group", "mechanical steps as a group");
        check(session.apply(results).isEmpty() && results.size() == 3 && one(session, "SELECT COUNT(*) FROM w_orders WHERE k1 = 'd'") == "295", "applied");
        QString late;
        check(session.test(dates, late, out).isEmpty(), "a test");
        check(session.approve(user, { wordsId }).isEmpty() && session.apply(results).isEmpty(), "the rows change");
        QString lateId;
        check(!session.propose(late, QString(), lateId).isEmpty() && session.propose(late, QString(), lateId).contains("again"),
              "a test of other rows cannot be proposed", session.propose(late, QString(), lateId));

        // ---- items of a judgment: only the ticked ones
        toImportRecipe::Step lookup = step("lookup", "orders", { { "column", "c3" }, { "from", QJsonObject { { "source", "customers" }, { "key", QJsonArray { "c2" } },
                                                                                                                { "take", QJsonArray { "c1" } } } },
                                                                 { "compare", QJsonArray { "trim", "runs", "case", "invisible" } }, { "unmatched", "keep_empty" },
                                                                 { "matches", QJsonArray { QJsonObject { { "here", "Jon Smith Ltd" }, { "there", "Smith, Jon Ltd" } },
                                                                                           QJsonObject { { "here", "Quince Trading" }, { "there", "Harbor Tools Inc" } } } } });
        QString lookupTest, lookupId;
        check(session.test(lookup, lookupTest, out).isEmpty() && session.propose(lookupTest, QString(), lookupId).isEmpty(), "a lookup with two pairs proposed",
              session.test(lookup, lookupTest, out));
        check(!session.approveItems(user, lookupId, { 5 }).isEmpty(), "an item that is not there");
        check(session.approveItems(user, lookupId, { 0 }).isEmpty(), "the user ticks one pair");
        const toImportRecipe::Step *applied = session.recipe().step(lookupId);
        check(session.state(*applied, applied->keys.value("matches").toArray().at(0).toObject()) == toImportSession::Approved
              && session.state(*applied, applied->keys.value("matches").toArray().at(1).toObject()) == toImportSession::Pending, "one item approved, one pending");
        check(session.apply(results).isEmpty() && one(session, "SELECT COUNT(*) FROM w_orders WHERE c9 IS NULL") == "4"
              && results.last().outcome.evidence.value("matched_by_item").toInt() == 4 && results.last().differsFromTest,
              "only the ticked pair is used, and the result says it differs from the test of both", one(session, "SELECT COUNT(*) FROM w_orders WHERE c9 IS NULL"));
        {
            // an item approved in the file by another hand
            toImportRecipe::Step *edit = session.recipe().step(lookupId);
            QJsonArray matches = edit->keys.value("matches").toArray();
            QJsonObject item = matches.at(1).toObject();
            toImportRecipe::Approval forged;
            forged.at = "x";
            forged.how = "one";
            forged.digest = toImportRecipe::itemDigest(*edit, item);
            forged.sources.insert("orders", session.recipe().source("orders")->sha256);
            forged.sources.insert("customers", session.recipe().source("customers")->sha256);
            item["approved"] = forged.toJson();
            matches[1] = item;
            edit->keys["matches"] = matches;
            check(session.state(*edit, item) == toImportSession::ApprovedElsewhere && session.state(*edit) == toImportSession::Applied,
                  "an item's approval from elsewhere is seen as such, the step's own stands");
            check(session.apply(results).isEmpty() && one(session, "SELECT COUNT(*) FROM w_orders WHERE c9 IS NULL") == "4", "and the item is not used");
        }

        // ---- the recipe is saved, and never over an original
        QString error;
        check(session.outputPath("orders.xlsx", error).isEmpty() && error.contains("never writes"), "an output over an original is refused", error);
        check(session.outputPath("ORDERS.XLSX", error).isEmpty() && session.outputPath("../x.xlsx", error).isEmpty()
              && !session.outputPath("orders.corrected.xlsx", error).isEmpty(), "in any spelling, and outside the folder; a new file is fine");
        check(!session.save("../away").isEmpty() && session.save("Orders monthly").isEmpty() && QFile::exists(folder + "/Orders monthly.tora-recipe.json"),
              "saved beside the files");

        // ---- taking a step back: what stood on it is measured again
        check(session.takeBack(user, "s1").isEmpty() && session.state(*session.recipe().step("s1")) == toImportSession::Pending, "the first step taken back");
        check(session.reason("s1").contains("took the approval back"), "and it says why it waits again", session.reason("s1"));
        check(session.steps().rows("orders") == 309, "its rows are back");
        const toImportRecipe::Step *later = session.recipe().step(datesId);
        check(session.state(*later) == toImportSession::Pending && session.reason(datesId).contains("earlier step"),
              "a later step that now measures other rows has lost its approval, and says why", session.reason(datesId));
        check(one(session, "SELECT COUNT(*) FROM w_orders WHERE k1 = 'd'") == "5", "and is not applied");
        check(session.state(*session.recipe().step(cleanId)) == toImportSession::Pending, "so has the other step on that table: it now sees 12 rows more");
        check(session.state(*session.recipe().step(wordsId)) == toImportSession::Applied, "a step on another table measures the same and stays applied");
        {
            // a step taken back takes the approval of its items with it
            const bool had = session.recipe().step(lookupId)->keys.value("matches").toArray().at(0).toObject().contains("approved");
            check(session.takeBack(user, lookupId).isEmpty(), "the lookup taken back");
            bool none = true;
            for (const QJsonValue &item : session.recipe().step(lookupId)->keys.value("matches").toArray())
                none = none && !item.toObject().contains("approved") && session.state(*session.recipe().step(lookupId), item.toObject()) == toImportSession::Pending;
            check(had && none, "and its items wait again with it");
        }
        check(session.decline(user, lookupId).isEmpty() && !session.recipe().step(lookupId) && session.steps().columns("orders").size() == 8,
              "a declined step leaves the recipe, and what it made is gone");
        check(session.declined().size() == 1 && session.declined().at(0).value("step").toString() == lookupId && session.declined().at(0).value("state").toString() == "declined",
              "and stays on record as declined, for the one who proposed it");

        // ---- rule one: the originals are as they were
        check(bytes(folder + "/customers.xlsx") == customersBefore && bytes(folder + "/orders.xlsx") == ordersBefore, "the originals are byte for byte as they were");
    }
    check(QDir(scratch).entryList(QDir::Files).isEmpty(), "the scratch database is gone with the import", QDir(scratch).entryList(QDir::Files).join(","));

    // ---- the recipe on another computer: approvals do not travel
    {
        toImportApprovalsMemory other;
        toImportSession session(folder, scratch, other);
        const QString opened = session.open("Orders monthly");
        check(opened.isEmpty(), "the saved recipe is opened", opened);
        int elsewhere = 0, applied = 0;
        for (const toImportRecipe::Step &s : std::as_const(session.recipe().steps))
        {
            elsewhere += session.state(s) == toImportSession::ApprovedElsewhere;
            applied += session.state(s) == toImportSession::Applied || session.state(s) == toImportSession::Approved;
        }
        check(elsewhere >= 4 && applied == 0 && session.steps().rows("orders") == 309, "every approval in it is from elsewhere: nothing is applied",
              QString("%1 elsewhere, %2 applied").arg(elsewhere).arg(applied));
    }
    {
        // on the computer that gave them, they hold
        toImportSession session(folder, scratch, store);
        const QString opened = session.open("Orders monthly");
        check(opened.isEmpty() && session.steps().rows("orders") == 297
              && one(session, "SELECT COUNT(*) FROM w_orders WHERE k1 = 'd'") == "295", "opened where it was approved: applied again", opened);

        // ---- rule one: a file that changes stops everything
        QFile original(folder + "/orders.xlsx");
        check(original.open(QIODevice::Append) && original.write("x") == 1, "somebody changes an original");
        original.close();
        QString test, id;
        toImportSteps::Outcome out;
        const toImportRecipe::Step trim = step("trim", "orders", { { "columns", QJsonArray { "c3" } }, { "what", "ends" } });
        const QString stopped = session.test(trim, test, out);
        QList<toImportSession::Result> results;
        check(stopped.contains("orders.xlsx") && stopped.contains("changed") && !session.apply(results).isEmpty() && !session.save("again").isEmpty()
              && !session.approve(user, { "s1" }).isEmpty() && !session.propose("t1", QString(), id).isEmpty(), "nothing runs any more", stopped);
        // even when the file is put back: these rows are of a file that was changed under them
        check(original.resize(ordersBefore.size()) && !session.test(trim, test, out).isEmpty(), "and it stays stopped");
    }
    {
        // a recipe on a file that is not its file
        QFile original(folder + "/customers.xlsx");
        check(original.open(QIODevice::Append) && original.write("x") == 1, "another file changed");
        original.close();
        toImportSession session(folder, scratch, store);
        check(session.open("Orders monthly").contains("customers.xlsx"), "a recipe is not opened on a file that is not the one it was made for",
              session.open("Orders monthly"));
    }

    check(toImportSession::sameNumbers(QJsonObject { { "rows_in", 3 }, { "samples", QJsonArray { 1 } }, { "at", "a" } }, QJsonObject { { "rows_in", 3 }, { "test", "t2" } })
          && !toImportSession::sameNumbers(QJsonObject { { "rows_in", 3 } }, QJsonObject { { "rows_in", 4 } }), "same numbers");

    printf(Failures ? "%d failed\n" : "ok\n", Failures);
    return Failures ? 1 : 0;
}
