# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Adapt the target neutral grammars for the C++ target, as upstream's
# Cpp/transformGrammar.py does: the header of each base class goes in, and
# "this." of the predicates becomes "this->". Nothing else changes.
# The base classes are copied beside them into the namespace toMySqlGrammar,
# which ANTLR is told to use for the generated classes: TOra has an editor
# lexer of its own called MySQLLexer. Usage:
#   cmake -DIN=<dir with the .g4 files> -DOUT=<dir to write to> -P prepare.cmake

foreach(_kind Lexer Parser)
  string(TOLOWER ${_kind} _lower)
  file(READ ${IN}/MySQL${_kind}.g4 _grammar)
  string(FIND "${_grammar}" "// Insert here @header for ${_lower}." _found)
  if(_found EQUAL -1)
    message(FATAL_ERROR "MySQL${_kind}.g4 has no place for the @header; see README.md of extlibs/mysql-grammar")
  endif()
  string(REPLACE "// Insert here @header for ${_lower}." "@header {#include \"MySQL${_kind}Base.h\"}" _grammar "${_grammar}")
  string(REPLACE "this." "this->" _grammar "${_grammar}")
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
  file(WRITE ${OUT}/${_file} "${_head}\nnamespace toMySqlGrammar {\n${_tail}\n} // namespace toMySqlGrammar\n")
endforeach()
