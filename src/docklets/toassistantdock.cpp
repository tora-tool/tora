// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toquestion.h"
#include "core/toglobalevent.h"
#include "docklets/toassistantdock.h"
#include "widgets/toworkspace.h"
#include "widgets/totoolwidget.h"
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPushButton>
#include "assistant/toassistantlogview.h"
#include "assistant/toassistantchatstore.h"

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
#include "core/utils.h"
#include "core/toeditorconfiguration.h"
#include "main/topreferences.h"
#include "widgets/toterminal.h"

#include <QtCore/QFileInfo>
#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QProcess>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStandardPaths>
#include <QtCore/QTimer>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QFileDialog>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QDialog>
#include <QtWidgets/QDialogButtonBox>
#include <QtCore/QEvent>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>
#include <QtGui/QPainter>

namespace
{
    // A line that gives way: what does not fit ends in an ellipsis, and the
    // tooltip has it whole. A plain label would hold the panel as wide as its text.
    class ShortenedLine : public QLabel
    {
    public:
        using QLabel::QLabel;
        QSize minimumSizeHint() const override
        {
            return QSize(0, QLabel::minimumSizeHint().height());
        }
        QSize sizeHint() const override
        {
            return QSize(0, QLabel::sizeHint().height());
        }
    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter(this);
            painter.setPen(palette().color(foregroundRole()));
            const QString shown = fontMetrics().elidedText(text(), Qt::ElideRight, contentsRect().width());
            painter.drawText(contentsRect(), int(alignment()) | Qt::TextSingleLine, shown);
        }
        bool event(QEvent *e) override
        {
            if (e->type() == QEvent::ToolTip)
                setToolTip(fontMetrics().horizontalAdvance(text()) > contentsRect().width() ? text() : QString());
            return QLabel::event(e);
        }
    };
}

REGISTER_VIEW("Assistant", toAssistantDock);

toAssistantDock::toAssistantDock(QWidget *parent, toWFlags flags)
    : toDocklet(tr("Assistant"), parent, flags)
{
    // a question of TOra's leaves this panel usable: the user can tell the
    // assistant what the question says, or ask it what to answer
    setProperty(toQuestion::StaysUsable, true);
    setObjectName("Assistant Docklet");

    QWidget *body = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(body);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // ---- One thin row: the agent, what the connection is, and a few buttons
    QWidget *header = new QWidget(body);
    header->setObjectName("assistantHeader");
    QHBoxLayout *top = new QHBoxLayout(header);
    top->setContentsMargins(6, 3, 4, 3);
    top->setSpacing(4);
    // the panel's name, for a window that shows the panel without a title bar of its own
    QLabel *title = new QLabel(tr("Assistant"), header);
    title->setObjectName("assistantTitle");
    title->hide();
    top->addWidget(title);
    const auto flat = [header](const QString &tip)
    {
        QToolButton *button = new QToolButton(header);
        button->setAutoRaise(true);
        button->setToolTip(tip);
        button->setFocusPolicy(Qt::NoFocus);
        return button;
    };

    toAssistantChatStore::setFolder(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/assistant-history/chats");
    m_agentId = QSettings().value("Assistant/Agent", "claude").toString();
    m_agent = flat(tr("The agent program that runs here. Choosing another takes effect when it is next started."));
    m_agent->setObjectName("assistantAgent");
    m_agent->setPopupMode(QToolButton::InstantPopup);
    m_agent->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QFont strong = m_agent->font();
    strong.setBold(true);
    m_agent->setFont(strong);
    // its own arrow is in its text
    m_agent->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    QMenu *agents = new QMenu(m_agent);
    for (const toAssistantAgent &agent : toAssistantAgent::all())
    {
        QAction *choose = agents->addAction(agent.id == "custom" || !agent.program().isEmpty() ? agent.name : tr("%1 (not installed)").arg(agent.name));
        const QString id = agent.id;
        connect(choose, &QAction::triggered, this, [this, id]()
        {
            m_agentId = id;
            agentChosen();
        });
    }
    m_agent->setMenu(agents);
    top->addWidget(m_agent);

    // DEV, TEST or PROD: what TOra holds the agent to on this connection; a click changes it
    m_badge = flat(QString());
    m_badge->setPopupMode(QToolButton::InstantPopup);
    m_badge->setToolButtonStyle(Qt::ToolButtonTextOnly);
    QMenu *types = new QMenu(m_badge);
    static const char *const typeNames[] =
    {
        QT_TR_NOOP("Development: TOra asks before what could lose data or code for good"),
        QT_TR_NOOP("Test: the same, and once for each object the assistant compiles"),
        QT_TR_NOOP("Production: TOra shows you every change before it runs"),
    };
    for (int type = 0; type < 3; ++type)
        connect(types->addAction(tr(typeNames[type])), &QAction::triggered, this, [this, type]()
    {
        if (toConnection *connection = shownConnection())
            setType(*connection, type);
    });
    m_badge->setMenu(types);
    top->addWidget(m_badge);
    // who pays for Claude Code: the subscription, or a company's or cloud provider's account
    m_billing = new QLabel(header);
    m_billing->hide();
    top->addWidget(m_billing);
    top->addStretch(1);

    m_new = flat(tr("New chat: end this conversation with the agent and start a fresh one"));
    m_new->setObjectName("assistantNew");
    m_new->setIcon(toIcons::icon("add"));
    top->addWidget(m_new);
    // not "restart": beside a database tool that would be read as restarting the database
    m_restart = flat(tr("Reload the agent and continue this chat, where the agent can. For when it hangs, or after changing a setting. The database is not touched."));
    m_restart->setObjectName("assistantReload");
    m_restart->setIcon(toIcons::icon("refresh"));
    top->addWidget(m_restart);

    QToolButton *more = flat(tr("More"));
    more->setObjectName("assistantMore");
    more->setText(QString::fromUtf8("\u22ef"));
    more->setPopupMode(QToolButton::InstantPopup);
    more->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    QMenu *menu = new QMenu(more);
    m_toggle = menu->addAction(QString());
    connect(m_toggle, &QAction::triggered, this, &toAssistantDock::toggleForm);
    menu->addSeparator();
    connect(menu->addAction(tr("&Folder...")), &QAction::triggered, this, &toAssistantDock::chooseFolder);
    connect(menu->addAction(tr("&Connection type...")), &QAction::triggered, this, &toAssistantDock::editPermissions);
    m_setup = menu->addAction(tr("&Set up the agent's command..."));
    connect(m_setup, &QAction::triggered, this, &toAssistantDock::setupCustom);
    // The conversations kept for this agent and folder, to take one up again
    QMenu *earlier = menu->addMenu(tr("&Earlier chats"));
    earlier->setToolTipsVisible(true);
    connect(earlier, &QMenu::aboutToShow, this, [this, earlier]()
    {
        earlier->clear();
        const QList<toAssistantChatStore::Chat> kept = toAssistantChatStore::list(m_agentId, toAssistantPermissions::projectFolder(), 15);
        for (const toAssistantChatStore::Chat &chat : kept)
        {
            QString title = chat.title;
            title.replace('&', "&&");
            QAction *action = earlier->addAction(QLocale().toString(chat.changed, "MMM d, HH:mm") + "   " + title);
            action->setToolTip(tr("Take up this conversation again: it is shown as it was, and the agent remembers it"));
            const QString file = chat.file;
            connect(action, &QAction::triggered, this, [this, file]()
            {
                m_resumeFile = file;
                start();
            });
        }
        if (kept.isEmpty())
            earlier->addAction(m_agentId == "claude" ? tr("None kept yet for this agent in this folder")
                               : tr("Only Claude Code can take up a conversation again"))->setEnabled(false);
    });
    connect(menu->addAction(tr("&What the assistant did...")), &QAction::triggered, this, [this]()
    {
        // one window, kept: the log goes on while it is closed
        if (!m_log)
            m_log = new toAssistantLogView(window());
        m_log->show();
        m_log->raise();
        m_log->activateWindow();
    });
    m_undo = menu->addAction(tr("&Undo last compile"));
    m_undo->setToolTip(tr("Put back the source an object had before the assistant last compiled it"));
    m_undo->setVisible(false);
    connect(m_undo, &QAction::triggered, this, [this]()
    {
        if (m_session)
            m_session->undoLastCompile([this](const QString &result)
        {
            if (!result.isEmpty())
                said(result);
        });
    });
    // Agents pick their colors for a dark terminal unless their own theme
    // says otherwise: pale on a light ground. So dark it is, with a way out.
    m_dark = menu->addAction(tr("&Dark terminal"));
    m_dark->setCheckable(true);
    m_dark->setChecked(QSettings().value("Assistant/DarkTerminal", true).toBool());
    connect(m_dark, &QAction::toggled, this, [this](bool dark)
    {
        QSettings().setValue("Assistant/DarkTerminal", dark);
        if (m_terminal)
            m_terminal->setDark(dark);
    });
    menu->addSeparator();
    QMenu *position = menu->addMenu(tr("Dock &position"));
    const auto place = [this](Qt::DockWidgetArea area)
    {
        if (QMainWindow *window = qobject_cast<QMainWindow*>(parentWidget()))
        {
            window->addDockWidget(area, this);
            setFloating(false);
            window->resizeDocks({ this }, { defaultWidth() }, Qt::Horizontal);
        }
    };
    connect(position->addAction(tr("At the &right")), &QAction::triggered, this, [place]() { place(Qt::RightDockWidgetArea); });
    connect(position->addAction(tr("At the &left")), &QAction::triggered, this, [place]() { place(Qt::LeftDockWidgetArea); });
    connect(position->addAction(tr("&Floating window")), &QAction::triggered, this, [this]() { setFloating(true); });
    connect(menu->addAction(tr("&Preferences...")), &QAction::triggered, this, [this]()
    {
        toPreferences::displayPreferences(window());
    });
    more->setMenu(menu);
    top->addWidget(more);
    layout->addWidget(header);

    QFrame *rule = new QFrame(body);
    rule->setFrameShape(QFrame::HLine);
    rule->setFrameShadow(QFrame::Plain);
    rule->setStyleSheet("color: palette(mid);");
    rule->setFixedHeight(1);
    layout->addWidget(rule);

    // ---- What kind of database this is, asked here and not in a window: the
    // agent starts meanwhile, held to production's rules until it is answered
    m_typeAsk = new QFrame(body);
    m_typeAsk->setObjectName("assistantTypeAsk");
    m_typeAsk->setProperty("assistantGate", true);   // the user's to answer, never the agent's
    m_typeAsk->setStyleSheet("QFrame#assistantTypeAsk { background-color: palette(alternate-base); border-bottom: 1px solid palette(mid); }");
    QVBoxLayout *ask = new QVBoxLayout(m_typeAsk);
    ask->setContentsMargins(12, 8, 12, 8);
    ask->setSpacing(6);
    m_typeQuestion = new QLabel(m_typeAsk);
    m_typeQuestion->setObjectName("assistantTypeQuestion");
    m_typeQuestion->setWordWrap(true);
    m_typeQuestion->setTextFormat(Qt::RichText);
    ask->addWidget(m_typeQuestion);
    QHBoxLayout *answers = new QHBoxLayout;
    answers->setSpacing(6);
    static const char *const answerNames[] = { QT_TR_NOOP("Development"), QT_TR_NOOP("Test"), QT_TR_NOOP("Production"), QT_TR_NOOP("Not Now") };
    static const char *const answerIds[] = { "assistantTypeDevelopment", "assistantTypeTest", "assistantTypeProduction", "assistantTypeLater" };
    for (int answer = 0; answer < 4; ++answer)
    {
        QPushButton *button = new QPushButton(tr(answerNames[answer]), m_typeAsk);
        button->setObjectName(answerIds[answer]);
        button->setFocusPolicy(Qt::TabFocus);   // a click does not take the keys from the agent
        button->setAutoDefault(false);
        connect(button, &QPushButton::clicked, this, [this, answer]()
        {
            toConnection *connection = shownConnection();
            if (!connection)
                return;
            toAssistantPermissions::noteAsked(*connection);
            m_typeAsked.removeAll(connection->description(false));
            if (answer < 3)
                setType(*connection, answer);
            showConnection();
        });
        answers->addWidget(button);
    }
    answers->addStretch(1);
    ask->addLayout(answers);
    m_typeAsk->hide();
    layout->addWidget(m_typeAsk);

    // ---- The agent, or what is said in its place
    m_pages = new QStackedWidget(body);
    QWidget *messagePage = new QWidget(m_pages);
    QVBoxLayout *messageLayout = new QVBoxLayout(messagePage);
    messageLayout->setContentsMargins(12, 12, 12, 12);
    m_message = new QLabel(messagePage);
    m_message->setWordWrap(true);
    m_message->setTextFormat(Qt::RichText);
    m_message->setObjectName("assistantMessage");
    m_message->setTextInteractionFlags(Qt::TextBrowserInteraction);
    // links go to the browser, but for "What is this?", which shows or
    // hides the longer text of the welcome
    connect(m_message, &QLabel::linkActivated, this, [this](const QString &link)
    {
        if (link == QLatin1String("tora:what"))
        {
            m_whatShown = !m_whatShown;
            if (!m_session)
                welcome();
        }
        else
            QDesktopServices::openUrl(QUrl(link));
    });
    messageLayout->addWidget(m_message);
    m_start = new QPushButton(messagePage);
    m_start->setObjectName("assistantStart");
    messageLayout->addWidget(m_start, 0, Qt::AlignLeft);
    m_continue = new QPushButton(tr("Continue the last chat"), messagePage);
    m_continue->setObjectName("assistantContinue");
    m_continue->setToolTip(tr("Start the agent with the conversation it had last in this project folder: it remembers what was said and done.\n"
                              "The agent keeps its conversations itself; TOra asks it to take up the latest."));
    messageLayout->addWidget(m_continue, 0, Qt::AlignLeft);
    messageLayout->addStretch();
    m_pages->addWidget(messagePage);
    m_terminalPage = new QWidget(m_pages);
    (new QVBoxLayout(m_terminalPage))->setContentsMargins(0, 0, 0, 0);
    m_pages->addWidget(m_terminalPage);
    layout->addWidget(m_pages, 1);

    // ---- Under it, small and muted: the connection, and what the agent has TOra do
    QWidget *footer = new QWidget(body);
    QHBoxLayout *foot = new QHBoxLayout(footer);
    foot->setContentsMargins(8, 2, 8, 3);
    m_connectionLabel = new QLabel(footer);
    m_activity = new ShortenedLine(footer);
    m_activity->setObjectName("assistantActivity");
    // what happened is news for a moment; work under way ("...") stays said until it ends
    m_activityFades = new QTimer(this);
    m_activityFades->setSingleShot(true);
    m_activityFades->setInterval(8000);
    connect(m_activityFades, &QTimer::timeout, m_activity, &QLabel::clear);
    m_activity->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    for (QLabel *label : { m_connectionLabel, m_activity })
    {
        QFont reduced = label->font();
        reduced.setPointSizeF(reduced.pointSizeF() * 0.85);
        label->setFont(reduced);
        label->setForegroundRole(QPalette::PlaceholderText);
    }
    foot->addWidget(m_connectionLabel);
    foot->addWidget(m_activity, 1);
    layout->addWidget(footer);

    setWidget(body);
    writeBriefing();
    // "Send to the assistant" from an editor, a grid, an error: into the
    // field of the chat, for the user to send. With no chat running the dock
    // shows and keeps it for the chat that is started next.
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_sendToAssistant, this, [this](const QString &text)
    {
        show();
        raise();
        if (m_chat)
        {
            if (m_tabs)
                m_tabs->setCurrentWidget(m_chat);
            m_chat->compose(text);
        }
        else
        {
            m_handed += (m_handed.isEmpty() ? QString() : QString("\n")) + text;
            said(tr("Kept for the chat: start the agent in the chat window to send it."));
        }
    });
    connect(m_start, &QPushButton::clicked, this, &toAssistantDock::start);
    connect(m_continue, &QPushButton::clicked, this, [this]()
    {
        // the newest conversation TOra kept for this agent and folder: shown again as it was.
        // Without one, the agent is asked for its own latest.
        const QList<toAssistantChatStore::Chat> kept = toAssistantChatStore::list(m_agentId, toAssistantPermissions::projectFolder(), 1);
        if (!kept.isEmpty())
            m_resumeFile = kept.first().file;
        else
            m_resume = true;
        start();
    });
    connect(m_new, &QToolButton::clicked, this, &toAssistantDock::start);
    connect(m_restart, &QToolButton::clicked, this, [this]()
    {
        m_resume = true;
        resumeShown();
        start();
    });
    // the session, the badge and the label follow the tab in front, and
    // the main window's connection when no tab is open
    connect(&toWorkSpaceSingle::Instance(), &toWorkSpace::activeToolChaged, this, &toAssistantDock::followFront);
    // the connection chosen in the window without a tab of it coming to the front (a row of the connections) is followed too
    connect(&toConnectionRegistrySing::Instance(), qOverload<int>(&toConnectionRegistry::activeConnectionChanged), this, [this]()
    {
        try
        {
            if (m_session && !toConnectionRegistrySing::Instance().isEmpty())
                m_session->follow(toConnectionRegistrySing::Instance().currentConnection());
        }
        catch (...)
        {
        }
        showConnection();
    });
    connect(&toConnectionRegistrySing::Instance(), &QAbstractItemModel::rowsRemoved, this, &toAssistantDock::showConnection);
    connect(&toGlobalEventSingle::Instance(), &toGlobalEvent::s_connectionTypeChanged, this, &toAssistantDock::showConnection);

    m_chatForm = QSettings().value("Assistant/Mode", toTerminal::available() ? 0 : 1).toInt() == 1;
    agentChosen();
    showConnection();
}

toConnection *toAssistantDock::frontConnection()
{
    if (toConnectionRegistrySing::Instance().isEmpty())
        return nullptr;
    if (toToolWidget *tool = toWorkSpaceSingle::Instance().currentTool())
        try
        {
            return &tool->connection();
        }
        catch (...)
        {
        }
    return &toConnectionRegistrySing::Instance().currentConnection();
}

toConnection *toAssistantDock::shownConnection() const
{
    if (m_session)
        return &m_session->connection();
    return frontConnection();
}

void toAssistantDock::said(const QString &text)
{
    m_activity->setText(text);
    if (text.isEmpty() || text.endsWith(QLatin1String("...")))
        m_activityFades->stop();
    else
        m_activityFades->start();
}

void toAssistantDock::followFront()
{
    if (m_session)
        if (toConnection *front = frontConnection())
            m_session->follow(*front);
    showConnection();
}

void toAssistantDock::setType(toConnection &connection, int type)
{
    toAssistantPermissions permissions = toAssistantPermissions::of(connection);
    if (type < 0 || (permissions.known && type == permissions.type))
        return;
    // a production database stays one: a stray click is not to take TOra's gate away
    if (permissions.known && permissions.production() && !toAssistantPermissions::mayLower(this, connection.description(false), type))
        return;
    permissions.type = type;
    permissions.store(connection);
    showConnection();
}

// The assistant starts on a connection nobody said the type of. Asked once,
// in the panel; left unanswered it stays production until the badge says else.
void toAssistantDock::askType(toConnection &connection)
{
    if (toAssistantPermissions::of(connection).known || toAssistantPermissions::asked(connection))
        return;
    const QString which = connection.description(false);
    if (!m_typeAsked.contains(which))
        m_typeAsked << which;
    showConnection();
}

bool toAssistantDock::providerSetup()
{
    return toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantProviderBool).toBool();
}

// "Company" beside the badge when Claude Code runs on a company's setup, from its own account of its login
void toAssistantDock::showBilling(const QByteArray &status)
{
    QString explanation;
    const QString name = toAssistantLaunch::billing(status, &explanation);
    if (name.isEmpty())
    {
        m_billing->hide();
        return;
    }
    // A subscription is the usual case: nothing shown. Otherwise it runs on
    // a company's setup (the preference allows nothing else): said in a
    // word, and how in the tooltip (Bedrock, a gateway, a key)
    if (QJsonDocument::fromJson(status).object().value("authMethod").toString() == "claude.ai")
    {
        m_billing->hide();
        return;
    }
    if (!providerSetup())
        explanation += ' ' + tr("TOra does not start it that way unless the preference \"Assistant: let Claude Code use a company or cloud provider setup\" is on.");
    m_billing->setText(tr("Company"));
    m_billing->setToolTip(explanation);
    m_billing->setStyleSheet("QLabel { color: palette(placeholder-text); padding: 0px 4px; }");
    m_billing->show();
}

// The connection in the footer, and its type as the badge in the header
void toAssistantDock::showConnection()
{
    toConnection *shown = shownConnection();
    if (!shown)
    {
        m_badge->hide();
        m_typeAsk->hide();
        m_connectionLabel->clear();
        return;
    }
    toConnection &connection = *shown;
    static const char *const names[] = { "DEV", "TEST", "PROD" };
    // green, amber, red: dark enough for white letters
    static const char *const colors[] = { "#2e7d32", "#b26a00", "#c62828" };
    const toAssistantPermissions permissions = toAssistantPermissions::of(connection);
    const int type = permissions.type;
    m_badge->setText(permissions.known ? QString::fromLatin1(names[type]) : tr("NOT SET"));
    m_badge->setStyleSheet(QString("QToolButton { background-color: %1; color: white; font-weight: bold; border: none; border-radius: 7px;"
                                   " padding: 0px 7px; } QToolButton::menu-indicator { image: none; }").arg(QLatin1String(permissions.known ? colors[type] : "#5f6b76")));
    m_badge->setToolTip((!permissions.known ? tr("You have not said what %1 is, so TOra treats it as production: it shows you every change before it runs. Click to set it.")
                         : type == toAssistantContext::Development ? tr("%1 is a development connection: TOra asks you only before the assistant does something that could lose data or code for good. Click to change.")
                         : type == toAssistantContext::Test ? tr("%1 is a test connection: TOra asks you once for each object the assistant compiles, and before what could lose data or code for good. Click to change.")
                         : tr("%1 is a production connection: TOra shows you every change before it runs. Click to change."))
                        .arg(connection.description(false)));
    m_badge->show();
    // the question for its type, while it is open for this connection
    const bool asks = !permissions.known && m_typeAsked.contains(connection.description(false)) && !toAssistantPermissions::asked(connection);
    if (asks)
        m_typeQuestion->setText(tr("<b>What kind of database is %1?</b> Until you choose, TOra treats it as production: it shows you every change "
                                   "the assistant makes before it runs. On a development database it asks only before what could lose data or code "
                                   "for good, on a test database also once for each object the assistant compiles. The badge above changes it later.")
                                .arg(connection.description(false).toHtmlEscaped()));
    m_typeAsk->setVisible(asks);
    m_connectionLabel->setText(connection.label());
    m_connectionLabel->setToolTip(connection.description(true));
}

// From the terminal to the chat window or back. With an agent running it is
// started anew in the other form, picking the conversation up where it can.
// The terminal's tab beside the chat window goes: its agent has ended, or the user closed it.
void toAssistantDock::closeTerminalTab()
{
    if (!m_tabs || !m_terminal)
        return;
    disconnect(m_terminal, nullptr, this, nullptr);
    m_tabs->removeTab(m_tabs->indexOf(m_terminal));
    m_terminal->retire();
    m_terminal = nullptr;
    m_tabs->tabBar()->hide();
    m_dark->setVisible(false);
    agentChosen();
}

void toAssistantDock::toggleForm()
{
    // With the chat window running the terminal is a tab beside it: opened,
    // or brought to the front, or closed if it is in front already.
    if (m_chat && m_tabs)
    {
        if (!m_terminal)
        {
            if (m_openTerminal)
                m_openTerminal();
        }
        else if (m_tabs->currentWidget() == m_terminal)
            closeTerminalTab();
        else
            m_tabs->setCurrentWidget(m_terminal);
        return;
    }
    m_chatForm = !m_chatForm;
    QSettings().setValue("Assistant/Mode", m_chatForm ? 1 : 0);
    agentChosen();
    if (m_session || m_check)
    {
        m_resume = true;
        resumeShown();
        start();
    }
}

toAssistantDock::~toAssistantDock()
{
    if (m_session)
        m_session->end(true);
}

QIcon toAssistantDock::icon() const
{
    return toIcons::icon("describe");
}

Qt::DockWidgetArea toAssistantDock::defaultArea() const
{
    return Qt::RightDockWidgetArea;
}

// A quarter of the window, and no more than 400 pixels: beside it the tools
// keep the room their toolbars need. Once the user has sized it the size
// is the user's (toMain::viewCallback, and the window's saved state).
int toAssistantDock::defaultWidth() const
{
    const QWidget *window = parentWidget() ? parentWidget()->window() : nullptr;
    return window ? qMin(400, window->width() / 4) : 400;
}

// Limit the initial dock width because its widest row can consume over half the
// window. Subsequent opens use the saved layout.
void toAssistantDock::showEvent(QShowEvent *event)
{
    toDocklet::showEvent(event);
    setProperty("placedOnce", true);    // toMain::viewCallback leaves the width alone
    if (QSettings().value("Assistant/PanelPlaced").toBool() || isFloating())
        return;
    QSettings().setValue("Assistant/PanelPlaced", true);
    QTimer::singleShot(0, this, [this]()
    {
        if (QMainWindow *window = qobject_cast<QMainWindow*>(parentWidget()))
            if (!isFloating() && isVisible())
                window->resizeDocks({ this }, { defaultWidth() }, Qt::Horizontal);
    });
}

QString toAssistantDock::name() const
{
    return tr("Assistant");
}

// What the current connection is: the one thing TOra holds an agent to.
// Read anew by every tool call, so a change holds at once.
void toAssistantDock::editPermissions()
{
    toConnection *shown = shownConnection();
    if (!shown)
        return;
    toConnection &connection = *shown;
    const toAssistantPermissions permissions = toAssistantPermissions::of(connection);

    QDialog dialog(this);
    dialog.setProperty("assistantGate", true);   // the user's to answer, never the agent's
    dialog.setWindowTitle(tr("Connection type"));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    layout->addWidget(new QLabel(tr("%1 is a").arg(connection.description(false)), &dialog));
    QComboBox *type = new QComboBox(&dialog);
    type->addItem(tr("Development connection: TOra asks before what could lose data or code for good"));
    type->addItem(tr("Test connection: the same, and once for each object the assistant compiles"));
    type->addItem(tr("Production connection: TOra shows you every change before it runs"));
    type->setPlaceholderText(tr("Not set: treated as Production"));
    type->setCurrentIndex(permissions.known ? permissions.type : -1);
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
    setType(connection, type->currentIndex());
}

// The folder the agent works in: its own file tools are kept to it.
void toAssistantDock::chooseFolder()
{
    const QString folder = TOFileDialog::getExistingDirectory(this, tr("Project folder of the assistant"), toAssistantPermissions::projectFolder());
    if (folder.isEmpty())
        return;
    toAssistantPermissions::setProjectFolder(folder);
    writeBriefing();
    said(tr("The agent works in %1 from its next start.").arg(QDir::toNativeSeparators(folder)));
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

// The conversation that shows is put away so that the start that follows shows it again
void toAssistantDock::resumeShown()
{
    if (m_chat && m_agentId == "claude")
        m_resumeFile = m_chat->keepNow();
}

void toAssistantDock::say(const QString &html, const QString &button)
{
    m_said = html;
    showSaid();
    m_start->setText(button);
    m_start->setVisible(!button.isEmpty());
    // only Claude Code is asked to continue for now: the others are started without a way to
    m_continue->setVisible(!button.isEmpty() && m_agentId == "claude");
    m_pages->setCurrentIndex(0);
    showRunning(false);
}

// A label keeps the link color it was made with: said in the text, and said
// again when the colors change
void toAssistantDock::showSaid()
{
    QString html = m_said;
    m_message->setText(html.replace("<a href=", QString("<a style=\"color: %1;\" href=").arg(palette().color(QPalette::Link).name())));
}

void toAssistantDock::changeEvent(QEvent *event)
{
    toDocklet::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && !m_said.isEmpty())
        showSaid();
}

void toAssistantDock::stop(bool now)
{
    if (m_terminal)
    {
        // without the signal: the program is ended on purpose here
        disconnect(m_terminal, nullptr, this, nullptr);
        m_terminal->retire();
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
    }
    m_openTerminal = nullptr;
    // the session holds sessions borrowed from the connection: given back
    // at once when the connection is closing, it must still be there
    if (m_session)
        m_session->end(now);
    m_session.clear();
    m_files.reset();
    m_activity->clear();
    m_undo->setVisible(false);
    showRunning(false);
}

// The words on the button that starts the agent
QString toAssistantDock::startText() const
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agentId);
    if (agent.id == "custom")
        return wantsChat() ? tr("Start the agent in a chat window") : tr("Start the agent");
    if (wantsChat())
        return tr("Start %1 in a chat window").arg(agent.name);
#if defined(Q_OS_MACOS)
    return toTerminal::available() ? tr("Start %1").arg(agent.name) : tr("Open %1 in a Terminal window").arg(agent.name);
#elif defined(Q_OS_LINUX)
    return toTerminal::available() ? tr("Start %1").arg(agent.name) : tr("Open %1 in a terminal window").arg(agent.name);
#else
    return toTerminal::available() ? tr("Start %1").arg(agent.name) : tr("Open %1 in Windows Terminal").arg(agent.name);
#endif
}

bool toAssistantDock::wantsChat() const
{
    return m_chatForm && toAssistantAgent::find(m_agentId).chat();
}

// The buttons that belong to an agent that runs
void toAssistantDock::showRunning(bool running)
{
    m_new->setVisible(running);
    m_restart->setVisible(running);
}

// An agent was chosen: what it can do here, and what is said before it is started
void toAssistantDock::agentChosen()
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agentId);
    QSettings().setValue("Assistant/Agent", agent.id);
    m_agent->setText(agent.id == "custom" ? tr("Agent") + QString::fromUtf8(" \u25be") : agent.name + QString::fromUtf8(" \u25be"));
    // the chat window is for agents that can be talked to by a program
    m_toggle->setEnabled(agent.chat());
    m_toggle->setText(m_chat ? (m_terminal ? tr("Close the &terminal tab") : tr("Open a &terminal tab"))
                      : wantsChat() ? tr("Switch to the &terminal") : tr("Switch to the &chat window"));
    if (m_chat)
        m_toggle->setEnabled(toTerminal::available());
    m_setup->setVisible(agent.id == "custom");
    if (agent.id != "claude")
        m_billing->hide(); // known for Claude Code alone
    if (!m_session)
        welcome();
}

void toAssistantDock::welcome()
{
    const toAssistantAgent agent = toAssistantAgent::find(m_agentId);
    // One line and the buttons; the rest for whoever asks
    QString text = tr("<p>An AI agent of your choice, working with TOra's tools on the current connection. "
                      "<a href=\"tora:what\">%1</a></p>").arg(m_whatShown ? tr("Less") : tr("What is this?"));
    if (m_whatShown)
        text += tr("<p>The agent you choose above runs here, under your own login to it, with TOra's tools for the current connection: "
                   "it looks up tables, columns, keys, procedures and plans, runs queries, writes code into your editor, compiles it and "
                   "fixes what does not compile, and runs scripts. What its queries return goes to the service the agent runs on.</p>"
                   "<p>TOra has no API key and asks for none. In the terminal you type and TOra sends the agent nothing; "
                   "in the chat window TOra passes on what you type, and nothing else.</p>")
                + (agent.note.isEmpty() ? QString() : "<p><i>" + agent.note.toHtmlEscaped() + "</i></p>");
    say(text, startText());
}

// The command lines of an agent of the user's own
void toAssistantDock::setupCustom()
{
    QDialog dialog(this);
    dialog.setProperty("assistantGate", true);   // the user's to answer, never the agent's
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
    const toAssistantAgent agent = toAssistantAgent::find(m_agentId);
    const QString again = startText();
    if (toConnectionRegistrySing::Instance().isEmpty())
    {
        say(tr("<p>Connect to a database first: the tools work on the current connection.</p>"), again);
        return;
    }
    toConnection &connection = *frontConnection();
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
        login.environment = toAssistantLaunch::claudeEnvironment(QProcess::systemEnvironment(), providerSetup());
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
    for (const QString &entry : toAssistantLaunch::claudeEnvironment(QProcess::systemEnvironment(), providerSetup()))
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    check->setProcessEnvironment(environment);
    const QPointer<toConnection> to(&connection);
    const auto checked = [this, check, to, agent, program, link, again]()
    {
        if (m_check != check)
            return; // started anew meanwhile
        check->deleteLater();
        const QByteArray status = check->readAllStandardOutput();
        showBilling(status);
        QString why;
        if (!to)
            say(tr("<p>The connection was closed.</p>"), again);
        else if (!toAssistantLaunch::loggedIn(status, why, providerSetup()))
        {
            if (QJsonDocument::fromJson(status).object().value("loggedIn").toBool())
                // logged in, but through a key, a gateway or a cloud provider, which the preference allows
                say(tr("<p><b>%1</b></p><p>If that is your company's setup (Amazon Bedrock, a gateway, single sign-on), turn on "
                       "Preferences, Global, \"Assistant: let Claude Code use a company or cloud provider setup\", "
                       "then try again. It is billed per use to whoever owns that account.</p>"
                       "<p>Otherwise log in with your own account (<code>claude auth login</code>). How to: %2</p>")
                    .arg(why.toHtmlEscaped(), link), tr("Try again"));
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
    // asked for by Restart and by changing between terminal and chat window; good for this start alone
    const bool resume = m_resume;
    m_resume = false;
    const QString again = startText();
    const QPointer<toConnection> there(&connection);
    askType(connection);
    if (!there)
    {
        say(tr("<p>The connection was closed.</p>"), again);
        return;
    }
    m_session = new toAssistantSession(connection, this);
    // gone with its connection, before it
    connect(m_session, &toAssistantSession::connectionClosing, this, [this]()
    {
        stop(true);
        say(tr("<p>The connection was closed, and the agent with it.</p>"), startText());
    });
    if (!m_session->listen())
    {
        const QString why = m_session->error();
        stop();
        say(tr("<p>TOra could not offer its tools: %1</p>").arg(why.toHtmlEscaped()), again);
        return;
    }
    // the user brought a tab of another connection to the front: said where it shows
    connect(m_session, &toAssistantSession::connectionChanged, this, [this](const QString &description, int type)
    {
        static const char *const names[] = { QT_TR_NOOP("development"), QT_TR_NOOP("test"), QT_TR_NOOP("PRODUCTION") };
        const bool known = !m_session || toAssistantPermissions::of(m_session->connection()).known;
        const QString line = tr("Now on %1, %2.").arg(description, known ? tr(names[qBound(0, type, 2)]) : tr("type not set, treated as PRODUCTION"));
        if (m_chat)
            m_chat->note(line);
        said(line);
        m_undo->setVisible(m_session && m_session->canUndoCompile());
        showConnection();
    });
    connect(m_session, &toAssistantSession::activity, this, [this](const QString &text)
    {
        said(text);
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
    const bool provider = providerSetup();

    if (wantsChat())
    {
        QStringList reading;
        for (const toAssistantTool &tool : toAssistantTools::all())
            if (tool.effect == toAssistantTool::Reads)
                reading << tool.name;
        const bool claude = agent.id == "claude";
        toAssistantLaunch how = claude
                                      ? toAssistantLaunch::claudeChat(program, configFile, reading, allowWeb, allowShell, directory, QProcess::systemEnvironment(), provider)
                                      : toAssistantLaunch::chat(agent, program, allowWeb, allowShell, directory, QProcess::systemEnvironment());
        if (!how.problem.isEmpty())
        {
            stop();
            say("<p>" + how.problem.toHtmlEscaped() + "</p>", again);
            return;
        }
        // A conversation of TOra's store is taken up by the id the agent gave it, and shown again
        QString shownAgain;
        const QString wanted = m_resumeFile;
        m_resumeFile.clear();
        if (claude && !wanted.isEmpty())
        {
            const toAssistantChatStore::Chat kept = toAssistantChatStore::load(wanted);
            if (!kept.session.isEmpty())
            {
                how.arguments << "--resume" << kept.session;
                shownAgain = wanted;
            }
        }
        if (shownAgain.isEmpty() && resume && claude)
            how.arguments << "--continue";
        toAssistantConversation *conversation = claude ? static_cast<toAssistantConversation*>(new toAssistantClaudeStream)
                                                : static_cast<toAssistantConversation*>(new toAssistantAcp);
        // The chat window, and beside it, when the user opens one, the
        // terminal: each a tab. With the chat window alone no tab shows.
        m_tabs = new QTabWidget(m_terminalPage);
        m_tabs->setDocumentMode(true);
        m_tabs->setTabsClosable(true);
        m_tabs->tabBar()->hide();
        m_terminalPage->layout()->addWidget(m_tabs);
        toAssistantChat::setProse(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantFontInt).toInt(),
                                  toConfigurationNewSingle::Instance().option(ToConfiguration::Global::AssistantFontSizeInt).toInt(),
                                  Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString()));
        m_chat = new toAssistantChat(agent.name, conversation, m_tabs);
        m_chat->keep(agent.id, toAssistantPermissions::projectFolder());
        if (!m_handed.isEmpty())
        {
            m_chat->compose(m_handed);
            m_handed.clear();
        }
        if (!shownAgain.isEmpty())
            m_chat->restore(shownAgain);
        else if (resume && claude)
            m_chat->note(tr("Continuing the last conversation in this folder. The agent remembers it; what was said before is not shown again here."));
        else
        {
            // a new conversation: TOra's greeting, for this connection
            QString connection;
            toAssistantPermissions permissions;
            if (!toConnectionRegistrySing::Instance().isEmpty())
            {
                toConnection &current = m_session ? m_session->connection() : *frontConnection();
                connection = current.description(false);
                permissions = toAssistantPermissions::of(current);
            }
            m_chat->welcome(connection, permissions.type, permissions.known);
        }
        // code in the conversation, and what is typed, in the font of the editor
        m_chat->setCodeFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString()));
        m_tabs->addTab(m_chat, tr("Chat"));
        // the chat's tab is not to be closed: the new chat and the menu are for that
        m_tabs->tabBar()->setTabButton(0, QTabBar::RightSide, nullptr);
        m_tabs->tabBar()->setTabButton(0, QTabBar::LeftSide, nullptr);
        connect(m_tabs, &QTabWidget::tabCloseRequested, this, [this](int)
        {
            closeTerminalTab();
        });
        connect(m_tabs, &QTabWidget::currentChanged, this, [this](int)
        {
            if (m_tabs && m_tabs->currentWidget())
                m_tabs->currentWidget()->setFocus();
        });
        if (toTerminal::available())
        {
            // how the terminal is started when its tab is asked for
            const QString socket = m_session->socketName();
            m_openTerminal = [=, this]()
            {
                const toAssistantLaunch inTerminal = toAssistantLaunch::terminal(agent, program, tora, socket, configFile, reading, allowWeb, allowShell,
                                                                                 directory, QProcess::systemEnvironment(), provider);
                if (!inTerminal.problem.isEmpty())
                {
                    said(inTerminal.problem);
                    return;
                }
                m_terminal = toTerminal::create(m_tabs);
                m_terminal->setDark(m_dark->isChecked());
                m_tabs->addTab(m_terminal, tr("Terminal"));
                m_tabs->tabBar()->show();
                m_tabs->setCurrentWidget(m_terminal);
                connect(m_terminal, &toTerminal::finished, this, &toAssistantDock::closeTerminalTab);
                m_terminal->start(inTerminal.program, inTerminal.arguments, inTerminal.environment, inTerminal.workingDirectory);
                m_dark->setVisible(true);
                agentChosen(); // the words of the menu
            };
        }
        connect(m_chat, &toAssistantChat::terminalWanted, this, &toAssistantDock::toggleForm);
        connect(m_chat, &toAssistantChat::stopped, this, [this]()
        {
            if (m_session)
                m_session->withdrawQuestions();
        });
        m_pages->setCurrentIndex(1);
        showRunning(true);
        m_dark->setVisible(false);
        agentChosen();
        m_chat->start(how, toAssistantLaunch::chatServers(tora, m_session->socketName()));
        m_chat->setFocus();
        return;
    }

    QStringList reading;
    for (const toAssistantTool &tool : toAssistantTools::all())
        if (tool.effect == toAssistantTool::Reads)
            reading << tool.name;
    toAssistantLaunch how = toAssistantLaunch::terminal(agent, program, tora, m_session->socketName(), configFile, reading,
                                                        allowWeb, allowShell, directory, QProcess::systemEnvironment(), provider);
    if (resume && agent.id == "claude")
        how.arguments << "--continue"; // the last conversation in this folder
    if (!how.problem.isEmpty())
    {
        stop();
        say("<p>" + how.problem.toHtmlEscaped() + "</p>", again);
        return;
    }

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
        showRunning(true);
        m_dark->setVisible(true);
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
        showRunning(false);
    }
    else
    {
        stop();
        say(tr("<p>A terminal window could not be opened.</p>"), again);
    }
}

// Start a program in a terminal window of the system: Terminal on macOS,
// Windows Terminal on Windows, the user's terminal on Linux. For builds
// without a terminal of TOra's own.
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
#elif defined(Q_OS_LINUX)
    // a build without TOra's own terminal: the user's terminal program, the
    // one $TERMINAL names, else the first of the usual ones there is
    QStringList candidates;
    if (!qEnvironmentVariable("TERMINAL").isEmpty())
        candidates << qEnvironmentVariable("TERMINAL");
    candidates << "x-terminal-emulator" << "konsole" << "gnome-terminal" << "xfce4-terminal" << "xterm";
    for (const QString &candidate : std::as_const(candidates))
    {
        const QString program = QStandardPaths::findExecutable(candidate);
        if (program.isEmpty())
            continue;
        QProcess window;
        QProcessEnvironment environment;
        for (const QString &entry : how.environment)
            environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
        window.setProcessEnvironment(environment);
        window.setWorkingDirectory(how.workingDirectory);
        window.setProgram(program);
        // gnome-terminal takes what follows "--"; the others take -e and the program
        const QString separator = QFileInfo(program).fileName() == "gnome-terminal" ? QString("--") : QString("-e");
        window.setArguments(QStringList { separator, how.program } + how.arguments);
        if (window.startDetached())
            return true;
    }
    return false;
#else
    QProcess window;
    QProcessEnvironment environment;
    for (const QString &entry : how.environment)
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    window.setProcessEnvironment(environment);
    window.setWorkingDirectory(how.workingDirectory);
    // by its full path: a bare name is looked for in the current folder first
    const QString terminal = QStandardPaths::findExecutable("wt.exe");
    if (terminal.isEmpty())
        return false;
    window.setProgram(terminal);
    window.setArguments(QStringList { "-d", QDir::toNativeSeparators(how.workingDirectory), "--", how.program } + how.arguments);
    return window.startDetached();
#endif
}
