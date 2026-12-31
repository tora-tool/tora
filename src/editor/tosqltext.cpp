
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

#include "core/toquestion.h"
#include "core/toglobalevent.h"
#include "editor/tosqltext.h"
#include "core/tolook.h"
#include "core/toeditortheme.h"
#include "core/toicons.h"
#include <QtCore/QRegularExpression>
#include "core/tosingletonimpl.h"
#include "editor/tosyntaxanalyzernl.h"
#include "editor/tosyntaxanalyzermysql.h"
#include "editor/tosyntaxanalyzeroracle.h"
#include "editor/tosyntaxanalyzerpostgresql.h"
#include "core/toconnection.h"
#include "core/toconnectiontraits.h"
#include "core/tologger.h"
#include "core/tolog.h"
#include "core/toconnectionlife.h"
#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QPointer>
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"
#include "editor/toworksheettext.h"
#include "core/tosyntaxanalyzer.h"
#include "parsing/toscriptsplit.h"
#include "parsing/tosqltokens.h"

#include "parsing/tsqlparse.h"
#include "parsing/tosqlformat.h"


#ifdef TORA_EXPERIMENTAL
#include "parsing/tsqllexer.h"
#include <QToolTip>
#endif

#include <QMenu>
#include <QtWidgets/QApplication>
#include <QtGui/QPainter>
#include <QtWidgets/QFontDialog>
#include <QToolTip>
#include <QHelpEvent>
#include <QListWidget>
#include <QVBoxLayout>
#include <QApplication>

#include <Qsci/qsciapis.h>
#include <Qsci/qsciabstractapis.h>
#include <Qsci/qscistyle.h>

// Margins: 0 the line numbers of the text, 1 the markers, 2 the lines of each statement
static const int STATEMENT_MARGIN = 2;
static const int TARGET_MARGIN = 3;   // the bar beside the statement Run takes

//#include <Qsci/qscilexersql.h>

toSqlText::toSqlText(QWidget *parent, const char *name)
    : toScintilla(parent)
    , highlighterType(QsciSql)
    // FIXME: disabled due repainting issues
    //, m_currentLineMarginHandle(QsciScintilla::markerDefine(QsciScintilla::RightArrow))
    , m_analyzerNL(NULL)
    , m_analyzerOracle(NULL)
    , m_analyzerMySQL(NULL)
    , m_analyzerPostgreSQL(NULL)
    , m_parserTimer(new QTimer(this))
    , m_parserThread(new QThread(this))
    , m_haveFocus(true)
    , m_wrap(new QAction("Wrap", this))
    , m_indent(new QAction(toIcons::icon("indent"), "Indent", this))
{
    using namespace ToConfiguration;
#if defined(Q_OS_WIN)
    mono = QFont("Courier New", 10);
#elif defined(Q_OS_MAC)
    mono = QFont("Courier", 12);
#else
    mono = QFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(Editor::ConfCodeFont).toString()));
#endif

    // Setup QsciScintilla stuff
    // QsciScintilla::setFolding(QsciScintilla::BoxedFoldStyle);

    // Next to the line numbers of the text, the lines of each statement numbered
    // from 1, as Oracle numbers them in its errors
    setMarginType(STATEMENT_MARGIN, TextMarginRightJustified);
    setMarginWidth(STATEMENT_MARGIN, 0);

    connect(this, &QsciScintilla::textChanged, this, &toSqlText::highlightSqlIndicators);

    // The statements are found again a moment after the typing stops
    m_parserTimer->setInterval(250);
    m_parserTimer->setSingleShot(true);
    m_parserThread->setObjectName("toSqlText ParserThread");
    m_worker = new toSqlTextWorker(NULL);
    m_worker->moveToThread(m_parserThread);
    connect(m_parserTimer, &QTimer::timeout, this, &toSqlText::process);
    connect(this, &QsciScintilla::textChanged, this, [this]()
    {
        ++m_revision;
        dropWaiting();
        m_parserTimer->start();
    });
    connect(this, &toSqlText::parsingRequested,  m_worker, &toSqlTextWorker::process);
    connect(m_worker, &toSqlTextWorker::processed, this, &toSqlText::processed);
    connect(m_worker, &toSqlTextWorker::finished,  m_parserThread, &QThread::quit);
    connect(m_worker, &toSqlTextWorker::finished,  m_worker, &QObject::deleteLater);
    connect(m_parserThread, &QThread::finished,  m_parserThread, &QObject::deleteLater);

    // Connect signals&slots
    connect(&toHighlighterTypeButtonSingle::Instance(),
            qOverload<int>(&toHighlighterTypeButton::toggled),
            this,
            qOverload<int>(&toSqlText::setHighlighter));
    m_parserThread->start();
    setHighlighter(highlighterType);
    // The statement margin is off here: an editor that holds one object's
    // code (the PL/SQL editor, the browser) numbers its lines as Oracle does
    // already. The SQL Editor, which holds many statements, turns it on.
    scheduleParsing();

    m_indent->setShortcut(Qt::CTRL | Qt::ALT | Qt::Key_Backslash);
    // what it does is formatting: found by that word too
    m_indent->setToolTip(tr("Format the statement at the cursor: lay it out anew"));
    connect(m_indent, &QAction::triggered, this, &toSqlText::indentCurrentSql);

    m_wrap->setCheckable(true);
    connect(m_wrap, &QAction::toggled, this, &toScintilla::setWordWrap);
}

void toSqlText::keyPressEvent(QKeyEvent * e)
{
    // openscad's explanation:
    // QScintilla hijacks all keyboard bindings, so any key bound both by QScintilla and the global menus will be shadowed by scintilla.
    //
    // Event configuration:
    //
    // Default keymap is created: MapDefault in KeyMap.cpp:81
    // Ctrl-[a-z] (Mac: Cmd-[a-z]) is disabled (qscicommandset.cpp:869)
    // Add key bindings from cmd_table in qscicommandset.cpp:55
    //
    // Event handling:
    // QScintilla events are first handled in QsciScintilla::event(QEvent *e) (qscintilla.cpp:4129) -> this code overrides any global menu shortcuts if they're bound by qscintilla
    // QScintilla events are handled in QsciScintillaBase::keyPressEvent(QKeyEvent *e) (qscintillabase.cpp:376) -> this triggers the actual qscintilla operation
    // If event is not consumed, it bubbles up the event handler (widget) hierarchy
    //
    // "accept" all QKeyEvent(s) before QScintilla sees them

#if TORA_INCREMENTAL_SEARCH
    //    if (Search)
    //    {
    //        bool ok = false;
    //        if (e->modifiers() == Qt::NoModifier && e->key() == Qt::Key_Backspace)
    //        {
    //            int len = SearchString.length();
    //            if (len > 0)
    //                SearchString.truncate(len - 1);
    //            ok = true;
    //        }
    //        else if (e->key() != Qt::Key_Escape)
    //        {
    //            QString t = e->text();
    //            if (t.length())
    //            {
    //                SearchString += t;
    //                ok = true;
    //            }
    //            else if (e->key() == Qt::Key_Shift ||
    //                     e->key() == Qt::Key_Control ||
    //                     e->key() == Qt::Key_Meta ||
    //                     e->key() == Qt::Key_Alt)
    //            {
    //                ok = true;
    //            }
    //        }
    //
    //        if (ok)
    //        {
    //            incrementalSearch(m_searchDirection, false);
    //            e->accept();
    //            return ;
    //        }
    //        else
    //        {
    //            Search = false;
    //            LastSearch = SearchString;
    //            Utils::toStatusMessage(QString());
    //        }
    //    }
#endif

    // this case is even more special. m_indent QAction is owned by me (toSqlText, descendant of QScintilla)
    // check if QKeyEvent matched QKeySequence and then call indent method directly
    if (Utils::toCheckKeyEvent(e, m_indent->shortcut()))
    {
        indentCurrentSql();
        e->accept();
        return;
    }

    super::keyPressEvent(e);
}

toSqlText::~toSqlText()
{
    // a cut under way is given up, not waited for
    m_worker->want(++m_parseSerial);
    m_parserThread->quit();
    m_parserThread->wait();
    delete m_parserThread;
    // its thread is over, and nothing else ever deleted it
    delete m_worker;
}

#define declareStyle(style,color, paper, font) styleNames[style] = tr(#style); \
    super::lexer()->setColor(color, style); \
    super::lexer()->setPaper(paper, style); \
    super::lexer()->setFont(font, style);

void toSqlText::setHighlighter(HighlighterTypeEnum h)
{
    using namespace ToConfiguration;

    // TODO handle bgthread working here
    QsciLexer *lexer = super::lexer();
    highlighterType = h;
    switch (highlighterType)
    {
        case None:
            if (m_analyzerNL == NULL)
                m_analyzerNL = new toSyntaxAnalyzerNL(this);
            m_currentAnalyzer = m_analyzerNL;
            setLexer(NULL);
            break;
        case QsciSql:
            if (m_analyzerNL == NULL)
                m_analyzerNL = new toSyntaxAnalyzerNL(this);
            m_currentAnalyzer = m_analyzerNL;
            setLexer(m_currentAnalyzer ? m_currentAnalyzer->createLexer(this) : NULL);
            break;
        case Oracle:
            if ( m_analyzerOracle == NULL)
                m_analyzerOracle = new toSyntaxAnalyzerOracle(this);
            m_currentAnalyzer = m_analyzerOracle;
            setLexer(m_currentAnalyzer ? m_currentAnalyzer->createLexer(this) : NULL);
            break;
#ifdef TORA_EXPERIMENTAL
        case MySQL:
            if ( m_analyzerMySQL == NULL)
            	m_analyzerMySQL = new toSyntaxAnalyzerMysql(this);
            m_currentAnalyzer = m_analyzerMySQL;
            setLexer(m_currentAnalyzer ? m_currentAnalyzer->createLexer(this) : NULL);
            break;
        case PostgreSQL:
            if ( m_analyzerPostgreSQL == NULL)
            	m_analyzerPostgreSQL = new toSyntaxAnalyzerPostgreSQL(this);
        	m_currentAnalyzer = m_analyzerPostgreSQL;
            setLexer(m_currentAnalyzer ? m_currentAnalyzer->createLexer(this) : NULL);
            break;
#endif
    }
#ifdef QT_DEBUG
	if (super::lexer())
	{
		QString txt = QLatin1String(ENUM_NAME(toSqlText, HighlighterTypeEnum, highlighterType));
		TLOG(10, toDecorator, __HERE__) << " Lexer: " << txt << std::endl;

		QMetaEnum m_enum = toSyntaxAnalyzer::staticMetaObject.enumerator(toSyntaxAnalyzer::staticMetaObject.indexOfEnumerator("WordClassEnum"));
		QString fontName = super::lexer()->font(0).toString();
		for (int idx = 0; idx < m_enum.keyCount(); idx++)
		{
			unsigned ival = m_enum.value(idx);
			QString  sval = m_enum.key(idx);
			TLOG(10, toNoDecorator, __HERE__) << "  Analyzer:" << sval << '(' << ival << ')' << std::endl;
			if (super::lexer() == NULL)
				break;
			QColor c = super::lexer()->color(ival);
			QColor p = super::lexer()->paper(ival);
			QFont  f = super::lexer()->font(ival);
			TLOG(10, toNoDecorator, __HERE__) << "  Style:" << sval << std::endl
				<< "   Fore:" << c.name() << '(' << c.red() << ' ' << c.green() << ' ' << c.blue() << ' ' << c.alpha() << ')' << std::endl
				<< "   Back:" << p.name() << '(' << p.red() << ' ' << p.green() << ' ' << p.blue() << ' ' << p.alpha() << ')' << std::endl
				<< "   Font:" << f.toString() << std::endl;
		}
	}
#endif

    if (lexer) // delete the "old" lexer - if any
        delete lexer;

    applyTheme();
    // Another analyzer may cut the text differently
    m_parserTimer->start();
    //update(); gets called by setFont
}

void toSqlText::indentCurrentSql() // slot
{
    whenStatementsKnown([this]() { indentAtCursor(); });
}

void toSqlText::indentAtCursor()
{
    Utils::toBusy busy;
    using namespace SQLParser;
    const toSyntaxAnalyzer::statement stat = currentStatement();
    if (stat.none)
    {
        // nothing of another statement is laid out in its place
        if (stat.refused)
            Utils::toStatusMessage(toSyntaxAnalyzer::modeUnread(), false, false);
        return;
    }
    try
    {
        using namespace ToConfiguration;
        toConfiguration &configuration = toConfigurationNewSingle::Instance();
        toSqlFormatOptions options;
        options.style = toSqlFormatOptions::Style(configuration.option(Editor::FormatStyleInt).toInt());
        options.keywordCase = toSqlFormatOptions::Case(configuration.option(Editor::FormatKeywordCaseInt).toInt());
        options.identifierCase = toSqlFormatOptions::Case(configuration.option(Editor::FormatIdentifierCaseInt).toInt());
        options.lineWidth = configuration.option(Editor::IndentLineWidthInt).toInt();
        options.indentWidth = configuration.option(Editor::IndentWidthInt).toInt();
        // The text is read in the language of the connection the editor is in
        try
        {
            const toConnection &connection = toConnection::currentConnection(this);
            if (connection.providerIs("QMYSQL"))
            {
                options.dialect = toSqlFormatOptions::MySql;
                // "8.4.3": 80403, which decides what the grammar takes
                // MariaDB's numbers (10.11, 12.3) are not MySQL's: the newest grammar
                const QRegularExpressionMatch number = QRegularExpression("^(\\d+)\\.(\\d+)\\.(\\d+)").match(connection.version());
                if (number.hasMatch() && !connection.mariaDb())
                    options.serverVersion = number.captured(1).toInt() * 10000 + number.captured(2).toInt() * 100 + number.captured(3).toInt();
            }
            else if (connection.providerIs("QPSQL"))
                options.dialect = toSqlFormatOptions::Postgres;
        }
        catch (const QString &)
        {
            // an editor outside a connection's window: Oracle's language
        }
        const toSqlFormatResult result = toSqlFormat(stat.sql, options);
        if (!result.ok)
            throw result.error;
        if (result.text == stat.sql)
            return;

        // What ends the statement stays where it is: the text laid out is the
        // statement without it, which stands at the beginning of its range
        int until = stat.posTo;
        if (stat.sqlGiven)
        {
            const QByteArray sent = stat.sql.toUtf8();
            until = stat.posFrom + int(sent.size());
            QByteArray stands(sent.size() + 1, '\0');
            if (until > stat.posTo || SendScintilla(QsciScintilla::SCI_GETTEXTRANGE, stat.posFrom, until, stands.data()) != sent.size()
                    || QByteArray(stands.constData(), sent.size()) != sent)
                return;
        }
        beginUndoAction();
        setSelection(stat.posFrom, until);
        removeSelectedText();
        insert(result.text);
        endUndoAction();
    }
    TOCATCH
}
// Indicator number used to color bind variables, see QsciScintilla docs; 9 marks search results
static const int BIND_INDICATOR = 10;
static const int DOLLAR_INDICATOR = 11;

void toSqlText::setPostgreSqlHighlighting(bool enabled)
{
    if (m_postgreSqlHighlighting == enabled)
        return;
    m_postgreSqlHighlighting = enabled;
    applyTheme();
}

/** Colors, font, line spacing and brace matching, from the theme and the options */
void toSqlText::applyTheme()
{
    using namespace ToConfiguration;
    const toEditorTheme::Colors colors = toEditorTheme::colors();
    const QFont font = Utils::toStringToFont(toConfigurationNewSingle::Instance().option(Editor::ConfCodeFont).toString());

    if (QsciLexer *lexer = super::lexer())
    {
        if (highlighterType == QsciSql)
        {
            // Restore the stock list too when a worksheet changes providers.
            QByteArray words(lexer->keywords(1));
            if (m_postgreSqlHighlighting)
                words += " generated always comment jsonb";
            SendScintilla(QsciScintilla::SCI_SETKEYWORDS, static_cast<uintptr_t>(0), words.constData());
            SendScintilla(QsciScintilla::SCI_INDICSETSTYLE, DOLLAR_INDICATOR, QsciScintilla::INDIC_TEXTFORE);
            SendScintilla(QsciScintilla::SCI_INDICSETFORE, DOLLAR_INDICATOR, lexer->color(QsciLexerSQL::SingleQuotedString));
        }
        lexer->setDefaultPaper(colors.paper);
        lexer->setDefaultColor(colors.text);
    }
    else
    {
        setPaper(colors.paper);
        setColor(colors.text);
    }
    setFont(font);
    setMarginsFont(font);
    // A line is as high as the tallest font among all styles, used or not.
    // The ones the highlighter does not describe would keep the
    // application's font, which is taller than the code font on some
    // systems and is taken at another moment each time: all get the code font.
    {
        const QsciLexer *described = super::lexer();
        const QByteArray family = font.family().toUtf8();
        for (int style = 0; style <= STYLE_MAX; ++style)
            if (style != STYLE_LINENUMBER && (!described || described->description(style).isEmpty()))
            {
                SendScintilla(SCI_STYLESETFONT, style, family.constData());
                SendScintilla(SCI_STYLESETSIZEFRACTIONAL, style, qRound(font.pointSizeF() * 100));
            }
    }
    // with the bracket the numbers stand on the text's own ground, and the text a little off them
    setMarginsBackgroundColor(bracketed() ? colors.paper : colors.marginPaper);
    setMarginsForegroundColor(colors.marginText);
    SendScintilla(SCI_SETMARGINLEFT, 0, bracketed() ? 12L : 1L);
    if (bracketed())
        setMarginWidth(STATEMENT_MARGIN, 0);
    else if (m_statementNumbers && m_statementMarginDigits > 0)
        setMarginWidth(STATEMENT_MARGIN, QString(m_statementMarginDigits + 1, QLatin1Char('0')));
    setCaretForegroundColor(colors.text);
    // the editor takes these from the palette only when it is made
    setSelectionBackgroundColor(QApplication::palette().color(QPalette::Highlight));
    setSelectionForegroundColor(QApplication::palette().color(QPalette::HighlightedText));
    setCaretLineBackgroundColor(colors.caretLine);
    // The tint is the color at the strength of the option; without it the line is a solid bar
    SendScintilla(QsciScintilla::SCI_SETCARETLINEBACKALPHA, toConfigurationNewSingle::Instance().option(Editor::CaretLineAlphaInt).toInt());

    // A little air between the lines, split above and below the text
    const int spacing = qBound(0, toConfigurationNewSingle::Instance().option(Editor::LineSpacingInt).toInt(), 20);
    SendScintilla(QsciScintilla::SCI_SETEXTRAASCENT, spacing - spacing / 2);
    SendScintilla(QsciScintilla::SCI_SETEXTRADESCENT, spacing / 2);

    // long lines go on in the next row when asked for; the text is as it was
    setWordWrap(toConfigurationNewSingle::Instance().option(Editor::WrapLinesBool).toBool());

    if (toConfigurationNewSingle::Instance().option(Editor::MatchBracesBool).toBool())
    {
        setBraceMatching(QsciScintilla::SloppyBraceMatch);
        setMatchedBraceBackgroundColor(colors.matchedBrace);
        setMatchedBraceForegroundColor(colors.text);
        setUnmatchedBraceBackgroundColor(colors.paper);
        setUnmatchedBraceForegroundColor(colors.unmatchedBrace);
    }
    else
        setBraceMatching(QsciScintilla::NoBraceMatch);

    // The statement margin; a lexer clears these styles, so they are set again with the theme
    QsciStyle(OneLine, QStringLiteral("Statement lines"), colors.text, colors.statementPaper, font).apply(this);
    QsciStyle(OneLineAlt, QStringLiteral("Statement lines, alternate"), colors.text, colors.statementPaperAlt, font).apply(this);

    SendScintilla(QsciScintilla::SCI_INDICSETSTYLE, BIND_INDICATOR, QsciScintilla::INDIC_TEXTFORE);
    SendScintilla(QsciScintilla::SCI_INDICSETFORE, BIND_INDICATOR, colors.bindVariable);
    highlightSqlIndicators();
}

static bool postgresInitial(unsigned char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c >= 128;
}

static bool postgresWord(char c)
{
    return postgresInitial(c) || (c >= '0' && c <= '9') || c == '$';
}

// Scintilla positions are UTF-8 byte offsets. A tag is empty or an
// identifier without dollar signs. Neither $1 nor name$tag$ opens a string.
static int postgresTagLength(QByteArrayView sql, int at)
{
    if (at && postgresWord(sql[at - 1]))
        return 0;
    int end = at + 1;
    while (end < sql.size() && (postgresInitial(sql[end]) || (end > at + 1 && sql[end] >= '0' && sql[end] <= '9')))
        ++end;
    return end < sql.size() && sql[end] == '$' ? end - at + 1 : 0;
}

/** Color bind variables (:name, :1, :"Name") and PostgreSQL dollar tags.
 *  QScintilla's SQL lexer has no style for them, so they are marked with an
 *  indicator that changes the text color. TOra's own lexers style them.
 */
void toSqlText::highlightSqlIndicators()
{
    const QByteArray utf8 = text().toUtf8();
    const int length = utf8.size();
    SendScintilla(QsciScintilla::SCI_SETINDICATORCURRENT, DOLLAR_INDICATOR);
    SendScintilla(QsciScintilla::SCI_INDICATORCLEARRANGE, 0, length);
    SendScintilla(QsciScintilla::SCI_SETINDICATORCURRENT, BIND_INDICATOR);
    SendScintilla(QsciScintilla::SCI_INDICATORCLEARRANGE, 0, length);
    if (highlighterType != QsciSql || length > 2 * 1024 * 1024)
        return;

    auto isWord = [](char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || c == '#';
    };
    const char *t = utf8.constData();
    const QByteArrayView sql(utf8);
    int bodyEnd = length, afterBody = length;
    for (int i = 0; i < length; )
    {
        if (i >= bodyEnd)
        {
            i = afterBody;
            bodyEnd = length;
            continue;
        }
        const char c = t[i];
        if (c == '\'' || c == '"')
        {
            // 'text' and "Quoted Identifier"; a doubled quote stays inside
            const bool escapes = m_postgreSqlHighlighting && c == '\'' && i > 0
                && (t[i - 1] == 'E' || t[i - 1] == 'e') && (i == 1 || !postgresWord(t[i - 2]));
            for (++i; i < bodyEnd; ++i)
                if (escapes && t[i] == '\\')
                    ++i;
                else if (t[i] == c)
                {
                    if (i + 1 < bodyEnd && t[i + 1] == c)
                        ++i;
                    else
                        break;
                }
            ++i;
        }
        else if (c == '-' && i + 1 < bodyEnd && t[i + 1] == '-')
        {
            while (i < bodyEnd && t[i] != '\n')
                ++i;
        }
        else if (c == '/' && i + 1 < bodyEnd && t[i + 1] == '*')
        {
            int depth = 1;
            i += 2;
            while (i < bodyEnd && depth)
            {
                if (i + 1 < bodyEnd && t[i] == '*' && t[i + 1] == '/')
                {
                    --depth;
                    i += 2;
                }
                else if (m_postgreSqlHighlighting && i + 1 < bodyEnd && t[i] == '/' && t[i + 1] == '*')
                {
                    ++depth;
                    i += 2;
                }
                else
                    ++i;
            }
        }
        else if (m_postgreSqlHighlighting && c == '$')
        {
            const int width = postgresTagLength(sql.first(bodyEnd), i);
            if (!width)
            {
                ++i;
                continue;
            }
            // Find the exact, case-sensitive end even if it follows a word.
            // Scan the function body for inner literals, skipping their text.
            const int close = sql.first(bodyEnd).indexOf(sql.sliced(i, width), i + width);
            SendScintilla(QsciScintilla::SCI_SETINDICATORCURRENT, DOLLAR_INDICATOR);
            SendScintilla(QsciScintilla::SCI_INDICATORFILLRANGE, i, width);
            if (close >= 0)
                SendScintilla(QsciScintilla::SCI_INDICATORFILLRANGE, close, width);
            SendScintilla(QsciScintilla::SCI_SETINDICATORCURRENT, BIND_INDICATOR);
            if (close < 0)
                i = bodyEnd;
            else if (bodyEnd < length)
                i = close + width;
            else
            {
                bodyEnd = close;
                afterBody = close + width;
                i += width;
            }
        }
        else if (c == ':' && (i == 0 || (t[i - 1] != ':' && !isWord(t[i - 1]))))
        {
            int end = i + 1;
            if (end < bodyEnd && t[end] == '"')
            {
                for (++end; end < bodyEnd && t[end] != '"' && t[end] != '\n'; ++end)
                    ;
                end = (end < bodyEnd && t[end] == '"') ? end + 1 : i + 1;
            }
            else
                while (end < bodyEnd && isWord(t[end]))
                    ++end;
            if (end > i + 1)
                SendScintilla(QsciScintilla::SCI_INDICATORFILLRANGE, i, end - i);
            i = end;
        }
        else
            ++i;
    }
}

// Native (index 1) requires an Oracle connection. Use QsciSQL (index 0)
// elsewhere, including standalone editors. See #29 and jay23606's PR #171.
toSqlText::HighlighterTypeEnum toSqlText::preferredHighlighter() const
{
    using namespace ToConfiguration;
    if (toConfigurationNewSingle::Instance().option(Editor::SyntaxHighlightingInt).toInt() != 1)
        return QsciSql;
    try
    {
        return toConnection::currentConnection(const_cast<toSqlText *>(this)).providerIs("Oracle") ? Oracle : QsciSql;
    }
    catch (...)
    {
        return QsciSql;
    }
}

// Not in the constructor: there the editor is not yet in its tool window,
// which is where its connection is found, and a subclass's setHighlighter
// could not be reached
void toSqlText::showEvent(QShowEvent *e)
{
    if (!m_highlighterSet)
    {
        m_highlighterSet = true;
        const HighlighterTypeEnum wanted = preferredHighlighter();
        if (wanted != highlighterType)
            setHighlighter(wanted);
    }
    super::showEvent(e);
}

void toSqlText::setHighlighter(int h) // slot
{
    QWidget *focus = qApp->focusWidget();

    if (focus == this)
    {
        // What the user picks for an editor stays, whatever the preference says
        m_highlighterSet = true;
        setHighlighter((HighlighterTypeEnum)h);
    }
    TLOG(9, toDecorator, __HERE__) << " for: " << (focus ? focus->metaObject()->className() : QString("NULL")) << std::endl;
}

#ifdef QT_DEBUG
void toSqlText::reportFocus()
{
    QWidget *focus = qApp->focusWidget();
    TLOG(9, toDecorator, __HERE__) << (focus ? focus->metaObject()->className() : QString("NULL")) << std::endl;
}
#endif

void toSqlText::setFont (const QFont & font)
{
    // Only sets font lexer - one for all styles
    // this may (or may not) need to be changed in a future
    QsciLexer *lexer = super::lexer();
    if (lexer)
    {
        lexer->setDefaultFont(font);
        lexer->setFont(font);

        /* this is workaround against qscintilla 1.6 setFont(font) bug */
        if ( qobject_cast<QsciLexerSQL*>(lexer))
        {
            lexer->setFont(font, QsciLexerSQL::Default);
            lexer->setFont(font, QsciLexerSQL::Comment);
            lexer->setFont(font, QsciLexerSQL::CommentLine);
            lexer->setFont(font, QsciLexerSQL::PlusComment);
            lexer->setFont(font, QsciLexerSQL::CommentLineHash);
            lexer->setFont(font, QsciLexerSQL::CommentDocKeyword);
            lexer->setFont(font, QsciLexerSQL::CommentDocKeywordError);
            lexer->setFont(font, QsciLexerSQL::DoubleQuotedString);
            lexer->setFont(font, QsciLexerSQL::SingleQuotedString);
            lexer->setFont(font, QsciLexerSQL::PlusPrompt);
        }
        update();
    }
    super::setFont(font);
}

void toSqlText::tableAtCursor(toSqlText::Word &schema, toSqlText::Word &table, QString *link)
{
    // Two sources answer two questions. The lexer of the tab's database says
    // what is code, a comment, a text and a name between quote characters,
    // also one begun on an earlier line. Inside code the words are those of
    // the editor's character classes, a quoted name counting as word
    // characters: what stands together without a blank is one word, so
    // name@link names nothing here.
    // A comment is no word and parts nothing, so owner, dot and name may
    // stand on either side of one, or on two lines. A text parts what stands
    // on its two sides. With the cursor in one of them there is no name,
    // unless it holds code of its own, which is then read alone.
    // The word under the cursor is the first that ends at or behind it on
    // the cursor's line.
    try
    {
        int curline, curcol;
        getCursorPosition (&curline, &curcol);
        const int pos = positionFromLineIndex(curline, curcol);
        const int line_end = SendScintilla(QsciScintilla::SCI_GETLINEENDPOSITION, curline);
        const int line_start = positionFromLineIndex(curline, 0);
        // the editor counts in bytes, the tokens in UTF-16 units
        const QString all = text();
        const qsizetype from = text(0, line_start).size();
        const qsizetype at = from + text(line_start, pos).size();
        const qsizetype to = at + text(pos, line_end).size();
        const auto bytes = [&](qsizetype unit)
        {
            const QString before = all.left(unit);
            return int(isUtf8() ? before.toUtf8().size() : before.toLatin1().size());
        };

        // a run of word characters, a run of signs, or a text (empty)
        struct Piece
        {
            qsizetype start, end;
            bool word;
        };
        QList<Piece> pieces;
        int idx = -1;
        // the cursor stands right behind a comment or a text
        bool behind = false;
        bool enough = false;
        const auto add = [&](qsizetype start, qsizetype end, bool named, bool word)
        {
            if (enough)
                return;
            if (idx == -1 && end >= at && (named || start >= at))
            {
                if (start >= to || (behind && start != at))
                {
                    enough = true;
                    return;
                }
                idx = pieces.size();
            }
            pieces << (named ? Piece { start, end, word } : Piece { start, start, false });
            // four before the one under the cursor (a link's name and its
            // owner) and four behind it (a name two further, and its link)
            if (idx == -1 && pieces.size() > 4)
                pieces.removeFirst();
            enough = idx != -1 && pieces.size() >= idx + 5;
        };
        const toScriptSplit::Dialect dialect = toScriptSplit::Dialect(qBound(0, statementDialect(), 2));
        // the whole text, then the inside of what holds code around the cursor
        qsizetype first = 0, last = all.size();
        for (bool again = true; again; )
        {
            again = false;
            qsizetype runStart = -1, runEnd = -1;
            bool runWord = false;
            const auto close = [&]()
            {
                if (runStart != -1)
                    add(runStart, runEnd, true, runWord);
                runStart = -1;
            };
            const auto run = [&](qsizetype start, qsizetype end, bool word)
            {
                if (runStart != -1 && runEnd == start && runWord == word)
                {
                    runEnd = end;
                    return;
                }
                close();
                runStart = start;
                runEnd = end;
                runWord = word;
            };
            const QString code = all.mid(first, last - first);
            toSqlTokens::Reader reader(code, dialect, tabTextModes());
            for (toSqlTokens::Token token = reader.next(); token.kind != toSqlTokens::End && !enough; token = reader.next())
            {
                token.start += first;
                token.end += first;
                if (token.kind == toSqlTokens::Code)
                {
                    for (qsizetype i = token.start; i < token.end; ++i)
                    {
                        const ushort unit = all.at(i).unicode();
                        const CharClassify::cc is = unit < 0x80 ? m_charClasifier.GetClass(static_cast<unsigned char>(unit)) : CharClassify::ccWord;
                        if (is == CharClassify::ccWord || is == CharClassify::ccPunctuation)
                            run(i, i + 1, is == CharClassify::ccWord);
                        else
                            close();
                    }
                    continue;
                }
                if (token.kind == toSqlTokens::Name)
                {
                    run(token.start, token.end, true);
                    continue;
                }
                close();
                if (token.kind == toSqlTokens::Blank)
                    continue;
                const bool open = token.kind == toSqlTokens::OpenText || token.kind == toSqlTokens::OpenComment
                                  || token.kind == toSqlTokens::OpenExecutable;
                if (token.start < at && (at < token.end || open))
                {
                    if (!toSqlTokens::inside(all, token, first, last) || at < first || at > last)
                        return;
                    pieces.clear();
                    behind = false;
                    again = true;
                    break;
                }
                if (token.start < at && token.end == at)
                    behind = true;
                if (token.kind == toSqlTokens::Text || token.kind == toSqlTokens::OpenText)
                    add(token.start, token.end, false, false);
            }
            if (!again)
                close();
        }
        if (idx == -1)
            return;
        const auto word = [&](int i)
        {
            if (i < 0 || i >= pieces.size() || pieces.at(i).start == pieces.at(i).end)
                return Word();
            const Piece &one = pieces.at(i);
            return Word(all.mid(one.start, one.end - one.start), bytes(one.start), bytes(one.end));
        };
        // Oracle: a name and the link behind it are one reference, whatever
        // stands between them, and with the cursor in the link too
        const bool links = link && dialect == toScriptSplit::Oracle;
        if (links)
        {
            const QString here = word(idx).text(), before = word(idx - 1).text();
            const int name = before == QLatin1String("@") ? idx - 2
                             : here.startsWith(QLatin1Char('@')) || (before.size() > 1 && before.endsWith(QLatin1Char('@'))) ? idx - 1 : idx;
            if (name >= 0 && pieces.at(name).word)
                idx = name;
        }
        const Word sa = word(idx - 2), sb = word(idx - 1), sc = word(idx), sd = word(idx + 1), se = word(idx + 2);
        int tableAt = idx;
        if ( sc.text() == ".")
        {
            schema = sb;
            table = sd;
            tableAt = idx + 1;
        }
        else if ( sb.text() == "." && !sa.text().isEmpty() && !sc.text().isEmpty())
        {
            schema  = sa;
            table = sc;
        }
        else if ( sd.text() == "." && !se.text().isEmpty() && !sc.text().isEmpty())
        {
            schema = sc;
            table = se;
            tableAt = idx + 2;
        }
        else
        {
            table = sc;
        }
        if (links && !table.text().isEmpty())
        {
            const QString next = word(tableAt + 1).text();
            if (table.text().size() > 1 && table.text().endsWith(QLatin1Char('@')))
                *link = next;
            else if (next == QLatin1String("@"))
                *link = next + word(tableAt + 2).text();
            else if (next.startsWith(QLatin1Char('@')))
                *link = next;
        }
    }
    catch (...)
    {
        TLOG(1, toDecorator, __HERE__) << "	Ignored exception." << std::endl;
    }
}

void toSqlText::tableAtCursor(toCache::ObjectRef &objectRef)
{
	Word schema, table;
	QString link;
	tableAtCursor(schema, table, &link);
	objectRef.first = schema.text();
	// (with its link the name is none of this database)
	objectRef.second = table.text() + link;
}

// The statements are those of the published list whatever colors the text:
// the highlighter's own analyzer is not asked for them
toSyntaxAnalyzer* toSqlText::analyzer()
{
    if (m_analyzerNL == NULL)
        m_analyzerNL = new toSyntaxAnalyzerNL(this);
    return m_analyzerNL;
}

int toSqlText::statementDialect() const
{
    return cutKey().dialect;
}

toSqlText::CutKey toSqlText::cutKey() const
{
    CutKey key;
    // MySQL and PostgreSQL: the statements as Run Script cuts them (the
    // analyzer is Oracle's, and cut a DO block's body into statements)
    try
    {
        const toConnection &connection = toConnection::currentConnection(const_cast<toSqlText *>(this));
        if (connection.providerIs("QPSQL"))
            key.dialect = toScriptSplit::Postgres;
        else if (connection.providerIs("QMYSQL"))
            key.dialect = toScriptSplit::MySql;
    }
    catch (...)
    {
        // an editor outside a connection's window: the analyzer's
    }
    // The statements as Execute takes them: cut where a script's are, and
    // at blank lines too when the option says so. Like the bind variables:
    // a text this big is not parsed as you type, and only what is written
    // out ends a statement in it.
    if (key.dialect < 0)
        key.dialect = toScriptSplit::Oracle;
    key.blankEnds = length() <= 2 * 1024 * 1024
                    && toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::BlankLineEndsStatementBool).toBool();
    // as the tab's session reads text now
    if (key.dialect == toScriptSplit::MySql)
        key.textModes = tabTextModes();
    return key;
}

bool toSqlText::statementsKnown() const
{
    return m_cutRevision == m_revision && m_cutKey.dialect >= 0 && m_cutKey == cutKey();
}

void toSqlText::requestCut()
{
    m_parserTimer->stop();
    m_askedRevision = m_revision;
    m_askedKey = cutKey();
    m_worker->want(++m_parseSerial);
    emit parsingRequested(text(), m_currentAnalyzer, m_parseSerial, m_askedKey.dialect, m_askedKey.textModes, m_askedKey.blankEnds);
}

bool toSqlText::whenStatementsKnown(std::function<void()> then)
{
    // one waits: a second key does nothing
    if (m_waiting)
        return false;
    const CutKey key = cutKey();
    // another analyzer finds its statements by itself
    if (key.dialect < 0 || statementsKnown())
    {
        then();
        return true;
    }
    Utils::toStatusMessage(tr("Finding the statement at the cursor..."), false, false);
    if (m_askedRevision != m_revision || !(m_askedKey == key))
        requestCut();
    m_waiting = std::move(then);
    // what it asks the user when it goes on is asked as it would be now
    m_waitingAct = toQuestion::userAct();
    m_waitingRevision = m_revision;
    m_waitingKey = key;
    // where the cursor and the selection stand: the editor tells of a
    // change of them only at its next drawing, so they are compared
    m_waitingCursor = SendScintilla(SCI_GETCURRENTPOS);
    m_waitingAnchor = SendScintilla(SCI_GETANCHOR);
    emit waitingForStatements(true);
    return true;
}

bool toSqlText::dropWaiting()
{
    if (!m_waiting)
        return false;
    m_waiting = nullptr;
    emit waitingForStatements(false);
    return true;
}

toSyntaxAnalyzer::statement toSqlText::currentStatementWaited(int milliseconds)
{
    const CutKey key = cutKey();
    if (key.dialect >= 0 && !statementsKnown())
    {
        if (m_askedRevision != m_revision || !(m_askedKey == key))
            requestCut();
        QPointer<toSqlText> here(this);
        QElapsedTimer time;
        time.start();
        while (here && !statementsKnown() && time.elapsed() < milliseconds)
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents | QEventLoop::WaitForMoreEvents, 20);
        if (!here)
        {
            toSyntaxAnalyzer::statement nothing;
            nothing.none = true;
            return nothing;
        }
    }
    return currentStatement();
}

toSyntaxAnalyzer::statement toSqlText::currentStatement() const
{
    int cpos, cline;
    getCursorPosition(&cline, &cpos);
    toSyntaxAnalyzer *statements = const_cast<toSqlText *>(this)->analyzer();
    toSyntaxAnalyzer::statement stat = statements->getStatementAt(cline, cpos);
    // no statement there: nothing to read from the text
    if (!stat.none)
        statements->sanitizeStatement(stat);

    return stat;
}

void toSqlText::focusInEvent(QFocusEvent *e)
{
#ifdef QT_DEBUG
    QTimer::singleShot(1000, this, &toSqlText::reportFocus);
#endif

    m_haveFocus = true;
    toHighlighterTypeButtonSingle::Instance().setEnabled(true);
    toHighlighterTypeButtonSingle::Instance().setValue(highlighterType);
    TLOG(9, toDecorator, __HERE__) << this << " " << highlighterType << std::endl;
    scheduleParsing();
    // how the session reads text may have changed while the focus was elsewhere
    if (!statementsKnown())
        m_parserTimer->start();
    super::focusInEvent(e);
}

void toSqlText::focusOutEvent(QFocusEvent *e)
{
    m_haveFocus = false;
    // (greyed, it goes on showing this editor's way: "off" would say what is not so)
    toHighlighterTypeButtonSingle::Instance().setDisabled(true);
    unScheduleParsing();
    super::focusOutEvent(e);
}

void toSqlText::populateContextMenu(QMenu *popup)
{
    popup->addAction(m_wrap);
    popup->addAction(m_indent);
    // The same font as Preferences, Editor: for every editor, and kept
    QAction *font = popup->addAction(tr("Editor &Font..."));
    font->setObjectName("editorFont");
    connect(font, &QAction::triggered, this, [this]()
    {
        using namespace ToConfiguration;
        toConfiguration &settings = toConfigurationNewSingle::Instance();
        bool chosen = false;
        const QFont now = Utils::toStringToFont(settings.option(Editor::ConfCodeFont).toString());
        const QFont wanted = QFontDialog::getFont(&chosen, now, this, tr("Editor Font"));
        if (!chosen || wanted == now)
            return;
        settings.setOption(Editor::ConfCodeFont, QVariant(wanted.toString()));
        settings.saveAll();
        const auto widgets = QApplication::allWidgets();
        for (QWidget *widget : widgets)
            if (toSqlText *editor = qobject_cast<toSqlText*>(widget))
                editor->applyTheme();
    });
    popup->addSeparator();
    // What is selected, else the whole text, into the field of the assistant's chat; the user sends it
    QAction *send = popup->addAction(hasSelectedText() ? tr("Send the selection to the &assistant") : tr("Send this text to the &assistant"));
    send->setEnabled(!text().trimmed().isEmpty());
    connect(send, &QAction::triggered, this, [this]()
    {
        const QString code = hasSelectedText() ? selectedText() : text();
        toGlobalEventSingle::Instance().sendToAssistant("```sql\n" + code.trimmed() + "\n```\n");
    });
    popup->addSeparator();
    super::populateContextMenu(popup);
}

// Hooks for the background work of subclasses, which follows the focus.
// The statement margin does not: it follows changes of the text.
void toSqlText::scheduleParsing()
{
}

void toSqlText::unScheduleParsing()
{
}

void toSqlText::setShowsRunTarget(bool shows)
{
    if (m_targetMarker < 0)
    {
        m_targetMarker = markerDefine(QsciScintilla::FullRectangle);
        // a margin of its own between the numbers and the text, and no other
        if (SendScintilla(SCI_GETMARGINS) <= TARGET_MARGIN)
            SendScintilla(SCI_SETMARGINS, TARGET_MARGIN + 1);
        setMarginType(TARGET_MARGIN, SymbolMargin);
        m_targetTop = markerDefine(QsciScintilla::Invisible);
        m_targetBottom = markerDefine(QsciScintilla::Invisible);
        const int ours = (1 << m_targetMarker) | (1 << m_targetTop) | (1 << m_targetBottom);
        setMarginMarkerMask(TARGET_MARGIN, ours);
        for (int other = 0; other < TARGET_MARGIN; ++other)
            setMarginMarkerMask(other, marginMarkerMask(other) & ~ours);
        connect(this, &QsciScintilla::cursorPositionChanged, this, &toSqlText::markRunTarget);
        connect(this, &QsciScintilla::selectionChanged, this, &toSqlText::markRunTarget);
        connect(this, &QsciScintilla::textChanged, this, &toSqlText::markRunTarget);
        connect(this, &toSqlText::statementsFound, this, &toSqlText::markRunTarget);
    }
    m_runTarget = shows;
    applyTheme();
    markRunTarget();
}

QPair<int, int> toSqlText::runTargetLines() const
{
    if (m_targetMarker < 0)
        return { -1, -1 };
    const int first = int(const_cast<toSqlText*>(this)->SendScintilla(SCI_MARKERNEXT, 0, 1 << m_targetMarker));
    if (first < 0)
        return { -1, -1 };
    const int last = int(const_cast<toSqlText*>(this)->SendScintilla(SCI_MARKERPREVIOUS, lines() - 1, 1 << m_targetMarker));
    return { first, last };
}

bool toSqlText::bracketed() const
{
    return m_runTarget && toLook::theme() == toLook::Theme::Flow;
}

void toSqlText::markRunTarget()
{
    if (m_targetMarker < 0)
        return;
    markerDeleteAll(m_targetMarker);
    markerDeleteAll(m_targetTop);
    markerDeleteAll(m_targetBottom);
    // the margin is there in Flow only, always as wide: the text does not move
    const bool flow = bracketed();
    const int wide = 11;
    if (marginWidth(TARGET_MARGIN) != (flow ? wide : 0))
        setMarginWidth(TARGET_MARGIN, flow ? wide : 0);
    // what is drawn says what Run takes: nothing when that is not known yet
    if (!flow || hasSelectedText() || !statementsKnown())
        return;
    const toSyntaxAnalyzer::statement target = currentStatement();
    if (target.none || target.refused || target.pending || target.lineTo < target.lineFrom)
        return;
    int sharing = 0;
    for (const toScriptSplit::Statement &each : m_cut)   // its lines count from 1
        if (each.firstLine - 1 <= target.lineTo && each.lastLine - 1 >= target.lineFrom)
            ++sharing;
    if (sharing > 1)
        return; // a line holds another statement too: a bar would say both run
    const bool dark = palette().color(QPalette::Base).lightness() < 128;
    const QColor amber = dark ? QColor(0xff, 0xbd, 0x59) : QColor(0x94, 0x50, 0x00);
    // a bracket: a line down the statement with a hook at its first and at its last line
    const int high = textHeight(0);
    if (high != m_targetHeight || amber != m_targetColor)
    {
        m_targetHeight = high;
        m_targetColor = amber;
        const auto piece = [&](bool top, bool bottom)
        {
            QImage image(wide, high, QImage::Format_ARGB32);
            image.fill(Qt::transparent);
            QPainter painter(&image);
            painter.fillRect(2, 0, 2, high, amber);
            if (top)
                painter.fillRect(2, 0, 7, 2, amber);
            if (bottom)
                painter.fillRect(2, high - 2, 7, 2, amber);
            return image;
        };
        markerDefine(piece(false, false), m_targetMarker);
        markerDefine(piece(true, false), m_targetTop);
        markerDefine(piece(false, true), m_targetBottom);
    }
    for (int line = target.lineFrom; line <= target.lineTo && line < target.lineFrom + 5000; ++line)
        markerAdd(line, m_targetMarker);
    markerAdd(target.lineFrom, m_targetTop);
    if (target.lineTo < target.lineFrom + 5000)
        markerAdd(target.lineTo, m_targetBottom);
}

void toSqlText::setStatementLineNumbers(bool show)
{
    m_statementNumbers = show;
    if (show)
    {
        // asked again, for the numbers
        m_askedRevision = -1;
        m_parserTimer->start();
        return;
    }
    clearMarginText();
    setMarginWidth(STATEMENT_MARGIN, 0);
    m_statementMarginDigits = 0;
}

QString toSqlText::marginToolTip(int x) const
{
    // the margins lie side by side from the left edge, in their order
    int left = 0;
    for (int margin = 0; margin <= STATEMENT_MARGIN; ++margin)
    {
        const int width = marginWidth(margin);
        if (x >= left && x < left + width)
        {
            if (margin == 0)
                return tr("Line numbers of the file");
            if (margin == STATEMENT_MARGIN)
                return tr("Line numbers within each statement: the line Oracle names in an error and the debugger shows");
            return QString();
        }
        left += width;
    }
    return QString();
}

bool toSqlText::viewportEvent(QEvent *e)
{
    if (e->type() == QEvent::ToolTip)
    {
        const QHelpEvent *help = static_cast<QHelpEvent*>(e);
        const QString said = marginToolTip(help->pos().x());
        if (!said.isEmpty())
        {
            QToolTip::showText(help->globalPos(), said, viewport());
            return true;
        }
    }
    return super::viewportEvent(e);
}

#ifdef TORA_EXPERIMENTAL
bool toSqlText::showToolTip(toSqlText::ToolTipData const& t)
{
    int start_pos = SendScintilla(QsciScintilla::SCI_POSITIONFROMLINE, t.line);
    int end_pos   = SendScintilla(QsciScintilla::SCI_GETLINEENDPOSITION, t.line);

    int word_len = end_pos - start_pos;
    if (word_len <= 0)
        return false;

    char *buf = new char[word_len + 1];
    SendScintilla(SCI_GETTEXTRANGE, start_pos, end_pos, buf);
    QString word = convertTextS2Q(buf);

    std::unique_ptr <SQLLexer::Lexer> lexer(LexerFactTwoParmSing::Instance().create("OracleGuiLexer", "", "toSqlText::showToolTip"));
    lexer->setStatement(buf, word_len + 1);
    SQLLexer::Lexer::token_const_iterator i = lexer->begin();
    QString toolTipText;

    long offset = t.textPosition - start_pos;

    do
    {
	if (i->getPosition().getLinePos() > offset)
	    break;
	toolTipText  = i->getText();
	toolTipText += i->getPosition().toString();
	toolTipText += '(' + i->getTokenTypeName() + '/' + i->_mOrigTypeText + ')';
        i++;
    }
    while(i != lexer->end());

    QToolTip::showText(t.globalPos, toolTipText, viewport(), t.rect);

    delete[] buf;

    return true;
}
#endif

void toSqlText::process()
{
    // nothing has changed since the statements were asked for
    if (m_askedRevision == m_revision && m_askedKey == cutKey())
        return;
    requestCut();
}

int toSqlText::tabTextModes() const
{
    for (const QObject *above = parent(); above; above = above->parent())
        if (above->metaObject()->indexOfMethod("textModes()") >= 0)
        {
            int modes = 0;
            if (QMetaObject::invokeMethod(const_cast<QObject *>(above), "textModes", Qt::DirectConnection, Q_RETURN_ARG(int, modes)))
                return modes;
        }
    try
    {
        return toConnection::currentConnection(const_cast<toSqlText *>(this)).textModes();
    }
    catch (...)
    {
        // an editor without a connection
    }
    return 0;
}

/** Number the lines of each statement from 1, the statements in alternating colors.
 *  Only lines whose number or color changes are written: Scintilla moves the
 *  margin text with its line when lines are added or removed above. */
void toSqlText::processed(int serial, QList<int> ranges)
{
    if (serial != m_parseSerial)
        return; // asked again since
    m_cut = m_worker->statements(serial);
    m_cutRevision = m_askedRevision;
    m_cutKey = m_askedKey;
    // an answer for a text or a reading that is no more is not drawn
    // beside this text; the next request is on its way
    const bool current = statementsKnown();
    // Like the bind variables: no numbers beside a text this big
    if (m_statementNumbers && current)
        drawStatementNumbers(length() > 2 * 1024 * 1024 ? QList<int>() : ranges);
    ++m_answers;
    if (current)
        emit statementsFound();
    if (!m_waiting)
        return;
    // the statements of another reading: asked for again, the action waits
    // only if nothing it was asked under has changed
    if (!current && m_waitingRevision == m_revision && m_waitingKey == cutKey())
    {
        if (m_askedRevision != m_revision || !(m_askedKey == m_waitingKey))
            requestCut();
        return;
    }
    const std::function<void()> then = std::move(m_waiting);
    m_waiting = nullptr;
    emit waitingForStatements(false);
    // as it was asked: the same text, reading, cursor and selection
    if (current && m_waitingRevision == m_revision && m_waitingKey == m_cutKey && m_waitingCursor == SendScintilla(SCI_GETCURRENTPOS)
            && m_waitingAnchor == SendScintilla(SCI_GETANCHOR))
    {
        const toQuestion::Resumed asUser(m_waitingAct);
        then();
    }
    else
        Utils::toStatusMessage(tr("The text or the cursor has changed: nothing was run"), false, false);
}

void toSqlText::drawStatementNumbers(const QList<int> &ranges)
{
    const int count = lines();
    QList<int> number(count, 0), style(count, 0);
    int longest = 0;
    for (int i = 0; i + 1 < ranges.size(); i += 2)
    {
        const int from = qMax(ranges.at(i), 0), to = qMin(ranges.at(i + 1), count - 1);
        for (int line = from; line <= to; ++line)
        {
            number[line] = line - from + 1;
            style[line] = (i / 2) % 2 ? OneLineAlt : OneLine;
        }
        longest = qMax(longest, to - from + 1);
    }

    char current[32];
    for (int line = 0; line < count; ++line)
    {
        const QByteArray wanted = number.at(line) ? QByteArray::number(number.at(line)) : QByteArray();
        const long length = SendScintilla(SCI_MARGINGETTEXT, line, (long) 0);
        bool same = length == wanted.size();
        if (same && length > 0)
        {
            SendScintilla(SCI_MARGINGETTEXT, line, current);
            same = wanted == QByteArray(current, length)
                   && SendScintilla(SCI_MARGINGETSTYLE, line) == style.at(line);
        }
        if (same)
            continue;
        if (wanted.isEmpty())
            clearMarginText(line);
        else
            setMarginText(line, QString::fromLatin1(wanted), style.at(line));
    }

    const int digits = qMax(2, int(QString::number(longest).size()));
    if (digits != m_statementMarginDigits)
    {
        m_statementMarginDigits = digits;
        // where the bracket marks the statement its own numbers are not shown too
        if (bracketed())
            setMarginWidth(STATEMENT_MARGIN, 0);
        else
            setMarginWidth(STATEMENT_MARGIN, QString(digits + 1, QLatin1Char('0')));
    }
}

toSqlTextWorker::toSqlTextWorker(QObject *parent)
    : QObject(parent)
{
}

toSqlTextWorker::~toSqlTextWorker()
{
}

// getStatements works on the text it is given alone, so it may run here
void toSqlTextWorker::want(int serial)
{
    m_wanted = serial;
    m_giveUp = true;
}

QList<toScriptSplit::Statement> toSqlTextWorker::statements(int serial)
{
    QMutexLocker lock(&m_lock);
    return serial == m_serial ? m_statements : QList<toScriptSplit::Statement>();
}

void toSqlTextWorker::process(QString text, toSyntaxAnalyzer *analyzer, int serial, int dialect, int textModes, bool blankEnds)
{
    // asked again since: that request follows
    if (serial != m_wanted)
        return;
    m_giveUp = false;
    if (serial != m_wanted)
        return;
    QList<int> ranges;
    QList<toScriptSplit::Statement> statements;
    if (dialect >= 0)
    {
        toScriptSplit::Judging judging;
        judging.canceled = &m_giveUp;
        statements = toScriptSplit::splitUnrun(text, toScriptSplit::Dialect(dialect), textModes, blankEnds, &judging);
        static const char *const names[] = { "Oracle", "MySQL", "PostgreSQL" };
        if (!m_giveUp)
            for (const toScriptSplit::Judging::Late &each : std::as_const(judging.late))
                toLog::instance().append(QString::fromLatin1("Statement ends: no time left to judge the blank line %1 (%2, %3 and %4 characters "
                                                             "on its sides); taken for no end")
                                         .arg(each.line).arg(QLatin1String(names[qBound(0, dialect, 2)])).arg(each.before).arg(each.behind));
        // the client's own commands are not sent: no numbers
        for (const toScriptSplit::Statement &each : std::as_const(statements))
            if (!each.sqlplus)
                ranges << each.firstLine - 1 << each.lastLine - 1;
    }
    else if (analyzer)
    {
        // the "/" that ends a block is SQL*Plus's, not sent to the database:
        // no number, as the blank lines between statements. The analyzer
        // joins a statement on the very next line to the block: cut there.
        const QStringList lines = text.split('\n');
        for (const toSyntaxAnalyzer::statement &each : analyzer->getStatements(text))
        {
            int from = each.lineFrom;
            for (int line = each.lineFrom; line <= each.lineTo; ++line)
                if (lines.value(line).trimmed() == QLatin1String("/"))
                {
                    if (line > from)
                        ranges << from << line - 1;
                    from = line + 1;
                }
            // what follows the last "/", unless only blank lines
            int to = each.lineTo;
            while (to >= from && lines.value(to).trimmed().isEmpty())
                --to;
            if (to >= from)
                ranges << from << to;
        }
    }
    // given up on the way: what was cut is not the statements of the text
    if (m_giveUp || serial != m_wanted)
        return;
    {
        QMutexLocker lock(&m_lock);
        m_statements = statements;
        m_serial = serial;
    }
    toTestBarrier::at("editor.statements");
    emit processed(serial, ranges);
}

toHighlighterTypeButton::toHighlighterTypeButton(QWidget *parent, const char *name)
    : toToggleButton(ENUM_REF(toSqlText, HighlighterTypeEnum), parent, name)
{
    setToolTip(tr("How the editor in front colors its text. Click for the next way."));
    named();
}

toHighlighterTypeButton::toHighlighterTypeButton()
    : toToggleButton(ENUM_REF(toSqlText, HighlighterTypeEnum), NULL)
{
    setToolTip(tr("How the editor in front colors its text. Click for the next way."));
    named();
}

void toHighlighterTypeButton::named()
{
    // the keys are names of the code: the button says what they are for
    const QMetaEnum ways = ENUM_REF(toSqlText, HighlighterTypeEnum);
    QStringList labels;
    for (int i = 0; i < ways.keyCount(); ++i)
        switch (ways.value(i))
        {
            case toSqlText::None:
                labels << tr("Highlighting: off");
                break;
            case toSqlText::QsciSql:
                labels << tr("Highlighting: SQL");
                break;
            default:
                labels << tr("Highlighting: %1").arg(QString::fromLatin1(ways.key(i)));
        }
    setLabels(labels);
    // nothing to say before an editor has had the focus
    hide();
}

void toHighlighterTypeButton::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::EnabledChange && isEnabled())
        show();
    toToggleButton::changeEvent(e);
}

QColor toSqlText::lightCyan =  QColor(Qt::cyan).lighter(180);
QColor toSqlText::lightMagenta = QColor(Qt::magenta).lighter(180);


// The only instance, see core/tosingleton.h
template class toSingleton<toHighlighterTypeButton, toSingletonNoDestroy>;
