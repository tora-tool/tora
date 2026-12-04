# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.


# Adapt the target neutral grammars for the C++ target, as upstream's
# Cpp/transformGrammar.py does: the header of each base class goes in, and
# "this." of the predicates becomes "this->". The base classes are copied
# beside them into the namespace toPgGrammar, which ANTLR is told to use for
# the generated classes, as for the MySQL grammar. TOra's changes to the
# parser grammar are in tora-changes.cmake, and one is made to the base
# classes; README.md describes them. Usage:
#   cmake -DIN=<dir with the .g4 files> -DOUT=<dir to write to> -P prepare.cmake

# For tora-changes.cmake: replace a text that must occur exactly once
function(tora_change _old _new)
  string(FIND "${_grammar}" "${_old}" _first)
  string(FIND "${_grammar}" "${_old}" _last REVERSE)
  if(_first EQUAL -1 OR NOT _first EQUAL _last)
    message(FATAL_ERROR "tora-changes.cmake: this text is not in PostgreSQLParser.g4 exactly once; see README.md of extlibs/postgresql-grammar:\n${_old}")
  endif()
  string(REPLACE "${_old}" "${_new}" _grammar "${_grammar}")
  set(_grammar "${_grammar}" PARENT_SCOPE)
endfunction()

foreach(_kind Lexer Parser)
  string(TOLOWER ${_kind} _lower)
  file(READ ${IN}/PostgreSQL${_kind}.g4 _grammar)
  string(FIND "${_grammar}" "// Insert here @header for C++ ${_lower}." _found)
  if(_found EQUAL -1)
    message(FATAL_ERROR "PostgreSQL${_kind}.g4 has no place for the @header; see README.md of extlibs/postgresql-grammar")
  endif()
  string(REPLACE "// Insert here @header for C++ ${_lower}." "@header {#include \"PostgreSQL${_kind}Base.h\"}" _grammar "${_grammar}")
  string(REPLACE "this." "this->" _grammar "${_grammar}")
  if(_kind STREQUAL "Parser")
    include(${IN}/tora-changes.cmake)
  endif()
  file(WRITE ${OUT}/PostgreSQL${_kind}.g4 "${_grammar}")
endforeach()

foreach(_file PostgreSQLLexerBase.h PostgreSQLLexerBase.cpp PostgreSQLParserBase.h PostgreSQLParserBase.cpp)
  file(STRINGS ${IN}/${_file} _lines)
  file(READ ${IN}/${_file} _text)
  if(_file STREQUAL "PostgreSQLLexerBase.cpp")
    # A letter above U+00FF in a name. Upstream asks std::iswalpha about
    # the code point cut to a char, which turns most of them away; the
    # server takes any character outside ASCII in a name (scan.l:
    # ident_start includes \200-\377, the bytes of UTF-8), and so does TOra.
    set(_was "return std::iswalpha(static_cast<char>(this->getInputStream()->LA(-1)));")
    string(FIND "${_text}" "${_was}" _found)
    if(_found EQUAL -1)
      message(FATAL_ERROR "PostgreSQLLexerBase.cpp: CharIsLetter has changed; see README.md of extlibs/postgresql-grammar")
    endif()
    string(REPLACE "${_was}" "return true;" _text "${_text}")
  endif()
  # the namespace opens after the last #include or #pragma
  set(_last "")
  foreach(_line IN LISTS _lines)
    if(_line MATCHES "^#(include|pragma)")
      set(_last "${_line}")
    endif()
  endforeach()
  if(_last STREQUAL "")
    message(FATAL_ERROR "${_file} has no #include or #pragma; see README.md of extlibs/postgresql-grammar")
  endif()
  string(FIND "${_text}" "${_last}" _at REVERSE)
  string(LENGTH "${_last}" _length)
  math(EXPR _at "${_at} + ${_length}")
  string(SUBSTRING "${_text}" 0 ${_at} _head)
  string(SUBSTRING "${_text}" ${_at} -1 _tail)
  file(WRITE ${OUT}/${_file} "${_head}\nnamespace toPgGrammar {\n${_tail}\n} // namespace toPgGrammar\n")
endforeach()
