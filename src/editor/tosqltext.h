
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

        void tableAtCursor(Word &schema, Word &table);

        toSyntaxAnalyzer* analyzer();

        toSyntaxAnalyzer::statement currentStatement() const;
#if 0
        void indentPriv(SQLParser::Token const*, QList<SQLParser::Token const*>&);
#endif
    private slots:
        void indentCurrentSql();
        void setHighlighter(int);
        void highlightBindVariables();
        void process();
    public:
        /** How the session of the tab this editor stands in reads text
         * (toScriptSplit::TextMode): asked of the first parent that knows
         * (the SQL Editor), else as the connection opens a session. */
        int tabTextModes() const;
        void processed(int serial, QList<int> ranges);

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
        int m_parseSerial = 0; // of the last request; older answers are dropped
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

    public slots:
        void process(QString text, toSyntaxAnalyzer *analyzer, int serial, int dialect, int textModes, bool blankEnds);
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
};

// this one will be usually parented by QStatusBar
typedef toSingleton<toHighlighterTypeButton, toSingletonNoDestroy> toHighlighterTypeButtonSingle;
