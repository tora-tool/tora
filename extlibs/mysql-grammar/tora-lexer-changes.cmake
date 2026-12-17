# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# TOra's changes to MySQLLexer.g4, applied at build time by prepare.cmake
# to its copy of the grammar (in which "this." is "this->" already); the
# vendored file stays unmodified. They are what finding the end of a
# statement needs of the tokens: a semicolon inside a text, a name or a
# comment must never show as a token of its own. See README.md.

# A text in quotes. Upstream lets the match end at a quote that the
# backslash before it escapes, when the text would stay open otherwise:
# 'C:\'; select 2 gave a text and a semicolon in every mode. With escapes
# on a backslash now always takes the character after it.
# A text or a name that is never closed is one token to the end.
tora_change([==[DOUBLE_QUOTED_TEXT
    : (
        DOUBLE_QUOTE (({this->isDoubleQuotedText()}? '\\')? .)*? DOUBLE_QUOTE
    )+
    ;

SINGLE_QUOTED_TEXT
    : (
        SINGLE_QUOTE (({this->isSingleQuotedText()}? '\\')? .)*? SINGLE_QUOTE
    )+
    ;
]==] [==[DOUBLE_QUOTED_TEXT
    : (
        DOUBLE_QUOTE ({this->isDoubleQuotedText()}? '\\' . | {!this->isDoubleQuotedText()}? '\\' | ~["\\])* DOUBLE_QUOTE
    )+
    ;

SINGLE_QUOTED_TEXT
    : (
        SINGLE_QUOTE ({this->isSingleQuotedText()}? '\\' . | {!this->isSingleQuotedText()}? '\\' | ~['\\])* SINGLE_QUOTE
    )+
    ;

TORA_OPEN_TAIL
    : DOUBLE_QUOTE ({this->isDoubleQuotedText()}? '\\' . | {!this->isDoubleQuotedText()}? '\\' | ~["\\])* '\\'? EOF
    | [nN]? SINGLE_QUOTE ({this->isSingleQuotedText()}? '\\' . | {!this->isSingleQuotedText()}? '\\' | ~['\\])* '\\'? EOF
    | BACK_TICK ( BACK_TICK BACK_TICK | ~[`] )* EOF
    ;
]==])

# A comment that is never closed: upstream's rule stops at the first
# asterisk or slash in it.
tora_change([==[INVALID_BLOCK_COMMENT
    : '/*' ~[*/]* EOF -> channel(HIDDEN)
    ;]==] [==[INVALID_BLOCK_COMMENT
    : '/*' ((~[!*] | '*'+ ~[*/]) (~'*' | '*'+ ~[*/])* '*'* | '*'*) EOF -> channel(HIDDEN)
    ;]==])

# For reading a script: a comment the server may run, /*! ... */ and
# MariaDB's /*M! ... */, is one token whatever the server's version, as
# the client reads it: nothing in it ends a statement. What it holds is
# read apart by whoever asks. (The predicate stands behind the first
# characters: one at the beginning of a rule keeps the lexer from
# remembering how a token may begin, and every token is slow.)
tora_change([==[options {
    superClass = MySQLLexerBase;
}]==] [==[options {
    superClass = MySQLLexerBase;
}

@members {
// reading a script for where its statements end
bool toraScript = false;
}]==])
tora_change([==[VERSION_COMMENT_START
    : ('/*!' DIGITS) (]==] [==[TORA_EXECUTABLE_COMMENT
    : '/*' 'M'? '!' {this->toraScript}? .*? '*/' -> channel(HIDDEN)
    ;

TORA_OPEN_EXECUTABLE_COMMENT
    : '/*' 'M'? '!' {this->toraScript}? (~'*' | '*'+ ~[*/])* '*'* EOF -> channel(HIDDEN)
    ;

VERSION_COMMENT_START
    : ('/*!' DIGITS) (]==])

# A character no rule begins with is a token, which the parser refuses.
# The lexer otherwise reports it and passes over it and the character
# after it, and a quote lost that way moves every text behind it. The last
# rule, and without a condition: one behind its first character would keep
# the lexer from remembering how any token begins.
tora_change([==[fragment DOUBLE_DASH
    : '--'
    ;]==] [==[TORA_UNKNOWN
    : .
    ;

fragment DOUBLE_DASH
    : '--'
    ;]==])
