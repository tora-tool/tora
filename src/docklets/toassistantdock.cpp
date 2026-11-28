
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

#include "docklets/toassistantdock.h"

#include "assistant/toassistantlaunch.h"
#include "assistant/toassistantsession.h"
#include "core/toconfiguration.h"
#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/toglobalconfiguration.h"
#include "core/toicons.h"
#include "widgets/toterminal.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QStandardPaths>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QVBoxLayout>

REGISTER_VIEW("Assistant", toAssistantDock);

toAssistantDock::toAssistantDock(QWidget *parent, toWFlags flags)
    : toDocklet(tr("Assistant"), parent, flags)
{
    setObjectName("Assistant Docklet");

    QWidget *body = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(body);
    layout->setContentsMargins(4, 4, 4, 4);

    QHBoxLayout *top = new QHBoxLayout;
    m_connectionLabel = new QLabel(body);
    top->addWidget(m_connectionLabel, 1);
    m_restart = new QPushButton(tr("Restart"), body);
    m_restart->setToolTip(tr("End Claude Code and start it again, for the connection that is current now"));
    m_restart->hide();
    top->addWidget(m_restart);
    m_rights = new QPushButton(tr("Connection type..."), body);
    m_rights->setToolTip(tr("Whether the current connection is a development, a test or a production one: what TOra itself asks you before the assistant changes something"));
    top->addWidget(m_rights);
    connect(m_rights, &QPushButton::clicked, this, &toAssistantDock::editPermissions);
    m_folder = new QPushButton(tr("Folder..."), body);
    m_folder->setToolTip(tr("The folder the agent works in: %1").arg(QDir::toNativeSeparators(toAssistantPermissions::projectFolder())));
    top->addWidget(m_folder);
    connect(m_folder, &QPushButton::clicked, this, &toAssistantDock::chooseFolder);
    m_undo = new QPushButton(tr("Undo last compile"), body);
    m_undo->setToolTip(tr("Put back the source an object had before the assistant last compiled it"));
    m_undo->hide();
    top->addWidget(m_undo);
    connect(m_undo, &QPushButton::clicked, this, [this]()
    {
        if (m_session)
            m_session->undoLastCompile([this](const QString &result)
        {
            if (!result.isEmpty())
                m_activity->setText(result);
        });
    });
    // Claude Code picks its colors for a dark terminal unless its own theme
    // says otherwise (/theme): pale on a light ground. So dark it is, with a
    // way out for who has set Claude Code to a light theme.
    m_dark = new QPushButton(tr("Dark"), body);
    m_dark->setCheckable(true);
    m_dark->setChecked(QSettings().value("Assistant/DarkTerminal", true).toBool());
    m_dark->setToolTip(tr("A dark terminal. Switch it off if your Claude Code is set to a light theme (/theme)."));
    top->addWidget(m_dark);
    connect(m_dark, &QPushButton::toggled, this, [this](bool dark)
    {
        QSettings().setValue("Assistant/DarkTerminal", dark);
        if (m_terminal)
            m_terminal->setDark(dark);
    });
    // A floating window is put back at the side with one click; dragging
    // it there does not work on every desktop.
    m_dock = new QPushButton(tr("Dock at the side"), body);
    m_dock->setToolTip(tr("Put this window into the right side of the main window, over its whole height"));
    m_dock->setVisible(isFloating());
    top->addWidget(m_dock);
    layout->addLayout(top);
    connect(this, &QDockWidget::topLevelChanged, m_dock, &QWidget::setVisible);
    connect(m_dock, &QPushButton::clicked, this, [this]()
    {
        if (QMainWindow *window = qobject_cast<QMainWindow*>(parentWidget()))
        {
            window->addDockWidget(Qt::RightDockWidgetArea, this);
            setFloating(false);
            window->resizeDocks({ this }, { defaultWidth() }, Qt::Horizontal);
        }
    });

    m_pages = new QStackedWidget(body);
    QWidget *messagePage = new QWidget(m_pages);
    QVBoxLayout *messageLayout = new QVBoxLayout(messagePage);
    m_message = new QLabel(messagePage);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::RichText);
    m_message->setOpenExternalLinks(true);
    m_message->setTextInteractionFlags(Qt::TextBrowserInteraction);
    messageLayout->addWidget(m_message);
    m_start = new QPushButton(messagePage);
    messageLayout->addWidget(m_start, 0, Qt::AlignLeft);
    messageLayout->addStretch();
    m_pages->addWidget(messagePage);
    m_terminalPage = new QWidget(m_pages);
    (new QVBoxLayout(m_terminalPage))->setContentsMargins(0, 0, 0, 0);
    m_pages->addWidget(m_terminalPage);
    layout->addWidget(m_pages, 1);

    m_activity = new QLabel(body);
    layout->addWidget(m_activity);
    QLabel *notice = new QLabel(tr("The assistant works in TOra for you: it looks things up, runs queries, writes and compiles code, runs scripts. "
                                   "Whether it asks you first is set in the agent itself; on a connection you have marked as production TOra shows you every change. "
                                   "It never commits for you. Other MCP servers you have configured keep their own permissions."), body);
    notice->setWordWrap(true);
    QFont smaller = notice->font();
    smaller.setPointSizeF(smaller.pointSizeF() * 0.9);
    notice->setFont(smaller);
    layout->addWidget(notice);

    setWidget(body);
    writeBriefing();
    connect(m_start, &QPushButton::clicked, this, &toAssistantDock::start);
    connect(m_restart, &QPushButton::clicked, this, &toAssistantDock::start);

    say(tr("<p>Your own Claude Code runs here, with TOra's tools for the current connection: it can look up tables, columns, "
           "keys, procedures and plans, run queries, write code into your editor, compile it and fix what does not compile, "
           "and run scripts. What its queries return goes to the service the assistant runs on.</p>"
           "<p>You type; TOra sends it nothing. It runs under your own login to Claude Code. TOra has no API key and asks for none.</p>"),
        toTerminal::available() ? tr("Start Claude Code") : tr("Open Claude Code in Windows Terminal"));
}

toAssistantDock::~toAssistantDock()
{
}

QIcon toAssistantDock::icon() const
{
    return toIcons::icon("describe");
}

Qt::DockWidgetArea toAssistantDock::defaultArea() const
{
    return Qt::RightDockWidgetArea;
}

int toAssistantDock::defaultWidth() const
{
    return 620;
}

QString toAssistantDock::name() const
{
    return tr("Assistant");
}

// What the current connection is: the one thing TOra holds an agent to.
// Read anew by every tool call, so a change holds at once.
void toAssistantDock::editPermissions()
{
    if (toConnectionRegistrySing::Instance().isEmpty())
        return;
    toConnection &connection = toConnectionRegistrySing::Instance().currentConnection();
    toAssistantPermissions permissions = toAssistantPermissions::of(connection);

    QDialog dialog(this);
    dialog.setWindowTitle(tr("Connection type"));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("%1 is a").arg(connection.description(false)), &dialog));
    QComboBox *type = new QComboBox(&dialog);
    type->addItem(tr("Development connection: TOra asks nothing"));
    type->addItem(tr("Test connection: TOra asks once for each object the assistant compiles"));
    type->addItem(tr("Production connection: TOra shows you every change before it runs"));
    type->setCurrentIndex(permissions.type);
    layout->addWidget(type);
    QLabel *note = new QLabel(tr("Besides this, whether the assistant asks you before it does something is set in the agent itself "
                                 "(in Claude Code: shift+tab cycles its permission modes). TOra tells the agent which of its tools only read "
                                 "and which change the database. Whatever is set, nothing is committed for you."), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    permissions.type = type->currentIndex();
    permissions.store(connection);
}

// The folder the agent works in: its own file tools are kept to it.
void toAssistantDock::chooseFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Project folder of the assistant"), toAssistantPermissions::projectFolder());
    if (folder.isEmpty())
        return;
    toAssistantPermissions::setProjectFolder(folder);
    writeBriefing();
    m_folder->setToolTip(tr("The folder the agent works in: %1. Takes effect when the agent is next started.").arg(QDir::toNativeSeparators(folder)));
}

// What an agent should know of TOra, as the files agents read on their own
// when they start in a folder. A file the user has made their own - one
// without the marker in its first line - is left alone.
void toAssistantDock::writeBriefing()
{
    static const QString marker = "<!-- Written by TOra and rewritten when it starts. Delete this line to keep your own version. -->";
    const QDir folder(toAssistantPermissions::projectFolder());
    for (const char *name : { "CLAUDE.md", "AGENTS.md", "GEMINI.md" })
    {
        QFile file(folder.filePath(QLatin1String(name)));
        if (file.exists())
        {
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const bool ours = QString::fromUtf8(file.readLine()).trimmed() == marker;
            file.close();
            if (!ours)
                continue;
        }
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
            file.write((marker + "\n\n# Working in TOra\n\n" + toAssistantTools::briefing() + "\n").toUtf8());
    }
}

void toAssistantDock::say(const QString &html, const QString &button)
{
    m_message->setText(html);
    m_start->setText(button);
    m_start->setVisible(!button.isEmpty());
    m_pages->setCurrentIndex(0);
    m_restart->hide();
}

void toAssistantDock::stop()
{
    if (m_terminal)
    {
        // without the signal: the program is ended on purpose here
        disconnect(m_terminal, nullptr, this, nullptr);
        m_terminal->deleteLater();
        m_terminal = nullptr;
    }
    if (m_session)
        m_session->deleteLater();
    m_session.clear();
    m_files.reset();
    m_activity->clear();
    m_undo->hide();
    m_connectionLabel->clear();
}

void toAssistantDock::start()
{
    stop();
    const QString again = toTerminal::available() ? tr("Start Claude Code") : tr("Open Claude Code in Windows Terminal");
    if (toConnectionRegistrySing::Instance().isEmpty())
    {
        say(tr("<p>Connect to a database first: the tools work on the current connection.</p>"), again);
        return;
    }
    toConnection &connection = toConnectionRegistrySing::Instance().currentConnection();
    const QString link = QString("<a href=\"%1\">%1</a>").arg(toAssistantLaunch::installUrl());
    const QString claude = toAssistantLaunch::findClaude();
    if (claude.isEmpty())
    {
        say(tr("<p><b>Claude Code is not installed</b>, or not where TOra looks for it (the PATH, <code>~/.local/bin</code>).</p>"
               "<p>How to install it and log in: %1</p><p>Then come back and try again.</p>").arg(link), tr("Try again"));
        return;
    }

    if (m_loginHere)
    {
        m_loginHere = false;
        launch(connection, claude);
        return;
    }

    // Is somebody logged in? This asks Claude Code about itself; nothing goes to a model.
    say(tr("<p>Checking the login of Claude Code...</p>"), QString());
    QProcess *check = new QProcess(this);
    m_check = check;
    QProcessEnvironment environment;
    for (const QString &entry : toAssistantLaunch::withoutApiSettings(QProcess::systemEnvironment()))
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    check->setProcessEnvironment(environment);
    const QPointer<toConnection> to(&connection);
    const auto checked = [this, check, to, claude, link, again]()
    {
        if (m_check != check)
            return; // started anew meanwhile
        check->deleteLater();
        QString why;
        if (!to)
            say(tr("<p>The connection was closed.</p>"), again);
        else if (const QByteArray status = check->readAllStandardOutput(); !toAssistantLaunch::loggedIn(status, why))
        {
            if (QJsonDocument::fromJson(status).object().value("loggedIn").toBool())
                // logged in, but with a key that bills an API: not started, and no way around it here
                say(tr("<p><b>%1</b></p><p>Log in with your own account instead (<code>claude auth login</code>). How to: %2</p>"
                       "<p>Then come back and try again.</p>").arg(why.toHtmlEscaped(), link), tr("Try again"));
            else
            {
                // Claude Code asks for the login itself when it starts; the user does it, in the terminal
                m_loginHere = true;
                say(tr("<p><b>%1</b></p><p>Start it here and it will take you through logging in with your own account; "
                       "your browser opens for that. TOra sees nothing of the login. How it works: %2</p>").arg(why.toHtmlEscaped(), link),
                    tr("Log in here"));
            }
        }
        else
            launch(*to, claude);
    };
    connect(check, &QProcess::finished, this, checked);
    connect(check, &QProcess::errorOccurred, this, [checked](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
            checked();
    });
    check->start(claude, { "auth", "status", "--json" });
}

void toAssistantDock::launch(toConnection &connection, const QString &claude)
{
    const QString again = toTerminal::available() ? tr("Start Claude Code") : tr("Open Claude Code in Windows Terminal");
    m_session = new toAssistantSession(connection, this);
    // gone with its connection
    connect(&connection, &QObject::destroyed, this, [this]()
    {
        stop();
        say(tr("<p>The connection was closed, and Claude Code with it.</p>"), tr("Start Claude Code"));
    });
    if (!m_session->listen())
    {
        const QString why = m_session->error();
        stop();
        say(tr("<p>TOra could not offer its tools: %1</p>").arg(why.toHtmlEscaped()), again);
        return;
    }
    connect(m_session, &toAssistantSession::activity, this, [this](const QString &text)
    {
        m_activity->setText(text);
        m_undo->setVisible(m_session && m_session->canUndoCompile());
    });

    // Where TOra's tools are, in a file that goes when the session does
    m_files.reset(new QTemporaryDir);
    const QString configFile = m_files->filePath("tora-mcp.json");
    QFile config(configFile);
    if (!m_files->isValid() || !config.open(QIODevice::WriteOnly)
            || config.write(toAssistantLaunch::mcpConfig(QCoreApplication::applicationFilePath(), m_session->socketName())) < 0)
    {
        stop();
        say(tr("<p>TOra could not write the file that tells Claude Code where its tools are.</p>"), again);
        return;
    }
    config.close();

    // The agent works in the project folder: its file tools are kept to
    // it, it finds TOra's briefing there, and its conversations by it.
    const QString directory = toAssistantPermissions::projectFolder();
    writeBriefing();
    const bool allowWeb = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantWebBool).toBool();
    const bool allowShell = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantShellBool).toBool();
    QStringList reading;
    for (const toAssistantTool &tool : toAssistantTools::all())
        if (tool.effect == toAssistantTool::Reads)
            reading << tool.name;
    const toAssistantLaunch how = toAssistantLaunch::claudeCode(claude, configFile, reading, allowWeb, allowShell, directory, QProcess::systemEnvironment());
    m_connectionLabel->setText(tr("Claude Code on %1").arg(connection.description(false)));

    if (toTerminal::available())
    {
        m_terminal = toTerminal::create(m_terminalPage);
        m_terminal->setDark(m_dark->isChecked());
        m_terminalPage->layout()->addWidget(m_terminal);
        connect(m_terminal, &toTerminal::finished, this, [this]()
        {
            stop();
            say(tr("<p>Claude Code has ended.</p>"), tr("Start Claude Code"));
        });
        m_pages->setCurrentIndex(1);
        m_restart->show();
        m_terminal->start(how.program, how.arguments, how.environment, how.workingDirectory);
        return;
    }

    // No terminal widget in this build: a terminal window of the system, set up the same way
    QProcess window;
    QProcessEnvironment environment;
    for (const QString &entry : how.environment)
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    window.setProcessEnvironment(environment);
    window.setWorkingDirectory(how.workingDirectory);
    window.setProgram("wt.exe");
    window.setArguments(QStringList { "-d", QDir::toNativeSeparators(how.workingDirectory), "--", how.program } + how.arguments);
    if (window.startDetached())
    {
        say(tr("<p>Claude Code is open in a Windows Terminal window, with TOra's tools for %1. "
               "Keep this dock open while you use it: the tools go with it.</p>").arg(connection.description(false).toHtmlEscaped()),
            tr("Open another"));
        m_restart->hide();
    }
    else
    {
        stop();
        say(tr("<p>Windows Terminal (<code>wt.exe</code>) could not be started. It is part of Windows 11 and in the Microsoft Store for Windows 10.</p>"),
            again);
    }
}
