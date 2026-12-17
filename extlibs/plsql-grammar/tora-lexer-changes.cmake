# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# TOra's changes to PlSqlLexer.g4, applied at build time by prepare.cmake
# to its copy of the grammar; the vendored file stays unmodified. They are
# what finding the end of a statement needs of the tokens: a semicolon or
# a slash inside a text, a name or a comment must never show as a token of
# its own. See README.md, "Change 3".

# nq'[...]', the national form of q'[...]': upstream reads "nq" as a name
# and the rest as an ordinary text, which ends at the first quote in it.
# A text, a quoted name or a comment that is never closed: upstream gives
# its characters one by one, so that what it holds looks like code. It is
# one token to the end of the text.
tora_change([==[DELIMITED_ID: '"' (~ [\u0000"] | '"' '"')+ '"';
]==] [==[DELIMITED_ID: '"' (~ [\u0000"] | '"' '"')+ '"';

TORA_NCHAR_STRING_PERL: 'N' 'Q' '\'' ~[ \t\r\n] .*? . '\'' {this->ToraIsNQQuoteDelimiter()}? -> type(NATIONAL_CHAR_STRING_LIT);

TORA_OPEN_TAIL
    : 'N'? 'Q' '\'' {this->ToraIsOpenQQuote()}? [\u0000-\u{10FFFF}]*
    | 'N'? '\'' (~'\'' | '\'' '\'')* EOF
    | '"' (~'"' | '"' '"')* EOF
    ;
]==])

tora_change([==[MULTI_LINE_COMMENT  : '/*' .*? '*/'                    -> channel(HIDDEN);
]==] [==[MULTI_LINE_COMMENT  : '/*' .*? '*/'                    -> channel(HIDDEN);
TORA_OPEN_COMMENT   : '/*' (~'*' | '*'+ ~[*/])* '*'* EOF      -> type(TORA_OPEN_TAIL);
]==])

tora_change([==[options {
    superClass = PlSqlLexerBase;
    caseInsensitive = true;
}]==] [==[options {
    superClass = PlSqlLexerBase;
    caseInsensitive = true;
}

@members {
// Reading a script for where its statements end. REM and PROMPT lines
// are no tokens of their own then: whether such a line is a command of
// SQL*Plus depends on where a statement begins, which the reader of the
// script decides.
bool toraScript = false;

// nq'[...]': IsQQuoteDelimiter() of the base class, one character on
bool ToraIsNQQuoteDelimiter()
{
    const ssize_t offset = static_cast<ssize_t>(tokenStartCharIndex) + 3 - static_cast<ssize_t>(getCharIndex());
    return ToraQuoteCloser(_input->LA(offset)) == _input->LA(-2);
}

// behind q': whether no closing delimiter and quote follow anywhere
bool ToraIsOpenQQuote()
{
    const size_t opening = _input->LA(1);
    if (opening == antlr4::IntStream::EOF || opening == ' ' || opening == '\t' || opening == '\r' || opening == '\n')
        return false;
    const size_t closing = ToraQuoteCloser(opening);
    for (ssize_t i = 2;; ++i)
    {
        const size_t c = _input->LA(i);
        if (c == antlr4::IntStream::EOF)
            return true;
        if (c == closing && _input->LA(i + 1) == '\'')
            return false;
    }
}

size_t ToraQuoteCloser(size_t opening)
{
    switch (opening)
    {
        case '[': return ']';
        case '{': return '}';
        case '<': return '>';
        case '(': return ')';
        default: return opening;
    }
}
}]==])

# REM and PROMPT at the beginning of a line, see toraScript above
tora_change([==['REM' {this->IsNewlineAtPos(-4)}?]==] [==['REM' {!this->toraScript && this->IsNewlineAtPos(-4)}?]==])
tora_change([==['PRO' {this->IsNewlineAtPos(-4)}?]==] [==['PRO' {!this->toraScript && this->IsNewlineAtPos(-4)}?]==])

# A character no rule begins with is a token, which the parser refuses.
# The lexer otherwise passes over it and the character after it, and a
# quote lost that way moves every text behind it.
tora_change([==[SPACES: [ \t\r\n\u3000]+ -> channel(HIDDEN);
]==] [==[SPACES: [ \t\r\n\u3000]+ -> channel(HIDDEN);

// The last rule, and without a condition: one behind its first character
// would keep the lexer from remembering how any token begins.
TORA_UNKNOWN: .;
]==])
