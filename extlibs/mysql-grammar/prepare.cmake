# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Adapt the target neutral grammars for the C++ target, as upstream's
# Cpp/transformGrammar.py does: the header of each base class goes in, and
# "this." of the predicates becomes "this->". One thing else changes, and is
# marked below.
# The base classes are copied beside them into the namespace toMySqlGrammar,
# which ANTLR is told to use for the generated classes: TOra has an editor
# lexer of its own called MySQLLexer. Usage:
#   cmake -DIN=<dir with the .g4 files> -DOUT=<dir to write to> -P prepare.cmake

# For tora-lexer-changes.cmake: replace a text that must occur exactly once
function(tora_change _old _new)
  string(FIND "${_grammar}" "${_old}" _first)
  string(FIND "${_grammar}" "${_old}" _last REVERSE)
  if(_first EQUAL -1 OR NOT _first EQUAL _last)
    message(FATAL_ERROR "tora-lexer-changes.cmake: this text is not in MySQLLexer.g4 exactly once; see README.md of extlibs/mysql-grammar:\n${_old}")
  endif()
  string(REPLACE "${_old}" "${_new}" _grammar "${_grammar}")
  set(_grammar "${_grammar}" PARENT_SCOPE)
endfunction()

foreach(_kind Lexer Parser)
  string(TOLOWER ${_kind} _lower)
  file(READ ${IN}/MySQL${_kind}.g4 _grammar)
  string(FIND "${_grammar}" "// Insert here @header for ${_lower}." _found)
  if(_found EQUAL -1)
    message(FATAL_ERROR "MySQL${_kind}.g4 has no place for the @header; see README.md of extlibs/mysql-grammar")
  endif()
  string(REPLACE "// Insert here @header for ${_lower}." "@header {#include \"MySQL${_kind}Base.h\"}" _grammar "${_grammar}")
  string(REPLACE "this." "this->" _grammar "${_grammar}")
  if(_kind STREQUAL "Lexer")
    # TOra's changes to the tokens, see README.md
    include(${IN}/tora-lexer-changes.cmake)
  endif()
  file(WRITE ${OUT}/MySQL${_kind}.g4 "${_grammar}")
endforeach()

foreach(_file MySQLLexerBase.h MySQLLexerBase.cpp MySQLParserBase.h MySQLParserBase.cpp SqlMode.h SqlModes.h SqlModes.cpp)
  file(STRINGS ${IN}/${_file} _lines)
  file(READ ${IN}/${_file} _text)
  # the namespace opens after the last #include or #pragma
  set(_last "")
  foreach(_line IN LISTS _lines)
    if(_line MATCHES "^#(include|pragma)")
      set(_last "${_line}")
    endif()
  endforeach()
  if(_last STREQUAL "")
    message(FATAL_ERROR "${_file} has no #include or #pragma; see README.md of extlibs/mysql-grammar")
  endif()
  string(FIND "${_text}" "${_last}" _at REVERSE)
  string(LENGTH "${_last}" _length)
  math(EXPR _at "${_at} + ${_length}")
  string(SUBSTRING "${_text}" 0 ${_at} _head)
  string(SUBSTRING "${_text}" ${_at} -1 _tail)
  if(_file STREQUAL "MySQLLexerBase.cpp")
    # TOra's one change: with ANSI_QUOTES a double quote delimits a name,
    # and in a name a backslash is a character like any other (as the
    # server has it); upstream lets it take the closing quote
    set(_upstream "bool MySQLLexerBase::isDoubleQuotedText() { return !this->isSqlModeActive(SqlMode::NoBackslashEscapes); }")
    string(FIND "${_tail}" "${_upstream}" _found)
    if(_found EQUAL -1)
      message(FATAL_ERROR "MySQLLexerBase.cpp: isDoubleQuotedText() is not as prepare.cmake expects; see README.md of extlibs/mysql-grammar")
    endif()
    string(REPLACE "${_upstream}"
           "bool MySQLLexerBase::isDoubleQuotedText() { return !this->isSqlModeActive(SqlMode::NoBackslashEscapes) && !this->isSqlModeActive(SqlMode::AnsiQuotes); }"
           _tail "${_tail}")
    # upstream leaves justEmittedDot unset until the first dot is emitted;
    # emit() reads it before that
    set(_upstream "    this->inVersionComment = false;\n}")
    string(FIND "${_tail}" "${_upstream}" _found)
    if(_found EQUAL -1)
      message(FATAL_ERROR "MySQLLexerBase.cpp: the constructor is not as prepare.cmake expects; see README.md of extlibs/mysql-grammar")
    endif()
    string(REPLACE "${_upstream}" "    this->inVersionComment = false;\n    this->justEmittedDot = false;\n}" _tail "${_tail}")
    # emitDot() queued a copy of the token it made with new and dropped the
    # original: the queue now owns that token
    set(_upstream "pendingTokens.push(std::make_unique<antlr4::CommonToken>(t));")
    string(FIND "${_tail}" "${_upstream}" _found)
    if(_found EQUAL -1)
      message(FATAL_ERROR "MySQLLexerBase.cpp: emitDot() is not as prepare.cmake expects; see README.md of extlibs/mysql-grammar")
    endif()
    string(REPLACE "${_upstream}" "pendingTokens.push(std::unique_ptr<antlr4::CommonToken>(t));" _tail "${_tail}")
  endif()
  file(WRITE ${OUT}/${_file} "${_head}\nnamespace toMySqlGrammar {\n${_tail}\n} // namespace toMySqlGrammar\n")
endforeach()
