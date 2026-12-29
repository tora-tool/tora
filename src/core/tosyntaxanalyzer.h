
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

#include <QtCore/QObject>
#include <QtGui/QColor>

#include <Qsci/qscilexersql.h>

class toSqlText;
class QsciLexer;
class toStylesMap;

/** provides two "independent" functionalities:
 * - lexer (used for syntax highlighting)
 * - pseudo-parser (used to get beginning and the and of the SQL statement)
 */
class toSyntaxAnalyzer : public QObject
{
        Q_OBJECT;
        friend class toSqlText;
    public:
        /** Indicates type of statement - DDL/DML or PLSQL block
            This is later used when deciding if trailing semicolon should
            be removed or not before executing.
         */
        enum statementClassEnum
        {
            UNKNOWN,
            SELECT,		// SELECT/WITH - this one shows data grid with result
            DML,		// INSERT/UPDATE/DELETE/MERGE
            DDL,        // CREATE
            PLSQL,      // DECLARE/BEGIN ...
            OTHER,      // ALTER SESSION ..., ANALYZE, SET ROLE, EXPLAIN
            SQLPLUS,		// sqlplus command
            COMMENT     // not a statement Class(type) but special type of firstWord
        };
        Q_ENUM(statementClassEnum)

        //! This enum defines the meanings of the different styles used by the
        //! SQL lexer. This enum is copied from QsciLexerSQL
        enum WordClassEnum
        {
            //! The default.  - not used at all - or used for whitespace only
            Default = QsciLexerSQL::Default,

            //! A comment.
            Comment = QsciLexerSQL::Comment,

            //! A line comment.
            ////CommentLine = 2,                    - not used, see Comment

            //! A JavaDoc/Doxygen style comment.
            ////CommentDoc = 3,                     - not used, see Comment

            //! A number.
            Number = QsciLexerSQL::Number,

            //! A keyword.
            Keyword = QsciLexerSQL::Keyword,

            //! A double-quoted string.
            DoubleQuotedString = 6,

            //! A single-quoted string.
            SingleQuotedString = QsciLexerSQL::SingleQuotedString,

            //! An SQL*Plus keyword.
            PlusKeyword = QsciLexerSQL::PlusKeyword,

            //! An SQL*Plus prompt.
            PlusPrompt = QsciLexerSQL::PlusPrompt,

            //! An operator.
            Operator = QsciLexerSQL::Operator,

            //! An identifier
            Identifier = QsciLexerSQL::Identifier,

            //! An SQL*Plus comment.
            ////PlusComment = 13,                 - not used, see Comment

            //! A '#' line comment.
            ////CommentLineHash = 15,             - not used, see Comment

            //! A JavaDoc/Doxygen keyword.        - not used, see Comment
            ////CommentDocKeyword = 17,

            //! A JavaDoc/Doxygen keyword error.  - not used, see Comment
            ////CommentDocKeywordError = 18,

            //! A keyword defined in keyword set number 5.  The class must be
            //! sub-classed and re-implement keywords() to make use of this style.
            KeywordSet5 = 19,

            //! A keyword defined in keyword set number 6.  The class must be
            //! sub-classed and re-implement keywords() to make use of this style.
            ////KeywordSet6 = 20,               - the style number is used for bind variables
            BindVariable = 20,

            //! A keyword defined in keyword set number 7.  The class must be
            //! sub-classed and re-implement keywords() to make use of this style.
            ////KeywordSet7 = 21,

            //! A keyword defined in keyword set number 8.  The class must be
            //! sub-classed and re-implement keywords() to make use of this style.
            ////KeywordSet8 = 22,

            //! A quoted identifier.
            QuotedIdentifier = QsciLexerSQL::QuotedIdentifier
        };
        Q_ENUM(WordClassEnum)

        /* statements is represented only by lines range */
        class statement
        {
            public:
                int lineFrom, lineTo;
                int posFrom, posTo;
                QString sql, firstWord;
                statementClassEnum statementType;
                /** No statement was found where one was asked for; the lines
                 * and the rest say nothing then. refused: and the user was
                 * told why. */
                bool none = false, refused = false;
                /** refused: what the user is told; the sql_mode one when empty */
                QString why;
                /** none, because the statements of the text as it stands
                 * now are still being found: to be asked again */
                bool pending = false;
                /** Part of its lines only (two statements on a line): the
                 * characters from columnFrom on lineFrom to columnTo on
                 * lineTo; -1 for the whole lines. */
                int columnFrom = -1, columnTo = -1;
                /** sql is what is to be sent, as a script's statement is cut:
                 * not to be read again from the positions, which are those
                 * of the text in the editor, its terminator included. */
                bool sqlGiven = false;
                /** Oracle: a block with no line holding "/" behind it, sent
                 * with all the text to this line (from 1); 0 for any other */
                int unclosedTo = 0;
                /** A blank line (from 1) that stood in its code where no
                 *  blank line ends a statement; 0 for none */
                int blankInside = 0;
                /** The assistant's: not run where the server sees more than
                 * one statement in it (toEventQuery::setOneStatement) */
                bool one = false;
                /** Not a statement of the editor's text (the assistant's own,
                 * made from its text): the lines and positions say nothing,
                 * and nothing in the editor is selected for it. */
                bool notInEditor = false;
                statement();
                statement(unsigned lf, unsigned lt);
                statement& operator=(statement const& other);
        };

        typedef QList<statement> statementList;

        //toSyntaxAnalyzer(toSqlText *parent);
        toSyntaxAnalyzer(QObject *parent);
        virtual ~toSyntaxAnalyzer();

        QColor getColor(WordClassEnum type) const;

        /*
         * this method should be "stateless" can be called from "both" threads
         */
        virtual statementList getStatements(QString const& text) = 0;

        virtual statement getStatementAt(unsigned line, unsigned linePos) = 0;

        /** Where the statement behind "of" begins, one that would be refused
         *  too; false when there is none, or when this analyzer cannot tell. */
        virtual bool statementAfter(const statement &of, int &line, int &column)
        {
            Q_UNUSED(of); Q_UNUSED(line); Q_UNUSED(column);
            return false;
        }
        /** Whether statementAfter() answers at all */
        virtual bool knowsNext() const { return false; }

        virtual QsciLexer* createLexer(QObject *parent = 0) = 0;

        virtual void sanitizeStatement(statement&) = 0;

        /** What is said of a statement that is refused */
        static QString modeUnread();
        /** ... and of one with no written end above a block or routine */
        static QString unendedAbove(int line, int unitLine);
        static QString routineUnended(int line);
        static QString unendedAboveDelimiter(int line, int delimiterLine);
    private:
        /** Colors allocated for the different @ref wordClass values.
         */
        QMap<WordClassEnum, QColor> Colors;

};
