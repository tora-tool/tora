// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportsession.h"

#include "core/tocsvreader.h"
#include "core/toxlsxreader.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonArray>
#include <QtCore/QSaveFile>

namespace
{
QString now()
{
    return QDateTime::currentDateTime().toOffsetFromUtc(QDateTime::currentDateTime().offsetFromUtc()).toString(Qt::ISODate);
}

// The hash of a file read through: empty when it cannot be read
QString hashOf(const QString &path, qint64 &size)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return QString();
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file))
        return QString();
    size = file.size();
    return QString::fromLatin1(hash.result().toHex());
}

bool textFile(const QString &file)
{
    const QString lower = file.toLower();
    return lower.endsWith(QLatin1String(".csv")) || lower.endsWith(QLatin1String(".txt")) || lower.endsWith(QLatin1String(".tsv"))
           || lower.endsWith(QLatin1String(".tab"));
}

const char *const Suffix = ".tora-recipe.json";
}

toImportSession::toImportSession(const QString &folder, const QString &scratch, toImportApprovals &store)
    : Folder(folder), ScratchFolder(scratch), Store(store)
{
    Steps = std::make_unique<toImportSteps>(Scratch, Recipe);
}

toImportSession::~toImportSession()
{
    Steps.reset();
    Scratch.close();
}

// ----------------------------------------------------------------- sources

// The columns of a source as first seen: heading, and what most of the values are
void toImportSession::describeColumns(toImportRecipe::Source &source, int count)
{
    source.columns.clear();
    QStringList headings;
    if (source.headerRow > 0)
    {
        auto query = Scratch.prepare(QStringLiteral("SELECT * FROM src_%1 WHERE _row = %2").arg(source.id).arg(source.headerRow));
        if (query && query->step())
            for (int c = 1; c <= count; ++c)
                headings << query->text(2 * c - 1);
    }
    QString where = QStringLiteral("_row >= %1 AND _row <> %2").arg(source.firstRow).arg(source.headerRow);
    if (source.lastRow > 0)
        where += QStringLiteral(" AND _row <= %1").arg(source.lastRow);
    for (int c = 1; c <= count; ++c)
    {
        static const QHash<QString, QString> kinds { { "t", "text" }, { "e", "text" }, { "n", "number" }, { "d", "date" }, { "m", "datetime" },
                                                     { "i", "time" }, { "b", "boolean" } };
        QString kind = QStringLiteral("empty");
        auto query = Scratch.prepare(QStringLiteral("SELECT k%1, COUNT(*) FROM src_%2 WHERE %3 AND k%1 IS NOT NULL GROUP BY k%1 ORDER BY 2 DESC, 1")
                                     .arg(c).arg(source.id, where));
        if (query && query->step())
            kind = kinds.value(query->text(0), QStringLiteral("text"));
        source.columns << toImportRecipe::Column { QStringLiteral("c%1").arg(c), c, headings.value(c - 1), kind };
    }
}

// What is wrong with the rows given for a block of data; empty if nothing
static QString blockUnsound(qint64 headerRow, qint64 firstRow, qint64 lastRow)
{
    if (headerRow < 0)
        return toImportSession::tr("The heading row is %1: give its number, or 0 for a file without headings").arg(headerRow);
    if (firstRow < 1)
        return toImportSession::tr("The first row of the data is %1: rows are counted from 1").arg(firstRow);
    if (lastRow < 0)
        return toImportSession::tr("The last row of the data is %1: give its number, or 0 for the end of the file").arg(lastRow);
    if (lastRow && lastRow < firstRow)
        return toImportSession::tr("The last row of the data (%1) is above its first row (%2)").arg(lastRow).arg(firstRow);
    return QString();
}

QString toImportSession::setBlock(const QString &id, qint64 headerRow, qint64 firstRow, qint64 lastRow)
{
    const QString stopped = checkSources(false);
    if (!stopped.isEmpty())
        return stopped;
    toImportRecipe::Source *source = Recipe.source(id);
    if (!source)
        return tr("There is no source %1").arg(id);
    if (const QString unsound = blockUnsound(headerRow, firstRow, lastRow); !unsound.isEmpty())
        return unsound;
    // the steps were measured on the block as it was: they go first, by the user's hand
    for (const toImportRecipe::Step &step : std::as_const(Recipe.steps))
        if (step.on == id || Recipe.reads(step).contains(id))
            return tr("Step %1 works on %2 already: the block of its data can be set only before anything is proposed for it").arg(step.id, id);
    source->headerRow = headerRow;
    source->firstRow = firstRow;
    source->lastRow = lastRow;
    describeColumns(*source, int(Scratch.columnIds(QStringLiteral("src_") + id).size()));
    QList<Result> results;
    return apply(results);
}

QString toImportSession::readSource(toImportRecipe::Source &source)
{
    QString error;
    const QString path = toImportRecipe::resolve(Folder, source.file, error);
    if (path.isEmpty())
        return error;
    if (!QFileInfo(path).isFile())
        return tr("There is no file %1 in the folder").arg(source.file);
    if (!Scratch.isOpen() && !Scratch.create(ScratchFolder))
        return Scratch.error();
    // the hash before the rows and after: what was read is what was hashed
    qint64 size = 0;
    const QString before = hashOf(path, size);
    if (before.isEmpty())
        return tr("The file %1 cannot be read").arg(source.file);
    toImportScratch::Loaded loaded;
    if (source.kind == QLatin1String("csv"))
    {
        toCsvReader reader;
        if (!reader.open(path))
            return tr("%1: %2").arg(source.file, reader.error());
        if (!source.csv.isEmpty())
        {
            toCsvReader::Format format = reader.format();
            const QString encoding = source.csv.value("encoding").toString();
            format.encoding = encoding == QLatin1String("UTF-16LE") ? toCsvReader::Utf16LE : encoding == QLatin1String("UTF-16BE") ? toCsvReader::Utf16BE
                              : encoding == QLatin1String("windows-1252") ? toCsvReader::Windows1252 : toCsvReader::Utf8;
            if (!source.csv.value("delimiter").toString().isEmpty())
                format.delimiter = source.csv.value("delimiter").toString().at(0);
            reader.setFormat(format);
        }
        else
        {
            const toCsvReader::Format format = reader.format();
            static const char *const names[] = { "UTF-8", "UTF-16LE", "UTF-16BE", "windows-1252" };
            source.csv = QJsonObject { { "delimiter", QString(format.delimiter) }, { "quote", "\"" }, { "encoding", QLatin1String(names[format.encoding]) } };
            // how the file begins and how its lines end, for whoever writes a file like it
            QFile bytes(path);
            if (bytes.open(QIODevice::ReadOnly))
            {
                const QByteArray head = bytes.read(1 << 20);
                source.csv.insert("byte_order_mark", head.startsWith("\xef\xbb\xbf") || head.startsWith("\xff\xfe") || head.startsWith("\xfe\xff") ? "yes" : "no");
                const bool wide = format.encoding == toCsvReader::Utf16LE || format.encoding == toCsvReader::Utf16BE;
                const QByteArray plain = wide ? QByteArray(head).replace('\0', "") : head;
                const qsizetype pairs = plain.count("\r\n"), feeds = plain.count('\n') - pairs, returns = plain.count('\r') - pairs;
                const int kinds = (pairs > 0) + (feeds > 0) + (returns > 0);
                source.csv.insert("line_ends", kinds == 0 ? "none" : kinds > 1 ? "mixed" : pairs ? "crlf" : feeds ? "lf" : "cr");
            }
        }
        if (!reader.select(0))
            return tr("%1: %2").arg(source.file, reader.error());
        loaded = Scratch.loadSource(source.id, reader);
    }
    else
    {
        toXlsxReader reader;
        if (!reader.open(path))
            return tr("%1: %2").arg(source.file, reader.error());
        const QList<toImportReader::Sheet> sheets = reader.sheets();
        int index = source.sheet.isEmpty() ? 0 : -1;
        for (int i = 0; i < sheets.size(); ++i)
            if (!source.sheet.isEmpty() && sheets.at(i).name == source.sheet)
                index = i;
        if (index < 0 || index >= sheets.size())
            return tr("%1 has no sheet \"%2\"").arg(source.file, source.sheet);
        source.sheet = sheets.at(index).name;
        if (!reader.select(index))
            return tr("%1: %2").arg(source.file, reader.error());
        loaded = Scratch.loadSource(source.id, reader);
    }
    if (!loaded.error.isEmpty())
        return tr("%1: %2").arg(source.file, loaded.error);
    qint64 sizeAfter = 0;
    if (hashOf(path, sizeAfter) != before)
        return tr("The file %1 changed while it was read").arg(source.file);
    if (!source.sha256.isEmpty() && source.sha256 != before)
    {
        // a recipe opened on a file that is not the one it was made for: that is a replay, not this
        return tr("The file %1 is not the file this recipe was made for (its contents differ)").arg(source.file);
    }
    source.sha256 = before;
    source.size = size;
    Files.insert(source.id, Seen { size, QFileInfo(path).lastModified() });

    if (source.columns.isEmpty())
        describeColumns(source, loaded.columns);
    return QString();
}

QString toImportSession::addSource(const QString &id, const QString &file, const QString &sheet, qint64 headerRow, qint64 firstRow, qint64 lastRow)
{
    if (!toImportScratch::validId(id))
        return tr("\"%1\" is no name for a source: lower-case letters, digits and _, a letter first").arg(id);
    if (Recipe.source(id) || Recipe.tablesBefore().contains(id))
        return tr("There is a source %1 already").arg(id);
    if (Recipe.sources.size() >= toImportRecipe::MaxSources)
        return tr("A recipe has at most %1 sources").arg(int(toImportRecipe::MaxSources));
    if (const QString unsound = blockUnsound(headerRow, firstRow, lastRow); !unsound.isEmpty())
        return unsound;
    toImportRecipe::Source source;
    source.id = id;
    source.kind = textFile(file) ? QStringLiteral("csv") : QStringLiteral("xlsx");
    source.file = file;
    source.sheet = sheet;
    source.headerRow = headerRow;
    source.firstRow = firstRow;
    source.lastRow = lastRow;
    const QString error = readSource(source);
    if (!error.isEmpty())
        return error;
    Recipe.sources << source;
    if (Recipe.created.isEmpty())
        Recipe.created = now();
    // the working tables anew: a source more, and every approved step again on top
    QList<Result> results;
    return apply(results);
}

QString toImportSession::checkSources(bool thorough)
{
    if (!Stopped.isEmpty())
        return Stopped;
    for (const toImportRecipe::Source &source : std::as_const(Recipe.sources))
    {
        if (source.kind == QLatin1String("table"))
            continue;
        QString error;
        const QString path = toImportRecipe::resolve(Folder, source.file, error);
        const QFileInfo info(path);
        bool same = !path.isEmpty() && info.isFile();
        if (same)
        {
            const Seen seen = Files.value(source.id);
            if (thorough || info.size() != seen.size || info.lastModified() != seen.modified)
            {
                qint64 size = 0;
                same = hashOf(path, size) == source.sha256;
                if (same)
                    Files.insert(source.id, Seen { size, info.lastModified() });
            }
        }
        if (!same)
        {
            // rule one. Nothing more runs on rows that are no longer the file's.
            Stopped = tr("The file %1 was changed, moved or removed after TOra read it. Nothing more is done with its rows: "
                         "close this import and begin again with the file as it is now.").arg(source.file);
            say(Stopped);
            return Stopped;
        }
    }
    return QString();
}

// ------------------------------------------------------- tests and proposals

QString toImportSession::test(const toImportRecipe::Step &given, QString &testId, toImportSteps::Outcome &outcome)
{
    const QString stopped = checkSources(false);
    if (!stopped.isEmpty())
        return stopped;
    Tested tested;
    tested.step = given;
    // the proposer's keys only: evidence, class and approval are never taken from outside
    tested.step.id = QStringLiteral("s1");
    tested.step.cls.clear();
    tested.step.evidence = QJsonObject();
    tested.step.approved = toImportRecipe::Approval();
    tested.step.note.clear();
    // a pair of a map that changes nothing is nothing to ask the user about
    if (tested.step.op == QLatin1String("map"))
    {
        QJsonArray pairs;
        for (const QJsonValue &pair : tested.step.keys.value("pairs").toArray())
            if (pair.toObject().value("from") != pair.toObject().value("to"))
                pairs << pair;
        if (!pairs.isEmpty())
            tested.step.keys["pairs"] = pairs;
    }
    tested.outcome = Steps->test(tested.step);
    outcome = tested.outcome;
    if (!outcome.ok())
        return outcome.error;
    tested.generation = Steps->generation();
    testId = QStringLiteral("t%1").arg(++LastTest);
    Tests.insert(testId, tested);
    return QString();
}

QString toImportSession::propose(const QString &testId, const QString &note, QString &stepId)
{
    const QString stopped = checkSources(true);
    if (!stopped.isEmpty())
        return stopped;
    const auto it = Tests.constFind(testId);
    if (it == Tests.constEnd())
        return tr("There is no test %1: test the step first").arg(testId);
    if (it->generation != Steps->generation())
        return tr("The rows changed since the test %1: test the step again").arg(testId);
    if (it->outcome.stopped)
        return tr("The step of the test %1 cannot be applied as it is: see \"many\" in its evidence").arg(testId);
    if (note.size() > toImportRecipe::MaxNote)
        return tr("A note has at most %1 characters").arg(int(toImportRecipe::MaxNote));
    if (Recipe.steps.size() >= toImportRecipe::MaxSteps)
        return tr("A recipe has at most %1 steps").arg(int(toImportRecipe::MaxSteps));
    toImportRecipe::Step step = it->step;
    step.id = Recipe.nextStepId();
    step.note = note;
    step.cls = it->outcome.cls;
    step.evidence = it->outcome.evidence;
    step.evidence["test"] = testId;
    step.evidence["at"] = now();
    Recipe.steps << step;
    const QString problem = Recipe.problem();
    if (!problem.isEmpty())
    {
        Recipe.steps.removeLast();
        return problem;
    }
    stepId = step.id;
    Recipe.modified = now();
    say(tr("Proposed: step %1 (%2 on %3, %4)").arg(step.id, step.op, step.on.isEmpty() ? step.keys.value("into").toString() : step.on, step.cls));
    return QString();
}

// ---------------------------------------------------------------- approvals

bool toImportSession::approvalHolds(const toImportRecipe::Approval &approval, const QString &digest, const QStringList &reads) const
{
    if (!approval.given() || approval.digest != digest)
        return false;
    for (const QString &id : reads)
    {
        const toImportRecipe::Source *source = Recipe.source(id);
        if (!source || approval.sources.value(id) != source->sha256)
            return false;
    }
    return true;
}

toImportRecipe::Approval toImportSession::approvalFor(const QString &digest, const QStringList &reads, const QString &how)
{
    toImportRecipe::Approval approval;
    approval.at = now();
    approval.how = how;
    approval.digest = digest;
    for (const QString &id : reads)
        if (const toImportRecipe::Source *source = Recipe.source(id))
            approval.sources.insert(id, source->sha256);
    Store.record(digest, approval.at);
    return approval;
}

toImportSession::State toImportSession::state(const toImportRecipe::Step &step) const
{
    if (!approvalHolds(step.approved, toImportRecipe::digest(step), Recipe.reads(step)))
        return Pending;
    if (!Store.given(step.approved.digest))
        return ApprovedElsewhere;
    return AppliedSteps.contains(step.id) ? Applied : Approved;
}

toImportSession::State toImportSession::state(const toImportRecipe::Step &step, const QJsonObject &item) const
{
    const toImportRecipe::Approval approval = toImportRecipe::Approval::fromJson(item.value("approved").toObject());
    if (!approvalHolds(approval, toImportRecipe::itemDigest(step, item), Recipe.reads(step)))
        return Pending;
    if (!Store.given(approval.digest))
        return ApprovedElsewhere;
    return AppliedSteps.contains(step.id) ? Applied : Approved;
}

QString toImportSession::approve(const toImportUser &, const QStringList &stepIds)
{
    const QString stopped = checkSources(true);
    if (!stopped.isEmpty())
        return stopped;
    if (stepIds.isEmpty())
        return tr("No step is chosen");
    for (const QString &id : stepIds)
    {
        const toImportRecipe::Step *step = Recipe.step(id);
        if (!step)
            return tr("There is no step %1").arg(id);
        if (step->evidence.isEmpty() || step->cls.isEmpty())
            return tr("Step %1 was never tested: there is nothing to approve it by").arg(id);
        if (stepIds.size() > 1 && step->cls != QLatin1String("mechanical"))
            return tr("Step %1 is a judgment: it is approved by itself, not in a group").arg(id);
    }
    const QString how = stepIds.size() > 1 ? QStringLiteral("group") : QStringLiteral("one");
    for (const QString &id : stepIds)
    {
        toImportRecipe::Step *step = Recipe.step(id);
        step->approved = approvalFor(toImportRecipe::digest(*step), Recipe.reads(*step), how);
        Reasons.remove(id);
        say(tr("Approved by the user: step %1 (%2 on %3), %4").arg(id, step->op, step->on.isEmpty() ? step->keys.value("into").toString() : step->on,
                                                                  how == QLatin1String("one") ? tr("by itself") : tr("in a group of %1").arg(stepIds.size())));
    }
    Recipe.modified = now();
    return QString();
}

QString toImportSession::approveItems(const toImportUser &user, const QString &stepId, const QList<int> &items)
{
    const QString stopped = checkSources(true);
    if (!stopped.isEmpty())
        return stopped;
    toImportRecipe::Step *step = Recipe.step(stepId);
    if (!step)
        return tr("There is no step %1").arg(stepId);
    const QString key = step->op == QLatin1String("map") ? QStringLiteral("pairs") : QStringLiteral("matches");
    if (step->op != QLatin1String("map") && step->op != QLatin1String("lookup"))
        return tr("Step %1 has no items").arg(stepId);
    QJsonArray list = step->keys.value(key).toArray();
    for (const int index : items)
        if (index < 0 || index >= list.size())
            return tr("Step %1 has no item %2").arg(stepId).arg(index + 1);
    const QStringList reads = Recipe.reads(*step);
    for (const int index : items)
    {
        QJsonObject item = list.at(index).toObject();
        item["approved"] = approvalFor(toImportRecipe::itemDigest(*step, item), reads, QStringLiteral("one")).toJson();
        list[index] = item;
        say(tr("Approved by the user: item %1 of step %2").arg(index + 1).arg(stepId));
    }
    step->keys[key] = list;
    // an item's approval is no part of the step's digest: the step's own approval stands, or is given now
    if (state(*step) == Pending || state(*step) == ApprovedElsewhere)
        return approve(user, QStringList(stepId));
    Recipe.modified = now();
    return QString();
}

QString toImportSession::decline(const toImportUser &, const QString &stepId)
{
    for (qsizetype i = 0; i < Recipe.steps.size(); ++i)
        if (Recipe.steps.at(i).id == stepId)
        {
            // what later steps stand on stays: a step others are "on" cannot leave
            const QString into = Recipe.steps.at(i).keys.value("into").toString();
            for (qsizetype j = i + 1; !into.isEmpty() && j < Recipe.steps.size(); ++j)
                if (Recipe.steps.at(j).on == into || Recipe.steps.at(j).keys.value("reads").toArray().contains(into) || Recipe.steps.at(j).keys.value("sources").toArray().contains(into) || Recipe.steps.at(j).keys.value("from").toObject().value("source").toString() == into)
                    return tr("Step %1 works on what step %2 makes: decline that one first").arg(Recipe.steps.at(j).id, stepId);
            for (const toImportRecipe::Load &load : std::as_const(Recipe.loads))
                if (!into.isEmpty() && load.from == into)
                    return tr("The load %1 reads what step %2 makes").arg(load.id, stepId);
            const bool wasApplied = AppliedSteps.contains(stepId);
            say(tr("Declined by the user: step %1 (%2)").arg(stepId, Recipe.steps.at(i).op));
            DeclinedSteps << QJsonObject { { "step", stepId }, { "op", Recipe.steps.at(i).op }, { "on", Recipe.steps.at(i).on },
                                           { "keys", Recipe.steps.at(i).keys }, { "note", Recipe.steps.at(i).note }, { "state", "declined" } };
            Recipe.steps.removeAt(i);
            AppliedSteps.remove(stepId);
            Reasons.remove(stepId);
            Recipe.modified = now();
            if (wasApplied)
            {
                QList<Result> results;
                return apply(results);
            }
            return QString();
        }
    return tr("There is no step %1").arg(stepId);
}

QString toImportSession::takeBack(const toImportUser &, const QString &stepId)
{
    toImportRecipe::Step *step = Recipe.step(stepId);
    if (!step)
        return tr("There is no step %1").arg(stepId);
    step->approved = toImportRecipe::Approval();
    // the items of the step were approved under it: they wait again with it
    for (const char *key : { "pairs", "matches" })
        if (step->keys.contains(QLatin1String(key)) && (step->op == QLatin1String("map") || step->op == QLatin1String("lookup")))
        {
            QJsonArray list = step->keys.value(QLatin1String(key)).toArray();
            for (qsizetype i = 0; i < list.size(); ++i)
            {
                QJsonObject item = list.at(i).toObject();
                item.remove(QLatin1String("approved"));
                list[i] = item;
            }
            step->keys[QLatin1String(key)] = list;
        }
    Reasons[stepId] = tr("the user took the approval back");
    say(tr("Taken back by the user: the approval of step %1").arg(stepId));
    Recipe.modified = now();
    if (!AppliedSteps.contains(stepId))
        return QString();
    QList<Result> results;
    return apply(results);
}

// ------------------------------------------------------------------ applying

bool toImportSession::sameNumbers(const QJsonObject &a, const QJsonObject &b)
{
    QJsonObject x = a, y = b;
    for (const char *key : { "samples", "test", "at" })
    {
        x.remove(QLatin1String(key));
        y.remove(QLatin1String(key));
    }
    return x == y;
}

QString toImportSession::apply(QList<Result> &results)
{
    results.clear();
    const QString stopped = checkSources(true);
    if (!stopped.isEmpty())
        return stopped;
    const QString error = Steps->start();
    if (!error.isEmpty())
        return error;
    const QSet<QString> before = AppliedSteps;
    AppliedSteps.clear();
    const toImportSteps::Items approvedItems = [this](const toImportRecipe::Step &step, const QJsonObject &item)
    {
        const State s = state(step, item);
        return s == Approved || s == Applied;
    };
    for (toImportRecipe::Step &step : Recipe.steps)
    {
        const State s = state(step);
        if (s != Approved && s != Applied)
            continue;
        // a table an earlier step makes may not be there: that step is pending
        if (!step.on.isEmpty() && !Steps->hasTable(step.on))
            continue;
        Result applied;
        applied.step = step.id;
        if (before.contains(step.id))
        {
            // It ran before on these rows as they then were. Does it still
            // do the same, now that something before it changed?
            toImportRecipe::Step probe = step;
            const toImportSteps::Outcome now = Steps->apply(probe, approvedItems);
            applied.outcome = now;
            if (!now.ok() || now.stopped || !sameNumbers(now.evidence, step.evidence))
            {
                // Not what the user approved. It was applied to measure it:
                // take everything back and go through the steps again
                // without this one.
                step.approved = toImportRecipe::Approval();
                // what the user is asked to approve next is what it measures now
                const QString test = step.evidence.value("test").toString();
                if (now.ok())
                {
                    step.evidence = now.evidence;
                    if (!test.isEmpty())
                        step.evidence["test"] = test;
                    step.evidence["at"] = ::now();
                }
                else
                    step.evidence["out_of_date"] = true;
                Reasons.insert(step.id, tr("changed by an earlier step"));
                say(tr("Step %1 measures differently after an earlier step changed: its approval is withdrawn, it is pending again").arg(step.id));
                AppliedSteps = before;
                AppliedSteps.remove(step.id);
                QList<Result> again;
                const QString rest = apply(again);
                applied.lostApproval = true;
                results = again;
                results << applied;
                return rest;
            }
        }
        else
        {
            applied.outcome = Steps->apply(step, approvedItems);
            if (!applied.outcome.ok())
            {
                results << applied;
                say(tr("Step %1 could not be applied: %2").arg(step.id, applied.outcome.error));
                continue;
            }
            if (applied.outcome.stopped)
            {
                results << applied;
                continue;
            }
            applied.differsFromTest = !sameNumbers(applied.outcome.evidence, step.evidence);
            const QString test = step.evidence.value("test").toString();
            step.evidence = applied.outcome.evidence;
            if (!test.isEmpty())
                step.evidence["test"] = test;
            step.evidence["at"] = now();
            say(tr("Applied: step %1 (%2), %3 rows changed%4").arg(step.id, step.op).arg(qint64(step.evidence.value("rows_changed").toDouble()))
                .arg(applied.differsFromTest ? tr(", other numbers than its test") : QString()));
        }
        AppliedSteps << step.id;
        results << applied;
    }
    // A step that waits was measured on the rows as they were when it was
    // proposed: what the user is asked to approve is what it does to them now.
    for (toImportRecipe::Step &step : Recipe.steps)
    {
        if (state(step) != Pending || step.evidence.isEmpty() || (!step.on.isEmpty() && !Steps->hasTable(step.on)))
            continue;
        toImportRecipe::Step probe = step;
        const toImportSteps::Outcome measured = Steps->test(probe);
        if (!measured.ok() || sameNumbers(measured.evidence, step.evidence))
            continue;
        const QString test = step.evidence.value("test").toString();
        step.evidence = measured.evidence;
        if (!test.isEmpty())
            step.evidence["test"] = test;
        step.evidence["at"] = now();
    }
    return QString();
}

// --------------------------------------------------------------------- files

QString toImportSession::outputPath(const QString &file, QString &error) const
{
    const QString path = toImportRecipe::resolve(Folder, file, error);
    if (path.isEmpty())
        return QString();
    for (const toImportRecipe::Source &source : Recipe.sources)
    {
        if (source.kind == QLatin1String("table"))
            continue;
        QString unused;
        const QString original = toImportRecipe::resolve(Folder, source.file, unused);
        if (!original.isEmpty() && (QFileInfo(original) == QFileInfo(path) || original.compare(path, Qt::CaseInsensitive) == 0))
        {
            error = tr("%1 is a file the user brought in. TOra never writes to an original.").arg(file);
            return QString();
        }
    }
    return path;
}

QString toImportSession::ProgramVersion;

QString toImportSession::setLoad(const QString &from, const QString &schema, const QString &table, const QString &mode, const QStringList &keys,
                                 const QList<LoadColumn> &columns, const QJsonObject &options)
{
    if (!Steps->hasTable(from))
        return tr("There is no table %1").arg(from);
    const QList<toImportSteps::Column> has = Steps->columns(from);
    toImportRecipe::Load load;
    load.from = from;
    load.schema = schema;
    load.name = table;
    load.mode = mode;
    load.keys = keys;
    load.options = options;
    for (const LoadColumn &one : columns)
    {
        if (!one.sequence.isEmpty())
            load.columns.insert(one.name, QJsonObject { { "sequence", one.sequence } });
        else if (one.column >= 0 && one.column < has.size())
            load.columns.insert(one.name, QJsonObject { { "column", has.at(one.column).id } });
        else if (one.column < 0 && !one.constant.isNull())
            load.columns.insert(one.name, QJsonObject { { "constant", one.constant } });
    }
    Recipe.loads.removeIf([&](const toImportRecipe::Load &had) { return had.from == from; });
    Recipe.loads << load;
    for (qsizetype i = 0; i < Recipe.loads.size(); ++i)
        Recipe.loads[i].id = QStringLiteral("l%1").arg(i + 1);
    Recipe.modified = now();
    return QString();
}

QString toImportSession::save(const QString &name)
{
    const QString stopped = checkSources(true);
    if (!stopped.isEmpty())
        return stopped;
    if (name.trimmed().isEmpty() || name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\')))
        return tr("\"%1\" is no name for a recipe").arg(name);
    Recipe.name = name;
    if (Recipe.writtenBy.isEmpty())
        Recipe.writtenBy = !ProgramVersion.isEmpty() ? ProgramVersion
                           : QCoreApplication::applicationVersion().isEmpty() ? QStringLiteral("4.0.0") : QCoreApplication::applicationVersion();
    Recipe.modified = now();
    const QString problem = Recipe.problem();
    if (!problem.isEmpty())
        return problem;
    QString error;
    const QString path = outputPath(name + QLatin1String(Suffix), error);
    if (path.isEmpty())
        return error;
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(Recipe.write()) < 0 || !file.commit())
        return tr("The recipe could not be written: %1").arg(file.errorString());
    say(tr("Recipe saved: %1").arg(QDir::toNativeSeparators(path)));
    return QString();
}

QString toImportSession::open(const QString &name)
{
    if (!Recipe.sources.isEmpty())
        return tr("This import has sources already: a recipe is opened into an empty one");
    QString error;
    const QString path = toImportRecipe::resolve(Folder, name + QLatin1String(Suffix), error);
    if (path.isEmpty())
        return error;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return tr("The recipe %1 cannot be read: %2").arg(name, file.errorString());
    toImportRecipe recipe;
    if (!recipe.read(file.readAll(), error))
        return error;
    for (const toImportRecipe::Source &source : std::as_const(recipe.sources))
        if (source.kind == QLatin1String("table"))
            return tr("Sources read from the database are not built into this version of TOra yet");
    Recipe = recipe;
    for (toImportRecipe::Source &source : Recipe.sources)
    {
        error = readSource(source);
        if (!error.isEmpty())
        {
            Recipe = toImportRecipe();
            Scratch.close();
            return error;
        }
    }
    // Every approval in the file is looked at through TOra's own record of
    // what the user approved here: see state(). Nothing is taken on trust.
    QList<Result> results;
    return apply(results);
}
