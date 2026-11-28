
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

#include "assistant/toassistantacp.h"
#include "assistant/toassistantchat.h"
#include "assistant/toassistantclaudestream.h"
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
#include <QtCore/QSignalBlocker>
#include <QtCore/QStandardPaths>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>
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

    // which agent, and how it is shown
    QHBoxLayout *chooser = new QHBoxLayout;
    m_agent = new QComboBox(body);
    for (const toAssistantAgent &agent : toAssistantAgent::all())
        m_agent->addItem(agent.id == "custom" || !agent.program().isEmpty() ? agent.name : tr("%1 (not installed)").arg(agent.name), agent.id);
    m_agent->setCurrentIndex(qMax(0, m_agent->findData(QSettings().value("Assistant/Agent", "claude"))));
    m_agent->setToolTip(tr("The agent program that runs here. Takes effect when it is next started."));
    chooser->addWidget(m_agent, 1);
    m_mode = new QComboBox(body);
    m_mode->addItem(tr("Terminal"));
    m_mode->addItem(tr("Chat window"));
    m_mode->setCurrentIndex(qBound(0, QSettings().value("Assistant/Mode", toTerminal::available() ? 0 : 1).toInt(), 1));
    chooser->addWidget(m_mode);
    m_setup = new QPushButton(tr("Set up..."), body);
    m_setup->setToolTip(tr("The command lines of an agent of your own"));
    chooser->addWidget(m_setup);
    layout->addLayout(chooser);
    connect(m_setup, &QPushButton::clicked, this, &toAssistantDock::setupCustom);

    QHBoxLayout *top = new QHBoxLayout;
    m_connectionLabel = new QLabel(body);
    top->addWidget(m_connectionLabel, 1);
    m_restart = new QPushButton(tr("Restart"), body);
    m_restart->setToolTip(tr("End the agent and start it again, for the connection and the choices that are current now"));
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
    m_dark->setToolTip(tr("A dark terminal: agents choose their colors for one. Switch it off if yours is set to a light theme (in Claude Code: /theme)."));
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
    // Only while the window floats. Asked anew whenever the dock is put
    // somewhere or shown: when it is made it belongs to no window yet and
    // counts as floating, and being put into the main window is not told
    // as a change of that.
    const auto showDockButton = [this]()
    {
        m_dock->setVisible(isFloating());
    };
    connect(this, &QDockWidget::topLevelChanged, this, showDockButton);
    connect(this, &QDockWidget::dockLocationChanged, this, showDockButton);
    connect(this, &QDockWidget::visibilityChanged, this, showDockButton);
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

    connect(m_agent, &QComboBox::currentIndexChanged, this, &toAssistantDock::agentChosen);
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this](int index)
    {
        QSettings().setValue("Assistant/Mode", index);
        // With an agent running the change is made at once: the agent is
        // started anew in the other form. Without one, the words change.
        if (m_session || m_check)
            start();
        else
            welcome();
    });
    agentChosen();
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
    if (m_chat)
    {
        disconnect(m_chat, nullptr, this, nullptr);
        m_chat->deleteLater();
        m_chat = nullptr;
    }
    if (m_tabs)
    {
        m_tabs->deleteLater();
        m_tabs = nullptr;
        m_terminalHolder = nullptr;
    }
    if (m_session)
        m_session->deleteLater();
    m_session.clear();
    m_files.reset();
    m_activity->clear();
    m_undo->hide();
    m_connectionLabel->clear();
}

// The words on the button that starts the agent
QString toAssistantDock::startText() const
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agent->currentData().toString());
    if (agent.id == "custom")
        return wantsChat() ? tr("Start the agent in a chat window") : tr("Start the agent");
    if (wantsChat())
        return tr("Start %1 in a chat window").arg(agent.name);
#ifdef Q_OS_MACOS
    return toTerminal::available() ? tr("Start %1").arg(agent.name) : tr("Open %1 in a Terminal window").arg(agent.name);
#else
    return toTerminal::available() ? tr("Start %1").arg(agent.name) : tr("Open %1 in Windows Terminal").arg(agent.name);
#endif
}

bool toAssistantDock::wantsChat() const
{
    return m_mode->currentIndex() == 1 && m_mode->isEnabled();
}

// An agent was chosen: what it can do here, and what is said before it is started
void toAssistantDock::agentChosen()
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agent->currentData().toString());
    QSettings().setValue("Assistant/Agent", agent.id);
    // the chat window is for agents that speak the protocol for it
    m_mode->setEnabled(agent.chat());
    if (!agent.chat())
    {
        // quietly: choosing an agent does not start one
        const QSignalBlocker quiet(m_mode);
        m_mode->setCurrentIndex(0);
    }
    m_mode->setToolTip(agent.chat() ? tr("Changing this while the agent runs starts it anew in the other form, as a new conversation. "
                                         "In the terminal the agent runs as it does anywhere. The chat window shows the conversation as text in TOra, and you type there. "
                                         "Beside the chat window there is a tab with the terminal, for what only the terminal can do; the agent starts there when you first open it, as a conversation of its own.")
                       : tr("%1 has no chat window in TOra; it runs in the terminal.").arg(agent.name));
    m_setup->setVisible(agent.id == "custom");
    if (!m_session)
        welcome();
}

void toAssistantDock::welcome()
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agent->currentData().toString());
    say(tr("<p>The agent you choose above runs here, under your own login to it, with TOra's tools for the current connection: "
           "it looks up tables, columns, keys, procedures and plans, runs queries, writes code into your editor, compiles it and "
           "fixes what does not compile, and runs scripts. What its queries return goes to the service the agent runs on.</p>"
           "<p>TOra has no API key and asks for none. In the terminal you type and TOra sends the agent nothing; "
           "in the chat window TOra passes on what you type, and nothing else.</p>")
        + (agent.note.isEmpty() ? QString() : "<p><i>" + agent.note.toHtmlEscaped() + "</i></p>"),
        startText());
}

// The command lines of an agent of the user's own
void toAssistantDock::setupCustom()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Another agent"));
    QFormLayout *form = new QFormLayout(&dialog);
    QLabel *about = new QLabel(tr("An agent program TOra does not know. In its command line, {mcp_config} stands for a JSON file that names "
                                  "TOra's MCP server (the form Claude Code and others read), {tora} for the program that is the server "
                                  "and {socket} for its argument after --assistant-mcp."), &dialog);
    about->setWordWrap(true);
    form->addRow(about);
    QLineEdit *terminal = new QLineEdit(QSettings().value("Assistant/CustomCommand").toString(), &dialog);
    terminal->setPlaceholderText("myagent --mcp-config {mcp_config}");
    form->addRow(tr("In the terminal:"), terminal);
    QLineEdit *chat = new QLineEdit(QSettings().value("Assistant/CustomChatCommand").toString(), &dialog);
    chat->setPlaceholderText("myagent --acp");
    chat->setToolTip(tr("How it is started to speak the Agent Client Protocol on its standard input and output. Empty if it does not."));
    form->addRow(tr("For the chat window:"), chat);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    dialog.resize(560, dialog.sizeHint().height());
    if (dialog.exec() != QDialog::Accepted)
        return;
    QSettings().setValue("Assistant/CustomCommand", terminal->text().trimmed());
    QSettings().setValue("Assistant/CustomChatCommand", chat->text().trimmed());
    agentChosen();
}

void toAssistantDock::start()
{
    stop();
    const toAssistantAgent agent = toAssistantAgent::find(m_agent->currentData().toString());
    const QString again = startText();
    if (toConnectionRegistrySing::Instance().isEmpty())
    {
        say(tr("<p>Connect to a database first: the tools work on the current connection.</p>"), again);
        return;
    }
    toConnection &connection = toConnectionRegistrySing::Instance().currentConnection();
    const QString program = agent.program();
    if (program.isEmpty())
    {
        if (agent.id == "custom")
            say(tr("<p>No command is set for an agent of your own, or its program is not found. \"Set up...\" above is where it goes.</p>"), tr("Try again"));
        else
            say(tr("<p><b>%1 is not installed</b>, or not where TOra looks for it (the PATH, <code>~/.local/bin</code>).</p>"
                   "<p>How to install it and log in: <a href=\"%2\">%2</a></p><p>Then come back and try again.</p>").arg(agent.name.toHtmlEscaped(), agent.installUrl),
                tr("Try again"));
        return;
    }
    if (m_loginWindow && agent.id == "claude")
    {
        // the login alone, in a window of the system; then the user starts the agent here
        m_loginWindow = false;
        toAssistantLaunch login;
        login.program = program;
        login.arguments << "auth" << "login";
        login.workingDirectory = toAssistantPermissions::projectFolder();
        login.environment = toAssistantLaunch::withoutApiSettings(QProcess::systemEnvironment());
        if (openInSystemTerminal(login))
            say(tr("<p>Log in in the terminal window that has opened. When it says you are logged in, come back and press the button below.</p>"),
                tr("Start"));
        else
            say(tr("<p>A terminal window could not be opened. Run <code>claude auth login</code> in a terminal yourself, then try again.</p>"), tr("Try again"));
        return;
    }
    m_loginWindow = false;
    if (agent.id != "claude" || m_loginHere)
    {
        // other agents say themselves if a login is missing: in the terminal, or as an answer in the chat
        m_loginHere = false;
        launch(connection, agent, program);
        return;
    }

    // Claude Code: is somebody logged in, and with an account? This asks
    // Claude Code about itself; nothing goes to a model.
    const QString link = QString("<a href=\"%1\">%1</a>").arg(agent.installUrl);
    say(tr("<p>Checking the login of Claude Code...</p>"), QString());
    QProcess *check = new QProcess(this);
    m_check = check;
    QProcessEnvironment environment;
    for (const QString &entry : toAssistantLaunch::withoutApiSettings(QProcess::systemEnvironment()))
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    check->setProcessEnvironment(environment);
    const QPointer<toConnection> to(&connection);
    const auto checked = [this, check, to, agent, program, link, again]()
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
            else if (!toTerminal::available())
            {
                // No terminal in this build: the login is done in a window
                // of the system, and the user comes back here to start.
                say(tr("<p><b>%1</b></p><p>\"Log in\" opens a terminal window that takes you through logging in with your own account; "
                       "your browser opens for that. TOra sees nothing of the login. When it says you are logged in, close that window "
                       "and press \"Start\" here. How it works: %2</p>").arg(why.toHtmlEscaped(), link), tr("Log in"));
                m_loginWindow = true;
            }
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
            launch(*to, agent, program);
    };
    connect(check, &QProcess::finished, this, checked);
    connect(check, &QProcess::errorOccurred, this, [checked](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
            checked();
    });
    check->start(program, { "auth", "status", "--json" });
}

void toAssistantDock::launch(toConnection &connection, const toAssistantAgent &agent, const QString &program)
{
    const QString again = startText();
    m_session = new toAssistantSession(connection, this);
    // gone with its connection
    connect(&connection, &QObject::destroyed, m_session, [this]()
    {
        stop();
        say(tr("<p>The connection was closed, and the agent with it.</p>"), startText());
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
    const QString tora = QCoreApplication::applicationFilePath();
    QFile config(configFile);
    if (!m_files->isValid() || !config.open(QIODevice::WriteOnly)
            || config.write(toAssistantLaunch::mcpConfig(tora, m_session->socketName())) < 0)
    {
        stop();
        say(tr("<p>TOra could not write the file that tells the agent where its tools are.</p>"), again);
        return;
    }
    config.close();

    // The agent works in the project folder: its file tools are kept to
    // it, it finds TOra's briefing there, and its conversations by it.
    const QString directory = toAssistantPermissions::projectFolder();
    writeBriefing();
    const bool allowWeb = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantWebBool).toBool();
    const bool allowShell = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantShellBool).toBool();
    const QString label = tr("%1 on %2").arg(agent.id == "custom" ? tr("Agent") : agent.name, connection.description(false));

    if (wantsChat())
    {
        QStringList reading;
        for (const toAssistantTool &tool : toAssistantTools::all())
            if (tool.effect == toAssistantTool::Reads)
                reading << tool.name;
        const bool claude = agent.id == "claude";
        const toAssistantLaunch how = claude
                                      ? toAssistantLaunch::claudeChat(program, configFile, reading, allowWeb, allowShell, directory, QProcess::systemEnvironment())
                                      : toAssistantLaunch::chat(agent, program, allowWeb, allowShell, directory, QProcess::systemEnvironment());
        if (!how.problem.isEmpty())
        {
            stop();
            say("<p>" + how.problem.toHtmlEscaped() + "</p>", again);
            return;
        }
        toAssistantConversation *conversation = claude ? static_cast<toAssistantConversation*>(new toAssistantClaudeStream)
                                                : static_cast<toAssistantConversation*>(new toAssistantAcp);
        // Beside the chat window a tab for the terminal, where this build
        // has one: some things only the terminal can do. One of the two is
        // in front, and the agent is started in the terminal only when its
        // tab is first opened.
        if (toTerminal::available())
        {
            m_tabs = new QTabWidget(m_terminalPage);
            m_tabs->setDocumentMode(true);
            m_terminalPage->layout()->addWidget(m_tabs);
        }
        m_chat = new toAssistantChat(agent.name, conversation, m_tabs ? static_cast<QWidget*>(m_tabs) : m_terminalPage);
        if (m_tabs)
        {
            m_tabs->addTab(m_chat, tr("Chat window"));
            m_terminalHolder = new QWidget(m_tabs);
            (new QVBoxLayout(m_terminalHolder))->setContentsMargins(0, 0, 0, 0);
            m_tabs->addTab(m_terminalHolder, tr("Terminal"));
            const QString socket = m_session->socketName();
            const QString name = agent.name;
            connect(m_tabs, &QTabWidget::currentChanged, this, [=, this](int index)
            {
                if (!m_tabs)
                    return; // the tabs are being taken down
                m_dark->setVisible(m_tabs->widget(index) == m_terminalHolder);
                if (m_tabs->widget(index) != m_terminalHolder || m_terminal)
                    return;
                const toAssistantLaunch inTerminal = toAssistantLaunch::terminal(agent, program, tora, socket, configFile, reading, allowWeb, allowShell,
                                                                                 directory, QProcess::systemEnvironment());
                if (!inTerminal.problem.isEmpty())
                {
                    m_activity->setText(inTerminal.problem);
                    return;
                }
                m_terminal = toTerminal::create(m_terminalHolder);
                m_terminal->setDark(m_dark->isChecked());
                m_terminalHolder->layout()->addWidget(m_terminal);
                connect(m_terminal, &toTerminal::finished, this, [this, name]()
                {
                    // the tab stays: opened again, the agent starts anew in it
                    m_terminal->deleteLater();
                    m_terminal = nullptr;
                    if (m_tabs)
                        m_tabs->setCurrentWidget(m_chat);
                    m_activity->setText(tr("%1 in the terminal has ended. Open the Terminal tab to start it again.").arg(name));
                });
                m_terminal->start(inTerminal.program, inTerminal.arguments, inTerminal.environment, inTerminal.workingDirectory);
            });
        }
        else
            m_terminalPage->layout()->addWidget(m_chat);
        m_connectionLabel->setText(label);
        m_pages->setCurrentIndex(1);
        m_restart->show();
        m_dark->hide();
        m_chat->start(how, toAssistantLaunch::chatServers(tora, m_session->socketName()));
        m_chat->setFocus();
        return;
    }

    QStringList reading;
    for (const toAssistantTool &tool : toAssistantTools::all())
        if (tool.effect == toAssistantTool::Reads)
            reading << tool.name;
    const toAssistantLaunch how = toAssistantLaunch::terminal(agent, program, tora, m_session->socketName(), configFile, reading,
                                                              allowWeb, allowShell, directory, QProcess::systemEnvironment());
    if (!how.problem.isEmpty())
    {
        stop();
        say("<p>" + how.problem.toHtmlEscaped() + "</p>", again);
        return;
    }
    m_connectionLabel->setText(label);

    if (toTerminal::available())
    {
        m_terminal = toTerminal::create(m_terminalPage);
        m_terminal->setDark(m_dark->isChecked());
        m_terminalPage->layout()->addWidget(m_terminal);
        const QString name = agent.name;
        connect(m_terminal, &toTerminal::finished, this, [this, name]()
        {
            stop();
            say(tr("<p>%1 has ended.</p>").arg(name.toHtmlEscaped()), startText());
        });
        m_pages->setCurrentIndex(1);
        m_restart->show();
        m_dark->show();
        m_terminal->start(how.program, how.arguments, how.environment, how.workingDirectory);
        return;
    }

    // No terminal widget in this build: a terminal window of the system, set up the same way
    if (openInSystemTerminal(how))
    {
        say(tr("<p>%1 is open in a terminal window of its own, with TOra's tools for %2. "
               "Keep this dock open while you use it: the tools go with it.</p>"
               "<p>To talk to it here in TOra, choose \"Chat window\" above.</p>").arg(agent.name.toHtmlEscaped(), connection.description(false).toHtmlEscaped()),
            tr("Open another"));
        m_restart->hide();
    }
    else
    {
        stop();
        say(tr("<p>A terminal window could not be opened.</p>"), again);
    }
}

// Start a program in a terminal window of the system: Terminal on macOS,
// Windows Terminal on Windows. For builds without a terminal of TOra's own.
bool toAssistantDock::openInSystemTerminal(const toAssistantLaunch &how)
{
#ifdef Q_OS_MACOS
    // Terminal runs a file that ends in ".command". The file sets the
    // folder and the environment and starts the program; it lives with the
    // other files of the session and goes with them.
    if (!m_files)
        m_files.reset(new QTemporaryDir);
    const auto quoted = [](const QString &text)
    {
        return "'" + QString(text).replace("'", "'\\''") + "'";
    };
    QString script = "#!/bin/zsh\ncd " + quoted(how.workingDirectory) + " || exit 1\n";
    // what was taken out of the environment for the program is unset here too
    for (const QString &entry : QProcess::systemEnvironment())
        if (!how.environment.contains(entry) && !entry.startsWith("TERM=") && !entry.startsWith("COLORTERM="))
            script += "unset " + entry.section('=', 0, 0) + "\n";
    script += "exec " + quoted(how.program);
    for (const QString &argument : how.arguments)
        script += " " + quoted(argument);
    script += "\n";
    static int count = 0;
    const QString scriptFile = m_files->filePath(QString("start-%1.command").arg(++count));
    QFile file(scriptFile);
    const bool written = file.open(QIODevice::WriteOnly) && file.write(script.toUtf8()) >= 0;
    file.close();
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return written && QProcess::startDetached("/usr/bin/open", { "-a", "Terminal", scriptFile });
#else
    QProcess window;
    QProcessEnvironment environment;
    for (const QString &entry : how.environment)
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    window.setProcessEnvironment(environment);
    window.setWorkingDirectory(how.workingDirectory);
    window.setProgram("wt.exe");
    window.setArguments(QStringList { "-d", QDir::toNativeSeparators(how.workingDirectory), "--", how.program } + how.arguments);
    return window.startDetached();
#endif
}
