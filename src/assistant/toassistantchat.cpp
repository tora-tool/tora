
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

#include "assistant/toassistantchat.h"

#include "assistant/toassistantconversation.h"

#include <QtCore/QJsonObject>
#include <QtCore/QMap>

#include <memory>
#include <QtCore/QProcess>
#include <QtCore/QTimer>
#include <QtGui/QKeyEvent>
#include <QtGui/QTextDocument>
#include <QtCore/QSettings>
#include <QtWidgets/QMenu>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QFrame>
#include <QtGui/QFontMetrics>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QTextBrowser>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QVBoxLayout>

namespace
{
    // The conversation as rich text: each piece is kept as it came, and the
    // whole is laid out anew when something was added - at most some ten
    // times a second, however fast the pieces of an answer arrive.
    class RichTextView : public toAssistantChatView
    {
        public:
            explicit RichTextView(QWidget *parent)
                : toAssistantChatView(parent)
                , m_browser(new QTextBrowser(this))
            {
                QVBoxLayout *layout = new QVBoxLayout(this);
                layout->setContentsMargins(0, 0, 0, 0);
                layout->addWidget(m_browser);
                m_browser->setOpenExternalLinks(true);
                // no box around it: the conversation is the window
                m_browser->setFrameShape(QFrame::NoFrame);
                m_browser->document()->setDocumentMargin(10);
                m_timer.setSingleShot(true);
                m_timer.setInterval(80);
                connect(&m_timer, &QTimer::timeout, this, [this]() { render(); });
            }

            void addUser(const QString &text) override
            {
                endAnswer();
                m_entries << Entry { User, QString(), text, QString() };
                changed();
            }
            void addAnswer(const QString &chunk) override
            {
                if (m_entries.isEmpty() || m_entries.last().kind != Answer || m_entries.last().closed)
                    m_entries << Entry { Answer, QString(), QString(), QString() };
                m_entries.last().text += chunk;
                changed();
            }
            void addThought(const QString &chunk) override
            {
                if (m_entries.isEmpty() || m_entries.last().kind != Thought)
                    m_entries << Entry { Thought, QString(), QString(), QString() };
                m_entries.last().text += chunk;
                changed();
            }
            void setTool(const QString &id, const QString &title, const QString &status) override
            {
                for (Entry &entry : m_entries)
                    if (entry.kind == Tool && entry.id == id)
                    {
                        if (!title.isEmpty())
                            entry.text = title;
                        if (!status.isEmpty())
                            entry.status = status;
                        changed();
                        return;
                    }
                // a tool divides what was said before it from what is said after
                endAnswer();
                m_entries << Entry { Tool, id, title, status };
                changed();
            }
            void addNote(const QString &text) override
            {
                endAnswer();
                m_entries << Entry { Note, QString(), text, QString() };
                changed();
            }
            void setCodeFont(const QFont &font) override
            {
                m_codeFont = font;
                changed();
            }
            void endAnswer() override
            {
                if (!m_entries.isEmpty() && m_entries.last().kind == Answer)
                    m_entries.last().closed = true;
            }

        private:
            enum Kind { User, Answer, Thought, Tool, Note };
            struct Entry
            {
                Kind kind;
                QString id, text, status;
                bool closed = false;
            };

            void changed()
            {
                if (!m_timer.isActive())
                    m_timer.start();
            }

            // Markdown to the HTML of Qt's rich text
            static QString markdown(const QString &text)
            {
                QTextDocument document;
                document.setMarkdown(text);
                QString html = document.toHtml();
                const qsizetype from = html.indexOf("<body"), to = html.lastIndexOf("</body>");
                if (from < 0 || to < 0)
                    return text.toHtmlEscaped();
                return html.mid(html.indexOf('>', from) + 1, to - html.indexOf('>', from) - 1);
            }

            void render()
            {
                QScrollBar *bar = m_browser->verticalScrollBar();
                // follow the answer as it grows, unless the user has scrolled up to read
                const bool atEnd = bar->value() >= bar->maximum() - 4;
                const int was = bar->value();
                const QPalette colors = palette();
                // less than the text, but to be read: two parts text, one part ground
                const QColor text = colors.color(QPalette::Text), ground = colors.color(QPalette::Base);
                const QString dim = QColor((2 * text.red() + ground.red()) / 3, (2 * text.green() + ground.green()) / 3,
                                           (2 * text.blue() + ground.blue()) / 3).name();
                const QString band = colors.color(QPalette::AlternateBase).name();
                // code stands out from prose
                const QString family = m_codeFont.family().isEmpty() ? QString("monospace") : m_codeFont.family();
                m_browser->document()->setDefaultStyleSheet(QString("pre { background-color: %1; margin: 6px 0px; font-family: '%2'; }"
                                                                    " code { background-color: %1; font-family: '%2'; }").arg(band, family));
                QString html;
                for (const Entry &entry : std::as_const(m_entries))
                {
                    switch (entry.kind)
                    {
                        case User:
                            html += QString("<table width=\"100%\" cellpadding=\"6\"><tr><td bgcolor=\"%1\"><b>%2</b></td></tr></table>")
                                    .arg(band, entry.text.toHtmlEscaped().replace('\n', "<br>"));
                            break;
                        case Answer:
                            html += markdown(entry.text);
                            break;
                        case Thought:
                            html += QString("<p style=\"color:%1\"><i>%2</i></p>").arg(dim, entry.text.toHtmlEscaped().replace('\n', "<br>"));
                            break;
                        case Tool:
                            html += QString("<p style=\"color:%1\">&#9881; %2%3</p>")
                                    .arg(dim, entry.text.toHtmlEscaped(),
                                         entry.status.isEmpty() || entry.status == "completed" ? QString() : " - " + entry.status.toHtmlEscaped());
                            break;
                        case Note:
                            html += QString("<p style=\"color:%1\">%2</p>").arg(dim, entry.text.toHtmlEscaped());
                            break;
                    }
                }
                m_browser->setHtml(html);
                bar->setValue(atEnd ? bar->maximum() : was);
            }

            QTextBrowser *m_browser;
            QFont m_codeFont;
            QList<Entry> m_entries;
            QTimer m_timer;
    };
}

toAssistantChatView *toAssistantChatView::create(QWidget *parent)
{
    return new RichTextView(parent);
}

toAssistantChat::toAssistantChat(const QString &agentName, toAssistantConversation *conversation, QWidget *parent)
    : QWidget(parent)
    , m_agentName(agentName)
    , m_view(toAssistantChatView::create(this))
    , m_input(new QPlainTextEdit(this))
    , m_send(new QToolButton(this))
    , m_process(new QProcess(this))
    , m_acp(conversation)
{
    m_acp->setParent(this);
    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_view, 1);

    // The field to type in, at the bottom: as high as what is in it, up to
    // a few lines. Beside it one button, which sends, or stops a turn that
    // runs; and the way to the terminal.
    QFrame *rule = new QFrame(this);
    rule->setFrameShape(QFrame::HLine);
    rule->setFrameShadow(QFrame::Plain);
    rule->setStyleSheet("color: palette(mid);");
    rule->setFixedHeight(1);
    layout->addWidget(rule);
    QHBoxLayout *bottom = new QHBoxLayout;
    bottom->setContentsMargins(8, 6, 6, 4);
    bottom->setSpacing(4);
    m_input->setPlaceholderText(tr("Ask %1. Enter sends, Shift+Enter starts a new line.").arg(agentName));
    m_input->setFrameShape(QFrame::NoFrame);
    m_input->setTabChangesFocus(true);
    m_input->installEventFilter(this);
    connect(m_input, &QPlainTextEdit::textChanged, this, &toAssistantChat::fitInput);
    bottom->addWidget(m_input, 1);
    m_mode = new QToolButton(this);
    m_mode->setAutoRaise(true);
    m_mode->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_mode->setPopupMode(QToolButton::InstantPopup);
    m_mode->setMenu(new QMenu(m_mode));
    // the arrow is in the text; the style's own would be a second one
    m_mode->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    m_mode->hide();
    bottom->addWidget(m_mode, 0, Qt::AlignBottom);
    m_send->setAutoRaise(true);
    m_send->setToolButtonStyle(Qt::ToolButtonTextOnly);
    bottom->addWidget(m_send, 0, Qt::AlignBottom);
    QToolButton *terminal = new QToolButton(this);
    terminal->setText(">_");
    terminal->setAutoRaise(true);
    terminal->setToolTip(tr("The terminal, in a tab beside this: for what only the agent's own terminal can do"));
    connect(terminal, &QToolButton::clicked, this, &toAssistantChat::terminalWanted);
    bottom->addWidget(terminal, 0, Qt::AlignBottom);
    layout->addLayout(bottom);
    setFocusProxy(m_input);
    setBusy(false);
    m_send->setEnabled(false);
    fitInput();

    connect(m_send, &QToolButton::clicked, this, [this]()
    {
        if (!m_busy)
        {
            send();
            return;
        }
        clearPermission();
        m_acp->cancel();
    });

    // the agent's lines in, TOra's lines out
    m_acp->setSender([this](const QByteArray &line)
    {
        m_process->write(line + '\n');
    });
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this]()
    {
        m_pending += m_process->readAllStandardOutput();
        qsizetype end;
        while ((end = m_pending.indexOf('\n')) >= 0)
        {
            const QByteArray line = m_pending.left(end).trimmed();
            m_pending.remove(0, end + 1);
            if (!line.isEmpty())
                m_acp->receive(line);
        }
    });
    connect(m_process, &QProcess::readyReadStandardError, this, [this]()
    {
        // its log; the end of it is shown if the program ends
        m_errors = (m_errors + QString::fromUtf8(m_process->readAllStandardError())).right(2000);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error)
    {
        if (error == QProcess::FailedToStart)
        {
            m_view->addNote(tr("%1 could not be started: %2").arg(m_agentName, m_process->errorString()));
            emit finished();
        }
    });
    connect(m_process, &QProcess::finished, this, [this]()
    {
        setBusy(false);
        m_busy = false;
        m_send->setText(tr("Send"));
        m_send->setEnabled(false);
        clearPermission();
        m_view->addNote(tr("%1 has ended.").arg(m_agentName) + (m_errors.trimmed().isEmpty() ? QString() : "\n" + m_errors.trimmed().right(600)));
        emit finished();
    });

    connect(m_acp, &toAssistantConversation::started, this, [this](const QString &agent)
    {
        m_view->addNote(tr("Connected to %1, with TOra's tools.").arg(agent.isEmpty() ? m_agentName : agent));
        m_send->setEnabled(true);
        m_input->setFocus();
    });
    connect(m_acp, &toAssistantConversation::modeChanged, this, &toAssistantChat::showMode);
    connect(m_acp, &toAssistantConversation::started, this, [this]()
    {
        showMode();
        // the mode chosen the last time with this agent, if it still has it
        const QString last = QSettings().value("Assistant/Mode/" + m_agentName).toString();
        if (!last.isEmpty() && last != m_acp->mode())
            for (const toAssistantConversation::Mode &each : m_acp->modes())
                if (each.id == last)
                    m_acp->setMode(last);
    });
    connect(m_acp, &toAssistantConversation::said, m_view, &toAssistantChatView::addAnswer);
    connect(m_acp, &toAssistantConversation::thought, m_view, &toAssistantChatView::addThought);
    connect(m_acp, &toAssistantConversation::toolChanged, this, [this](const QString &id, const QString &title, const QString &, const QString &status)
    {
        m_view->setTool(id, title, status);
    });
    connect(m_acp, &toAssistantConversation::turnEnded, this, [this](const QString &reason)
    {
        m_view->endAnswer();
        clearPermission();
        if (reason == "cancelled")
            m_view->addNote(tr("Stopped."));
        else if (reason == "max_tokens" || reason == "max_turn_requests")
            m_view->addNote(tr("The agent reached its limit for one turn. Ask it to go on."));
        else if (reason == "refusal")
            m_view->addNote(tr("The agent declined."));
        setBusy(false);
    });
    connect(m_acp, &toAssistantConversation::failed, this, [this](const QString &why)
    {
        m_view->addNote(tr("The agent reports an error: %1").arg(why));
    });
    connect(m_acp, &toAssistantConversation::loginNeeded, this, [this](const QString &how)
    {
        m_view->addNote(tr("%1 wants you to log in first%2. Start it in the terminal once, log in there, and come back.")
                        .arg(m_agentName, how.isEmpty() ? QString() : " (" + how + ")"));
    });
    // The agent asks whether it may do something: a dialog with the answers
    // it offers. The conversation goes on behind it, so it does not block.
    connect(m_acp, &toAssistantConversation::permissionAsked, this, [this](const QJsonValue &request, const QString &title, const QJsonArray &options)
    {
        QMessageBox *box = new QMessageBox(QMessageBox::Question, tr("%1 asks for permission").arg(m_agentName),
                                           tr("%1 wants to use a tool:").arg(m_agentName), QMessageBox::NoButton, window());
        box->setAttribute(Qt::WA_DeleteOnClose);
        box->setInformativeText(title);
        // closing the dialog without choosing is a no: the answer that refuses, if the agent offers one
        auto answers = std::make_shared<QMap<QAbstractButton*, QString> >();
        QString refusal;
        for (const QJsonValue &value : options)
        {
            const QJsonObject option = value.toObject();
            const bool refuses = option.value("kind").toString().startsWith("reject");
            QPushButton *button = box->addButton(option.value("name").toString(), refuses ? QMessageBox::RejectRole : QMessageBox::AcceptRole);
            answers->insert(button, option.value("optionId").toString());
            if (refuses && refusal.isEmpty())
            {
                refusal = option.value("optionId").toString();
                box->setDefaultButton(button);
                box->setEscapeButton(button);
            }
        }
        connect(box, &QMessageBox::finished, this, [this, box, request, answers, refusal]()
        {
            m_acp->answerPermission(request, answers->value(box->clickedButton(), refusal));
        });
        m_questions << box;
        m_view->addNote(tr("Asked you: %1").arg(title));
        box->open();
    });
}

toAssistantChat::~toAssistantChat()
{
    // without the signals: this is the end of the widget, not of a conversation to report
    disconnect(m_process, nullptr, this, nullptr);
    if (m_process->state() != QProcess::NotRunning)
    {
        m_process->closeWriteChannel(); // the protocol's way to end: its input closes
        if (!m_process->waitForFinished(1500))
        {
            m_process->kill();
            m_process->waitForFinished(1500);
        }
    }
}

void toAssistantChat::start(const toAssistantLaunch &launch, const QJsonArray &mcpServers)
{
    QProcessEnvironment environment;
    for (const QString &entry : launch.environment)
        environment.insert(entry.section('=', 0, 0), entry.section('=', 1));
    m_process->setProcessEnvironment(environment);
    m_process->setWorkingDirectory(launch.workingDirectory);
    m_view->addNote(tr("Starting %1 ...").arg(m_agentName));
    const QString folder = launch.workingDirectory;
    connect(m_process, &QProcess::started, this, [this, folder, mcpServers]()
    {
        m_acp->start(folder, mcpServers);
    });
    m_process->start(launch.program, launch.arguments);
}

void toAssistantChat::send()
{
    const QString text = m_input->toPlainText().trimmed();
    if (text.isEmpty() || !m_acp->ready() || m_acp->busy())
        return;
    m_input->clear();
    m_view->addUser(text);
    setBusy(true);
    // exactly what was typed
    m_acp->prompt(text);
}

void toAssistantChat::setBusy(bool busy)
{
    m_busy = busy;
    m_send->setText(busy ? tr("Stop") : tr("Send"));
    m_send->setToolTip(busy ? tr("Stop the turn that is running") : tr("Send (Enter)"));
    m_send->setEnabled(busy || m_acp->ready());
}

void toAssistantChat::setCodeFont(const QFont &font)
{
    m_view->setCodeFont(font);
    m_input->setFont(font);
    fitInput();
}

// The field is as high as its text, between one line and eight
void toAssistantChat::fitInput()
{
    const int line = QFontMetrics(m_input->font()).lineSpacing();
    const int lines = qBound(1, m_input->document()->blockCount(), 8);
    // a text that wraps needs more than its number of paragraphs: the layout knows
    const int wanted = qMax(lines * line, int(m_input->document()->size().height()) * line);
    m_input->setFixedHeight(qBound(line, wanted, 8 * line) + 10);
}

// The turn is over or stopped: questions still open are moot, and are
// answered by the conversation itself.
void toAssistantChat::clearPermission()
{
    for (const QPointer<QMessageBox> &box : std::as_const(m_questions))
        if (box)
        {
            disconnect(box, nullptr, this, nullptr);
            box->close();
        }
    m_questions.clear();
}

void toAssistantChat::showMode()
{
    const QList<toAssistantConversation::Mode> modes = m_acp->modes();
    m_mode->setVisible(!modes.isEmpty());
    m_mode->menu()->clear();
    QString current;
    for (const toAssistantConversation::Mode &each : modes)
    {
        QAction *action = m_mode->menu()->addAction(each.name);
        action->setToolTip(each.tip);
        action->setCheckable(true);
        action->setChecked(each.id == m_acp->mode());
        if (each.id == m_acp->mode())
            current = each.name;
        const QString id = each.id;
        connect(action, &QAction::triggered, this, [this, id]()
        {
            QSettings().setValue("Assistant/Mode/" + m_agentName, id);
            m_acp->setMode(id);
        });
    }
    m_mode->menu()->setToolTipsVisible(true);
    // a mode this list does not have (the agent's own business) is shown by its id
    m_mode->setText((current.isEmpty() ? m_acp->mode() : current) + QString::fromUtf8(" \xe2\x96\xbe"));
    m_mode->setToolTip(tr("The mode %1 works in: how much it asks before it acts. Shift+Tab goes to the next one.\n"
                          "On a connection marked production TOra asks about every change whatever the mode.").arg(m_agentName));
}

void toAssistantChat::nextMode()
{
    const QList<toAssistantConversation::Mode> modes = m_acp->modes();
    if (modes.isEmpty())
        return;
    int at = 0;
    for (int i = 0; i < modes.size(); ++i)
        if (modes.at(i).id == m_acp->mode())
            at = i;
    const QString id = modes.at((at + 1) % modes.size()).id;
    QSettings().setValue("Assistant/Mode/" + m_agentName, id);
    m_acp->setMode(id);
}

bool toAssistantChat::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_input && event->type() == QEvent::KeyPress)
    {
        QKeyEvent *key = static_cast<QKeyEvent*>(event);
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && !(key->modifiers() & Qt::ShiftModifier))
        {
            send();
            return true;
        }
        // Shift+Tab goes to the next mode, as in the agent's terminal
        if (key->key() == Qt::Key_Backtab && m_mode->isVisible())
        {
            nextMode();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}
