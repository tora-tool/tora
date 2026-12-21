// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toimportassist.h"
#include "core/toraversion.h"

#include <QtCore/QDir>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QPointer>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>

bool toImportApprovalsSettings::given(const QString &digest) const
{
    return !digest.isEmpty() && QSettings().contains(QStringLiteral("Import/Approvals/") + digest);
}

void toImportApprovalsSettings::record(const QString &digest, const QString &at)
{
    QSettings settings;
    settings.setValue(QStringLiteral("Import/Approvals/") + digest, at);
    settings.sync();
}

QString toImportAssist::scratchFolder()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/import-scratch");
}

toImportAssist::toImportAssist(const QString &folder, QObject *parent)
    : QObject(parent)
    , Folder(QDir(folder).absolutePath())
    , There(new QObject)
{
    toImportSession::ProgramVersion = QString::fromLatin1(TORAVERSION);
    // what a TOra that ended badly left behind, once for the program
    static const int swept = toImportScratch::sweep(scratchFolder());
    Q_UNUSED(swept);
    Thread.setObjectName(QStringLiteral("assisted import"));
    There->moveToThread(&Thread);
    Thread.start();
    QMetaObject::invokeMethod(There, [this]()
    {
        Session.reset(new toImportSession(Folder, scratchFolder(), Store));
        Session->log = [this](const QString &text) { emit logged(text); };
    }, Qt::QueuedConnection);
}

toImportAssist::~toImportAssist()
{
    // after what was handed over: the scratch database goes with the session, on its thread
    QMetaObject::invokeMethod(There, [this]()
    {
        Session.reset();
    }, Qt::BlockingQueuedConnection);
    Thread.quit();
    Thread.wait();
    delete There;
}

void toImportAssist::run(const Work &work, QObject *context, const std::function<void(const QString &)> &then)
{
    ++Waiting;
    const QPointer<QObject> guard(context);
    const bool answers = context && then;
    QMetaObject::invokeMethod(There, [this, work, guard, then, answers]()
    {
        const QString error = work ? work(*Session) : QString();
        const Snapshot now = take();
        QMetaObject::invokeMethod(this, [this, now, guard, then, answers, error]()
        {
            Last = now;
            --Waiting;
            emit changed();
            if (answers && guard)
                then(error);
        }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

// What a step does, in a line: its operation, its table, the columns by their headings
static QString described(toImportSession &session, const toImportRecipe::Step &step)
{
    QHash<QString, QString> headings;
    if (!step.on.isEmpty() && session.steps().hasTable(step.on))
        for (const toImportSteps::Column &column : session.steps().columns(step.on))
            headings.insert(column.id, column.heading);
    const auto named = [&](const QString &id)
    {
        const QString heading = headings.value(id);
        return heading.isEmpty() ? id : QStringLiteral("%1 \"%2\"").arg(id, heading);
    };
    QStringList parts;
    for (auto it = step.keys.begin(); it != step.keys.end(); ++it)
    {
        if (it.key() == QLatin1String("pairs") || it.key() == QLatin1String("matches"))
            continue;       // shown as the items below it
        QString value;
        if (it.key() == QLatin1String("column") || it.key() == QLatin1String("into"))
            value = named(it.value().toString());
        else if (it.key() == QLatin1String("columns") && it.value().isArray())
        {
            QStringList list;
            for (const QJsonValue &one : it.value().toArray())
                list << named(one.toString());
            value = list.join(QStringLiteral(", "));
        }
        else if (it.value().isString())
            value = it.value().toString();
        else if (it.value().isArray())
            value = QString::fromUtf8(QJsonDocument(it.value().toArray()).toJson(QJsonDocument::Compact));
        else if (it.value().isObject())
            value = QString::fromUtf8(QJsonDocument(it.value().toObject()).toJson(QJsonDocument::Compact));
        else
            value = it.value().toVariant().toString();
        parts << QStringLiteral("%1: %2").arg(it.key(), value);
    }
    if (!step.where.isEmpty())
        parts << QStringLiteral("where: %1").arg(QString::fromUtf8(QJsonDocument(step.where).toJson(QJsonDocument::Compact)));
    QString text = step.op;
    if (!step.on.isEmpty())
        text += QStringLiteral(" on ") + step.on;
    if (!parts.isEmpty())
        text += QStringLiteral(" (") + parts.join(QStringLiteral("; ")) + QLatin1Char(')');
    return text;
}

toImportAssist::Snapshot toImportAssist::take()
{
    Snapshot now;
    if (!Session)
        return now;
    now.stopped = Session->checkSources(false);
    now.scratch = Session->scratch().path();
    now.generation = Session->steps().generation();
    for (const QString &table : Session->recipe().tablesBefore())
        if (Session->steps().hasTable(table))
        {
            QStringList headings;
            for (const toImportSteps::Column &column : Session->steps().columns(table))
                headings << column.heading;
            now.headings.insert(table, headings);
            now.rows.insert(table, Session->steps().rows(table));
        }
    const toImportRecipe &recipe = Session->recipe();
    for (const toImportRecipe::Source &source : recipe.sources)
    {
        now.sources << QStringLiteral("%1: %2").arg(source.id, source.file);
        now.files.insert(source.id, QDir(Folder).filePath(source.file));
    }
    for (const toImportRecipe::Step &step : recipe.steps)
    {
        Row row;
        row.id = step.id;
        row.op = step.op;
        row.on = step.on;
        row.cls = step.cls;
        row.note = step.note;
        row.reason = Session->reason(step.id);
        row.summary = described(*Session, step);
        row.evidence = step.evidence;
        row.state = Session->state(step);
        const bool pairs = step.op == QLatin1String("map");
        const QJsonArray items = step.keys.value(pairs ? QLatin1String("pairs") : QLatin1String("matches")).toArray();
        if (pairs || step.op == QLatin1String("lookup"))
            for (const QJsonValue &value : items)
            {
                const QJsonObject item = value.toObject();
                Item one;
                one.label = pairs ? QStringLiteral("\"%1\"  →  \"%2\"").arg(item.value("from").toString(), item.value("to").toString())
                            : QStringLiteral("\"%1\"  =  \"%2\"").arg(item.value("here").toString(), item.value("there").toString());
                one.state = Session->state(step, item);
                row.items << one;
            }
        now.steps << row;
    }
    for (const QJsonObject &gone : Session->declined())
    {
        now.declined << QStringLiteral("%1  %2 on %3").arg(gone.value("step").toString(), gone.value("op").toString(), gone.value("on").toString());
        now.declinedNote << gone.value("note").toString();
        now.declinedKeys << gone.value("keys").toObject();
    }
    return now;
}
