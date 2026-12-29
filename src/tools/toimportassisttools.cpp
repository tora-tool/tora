// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toimportassisttools.h"

#include "core/toimportprofile.h"
#include "core/toxlsxreader.h"
#include "tools/toimportassist.h"
#include "tools/toimportdata.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QJsonArray>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtWidgets/QLabel>

#include <memory>

namespace
{
typedef std::function<void(const QJsonObject &)> Done;

// The answer of a call, given once: also when the window went away before the session came to it
struct Answer
{
    Done done;
    bool given = false;
    void give(const QJsonObject &result)
    {
        if (given)
            return;
        given = true;
        done(result);
    }
    ~Answer()
    {
        if (given)
            return;
        // not on whatever thread this ends on: the tools answer on the program's
        const Done late = done;
        QMetaObject::invokeMethod(qApp, [late]() { late(QJsonObject { { "error", "the import window was closed" } }); }, Qt::QueuedConnection);
    }
};

const char *stateName(toImportSession::State state)
{
    switch (state)
    {
        case toImportSession::Pending: return "pending";
        case toImportSession::ApprovedElsewhere: return "approved_elsewhere_not_counted";
        case toImportSession::Approved: return "approved";
        case toImportSession::Applied: return "applied";
    }
    return "pending";
}

QJsonObject sourceJson(toImportSession &session, const toImportRecipe::Source &source)
{
    QJsonArray columns;
    for (const toImportRecipe::Column &column : source.columns)
        columns << QJsonObject { { "id", column.id }, { "heading", column.heading }, { "mostly", column.kind } };
    QJsonObject out { { "id", source.id }, { "file", source.file }, { "header_row", source.headerRow }, { "first_row", source.firstRow },
                      { "rows", session.steps().hasTable(source.id) ? session.steps().rows(source.id) : 0 }, { "columns", columns } };
    if (!source.sheet.isEmpty())
        out.insert("sheet", source.sheet);
    if (source.lastRow)
        out.insert("last_row", source.lastRow);
    return out;
}

QJsonObject begun(toImportSession &session, const QString &folder)
{
    QJsonArray files, recipes, sources;
    const QDir dir(folder);
    const QStringList names = dir.entryList(QStringList() << "*.xlsx" << "*.csv" << "*.txt" << "*.tsv" << "*.tab" << "*.tora-recipe.json",
                                            QDir::Files | QDir::Readable, QDir::Name);
    int listed = 0, opened = 0;
    for (const QString &name : names)
    {
        if (name.endsWith(QLatin1String(".tora-recipe.json")))
        {
            recipes << name;
            continue;
        }
        if (++listed > 100)
            break;
        QJsonObject file { { "file", name }, { "bytes", QFileInfo(dir.filePath(name)).size() } };
        // each workbook is opened to name its sheets: the first 20, and the
        // others say that they were not
        if (name.endsWith(QLatin1String(".xlsx"), Qt::CaseInsensitive) && ++opened > 20)
            file.insert("sheets_not_listed", QStringLiteral("only the first 20 workbooks are opened here; import_add_file reads this one"));
        else if (name.endsWith(QLatin1String(".xlsx"), Qt::CaseInsensitive))
        {
            toXlsxReader reader;
            if (reader.open(dir.filePath(name)))
            {
                QJsonArray sheets;
                for (const toImportReader::Sheet &sheet : reader.sheets())
                    sheets << (sheet.hidden ? sheet.name + QStringLiteral(" (hidden)") : sheet.name);
                file.insert("sheets", sheets);
            }
            else
                file.insert("not_readable", reader.error());
        }
        files << file;
    }
    for (const toImportRecipe::Source &source : std::as_const(session.recipe().sources))
        sources << sourceJson(session, source);
    QJsonObject out { { "folder", folder }, { "files", files }, { "loaded", sources }, { "steps", session.recipe().steps.size() },
                      { "rules", "The files are never changed. Nothing is applied without the user's approval in TOra's Pending Changes list." } };
    if (!recipes.isEmpty())
        out.insert("recipes", recipes);
    if (listed > 100)
        out.insert("more_files", true);
    return out;
}

QHash<QString, QString> headingsOf(toImportSession &session, const QString &table)
{
    QHash<QString, QString> headings;
    for (const toImportSteps::Column &column : session.steps().columns(table))
        headings.insert(column.id, column.heading);
    return headings;
}

// What a step measured, as the assistant may see it: with row data switched
// off for it (DisableAssistantRowData), shapes and counts
QJsonObject evidenceFor(const QJsonObject &evidence, bool values)
{
    return values ? evidence : toImportSteps::shapesOnly(evidence);
}

QJsonObject pendingJson(toImportSession &session, bool values)
{
    QJsonArray steps;
    int waiting = 0;
    for (const toImportRecipe::Step &step : std::as_const(session.recipe().steps))
    {
        const toImportSession::State state = session.state(step);
        QJsonObject one { { "step", step.id }, { "op", step.op }, { "class", step.cls }, { "state", stateName(state) }, { "evidence", evidenceFor(step.evidence, values) } };
        if (!step.on.isEmpty())
            one.insert("on", step.on);
        if (!session.reason(step.id).isEmpty())
            one.insert("waits_again_because", session.reason(step.id));
        const bool pairs = step.op == QLatin1String("map");
        if (pairs || step.op == QLatin1String("lookup"))
        {
            QJsonArray items;
            for (const QJsonValue &value : step.keys.value(pairs ? QLatin1String("pairs") : QLatin1String("matches")).toArray())
            {
                QJsonObject item = value.toObject();
                const toImportSession::State each = session.state(step, item);
                item.remove("approved");
                if (!values)
                    item = toImportSteps::shapesOnly(item);
                item.insert("state", stateName(each));
                waiting += each == toImportSession::Pending || each == toImportSession::ApprovedElsewhere ? 1 : 0;
                items << item;
            }
            one.insert("items", items);
        }
        else
            waiting += state == toImportSession::Pending || state == toImportSession::ApprovedElsewhere ? 1 : 0;
        steps << one;
    }
    QJsonArray declined;
    for (const QJsonObject &one : session.declined())
        declined << one;
    return QJsonObject { { "steps", steps }, { "waiting_for_the_user", waiting },
                         { "declined_by_the_user", declined },
                         { "note", waiting ? "what waits is approved by the user in TOra's Pending Changes list, not by you and not by telling you"
                                   : "nothing waits for the user" } };
}
}

void toImportAssistTools::target(toImportData *window, const QJsonObject &input, bool values, const Done &done)
{
    toImportAssist *assist = window ? window->assist() : nullptr;
    if (!assist)
    {
        done(QJsonObject { { "error", "no assisted import is open: call import_begin first" } });
        return;
    }
    const QString table = input.value("table").toString(), into = input.value("into").toString().trimmed();
    if (into.isEmpty())
    {
        done(QJsonObject { { "error", "into: the table of the database the rows go to" } });
        return;
    }
    if (window->hasTransaction())
    {
        done(QJsonObject { { "error", "rows are loaded and not committed in the import window: the user commits or rolls back first" } });
        return;
    }
    // the snapshot the window shows may be a moment old: after what was handed over before this. The rows
    // are checked and loaded from the work copy, so its files must still be the ones that were read.
    const std::shared_ptr<Answer> answer = std::make_shared<Answer>();
    answer->done = done;
    const QPointer<toImportData> guard(window);
    assist->run([](toImportSession &session) { return session.checkSources(true); }, window, [answer, guard, table, into, values](const QString &refused)
    {
        toImportData *window = guard;
        if (!refused.isEmpty())
        {
            answer->give(QJsonObject { { "error", refused } });
            return;
        }
        if (!window->setWorkTable(table))
        {
            answer->give(QJsonObject { { "error", QStringLiteral("there is no table \"%1\" in the work copy").arg(table) } });
            return;
        }
        // the window reads, matches and checks by itself: first the work copy, and when that has come to rest the
        // table (asking for both at once would stop the reading of the first)
        QTimer *timer = new QTimer(window);
        timer->setInterval(150);
        const std::shared_ptr<int> waited = std::make_shared<int>(0);
        const std::shared_ptr<bool> asked = std::make_shared<bool>(false);
        QObject::connect(timer, &QTimer::timeout, window, [answer, guard, timer, waited, asked, table, into, values]()
        {
            toImportData *window = guard;
            *waited += 150;
            if (*waited < 450 || (!window->idle() && *waited < 120000))
                return;
            if (!*asked && window->idle())
            {
                *asked = true;
                *waited = 0;
                window->setTable(into);
                return;
            }
            if (*waited < 900)
                return;
            timer->stop();
            timer->deleteLater();
            QJsonObject out { { "table", table }, { "into", into } };
            if (!window->idle())
            {
                out.insert("error", "the import window is still reading or checking after two minutes");
                answer->give(out);
                return;
            }
            if (!window->hasTable())
            {
                answer->give(QJsonObject { { "error", QStringLiteral("the database has no table %1 that this login can see").arg(into) } });
                return;
            }
            const toImport::Table &target = window->targetTable();
            const toImport::Mapping mapping = window->mapping();
            const QStringList headings = window->assist()->snapshot().headings.value(table);
            QJsonArray columns;
            QStringList used;
            for (qsizetype i = 0; i < target.columns.size(); ++i)
            {
                const toImport::Source source = mapping.sources.value(i);
                QJsonObject one { { "column", target.columns.at(i).name } };
                if (source.kind == toImport::Source::File)
                {
                    one.insert("fed_by", headings.value(source.column));
                    used << headings.value(source.column);
                }
                else if (source.kind == toImport::Source::Constant)
                    one.insert("constant", source.text);
                else if (source.kind == toImport::Source::Sequence)
                    one.insert("sequence", source.text);
                else
                    one.insert("fed_by", QJsonValue());
                columns << one;
            }
            QJsonArray unused;
            for (const QString &heading : headings)
                if (!used.contains(heading))
                    unused << heading;
            out.insert("columns_of_the_table", columns);
            out.insert("columns_of_the_file_not_used", unused);
            out.insert("matched_by", "heading; the user can change it in the window");
            out.insert("check_column_of_the_window", window->checkLines());
            const toImportCheckResult &check = window->checkResult();
            if (window->checked())
            {
                QJsonArray first;
                for (qsizetype i = 0; i < check.first.size() && i < 40; ++i)
                {
                    const toImport::Failure &failure = check.first.at(i);
                    QJsonObject one { { "row", failure.row }, { "reason", failure.reason },
                                      { "column", failure.column >= 0 ? target.columns.value(failure.column).name : QStringLiteral("(the row)") } };
                    if (values)
                        one.insert("value", failure.value.left(200));
                    first << one;
                }
                QJsonObject checked { { "rows", check.rows }, { "failing_rows", check.failingRows }, { "failures", check.failures } };
                if (!first.isEmpty())
                    checked.insert("first_failures", first);
                if (!check.error.isEmpty())
                    checked.insert("error", check.error);
                out.insert("check", checked);
            }
            else
            {
                QString says;
                if (QLabel *status = window->findChild<QLabel*>("importStatus"))
                    says = status->text();
                if (QLabel *note = window->findChild<QLabel*>("importFileNote"))
                    if (!note->text().isEmpty())
                        says = note->text() + QLatin1Char('\n') + says;
                out.insert("check", QJsonObject { { "not_run", says.isEmpty() ? QStringLiteral("the import window shows what is missing") : says } });
            }
            out.insert("note", "nothing was loaded. import_load loads it uncommitted (or the user presses Load in the import window); with \"do not commit\" chosen the rows stay "
                               "uncommitted for a look, and Commit or Rollback there are the user's alone");
            answer->give(out);
        });
        timer->start();
    });
}

void toImportAssistTools::call(toImportData *window, const QString &what, const QJsonObject &input, bool values, const Done &done)
{
    toImportAssist *assist = window ? window->assist() : nullptr;
    if (!assist)
    {
        done(QJsonObject { { "error", "no assisted import is open: call import_begin first" } });
        return;
    }
    const QString folder = assist->folder();
    const std::shared_ptr<QJsonObject> result = std::make_shared<QJsonObject>();
    toImportAssist::Work work;
    if (what == QLatin1String("begin"))
        work = [result, folder](toImportSession &session)
    {
        *result = begun(session, folder);
        return QString();
    };
    else if (what == QLatin1String("add_file"))
        work = [result, input, values](toImportSession &session)
    {
        const QString id = input.value("id").toString();
        const qint64 header = input.contains("header_row") ? qint64(input.value("header_row").toDouble()) : 1;
        const qint64 first = input.contains("first_row") ? qint64(input.value("first_row").toDouble()) : header + 1;
        const QString error = session.addSource(id, input.value("file").toString(), input.value("sheet").toString(), header, first,
                                                qint64(input.value("last_row").toDouble()));
        if (!error.isEmpty())
            return error;
        *result = sourceJson(session, *session.recipe().source(id));
        toImportProfile::Options options;
        options.values = values;
        QString problem;
        const QJsonObject layout = toImportProfile::layout(session.scratch(), id, 15, options, problem);
        result->insert("rows_of_the_sheet", layout.value("rows_of_the_sheet"));
        result->insert("last_row_of_the_sheet", layout.value("last_row_of_the_sheet"));
        result->insert("rows_of_the_sheet_note", layout.value("rows_of_the_sheet_note"));
        result->insert("first_rows", layout.value("first_rows"));
        result->insert("kinds", layout.value("kinds"));
        result->insert("note", "check in first_rows that header_row and first_row are right; if not, import_set_block");
        return QString();
    };
    else if (what == QLatin1String("set_block"))
        work = [result, input](toImportSession &session)
    {
        const QString id = input.value("id").toString();
        const QString error = session.setBlock(id, qint64(input.value("header_row").toDouble()), qint64(input.value("first_row").toDouble()),
                                               qint64(input.value("last_row").toDouble()));
        if (error.isEmpty())
            *result = sourceJson(session, *session.recipe().source(id));
        return error;
    };
    else if (what == QLatin1String("profile"))
        work = [result, input, values](toImportSession &session)
    {
        const QString table = input.value("table").toString();
        if (!toImportScratch::validId(table) || !session.steps().hasTable(table))
            return QStringLiteral("there is no table \"%1\": the tables are the names given in import_add_file").arg(table);
        const QString stopped = session.checkSources(false);
        if (!stopped.isEmpty())
            return stopped;
        toImportProfile::Options options;
        options.values = values;
        options.rowsListed = qBound(1, input.value("rows_listed").toInt(30), 400);
        QString error;
        *result = toImportProfile::table(session.scratch(), QStringLiteral("w_") + table, headingsOf(session, table), options, error);
        result->insert("table", table);
        if (!values)
            result->insert("note", "the administrator has switched off row data for the assistant: shapes and counts only");
        return error;
    };
    else if (what == QLatin1String("test_step"))
        work = [result, input, values](toImportSession &session)
    {
        toImportRecipe::Step step;
        step.op = input.value("op").toString();
        step.on = input.value("on").toString();
        step.keys = input.value("keys").toObject();
        step.where = input.value("where").toObject();
        QString test;
        toImportSteps::Outcome outcome;
        const QString error = session.test(step, test, outcome);
        if (!error.isEmpty())
            return error;
        *result = QJsonObject { { "test", test }, { "class", outcome.cls }, { "evidence", evidenceFor(outcome.evidence, values) },
                                { "kept", false }, { "note", "measured by TOra, nothing was changed; import_propose puts it before the user" } };
        if (outcome.stopped)
            result->insert("cannot_be_applied_as_it_is", true);
        return QString();
    };
    else if (what == QLatin1String("propose"))
        work = [result, input](toImportSession &session)
    {
        QString id;
        const QString error = session.propose(input.value("test").toString(), input.value("note").toString(), id);
        if (error.isEmpty())
            *result = QJsonObject { { "step", id }, { "state", "pending" },
                                    { "note", "it waits in TOra's Pending Changes list; only the user's tick there approves it" } };
        return error;
    };
    else if (what == QLatin1String("pending"))
        work = [result, values](toImportSession &session)
    {
        *result = pendingJson(session, values);
        const QString stopped = session.checkSources(false);
        if (!stopped.isEmpty())
            result->insert("stopped", stopped);
        return QString();
    };
    else if (what == QLatin1String("apply"))
        work = [result, values](toImportSession &session)
    {
        QList<toImportSession::Result> results;
        const QString error = session.apply(results);
        if (!error.isEmpty())
            return error;
        QJsonArray applied;
        for (const toImportSession::Result &each : std::as_const(results))
        {
            QJsonObject one { { "step", each.step }, { "evidence", evidenceFor(each.outcome.evidence, values) } };
            if (each.lostApproval)
                one.insert("waits_again", "changed by an earlier step: the user approves it anew");
            else if (!each.outcome.error.isEmpty())
                one.insert("failed", each.outcome.error);
            else
                one.insert("applied", true);
            if (each.differsFromTest)
                one.insert("differs_from_its_test", true);
            applied << one;
        }
        *result = pendingJson(session, values);
        result->insert("applied_now", applied);
        return QString();
    };
    else if (what == QLatin1String("query"))
        work = [result, input, values](toImportSession &session)
    {
        if (!values)
            return QStringLiteral("the administrator has switched off row data for the assistant (DisableAssistantRowData): "
                                  "import_profile gives shapes and counts");
        const QString stopped = session.checkSources(false);
        if (!stopped.isEmpty())
            return stopped;
        QStringList tables;
        for (const QString &id : session.recipe().tablesBefore())
            if (session.steps().hasTable(id))
                tables << QStringLiteral("w_") + id;
        const int most = qBound(1, input.value("max_rows").toInt(50), 500);
        toImportScratch::Limits limits;
        limits.milliseconds = 20000;
        limits.aggregates = true;   // counts and totals are what it is for
        QJsonArray rows;
        QStringList columns;
        bool more = false;
        const QString error = session.scratch().selectRestricted(input.value("sql").toString(), tables, limits,
                                                                 [&](const QStringList &names, const QList<toImportScratch::Value> &row)
        {
            columns = names;
            if (rows.size() >= most)
            {
                more = true;
                return false;
            }
            QJsonArray one;
            for (const toImportScratch::Value &value : row)
                one << (value ? QJsonValue(value->left(400)) : QJsonValue());
            rows << one;
            return true;
        });
        if (!error.isEmpty() && !more)
            return error;
        *result = QJsonObject { { "columns", QJsonArray::fromStringList(columns) }, { "rows", rows }, { "row_count", rows.size() } };
        if (more)
            result->insert("more_rows", true);
        return QString();
    };
    else if (what == QLatin1String("save"))
    {
        // where the window loads the work copy to, as it stands there now: kept with the steps
        const QString from = window->workTable();
        const toImport::Table target = window->hasTable() ? window->targetTable() : toImport::Table();
        const toImport::Mapping mapping = window->mapping();
        static const char *const modes[] = { "insert", "update", "merge", "delete" };
        const QString mode = QLatin1String(modes[qBound(0, window->chosenMode(), 3)]);
        const QJsonObject chosen = window->chosenOptions();
        work = [result, input, folder, from, target, mapping, mode, chosen](toImportSession &session)
    {
        const QString name = input.value("name").toString();
        bool withLoad = false;
        if (!from.isEmpty() && !target.columns.isEmpty() && mapping.sources.size() == target.columns.size())
        {
            QList<toImportSession::LoadColumn> columns;
            QStringList keys;
            for (qsizetype i = 0; i < target.columns.size(); ++i)
            {
                const toImport::Source &source = mapping.sources.at(i);
                toImportSession::LoadColumn one;
                one.name = target.columns.at(i).name;
                if (source.kind == toImport::Source::File)
                    one.column = source.column;
                else if (source.kind == toImport::Source::Constant)
                    one.constant = source.text.isNull() ? QStringLiteral("") : source.text;
                else if (source.kind == toImport::Source::Sequence)
                    one.sequence = source.text;
                else
                    continue;
                columns << one;
                if (i < mapping.keys.size() && mapping.keys.at(i))
                    keys << one.name;
            }
            withLoad = session.setLoad(from, target.schema, target.name, mode, keys, columns, chosen).isEmpty();
        }
        const QString error = session.save(name);
        if (error.isEmpty())
            *result = QJsonObject { { "saved_as", QDir(folder).filePath(name + QStringLiteral(".tora-recipe.json")) },
                                    { "note", "the recipe holds real values of the files (examples, pairs); approvals in it count only on this user's TOra" } };
        if (error.isEmpty() && withLoad)
            result->insert("load_saved", QJsonObject { { "from", from }, { "table", target.schema + QLatin1Char('.') + target.name }, { "mode", mode } });
        return error;
    };
    }
    else
    {
        done(QJsonObject { { "error", "not a call of the assisted import: " + what } });
        return;
    }
    const std::shared_ptr<Answer> answer = std::make_shared<Answer>();
    answer->done = done;
    const QPointer<toImportData> shown(window);
    assist->run(work, window, [answer, result, what, shown, folder](const QString &error)
    {
        // the window shows the file with the block the import now reads it by
        if (error.isEmpty() && what == QLatin1String("set_block") && shown)
            shown->followBlock(QDir(folder).filePath(result->value("file").toString()), result->value("header_row").toInteger(),
                               result->value("first_row").toInteger(), result->value("last_row").toInteger());
        answer->give(error.isEmpty() ? *result : QJsonObject { { "error", error } });
    });
}
