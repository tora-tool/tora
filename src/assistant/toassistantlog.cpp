// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantlog.h"

#include <QtCore/QDir>
#include "core/topasswordmask.h"
#include <QtCore/QFile>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QSet>

toAssistantLog::toAssistantLog(QObject *parent)
    : QAbstractTableModel(parent)
{
}

toAssistantLog &toAssistantLog::instance()
{
    static toAssistantLog log;
    return log;
}

void toAssistantLog::setFolder(const QString &folder)
{
    m_folder = folder;
}

bool toAssistantLog::acts(const QString &tool)
{
    static const QSet<QString> acting
    {
        "execute_statement", "run_script", "compile_object", "trigger_action", "answer_dialog", "write_editor",
        "save_editor_to_file", "export_results", "screenshot", "set_control", "open_tab", "refresh_index", "add_schema_to_index",
    };
    return acting.contains(tool);
}

QString toAssistantLog::summary(const QString &tool, const QJsonObject &input)
{
    // the one thing a call is about, by the names the tools give it
    QString about;
    for (const char *key : { "sql", "statement", "script", "source", "id", "name", "object", "table", "button", "path", "file", "schema",
                             "name_pattern", "words", "query", "text" })
    {
        const QJsonValue value = input.value(QLatin1String(key));
        if (value.isString() && !value.toString().trimmed().isEmpty())
        {
            about = value.toString().simplified();
            break;
        }
    }
    if (about.size() > 110)
        about = about.left(110) + QString::fromUtf8("\xe2\x80\xa6");
    return about.isEmpty() ? tool : tool + "  " + about;
}

QString toAssistantLog::outcome(const QJsonObject &result, bool failed, State &state)
{
    state = Done;
    if (result.value("declined_by_user").toBool())
    {
        state = Declined;
        return tr("declined by you");
    }
    const QString error = result.value("error").toString();
    if (failed || !error.isEmpty())
    {
        state = Failed;
        const QString why = error.simplified();
        return why.isEmpty() ? tr("failed") : tr("failed: %1").arg(why.size() > 160 ? why.left(160) + QString::fromUtf8("\xe2\x80\xa6") : why);
    }
    // what a result says of itself, where it does
    if (result.contains("status"))
        return result.value("status").toString();
    if (result.contains("row_count"))
        return tr("%n row(s)", nullptr, result.value("row_count").toInt());
    if (result.contains("rows_affected"))
        return tr("%n row(s) changed", nullptr, result.value("rows_affected").toInt());
    if (result.value("rows").isArray())
        return tr("%n row(s)", nullptr, int(result.value("rows").toArray().size()));
    if (result.contains("dialog_open"))
        return tr("a dialog opened: %1").arg(result.value("dialog_open").toString().left(120));
    if (result.contains("pressed"))
        return tr("pressed %1").arg(result.value("pressed").toString());
    if (result.contains("saved_as"))
        return tr("saved as %1").arg(result.value("saved_as").toString());
    return tr("ok");
}

int toAssistantLog::begin(const QString &connection, const QString &tool, const QJsonObject &input)
{
    Entry entry;
    entry.when = QDateTime::currentDateTime();
    entry.connection = connection;
    entry.tool = tool;
    entry.what = toPasswordMask::mask(summary(tool, input));
    entry.acts = acts(tool);
    // the window of the log and its file: no password of a statement in them
    entry.detail = toPasswordMask::mask(QString::fromUtf8(QJsonDocument(input).toJson(QJsonDocument::Indented)).trimmed());
    // statements as they are, not as one line of JSON with \n in it
    for (const char *key : { "sql", "statement", "script", "source" })
        if (input.value(QLatin1String(key)).isString())
            entry.detail = toPasswordMask::mask(input.value(QLatin1String(key)).toString().trimmed()) + "\n\n-- " + tr("given as") + "\n" + entry.detail;

    if (m_entries.size() >= Most)
    {
        beginRemoveRows(QModelIndex(), 0, 0);
        m_entries.removeFirst();
        m_ids.removeFirst();
        endRemoveRows();
    }
    const int row = int(m_entries.size());
    beginInsertRows(QModelIndex(), row, row);
    m_entries << entry;
    m_ids << m_nextId;
    endInsertRows();
    return m_nextId++;
}

void toAssistantLog::end(int call, const QJsonObject &result, bool failed)
{
    const int row = int(m_ids.indexOf(call));
    if (row < 0)
        return;
    Entry &entry = m_entries[row];
    entry.result = toPasswordMask::mask(outcome(result, failed, entry.state));
    QString answer = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Indented)).trimmed();
    if (answer.size() > 6000)
        answer = answer.left(6000) + "\n" + tr("... (cut)");
    answer = toPasswordMask::mask(answer);
    entry.detail += "\n\n-- " + tr("answer") + "\n" + answer;
    emit dataChanged(index(row, 0), index(row, Columns - 1));

    if (m_folder.isEmpty())
        return;
    // Lookups are many and change nothing: the file keeps what was done, and what failed
    if (!entry.acts && entry.state == Done && entry.tool != "run_query")
        return;
    QDir().mkpath(m_folder);
    QFile file(m_folder + "/activity-" + entry.when.date().toString(Qt::ISODate) + ".log");
    if (!file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    // what was done in a database: its owner's alone
    file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    static const char *const states[] = { "running", "done", "failed", "declined" };
    const QJsonObject line
    {
        { "time", entry.when.toString(Qt::ISODate) }, { "connection", entry.connection }, { "tool", entry.tool },
        { "what", entry.what }, { "state", QLatin1String(states[entry.state]) }, { "result", entry.result },
    };
    file.write(QJsonDocument(line).toJson(QJsonDocument::Compact) + "\n");
}

int toAssistantLog::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

int toAssistantLog::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(Columns);
}

QVariant toAssistantLog::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return QVariant();
    const Entry &entry = m_entries.at(index.row());
    if (role == Qt::DisplayRole)
        switch (index.column())
        {
            case Time:       return entry.when.toString("HH:mm:ss");
            case Connection: return entry.connection;
            case What:       return entry.what;
            case Result:     return entry.state == Running ? tr("running ...") : entry.result;
        }
    if (role == Qt::ToolTipRole)
        return entry.detail.left(1500);
    // what did something stands out from what looked something up
    if (role == Qt::UserRole)
        return entry.acts;
    if (role == Qt::UserRole + 1)
        return int(entry.state);
    return QVariant();
}

QVariant toAssistantLog::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return QVariant();
    switch (section)
    {
        case Time:       return tr("Time");
        case Connection: return tr("Connection");
        case What:       return tr("What the agent did");
        case Result:     return tr("Result");
    }
    return QVariant();
}
