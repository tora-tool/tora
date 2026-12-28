// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantchat.h"
#include "assistant/toassistantquestion.h"

#include "assistant/toassistantconversation.h"
#include "assistant/toassistantmarkdown.h"
#include "core/toquestion.h"
#include "core/tolook.h"

#include <QtCore/QJsonObject>
#include <QtCore/QMap>

#include <memory>
#include <QtCore/QProcess>
#include <QtCore/QElapsedTimer>
#include <QtCore/QTimer>
#include <QtGui/QResizeEvent>
#include <QtWidgets/QStyle>
#include <QtGui/QAbstractTextDocumentLayout>
#include <QtGui/QDesktopServices>
#include <QtGui/QKeyEvent>
#include <QtGui/QTextDocument>
#include <QtCore/QSettings>
#include <QtWidgets/QMenu>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QApplication>
#include <QtCore/QLocale>
#include <QtGui/QTextCursor>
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
                // Links of the web open in the browser; "tora-ask:" ones are
                // examples of the greeting, to be put into the field
                m_browser->setOpenLinks(false);
                connect(m_browser, &QTextBrowser::anchorClicked, this, [this](const QUrl &url)
                {
                    if (url.scheme() == QLatin1String("tora-ask"))
                        emit suggestionChosen(url.path());
                    else
                        QDesktopServices::openUrl(url);
                });
                // no box around it: the conversation is the window
                m_browser->setFrameShape(QFrame::NoFrame);
                m_browser->document()->setDocumentMargin(14);
                m_browser->setFont(toAssistantChat::proseFont());
                m_timer.setSingleShot(true);
                m_timer.setInterval(80);
                connect(&m_timer, &QTimer::timeout, this, [this]() { render(); });

                // Follow the conversation only while scrolled to the bottom.
                // Wait for the scrollbar range change because layout determines
                // the final height.
                QScrollBar *bar = m_browser->verticalScrollBar();
                connect(bar, &QScrollBar::rangeChanged, this, [this, bar]()
                {
                    if (m_follow)
                        bar->setValue(bar->maximum());
                    showToEnd();
                });
                connect(bar, &QScrollBar::valueChanged, this, [this, bar](int value)
                {
                    if (!m_rendering)
                        m_follow = value >= bar->maximum() - 4;
                    showToEnd();
                });

                // An arrow over the lower right corner while the end is out of sight
                m_toEnd = new QToolButton(m_browser);
                m_toEnd->setText(QString::fromUtf8("\xe2\x86\x93"));
                m_toEnd->setToolTip(tr("Go to the end of the conversation, and follow it again"));
                m_toEnd->setCursor(Qt::PointingHandCursor);
                m_toEnd->setFixedSize(30, 30);
                m_toEnd->setStyleSheet("QToolButton { border: 1px solid palette(mid); border-radius: 15px; background-color: palette(window);"
                                       " font-size: 14pt; } QToolButton:hover { background-color: palette(midlight); }");
                m_toEnd->hide();
                connect(m_toEnd, &QToolButton::clicked, this, [this, bar]()
                {
                    m_follow = true;
                    bar->setValue(bar->maximum());
                    showToEnd();
                });
                m_browser->installEventFilter(this);
                applyLook();
            }

            void changeEvent(QEvent *event) override
            {
                toAssistantChatView::changeEvent(event);
                if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
                    QMetaObject::invokeMethod(this, &RichTextView::applyLook, Qt::QueuedConnection);
            }

            bool eventFilter(QObject *watched, QEvent *event) override
            {
                if (watched == m_browser && event->type() == QEvent::Resize)
                    showToEnd();
                return toAssistantChatView::eventFilter(watched, event);
            }

            void addUser(const QString &text) override
            {
                endAnswer();
                m_follow = true;   // what the user sends is seen, wherever they had scrolled to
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
            void setWelcome(const QString &html) override
            {
                m_welcome = html;
                changed();
            }
            void endAnswer() override
            {
                if (!m_entries.isEmpty() && m_entries.last().kind == Answer)
                    m_entries.last().closed = true;
            }
            QJsonArray entries() const override
            {
                static const char *const kinds[] = { "user", "answer", "thought", "tool", "note" };
                QJsonArray all;
                for (const Entry &entry : m_entries)
                {
                    QJsonObject each { { "kind", QLatin1String(kinds[entry.kind]) }, { "text", entry.text } };
                    if (!entry.status.isEmpty())
                        each.insert("status", entry.status);
                    all << each;
                }
                return all;
            }
            void setEntries(const QJsonArray &entries) override
            {
                static const QStringList kinds { "user", "answer", "thought", "tool", "note" };
                m_entries.clear();
                for (const QJsonValue &value : entries)
                {
                    const QJsonObject each = value.toObject();
                    const int kind = int(kinds.indexOf(each.value("kind").toString()));
                    if (kind < 0)
                        continue;
                    Entry entry { Kind(kind), QString(), each.value("text").toString(), each.value("status").toString() };
                    entry.closed = true;   // what comes now is new
                    // a tool that was running when the conversation was put away is not running now
                    if (entry.kind == Tool && entry.status == "in_progress")
                        entry.status.clear();
                    m_entries << entry;
                }
                if (!m_entries.isEmpty())
                    m_welcome.clear(); // a conversation shown again needs no greeting
                m_follow = true;
                changed();
            }

        private:
            enum Kind { User, Answer, Thought, Tool, Note };
            struct Entry
            {
                Kind kind;
                QString id, text, status;
                bool closed = false;
            };
            QPalette m_colors;

            void applyLook()
            {
                const bool flow = toLook::theme() == toLook::Theme::Flow;
                const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
                if (flow == m_flow && (!flow || m_dark == dark))
                    return;
                m_flow = flow;
                m_dark = dark;
                QPalette colors;
                if (flow)
                {
                    colors.setColor(QPalette::Base, QColor(dark ? "#0b1625" : "#f6f9fd"));
                    colors.setColor(QPalette::Text, QColor(dark ? "#edf3fc" : "#162d45"));
                    colors.setColor(QPalette::AlternateBase, QColor(dark ? "#172a40" : "#e2edf6"));
                    colors.setColor(QPalette::Link, QColor(dark ? "#58e6cc" : "#006d63"));
                }
                m_browser->setPalette(colors);
                // a palette set on a widget does not outlast a change of the application's
                // style sheet: the colors are also said in a sheet of the view's own
                m_colors = colors;
                const QString sheet = flow ? QStringLiteral("QTextBrowser { background: %1; color: %2; }")
                                             .arg(colors.color(QPalette::Base).name(), colors.color(QPalette::Text).name())
                                           : QString();
                if (m_browser->styleSheet() != sheet)
                    m_browser->setStyleSheet(sheet);
                // Code and links are styled when the HTML is parsed. Repaint
                // even when the conversation has no new messages.
                const QTextCursor cursor = m_browser->textCursor();
                const int anchor = cursor.anchor(), position = cursor.position();
                const bool restore = cursor.hasSelection() && !m_timer.isActive();
                m_shown.clear();
                render();
                if (restore && qMax(anchor, position) < m_browser->document()->characterCount())
                {
                    const int scroll = m_browser->verticalScrollBar()->value();
                    QTextCursor selection(m_browser->document());
                    selection.setPosition(anchor);
                    selection.setPosition(position, QTextCursor::KeepAnchor);
                    m_browser->setTextCursor(selection);
                    m_browser->verticalScrollBar()->setValue(scroll);
                }
            }

            void changed()
            {
                if (!m_timer.isActive())
                    m_timer.start();
            }

            void render()
            {
                QScrollBar *bar = m_browser->verticalScrollBar();
                const int was = bar->value();
                // setting the text moves the bar; that is not the user scrolling
                m_rendering = true;
                const QPalette colors = m_flow ? m_colors : palette();
                // less than the text, but to be read: two parts text, one part ground
                const QColor text = colors.color(QPalette::Text), ground = colors.color(QPalette::Base);
                const QString dim = QColor((2 * text.red() + ground.red()) / 3, (2 * text.green() + ground.green()) / 3,
                                           (2 * text.blue() + ground.blue()) / 3).name();
                const QString band = colors.color(QPalette::AlternateBase).name();
                // Use the editor font for code, subdued styling for tool
                // activity and a tinted background for user messages.
                const QString family = m_codeFont.family().isEmpty() ? QString("monospace") : m_codeFont.family();
                const QFont prose = toAssistantChat::proseFont();
                const qreal size = prose.pointSizeF();
                const QColor highlight = colors.color(QPalette::Highlight);
                const QString mine = m_flow ? QString(m_dark ? "#1c2e44" : "#dceaf6")
                                            : QColor((highlight.red() + 5 * ground.red()) / 6, (highlight.green() + 5 * ground.green()) / 6,
                                            (highlight.blue() + 5 * ground.blue()) / 6).name();
                // notes, tool lines and thinking: dimmed, at the size of the rest
                const QString smallSize = QString::number(size, 'f', 1), code = QString::number(size * 0.93, 'f', 1);
                m_browser->document()->setDefaultStyleSheet(
                    QString("p, li { line-height: 138%; }"
                            " p { margin-top: 0px; margin-bottom: 9px; }"
                            " h1 { font-size: %5pt; font-weight: 600; margin-top: 14px; margin-bottom: 6px; }"
                            " h2 { font-size: %6pt; font-weight: 600; margin-top: 12px; margin-bottom: 6px; }"
                            " h3, h4 { font-size: %7pt; font-weight: 600; margin-top: 10px; margin-bottom: 4px; }"
                            " pre { background-color: %1; margin: 8px 0px; font-family: '%2'; font-size: %3pt; line-height: 100%; }"
                            " td p, th p, li p { margin-top: 0px; margin-bottom: 0px; }"
                            " code { background-color: %1; font-family: '%2'; font-size: %3pt; }"
                            " th { background-color: %1; font-weight: 600; }"
                            " a { color: %4; text-decoration: none; }")
                    .arg(band, family, code, colors.color(QPalette::Link).name())
                    .arg(QString::number(size * 1.35, 'f', 1), QString::number(size * 1.2, 'f', 1), QString::number(size * 1.08, 'f', 1))
                    + (m_flow ? QStringLiteral(" p.greeting { font-size: 120%; margin-bottom: 12px; } li { margin-bottom: 5px; }") : QString()));
                QString html = m_welcome;
                for (const Entry &entry : std::as_const(m_entries))
                {
                    switch (entry.kind)
                    {
                        case User:
                            html += QString("<table width=\"100%\" cellpadding=\"9\" cellspacing=\"0\" style=\"margin-top:10px; margin-bottom:10px;\">"
                                            "<tr><td bgcolor=\"%1\">%2</td></tr></table>")
                                    .arg(mine, entry.text.toHtmlEscaped().replace('\n', "<br>"));
                            break;
                        case Answer:
                            html += toAssistantMarkdown::toHtml(entry.text);
                            break;
                        case Thought:
                            // the agent's summary of its thinking, not what it said: named, so it is not read as the answer
                            // nearer the text's own color than the tool lines: it may hold a request to the user
                            html += QString("<p style=\"color:%1; font-size:%3pt\">%4 <i>%2</i></p>")
                                    .arg(QColor((5 * text.red() + ground.red()) / 6, (5 * text.green() + ground.green()) / 6,
                                                (5 * text.blue() + ground.blue()) / 6).name(), entry.text.toHtmlEscaped().replace('\n', "<br>"), smallSize, tr("Thinking:").toHtmlEscaped());
                            break;
                        case Tool:
                            html += QString("<p style=\"color:%1; font-size:%4pt; margin-bottom:4px\">&#9881; %2%3</p>")
                                    .arg(dim, entry.text.toHtmlEscaped(),
                                         entry.status.isEmpty() || entry.status == "completed" ? QString() : " - " + entry.status.toHtmlEscaped(), smallSize);
                            break;
                        case Note:
                            html += QString("<p style=\"color:%1; font-size:%3pt\">%2</p>").arg(dim, entry.text.toHtmlEscaped(), smallSize);
                            break;
                    }
                }
                // An agent repeats the state of a tool many times: what is
                // shown already is not set again.
                if (html == m_shown)
                {
                    m_rendering = false;
                    return;
                }
                m_shown = html;
                // Suppress painting until layout and scroll restoration finish
                // to avoid flashing the start of the conversation on every
                // streamed update.
                QElapsedTimer taken;
                taken.start();
                m_browser->setUpdatesEnabled(false);
                m_browser->setHtml(html);
                m_browser->document()->documentLayout()->documentSize();   // lays all of it out now
                bar->setValue(m_follow ? bar->maximum() : was);
                m_browser->setUpdatesEnabled(true);
                m_rendering = false;
                showToEnd();
                // a long conversation takes long to lay out: it is not drawn
                // again sooner than four times that, so the window stays usable
                m_timer.setInterval(int(qBound(qint64(80), taken.elapsed() * 4, qint64(1500))));
            }

            void showToEnd()
            {
                QScrollBar *bar = m_browser->verticalScrollBar();
                m_toEnd->setVisible(!m_follow && bar->maximum() > 0);
                const QSize room = m_browser->viewport()->size();
                m_toEnd->move(room.width() - m_toEnd->width() - 14, room.height() - m_toEnd->height() - 12);
                m_toEnd->raise();
            }

            QTextBrowser *m_browser;
            QToolButton *m_toEnd = nullptr;
            bool m_follow = true, m_rendering = false;
            bool m_flow = false, m_dark = false;
            QFont m_codeFont;
            QList<Entry> m_entries;
            QString m_welcome;
            QString m_shown;   // the text last given to the browser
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
    , m_composer(new QFrame(this))
    , m_input(new QPlainTextEdit(m_composer))
    , m_send(new QToolButton(m_composer))
    , m_process(new QProcess(this))
    , m_acp(conversation)
{
    m_acp->setParent(this);
    // An example of the greeting goes into the field, in place of the one put
    // there before; what the user typed stays
    connect(m_view, &toAssistantChatView::suggestionChosen, this, [this](const QString &text)
    {
        if (!m_suggested.isEmpty() && m_input->toPlainText() == m_suggested)
            m_input->clear();
        compose(text);
        m_suggested = m_input->toPlainText();
    });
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
    m_composer->setObjectName(QStringLiteral("assistantComposer"));
    QHBoxLayout *bottom = new QHBoxLayout(m_composer);
    bottom->setContentsMargins(8, 6, 6, 4);
    bottom->setSpacing(4);
    // Two lines of hint in the empty field read as a message that had not been cleared: the keys are in the tooltip
    m_input->setPlaceholderText(tr("Ask %1").arg(agentName));
    m_input->setToolTip(tr("Enter sends, Shift+Enter starts a new line. While the agent works, Enter queues your message."));
    m_input->setFrameShape(QFrame::NoFrame);
    m_input->setTabChangesFocus(true);
    m_input->installEventFilter(this);
    connect(m_input, &QPlainTextEdit::textChanged, this, &toAssistantChat::fitInput);
    bottom->addWidget(m_input, 1);
    QHBoxLayout *actions = new QHBoxLayout;
    actions->setSpacing(4);
    m_mode = new QToolButton(m_composer);
    m_mode->setAutoRaise(true);
    m_mode->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_mode->setPopupMode(QToolButton::InstantPopup);
    m_mode->setMenu(new QMenu(m_mode));
    // the arrow is in the text; the style's own would be a second one
    m_mode->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    m_mode->hide();
    actions->addWidget(m_mode, 0, Qt::AlignBottom);
    m_model = new QToolButton(m_composer);
    m_model->setObjectName("assistantModel");
    m_model->setAutoRaise(true);
    m_model->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_model->setPopupMode(QToolButton::InstantPopup);
    m_model->setMenu(new QMenu(m_model));
    m_model->setStyleSheet("QToolButton::menu-indicator { image: none; }");
    m_model->hide();
    actions->addWidget(m_model, 0, Qt::AlignBottom);
    actions->addStretch();
    m_send->setAutoRaise(true);
    m_send->setToolButtonStyle(Qt::ToolButtonTextOnly);
    actions->addWidget(m_send, 0, Qt::AlignBottom);
    QToolButton *terminal = new QToolButton(m_composer);
    terminal->setText(">_");
    terminal->setAutoRaise(true);
    terminal->setToolTip(tr("The terminal, in a tab beside this: for what only the agent's own terminal can do"));
    connect(terminal, &QToolButton::clicked, this, &toAssistantChat::terminalWanted);
    actions->addWidget(terminal, 0, Qt::AlignBottom);
    bottom->addLayout(actions);
    layout->addWidget(m_composer);
    applyLook();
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
        emit stopped();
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
        if (!m_queued.isEmpty())
        {
            // not lost: back into the field
            m_input->setPlainText(m_queued.join("\n\n"));
            m_queued.clear();
        }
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
    connect(m_acp, &toAssistantConversation::modelChanged, this, [this]()
    {
        // the model chosen the last time with this agent, once, if it still has it
        const QString last = QSettings().value("Assistant/Model/" + m_agentName).toString();
        if (!m_modelRestored && !m_acp->models().isEmpty())
        {
            m_modelRestored = true;
            if (!last.isEmpty() && last != m_acp->model())
                for (const toAssistantConversation::Model &each : m_acp->models())
                    if (each.id == last)
                        m_acp->setModel(last);
        }
        showModel();
    });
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
        store();
        if (!m_queued.isEmpty())
            QTimer::singleShot(0, this, [this]()
            {
                if (m_queued.isEmpty() || !m_acp->ready() || m_acp->busy())
                    return;
                const QString text = m_queued.join("\n\n");
                m_queued.clear();
                // each stands in the chat already, where it was typed
                setBusy(true);
                m_acp->prompt(text);
            });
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
        box->setProperty("assistantGate", true);   // the user's to answer, never the agent's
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
        toQuestion::unbidden(box);
        box->open();
    });
    // The agent asks the user questions with choices: a dialog of them, and
    // the user's answers go back. Not answered is said as that.
    connect(m_acp, &toAssistantConversation::questionsAsked, this, [this](const QJsonValue &request, const QJsonArray &questions)
    {
        toAssistantQuestionDialog *dialog = new toAssistantQuestionDialog(m_agentName, questions, window());
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        connect(dialog, &QDialog::finished, this, [this, dialog, request]()
        {
            const QJsonObject answers = dialog->answers();
            m_acp->answerQuestions(request, answers);
            QStringList said;
            for (auto i = answers.begin(); i != answers.end(); ++i)
                said << i.value().toString();
            m_view->addNote(answers.isEmpty() ? tr("You did not answer.") : tr("You answered: %1").arg(said.join("; ")));
        });
        m_questions << dialog;
        QStringList asked;
        for (const QJsonValue &question : questions)
            asked << question.toObject().value("question").toString();
        m_view->addNote(tr("Asked you: %1").arg(asked.join(" ")));
        toQuestion::unbidden(dialog);
        dialog->open();
    });
}

toAssistantChat::~toAssistantChat()
{
    store();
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
    if (text.isEmpty() || !m_acp->ready())
        return;
    if (m_acp->busy())
    {
        // a turn is running: kept, and sent when it ends
        m_queued << text;
        m_input->clear();
        // shown as what the user said, where it was said
        m_view->addUser(text);
        m_view->addNote(tr("Queued: sent when this turn ends."));
        return;
    }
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
    if (m_flow)
        styleSend();
}

void toAssistantChat::note(const QString &text)
{
    m_view->addNote(text);
}

void toAssistantChat::keep(const QString &agentId, const QString &projectFolder)
{
    m_kept.agent = agentId;
    m_kept.folder = projectFolder;
}

void toAssistantChat::restore(const QString &file)
{
    const toAssistantChatStore::Chat was = toAssistantChatStore::load(file);
    if (was.session.isEmpty())
        return;
    // the same file goes on: the agent takes the session up under its id
    m_kept.file = was.file;
    m_kept.session = was.session;
    m_kept.title = was.title;
    m_kept.started = was.started;
    // the notes at the end are those of earlier starts with nothing said after them: one set is enough
    QJsonArray entries = was.entries;
    while (!entries.isEmpty() && entries.last().toObject().value("kind").toString() == QLatin1String("note"))
        entries.removeLast();
    m_view->setEntries(entries);
    m_view->addNote(tr("The conversation of %1 goes on here.").arg(QLocale().toString(was.changed, QLocale::ShortFormat)));
}

QString toAssistantChat::keepNow()
{
    store();
    return m_kept.file;
}

void toAssistantChat::welcome(const QString &connection, int type, bool typeKnown)
{
    // The examples: what to ask first, then the work the assistant is made
    // for; on production, where TOra shows every change, ones that change
    // nothing
    QStringList examples { tr("What can you do in TOra?"),
                           tr("Which tables in my schema have no primary key?"),
                           tr("Explain the plan of the statement in my editor and suggest improvements.") };
    if (type == 2)
        examples << tr("Which sessions are blocking others right now, and on what?")
                 << tr("List the invalid objects in my schema and say why each is invalid.");
    else
        examples << tr("List the invalid objects in my schema, then fix and recompile them.")
                 << tr("Write a package with insert, update and delete procedures for the table I name, compile it and fix any errors.");

    const QString rules = !typeKnown ? tr("You have not said what this connection is, so TOra treats it as production and shows you every change before it runs. "
                                          "The badge at the top sets it.")
                          : type == 0 ? tr("This is a development connection: TOra asks you first only before something that could lose data or code for good.")
                          : type == 1 ? tr("This is a test connection: TOra asks you once for each object before it is compiled, and before something that could lose data or code for good.")
                          : tr("This is a production connection: TOra shows you every change before it runs.");
    QString html = QString("<p class=\"greeting\"><b>%1</b></p>").arg(tr("%1 in TOra").arg(m_agentName).toHtmlEscaped());
    if (connection.isEmpty())
        html += QString("<p>%1</p>").arg(tr("No connection is open. Open one, and %1 can look at your schema, run queries and work on your code.")
                                         .arg(m_agentName).toHtmlEscaped());
    else
        html += QString("<p>%1</p><p>%2</p>")
                .arg(tr("%1 works on %2 with TOra's tools. It can look up tables, columns and code in your schema, "
                        "run queries that change nothing, read execution plans, and write PL/SQL into the editor, "
                        "compile it, read the errors and fix them until it compiles.")
                     .arg(m_agentName, connection).toHtmlEscaped(),
                     (rules + ' ' + tr("Nothing is ever committed for you: you commit or roll back.")).toHtmlEscaped());
    html += QString("<p>%1</p><ul>").arg(tr("For example (click one to put it in the box below):").toHtmlEscaped());
    for (const QString &example : std::as_const(examples))
        html += QString("<li><a href=\"tora-ask:%1\">%2</a></li>")
                .arg(QString::fromLatin1(QUrl::toPercentEncoding(example)), example.toHtmlEscaped());
    html += QStringLiteral("</ul>");
    m_view->setWelcome(html);
}

void toAssistantChat::compose(const QString &text)
{
    const QString there = m_input->toPlainText();
    m_input->setPlainText(there.trimmed().isEmpty() ? text : there + "\n\n" + text);
    QTextCursor end = m_input->textCursor();
    end.movePosition(QTextCursor::End);
    m_input->setTextCursor(end);
    m_input->setFocus();
    fitInput();
}

// After every turn, and when the window goes: what shows is what is kept.
void toAssistantChat::store()
{
    if (m_kept.agent.isEmpty())
        return;
    if (m_kept.session.isEmpty())
        m_kept.session = m_acp->sessionId();
    m_kept.entries = m_view->entries();
    // a conversation in which nothing was asked is not one to come back to
    if (toAssistantChatStore::titleOf(m_kept.entries).isEmpty())
        return;
    toAssistantChatStore::save(m_kept);
}

void toAssistantChat::setCodeFont(const QFont &font)
{
    // code in the answers is in the editor's face; what the user types is prose
    m_view->setCodeFont(font);
    m_input->setFont(proseFont());
    fitInput();
}

namespace
{
    int proseFace = 0, prosePoints = 0;
    QFont proseEditor;
}

void toAssistantChat::setProse(int face, int points, const QFont &editor)
{
    proseFace = face;
    prosePoints = points;
    proseEditor = editor;
}

// The face of the conversation. Automatic: a text face made for screens
// where the system has one, half a point larger than the labels of the
// program; else the program's own or the editor's, as the user chose.
QFont toAssistantChat::proseFont()
{
    QFont chosen = QApplication::font();
    qreal size = chosen.pointSizeF() + prosePoints;
    if (proseFace == 2 && !proseEditor.family().isEmpty())
        chosen.setFamily(proseEditor.family());
    else if (proseFace == 0)
    {
        static const QStringList have = QFontDatabase::families();
        for (const char *family : { "Inter", "Inter Variable", "Adwaita Sans", "Segoe UI Variable Text", "Segoe UI", "SF Pro Text" })
            if (have.contains(QLatin1String(family)))
            {
                chosen.setFamily(QLatin1String(family));
                break;
            }
        size += 0.5;
    }
    chosen.setPointSizeF(qMax(6.0, size));
    return chosen;
}

void toAssistantChat::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        QMetaObject::invokeMethod(this, &toAssistantChat::applyLook, Qt::QueuedConnection);
}

void toAssistantChat::applyLook()
{
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    m_flow = flow;
    // Keeping the same editor preserves the draft, cursor and undo stack.
    // With the actions below it the entire dock width is available to type.
    auto *bottom = static_cast<QBoxLayout*>(m_composer->layout());
    bottom->setDirection(QBoxLayout::TopToBottom);
    bottom->setContentsMargins(QMargins(10, 8, 10, 8));
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    const QString sheet = flow ? QStringLiteral(
        "QFrame#assistantComposer { background: %1; border: 1px solid %2; border-radius: 9px; margin: 2px 8px 8px; }"
        "QPlainTextEdit { background: %1; color: %3; border: none; border-bottom: 1px solid %2; }"
        "QPlainTextEdit:focus { border-bottom-color: %4; }"
        "QToolButton { color: %3; border: 1px solid transparent; border-radius: 5px; padding: 4px 7px; }"
        "QToolButton:hover, QToolButton:focus { border-color: %4; }"
        "QToolButton:pressed { background: %2; }")
        .arg(dark ? "#132337" : "#f6f9fd", dark ? "#425870" : "#a6bacf",
             dark ? "#edf3fc" : "#162d45", dark ? "#58e6cc" : "#007468")
        // the same frame under the other looks, in the window's own colors
        : QStringLiteral(
        "QFrame#assistantComposer { background: palette(base); border: 1px solid palette(mid); border-radius: 9px; margin: 2px 8px 8px; }"
        "QFrame#assistantComposer[typing=\"true\"] { border-color: palette(highlight); }"
        "QPlainTextEdit { background: palette(base); border: none; }");
    if (m_composer->styleSheet() != sheet)
        m_composer->setStyleSheet(sheet);
    styleSend();
    fitInput();
}

void toAssistantChat::styleSend()
{
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    const QString sheet = m_flow ? QStringLiteral(
        "QToolButton { padding: 5px 13px; border: 2px solid transparent; border-radius: 8px; font-weight: bold; }"
        "QToolButton:enabled { color: %1; background: %2; }"
        "QToolButton:enabled:focus, QToolButton:enabled:hover { border-color: %1; }"
        "QToolButton:pressed { background: %3; }"
        "QToolButton:disabled { color: %4; background: %5; }")
        .arg(dark ? "#081422" : "#ffffff",
             m_busy ? (dark ? "#ffbf4a" : "#985000") : (dark ? "#58e6cc" : "#007468"),
             m_busy ? (dark ? "#eea73c" : "#703c00") : (dark ? "#36c7ae" : "#00594f"),
             dark ? "#afbed0" : "#526477", dark ? "#284059" : "#dce6ee") : QString();
    if (m_send->styleSheet() != sheet)
        m_send->setStyleSheet(sheet);
}

// The field is as high as its text, up to eight lines
void toAssistantChat::fitInput()
{
    const int line = QFontMetrics(m_input->font()).lineSpacing();
    const int lines = qBound(1, m_input->document()->blockCount(), 8);
    // a text that wraps needs more than its number of paragraphs: the layout knows
    int wanted = qMax(lines * line, int(m_input->document()->size().height()) * line);
    // empty, the box shows its hint whole: wrapped to the box's width, up to three lines
    if (m_input->document()->isEmpty() && !m_input->placeholderText().isEmpty())
    {
        const int width = m_input->viewport()->width() - 2 * int(m_input->document()->documentMargin());
        const QRect hint = QFontMetrics(m_input->font()).boundingRect(QRect(0, 0, qMax(width, 40), 100 * line),
                                                                      Qt::TextWordWrap, m_input->placeholderText());
        wanted = qMax(wanted, qMin(hint.height(), 3 * line));
    }
    m_input->setFixedHeight(qBound(2 * line, wanted, 8 * line) + 10);
}

// The turn is over or stopped: questions still open are moot, and are
// answered by the conversation itself.
void toAssistantChat::clearPermission()
{
    for (const QPointer<QDialog> &box : std::as_const(m_questions))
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

void toAssistantChat::showModel()
{
    const QList<toAssistantConversation::Model> models = m_acp->models();
    m_model->setVisible(!models.isEmpty());
    m_model->menu()->clear();
    QMenu *older = nullptr;
    QString current;
    for (const toAssistantConversation::Model &each : models)
    {
        if (each.more && !older)
            older = m_model->menu()->addMenu(tr("&More"));
        QMenu *menu = each.more ? older : m_model->menu();
        // the agent's default says in its description which model it is: "Opus 5.5 · For ..."
        QString name = each.name;
        const QString stands = each.tip.section(QString::fromUtf8(" \xc2\xb7 "), 0, 0).trimmed();
        if (each.id == QLatin1String("default") && each.tip.contains(QString::fromUtf8(" \xc2\xb7 ")) && !stands.isEmpty())
            name = tr("Default (%1)").arg(stands);
        QAction *action = menu->addAction(name);
        action->setToolTip(each.tip);
        action->setCheckable(true);
        action->setChecked(each.id == m_acp->model());
        // the closed button names the model itself, to leave room for Send
        if (each.id == m_acp->model())
            current = each.id != QLatin1String("default") ? each.name : !stands.isEmpty() && name != each.name ? stands : tr("Default model");
        const QString id = each.id;
        connect(action, &QAction::triggered, this, [this, id]()
        {
            QSettings().setValue("Assistant/Model/" + m_agentName, id);
            m_acp->setModel(id);
        });
        menu->setToolTipsVisible(true);
    }
    m_model->setText((current.isEmpty() ? m_acp->model() : current) + QString::fromUtf8(" \xe2\x96\xbe"));
    m_model->setToolTip(tr("The model %1 answers with, from its own list for your login. A change holds from your next message on.").arg(m_agentName));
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
    if (watched == m_input && event->type() == QEvent::Resize
        && static_cast<QResizeEvent*>(event)->oldSize().width() != static_cast<QResizeEvent*>(event)->size().width())
        QTimer::singleShot(0, this, &toAssistantChat::fitInput);
    // the frame shows that the keyboard is in the field
    if (watched == m_input && (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut))
    {
        m_composer->setProperty("typing", event->type() == QEvent::FocusIn);
        m_composer->style()->unpolish(m_composer);
        m_composer->style()->polish(m_composer);
    }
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
