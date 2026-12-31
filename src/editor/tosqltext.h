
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#pragma once

#include "widgets/toscintilla.h"
#include "widgets/topushbutton.h"
#include "core/tocache.h"
#include "core/tosingleton.h"
#include "core/tosyntaxanalyzer.h"

#include "parsing/tsqlparse.h"

#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtCore/QStringList>
#include <QtGui/QKeyEvent>
#include <QWidget>

#include <QtCore/QMutex>

#include "parsing/toscriptsplit.h"

#include <atomic>
#include <functional>
#include <tuple>

class QListWidgetItem;
class QsciAbstractAPIs;
class QAction;

class toComplPopup;
class toSqlTextWorker;

/**
 * A editor which supports syntax highlighting.
 * The rest of the API comes unchanged from toScintilla
 * which is now derived from QScintilla.
 */
class toSqlText : public toScintilla
{
        Q_OBJECT;
        typedef toScintilla super;
    public:
        friend class toComplPopup;
			
        enum HighlighterTypeEnum
        {
            None   = 10,
            Oracle = 20,
#if defined(TORA_EXPERIMENTAL)
            MySQL  = 30,
            PostgreSQL = 40,
#endif
            QsciSql  = 50
        };
        Q_ENUM(HighlighterTypeEnum)

        // Styles of the margin that numbers the lines of each statement, alternating
        // from one statement to the next. Above the styles a lexer uses (0-127).
        enum Style
        {
            OneLine = 150,
            OneLineAlt = 151
        };

        // Word in SQL text a string literal, start position, end position
        class Word : public std::tuple<QString, int, int>
        {
        	typedef std::tuple<QString, int, int> super;
        public:
        	Word(QString text, int start, int end)
            : super(std::make_tuple(text, start, end))
        	{}
        	Word(super const& other)
        	: super(other)
        	{}

        	Word()
        	: super(std::make_tuple(QString(), 0, 0))
        	{}

        	QString const& text() const { return std::get<0>(*this); };
        	QString & text() { return std::get<0>(*this); };
        	int start() const { return std::get<1>(*this); };
        	int end() const { return std::get<2>(*this); };
        };

        static QColor lightCyan;
        static QColor lightMagenta;


        /** Create a new editor.
         * @param parent Parent of widget.
         * @param name Name of widget.
         */
        toSqlText(QWidget *parent, const char *name = NULL);

        /**
         * Cleaning up done here
         */
        virtual ~toSqlText();

        virtual void setHighlighter(toSqlText::HighlighterTypeEnum);
        void setPostgreSqlHighlighting(bool enabled);
        /** The highlighter in use */
        HighlighterTypeEnum highlighter() const
        {
            return highlighterType;
        }

        /** Apply the colors, font, line spacing and brace matching of the editor theme and options */
        void applyTheme();

        /** Show or hide the margin that numbers the lines of each statement from 1,
         *  as Oracle counts them in its error messages. Off by default; the SQL
         *  Editor shows it when the option Editor::StatementLineNumbersBool is set. */
        void setStatementLineNumbers(bool show);

        /** What the margin at x (in the viewport) shows, said in its tooltip; empty outside the two number margins */
        QString marginToolTip(int x) const;
        HighlighterTypeEnum getHighlighter(void);

        /**
         * Overriden to set font for lexer as well.
         * @param font the font to set
         */
        void setFont (const QFont & font);

        /** Get the tablename currently under the cursor
         * @param table Filled with tablename
         * @param mark select table name
         */
        void tableAtCursor(toCache::ObjectRef &table);

        /** @param link Oracle: filled with the database link written behind
         *  the name ("@link"), whatever stands between the two */
        void tableAtCursor(Word &schema, Word &table, QString *link = nullptr);

        /** What finds the statement at the cursor and reads it: the same
         * whichever highlighter colors the text */
        toSyntaxAnalyzer* analyzer();
        /** The toScriptSplit::Dialect the statements are cut as */
        int statementDialect() const;

        /** The statement at the cursor, from the statements that were
         * found for the text as it stands. They are found on a thread of
         * their own a moment after the text changes: until then the answer
         * is none and pending, and nothing is cut here. */
        toSyntaxAnalyzer::statement currentStatement() const;

        /** Whether the statements of the text as it stands, read as the
         * tab's session reads it now, are known */
        bool statementsKnown() const;
        /** Mark the lines of the statement Run would take at the caret
         * (in the Flow look): only from the published statements, never
         * with a selection, and not where it shares a line with another */
        void setShowsRunTarget(bool shows);
        /** The lines marked now: from, to, or -1, -1 */
        QPair<int, int> runTargetLines() const;
        /** The statements, when known: as the cutter of scripts gives them */
        const QList<toScriptSplit::Statement> &statements() const { return m_cut; }

        /** Calls then when the statements are known: at once, or when the
         * thread has found them. Dropped when the text, the cursor, the
         * selection or how the session reads text has changed by then, and
         * by dropWaiting(). One waits at a time: while one does, another is
         * not taken (false). */
        bool whenStatementsKnown(std::function<void()> then);
        /** Whether one waited */
        bool dropWaiting();
        bool waitsForStatements() const { return bool(m_waiting); }
        /** How many answers of the thread that finds the statements were taken: for the tests */
        int statementAnswers() const { return m_answers; }

        /** currentStatement(), waited for up to that long with the user's
         * keys and clicks held back: for the assistant and the tests */
        toSyntaxAnalyzer::statement currentStatementWaited(int milliseconds = 5000);
    private slots:
        void indentCurrentSql();
        void indentAtCursor();
        void setHighlighter(int);
        void highlightSqlIndicators();
        void process();
    public:
        /** How the session of the tab this editor stands in reads text
         * (toScriptSplit::TextMode): asked of the first parent that knows
         * (the SQL Editor), else as the connection opens a session. */
        int tabTextModes() const;
        void processed(int serial, QList<int> ranges);
    signals:
        /** An action has begun to wait for the statements, or waits no more */
        void waitingForStatements(bool waiting);
        /** The statements of the text as it is now are known */
        void statementsFound();
    private:
        /** What the cut of the text depends on besides the text */
        struct CutKey
        {
            int dialect = -1, textModes = 0;
            bool blankEnds = false;
            bool operator==(const CutKey &other) const = default;
        };
        CutKey cutKey() const;
        void requestCut();
        void drawStatementNumbers(const QList<int> &ranges);
    public:

#ifdef QT_DEBUG
        // This function should diagnose focus "stealing"
        void reportFocus();
#endif

    signals:
        /** dialect: -1 for the analyzer's statements, else a toScriptSplit::Dialect */
        void parsingRequested(QString text, toSyntaxAnalyzer *analyzer, int serial, int dialect, int textModes, bool blankEnds);

    protected:
        /*! \brief Override QScintilla event handler to display code completion popup */
        void keyPressEvent(QKeyEvent * e) override;

        void focusInEvent(QFocusEvent *e) override;
        void focusOutEvent(QFocusEvent *e) override;
        /** At its first show the editor is in its tool window: the highlighter of the preference is applied */
        void showEvent(QShowEvent *e) override;
        /** Tooltips on the margins: which line numbers each one gives */
        bool viewportEvent(QEvent *e) override;

        //void contextMenuEvent(QContextMenuEvent *) override;

        void populateContextMenu(QMenu *) override;

        virtual void scheduleParsing();
        virtual void unScheduleParsing();
#ifdef TORA_EXPERIMENTAL
        bool showToolTip(ToolTipData const& t) override;
#endif
    private:
        HighlighterTypeEnum highlighterType;
        bool m_postgreSqlHighlighting = false;
        /** What the "Syntax highlighting" preference means for this
         * editor: its Native choice is the Oracle lexer, the only native
         * one, and only in a window of an Oracle connection
         */
        HighlighterTypeEnum preferredHighlighter() const;
        bool m_highlighterSet = false;  // chosen once: by the preference at the first show, or by the user

        toSyntaxAnalyzer *m_analyzerNL, *m_analyzerOracle, *m_analyzerMySQL, *m_analyzerPostgreSQL, *m_currentAnalyzer;
        QMap<int,QString> styleNames;
        QFont mono; // line numbers font

        // toSqlTextWorker related variables
        QTimer *m_parserTimer;
        QThread *m_parserThread;
        toSqlTextWorker *m_worker;
        bool m_statementNumbers = false;
        // the bar beside the statement Run takes (Flow, the SQL Editor)
        bool m_runTarget = false;
        int m_targetMarker = -1;
        // the two ends of the bracket, and what the three were drawn for
        int m_targetTop = -1, m_targetBottom = -1, m_targetHeight = 0;
        QColor m_targetColor;
        /** The statement Run takes is marked here, and the numbers of the statements' own lines are not shown */
        bool bracketed() const;
        void markRunTarget();
        int m_parseSerial = 0; // of the last request; older answers are dropped
        // the text's revision: counted up at every change
        int m_revision = 0;
        // the request under way, and what the last answer taken was for
        int m_askedRevision = -1, m_cutRevision = -1;
        CutKey m_askedKey, m_cutKey;
        QList<toScriptSplit::Statement> m_cut;
        // an action that waits for the statements
        std::function<void()> m_waiting;
        int m_waitingAct = 0;   // the user's own key or click that asked for it
        int m_waitingRevision = -1;
        CutKey m_waitingKey;
        int m_answers = 0;
        long m_waitingCursor = 0, m_waitingAnchor = 0;
        int m_statementMarginDigits = 0;
    protected:
        bool m_haveFocus; // this flag handles situation when bg thread response is received after focus was lost

    private:
        QAction *m_wrap, *m_indent;
};

Q_DECLARE_METATYPE(toSqlText::HighlighterTypeEnum)

/* Utility class for @ref toCustomLexer
 * Instance of this class "lives" within background thread
 * and dispatches signals from/to the main thread
 *
 * NOTE: this class could by nested, but QT does not support it
 */
class toSqlTextWorker: public QObject
{
        Q_OBJECT;
        friend class toSqlText;
    signals:
        void finished();
        /** The statements of the text of request serial, as pairs of their first and last line */
        void processed(int serial, QList<int> ranges);
        void error(QString err);

    public:
        toSqlTextWorker(QObject *parent = 0);
        ~toSqlTextWorker();

        /** The statements of request serial; empty for another */
        QList<toScriptSplit::Statement> statements(int serial);
        /** From the window's thread: no request before this one is wanted any more */
        void want(int serial);

    public slots:
        void process(QString text, toSyntaxAnalyzer *analyzer, int serial, int dialect, int textModes, bool blankEnds);

    private:
        QMutex m_lock;
        QList<toScriptSplit::Statement> m_statements;
        int m_serial = -1;
        std::atomic<int> m_wanted { 0 };
        std::atomic<bool> m_giveUp { false };
};

/**
 * Subclass toToggleButton and iterate over values of HighlighterTypeEnum
 */
class toHighlighterTypeButton : public toToggleButton
{
        Q_OBJECT;
    public:
        toHighlighterTypeButton(QWidget *parent, const char *name = 0);
        toHighlighterTypeButton();
    protected:
        void changeEvent(QEvent *e) override;
    private:
        void named();
};

// this one will be usually parented by QStatusBar
typedef toSingleton<toHighlighterTypeButton, toSingletonNoDestroy> toHighlighterTypeButtonSingle;
