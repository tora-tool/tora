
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


#pragma once

#include "parsing/TokenAttr.hpp"

#include "antlr4-runtime.h"

#include <string_view>
#include <vector>

/** Base class of the ANTLR 4 lexers used by the editor.
 *
 *  It provides the lookahead tests the grammars use as semantic predicates
 *  and records the block context a grammar action assigns to a token.
 *
 *  Inside a predicate LA(1) is the first character not matched yet and
 *  LA(-1) the last one matched.
 */
class toGuiLexerBase : public antlr4::Lexer
{
    public:
        typedef SQLLexer::BlkCtx::BlockContextEnum BlockContextEnum;

        explicit toGuiLexerBase(antlr4::CharStream *input)
            : antlr4::Lexer(input)
        {
        }

        /** Block context of the token with the given index in the token stream. */
        BlockContextEnum blockContext(size_t tokenIndex) const
        {
            return tokenIndex < m_blockContexts.size() ? m_blockContexts[tokenIndex] : SQLLexer::BlkCtx::NONE;
        }

        std::unique_ptr<antlr4::Token> nextToken() override
        {
            m_pendingBlockContext = SQLLexer::BlkCtx::NONE;
            std::unique_ptr<antlr4::Token> token = antlr4::Lexer::nextToken();
            m_blockContexts.push_back(m_pendingBlockContext);
            return token;
        }

        void reset() override
        {
            antlr4::Lexer::reset();
            m_blockContexts.clear();
            m_pendingBlockContext = SQLLexer::BlkCtx::NONE;
        }

    protected:
        /** To be called from a grammar action of the rule matching the token. */
        void setBlockContext(BlockContextEnum context)
        {
            m_pendingBlockContext = context;
        }

        /** The token being matched starts in the first column. */
        bool atLineStart() const
        {
            return tokenStartCharPositionInLine == 0;
        }

        /** The token being matched is preceded by a line end and optional
         *  spaces or tabs. False on the first line of the input.
         *  Only valid as the first element of a rule.
         */
        bool afterNewlineAndSpaces()
        {
            ssize_t i = -1;
            while (isBlank(_input->LA(i)))
                --i;
            return isNewline(_input->LA(i));
        }

        /** The next character is a line end or the end of the input. */
        bool atLineEnd()
        {
            size_t c = _input->LA(1);
            return isNewline(c) || c == antlr4::IntStream::EOF;
        }

        bool aheadChar(char32_t expected)
        {
            return _input->LA(1) == expected;
        }

        /** Optional spaces or tabs, then the given character. */
        bool aheadSpacesThen(char32_t expected)
        {
            return _input->LA(skipBlanks(1)) == expected;
        }

        /** Optional spaces or tabs, then a line end. Not true at the end of the input. */
        bool aheadSpacesThenNewline()
        {
            return isNewline(_input->LA(skipBlanks(1)));
        }

        /** One or more spaces or tabs, then the given upper case word (as a prefix). */
        bool aheadSpaceThenWord(std::string_view word)
        {
            ssize_t i = skipBlanks(1);
            return i > 1 && aheadWordAt(i, word);
        }

        /** One or more spaces, tabs or line ends, then the given upper case word (as a prefix). */
        bool aheadWhiteThenWord(std::string_view word)
        {
            ssize_t i = 1;
            while (isBlank(_input->LA(i)) || isNewline(_input->LA(i)))
                ++i;
            return i > 1 && aheadWordAt(i, word);
        }

        /** The next character is a space, a tab, a line end or the end of the input. */
        bool aheadWhiteOrEof()
        {
            size_t c = _input->LA(1);
            return isBlank(c) || isNewline(c) || c == antlr4::IntStream::EOF;
        }

        /** The current line is terminated by a line end, not by the end of the input. */
        bool aheadNewlineBeforeEof()
        {
            for (ssize_t i = 1; ; ++i)
            {
                size_t c = _input->LA(i);
                if (isNewline(c))
                    return true;
                if (c == antlr4::IntStream::EOF)
                    return false;
            }
        }

        /** The quote just matched closes a q'[...]' literal: it follows the
         *  delimiter that pairs with the one opening the literal.
         */
        bool isQQuoteEnd()
        {
            const ssize_t current = static_cast<ssize_t>(_input->index());
            ssize_t opening = static_cast<ssize_t>(tokenStartCharIndex) + 2;   // q'[
            size_t first = _input->LA(static_cast<ssize_t>(tokenStartCharIndex) - current);
            if (first == U'N' || first == U'n')
                ++opening;                                                       // nq'[
            const ssize_t closing = current - 2;
            if (closing <= opening)
                return false;
            size_t open = _input->LA(opening - current);
            size_t close = _input->LA(closing - current);
            switch (open)
            {
                case U'[': return close == U']';
                case U'{': return close == U'}';
                case U'<': return close == U'>';
                case U'(': return close == U')';
                default:   return close == open;
            }
        }

        /** The q'[ just matched (LA(-1) is its delimiter) is closed somewhere ahead. */
        bool aheadQQuoteEnd()
        {
            size_t close = _input->LA(-1);
            switch (close)
            {
                case U'[': close = U']'; break;
                case U'{': close = U'}'; break;
                case U'<': close = U'>'; break;
                case U'(': close = U')'; break;
                default: break;
            }
            for (ssize_t i = 1; ; ++i)
            {
                size_t c = _input->LA(i);
                if (c == antlr4::IntStream::EOF)
                    return false;
                if (c == close && _input->LA(i + 1) == U'\'')
                    return true;
            }
        }

        /** The '$' just matched ends a dollar quoted string: the tag between
         *  it and the '$' before it is the tag the string was opened with.
         */
        bool isDollarQuoteEnd()
        {
            const ssize_t current = static_cast<ssize_t>(_input->index());
            const ssize_t start = static_cast<ssize_t>(tokenStartCharIndex);
            // Length of the opening delimiter, including both '$'
            ssize_t length = 2;
            while (_input->LA(start + length - 1 - current) != U'$')
                ++length;
            // The closing delimiter ends at the character just matched
            const ssize_t closing = current - length;
            if (closing < start + length || _input->LA(closing - current) != U'$')
                return false;
            for (ssize_t i = 1; i < length - 1; ++i)
                if (_input->LA(start + i - current) != _input->LA(closing + i - current))
                    return false;
            return true;
        }

    private:
        static bool isBlank(size_t c)
        {
            return c == U' ' || c == U'\t';
        }

        static bool isNewline(size_t c)
        {
            return c == U'\n' || c == U'\r';
        }

        ssize_t skipBlanks(ssize_t i)
        {
            while (isBlank(_input->LA(i)))
                ++i;
            return i;
        }

        bool aheadWordAt(ssize_t i, std::string_view word)
        {
            for (char expected : word)
            {
                size_t c = _input->LA(i++);
                if (c >= U'a' && c <= U'z')
                    c -= U'a' - U'A';
                if (c != static_cast<size_t>(expected))
                    return false;
            }
            return true;
        }

        std::vector<BlockContextEnum> m_blockContexts;
        BlockContextEnum m_pendingBlockContext = SQLLexer::BlkCtx::NONE;
};
