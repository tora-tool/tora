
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

#include "core/toconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toeventquery.h"
#include "core/tometadataindexer.h"
#include "editor/toworksheettext.h"
#include "tools/toworksheet.h"
#include "widgets/toworkspace.h"

#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>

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
        // A statement with a limit of time is canceled when that is over
        auto timedOut = std::make_shared<bool>(false);
        QTimer *limit = nullptr;
        if (job.timeoutSeconds > 0)
        {
            limit = new QTimer(query);
            limit->setSingleShot(true);
            connect(limit, &QTimer::timeout, query, [query, timedOut]()
            {
                *timedOut = true;
                query->stop();
            });
            limit->start(job.timeoutSeconds * 1000);
        }
        connect(query, &toEventQuery::dataAvailable, this, read);
        connect(query, &toEventQuery::error, this, [this, query, failed, timedOut, job](toEventQuery*, const toConnection::exception &problem)
        {
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            failed(*timedOut ? tr("canceled: it ran longer than %1 seconds. Narrow the query or ask for a longer limit.").arg(job.timeoutSeconds)
                   : QString(problem));
        });
        connect(query, &toEventQuery::done, this, [this, query, values, read, job, timedOut](toEventQuery *q, unsigned long)
        {
            read(q);
            const qsizetype width = qsizetype(q->columnCount());
            disconnect(query, nullptr, this, nullptr);
            query->deleteLater();
            Rows rows;
            if (*timedOut)
            {
                rows.ok = false;
                rows.error = tr("canceled: it ran longer than %1 seconds. Narrow the query or ask for a longer limit.").arg(job.timeoutSeconds);
                job.done(rows);
                next();
                return;
            }
            for (const auto &column : q->describe())
                rows.columns << column.Name;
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

// The agent's own query. The transaction is read only for as long as it
// runs, so that whatever the statement is, it changes nothing; the rollback
// after it ends that transaction, whether the query worked or not.
void toAssistantSession::runQuery(const QString &sql, int maxRows, int timeoutSeconds, std::function<void(const Rows &)> done)
{
    QString statement = sql.trimmed();
    while (statement.endsWith(';') || statement.endsWith('/'))
        statement.chop(1);

    Job readOnly, query, end;
    auto result = std::make_shared<Rows>();
    readOnly.sql = "set transaction read only";
    readOnly.done = [result](const Rows &rows)
    {
        if (!rows.ok)
            *result = rows; // then the query is not to count
    };
    query.sql = statement;
    query.maxRows = maxRows;
    query.timeoutSeconds = timeoutSeconds;
    query.done = [result](const Rows &rows)
    {
        if (result->ok)
            *result = rows;
        else
        {
            // no read-only transaction, so what came back is not handed on
            result->rows.clear();
            result->error = "the read-only transaction could not be started: " + result->error;
        }
    };
    end.sql = "rollback";
    end.done = [result, done](const Rows &)
    {
        done(*result);
    };
    m_jobs << readOnly << query << end;
    emit activity(tr("Query running (read only) ..."));
    if (!m_running)
        next();
}

void toAssistantSession::runWithConsent(const QString &sql, int kind, const QString &reason, std::function<void(const Outcome &)> done)
{
    Outcome outcome;
    if (!changesAllowed())
    {
        outcome.message = "the user has switched off changes by the assistant for this connection";
        done(outcome);
        return;
    }
    toWorksheet *sheet = worksheet();
    if (!sheet)
    {
        outcome.message = "there is no worksheet of this connection in front in TOra to run it in; ask the user to open one";
        done(outcome);
        return;
    }

    QString what;
    switch (kind)
    {
        case toAssistantTools::Change:
            what = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool).toBool()
                   ? tr("This changes data. Your setting \"auto commit\" is on: it will be committed at once.")
                   : tr("This changes data. It runs in the session of your worksheet and is not committed: "
                        "afterwards it is yours to Commit or Roll back.");
            break;
        case toAssistantTools::Block:
            what = tr("This is PL/SQL. It can change anything it has the rights for, and may commit by itself.");
            break;
        default:
            what = tr("Oracle commits this at once, together with anything uncommitted in the session of your worksheet. "
                      "It cannot be rolled back.");
    }
    // What may end the transaction behind the user's back
    const QStringList risks = toAssistantTools::mayCommit(sql);
    if (!risks.isEmpty() && kind != toAssistantTools::Definition)
        what += " " + tr("It may commit on its own: it has %1.").arg(risks.join(", "));
    const bool production = toAssistantPermissions::of(m_connection).production;
    // This dialog is the one gate: an agent may be set to run its tools
    // without asking. There is no way to switch it off, on any connection.
    QMessageBox box(production ? QMessageBox::Critical : QMessageBox::Warning, tr("The assistant asks to run a statement"),
                    production ? tr("The assistant wants to run this on %1, which you have marked as PRODUCTION:").arg(m_connection.description(false))
                    : tr("The assistant wants to run this on %1:").arg(m_connection.description(false)),
                    QMessageBox::NoButton, sheet->window());
    box.setInformativeText(QString("<pre>%1</pre><p>%4</p><p><b>%2</b></p>%3")
                           .arg(sql.toHtmlEscaped(), what.toHtmlEscaped(),
                                reason.isEmpty() ? QString() : tr("<p>Its reason: %1</p>").arg(reason.toHtmlEscaped()),
                                tr("It runs exactly as shown; there are no bind values.")));
    box.setTextFormat(Qt::RichText);
    QPushButton *run = box.addButton(tr("Run it"), QMessageBox::ActionRole);
    QPushButton *no = box.addButton(tr("Don't run"), QMessageBox::RejectRole);
    box.setDefaultButton(no);
    box.setEscapeButton(no);
    emit activity(tr("Waiting for your answer about a statement ..."));
    box.exec();
    if (box.clickedButton() != run)
    {
        outcome.declined = true;
        emit activity(tr("You declined a statement; it was not run."));
        done(outcome);
        return;
    }

    // into the editor, so that what ran is there to see, then run as the user would
    proposeSql(sql, reason);
    emit activity(tr("Statement running in your worksheet ..."));
    const QPointer<toAssistantSession> self(this);
    sheet->runForAssistant(sql, [self, done](bool error, const QString &message)
    {
        Outcome ran;
        ran.ran = !error;
        ran.message = message;
        if (self)
            emit self->activity(error ? tr("The statement failed.") : tr("The statement ran; nothing was committed for you."));
        done(ran);
    });
}

bool toAssistantSession::sampleRowsAllowed() const
{
    return rowsAllowed();
}

bool toAssistantSession::rowsAllowed() const
{
    return toAssistantPermissions::of(m_connection).readRows;
}

bool toAssistantSession::changesAllowed() const
{
    return toAssistantPermissions::of(m_connection).changeData;
}

namespace
{
    QString permissionsKey(const toConnection &connection, const char *name)
    {
        QString id = connection.user().toUpper() + "@" + connection.database();
        id.replace('/', '_').replace('\\', '_');
        return "Assistant/" + id + "/" + QLatin1String(name);
    }
}

toAssistantPermissions toAssistantPermissions::of(const toConnection &connection)
{
    const QSettings settings;
    toAssistantPermissions permissions;
    permissions.production = settings.value(permissionsKey(connection, "production"), false).toBool();
    // off on a production connection until the user says otherwise
    permissions.readRows = settings.value(permissionsKey(connection, "readRows"), !permissions.production).toBool();
    permissions.changeData = settings.value(permissionsKey(connection, "changeData"), !permissions.production).toBool();
    return permissions;
}

void toAssistantPermissions::store(const toConnection &connection) const
{
    QSettings settings;
    settings.setValue(permissionsKey(connection, "production"), production);
    settings.setValue(permissionsKey(connection, "readRows"), readRows);
    settings.setValue(permissionsKey(connection, "changeData"), changeData);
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
    if (name != "write_editor" || failed)
        emit activity(failed ? tr("Tool: %1 could not answer").arg(name) : tr("Tool: %1 answered").arg(name));
}
