
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "assistant/toassistantsession.h"

#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toeventquery.h"
#include "core/tometadataindexer.h"
#include "editor/toworksheettext.h"
#include "tools/toworksheet.h"
#include "widgets/toworkspace.h"

#include <memory>

toAssistantSession::toAssistantSession(toConnection &connection, QObject *parent)
    : QObject(parent)
    , m_connection(connection)
    , m_server(*this, this)
{
}

toAssistantSession::~toAssistantSession()
{
}

bool toAssistantSession::listen()
{
    return m_server.listen();
}

QString toAssistantSession::socketName() const
{
    return m_server.socketName();
}

QString toAssistantSession::error() const
{
    return m_server.error();
}

void toAssistantSession::run(const toAssistantStatement &, const QString &statementText, const QStringList &binds,
                             int maxRows, std::function<void(const Rows &)> done)
{
    Job job;
    job.sql = toAssistantTools::positionalBinds(statementText, binds, job.values);
    job.maxRows = maxRows;
    job.done = std::move(done);
    m_jobs << job;
    if (!m_running)
        next();
}

void toAssistantSession::next()
{
    if (m_jobs.isEmpty())
    {
        m_running = false;
        return;
    }
    m_running = true;
    const Job job = m_jobs.takeFirst();
    const auto failed = [this, job](const QString &why)
    {
        Rows rows;
        rows.ok = false;
        rows.error = why;
        job.done(rows);
        next();
    };
    try
    {
        if (!m_loan)
            m_loan = QSharedPointer<toConnectionSubLoan>(new toConnectionSubLoan(m_connection));
        toQueryParams params;
        for (const QString &value : job.values)
            params << value;
        toEventQuery *query = new toEventQuery(this, m_loan, job.sql, params, toEventQuery::READ_ALL);
        auto values = std::make_shared<QStringList>();
        const auto read = [values](toEventQuery *q)
        {
            while (q->hasMore())
            {
                const toQValue value = q->readValue();
                *values << (value.isNull() ? QString() : (QString) value);
            }
        };
        connect(query, &toEventQuery::dataAvailable, this, read);
        connect(query, &toEventQuery::error, this, [this, query, failed](toEventQuery*, const toConnection::exception &problem)
        {
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            failed(problem);
        });
        connect(query, &toEventQuery::done, this, [this, query, values, read, job](toEventQuery *q, unsigned long)
        {
            read(q);
            const qsizetype width = qsizetype(q->columnCount());
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            Rows rows;
            if (width > 0)
                for (qsizetype i = 0; i + width <= values->size(); i += width)
                {
                    if (job.maxRows > 0 && rows.rows.size() >= job.maxRows)
                    {
                        rows.truncated = true;
                        break;
                    }
                    rows.rows << values->mid(i, width);
                }
            job.done(rows);
            next();
        });
        query->start();
    }
    catch (const QString &problem)
    {
        failed(problem);
    }
    catch (...)
    {
        failed(tr("the statement could not be started"));
    }
}

QString toAssistantSession::currentSchema() const
{
    const QString schema = m_connection.defaultSchema();
    return schema.isEmpty() ? m_connection.user().toUpper() : schema;
}

QString toAssistantSession::connectionLabel() const
{
    return m_connection.description(true);
}

// The worksheet the user is in, if it is one of this connection: what
// another connection's editor holds is not this agent's to read.
toWorksheet *toAssistantSession::worksheet() const
{
    toWorksheet *sheet = qobject_cast<toWorksheet*>(toWorkSpaceSingle::Instance().currentTool());
    return sheet && &sheet->connection() == &m_connection ? sheet : nullptr;
}

QString toAssistantSession::editorStatement() const
{
    toWorksheet *sheet = worksheet();
    if (!sheet)
        return QString();
    if (sheet->editor()->hasSelectedText())
        return sheet->editor()->selectedText();
    return sheet->editor()->currentStatement().sql;
}

QString toAssistantSession::editorText() const
{
    toWorksheet *sheet = worksheet();
    return sheet ? sheet->editor()->text() : QString();
}

QString toAssistantSession::editorSelection() const
{
    toWorksheet *sheet = worksheet();
    return sheet && sheet->editor()->hasSelectedText() ? sheet->editor()->selectedText() : QString();
}

// The SQL goes to the end of the editor as a block of its own, selected, for
// the user to read. Nothing is run.
bool toAssistantSession::proposeSql(const QString &sql, const QString &note)
{
    toWorksheet *sheet = worksheet();
    if (!sheet)
        return false;
    toWorksheetText *editor = sheet->editor();
    // apart from what is there, with the note above it as a comment
    QString lead;
    if (!editor->text().trimmed().isEmpty())
        lead = editor->text().endsWith('\n') ? "\n" : "\n\n";
    for (const QString &line : note.split('\n', Qt::SkipEmptyParts))
        lead += "-- " + line.trimmed() + "\n";
    if (!lead.isEmpty())
        editor->append(lead);
    QString statement = sql.trimmed();
    if (!statement.endsWith(';') && !statement.endsWith('/'))
        statement += ";";
    const int from = editor->lines() - 1;
    editor->append(statement + "\n");
    const int to = qMax(from, editor->lines() - 2);
    editor->setSelection(from, 0, to, qMax(0, editor->lineLength(to) - 1));
    editor->ensureLineVisible(to);
    editor->setFocus();
    emit activity(tr("SQL was put into the editor; nothing was run."));
    return true;
}

bool toAssistantSession::sampleRowsAllowed() const
{
    return false; // the switch for it is not built yet; rows of tables stay unread
}

bool toAssistantSession::hasTransaction() const
{
    return false; // the session is the assistant's own
}

const toMetadataIndex *toAssistantSession::index() const
{
    const toMetadataIndexer *indexer = m_connection.findChild<toMetadataIndexer*>(QString(), Qt::FindDirectChildrenOnly);
    return indexer ? indexer->index() : nullptr;
}

void toAssistantSession::toolCalled(const QString &name, const QJsonObject &)
{
    emit activity(tr("Tool: %1 ...").arg(name));
}

void toAssistantSession::toolAnswered(const QString &name, const QJsonObject &, bool failed)
{
    if (name != "propose_sql" || failed)
        emit activity(failed ? tr("Tool: %1 could not answer").arg(name) : tr("Tool: %1 answered").arg(name));
}
