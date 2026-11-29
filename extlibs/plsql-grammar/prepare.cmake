# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Adapt the target neutral grammars for the C++ target, as upstream's
# Cpp/transformGrammar.py does. Usage:
#   cmake -DIN=<dir with the .g4 files> -DOUT=<dir to write to> -P prepare.cmake
foreach(_kind Lexer Parser)
  string(TOLOWER ${_kind} _lower)
  file(READ ${IN}/PlSql${_kind}.g4 _grammar)
  string(REPLACE "// Insert here @header for C++ ${_lower}." "@header {#include \"PlSql${_kind}Base.h\"}" _grammar "${_grammar}")
  string(REPLACE "this." "this->" _grammar "${_grammar}")
  if(_kind STREQUAL "Parser")
    # TOra's one change to the grammar: more keywords that can be names, see
    # README.md. They become a rule of their own, which regular_id refers to.
    file(STRINGS ${IN}/extra-names.txt _names REGEX "^[A-Z]")
    list(JOIN _names "\n    | " _alternatives)
    set(_anchor "regular_id\n    : non_reserved_keywords_pre12c")
    string(FIND "${_grammar}" "${_anchor}" _found)
    if(_found EQUAL -1)
      message(FATAL_ERROR "The rule regular_id of PlSqlParser.g4 does not start as expected; see README.md of extlibs/plsql-grammar")
    endif()
    string(REPLACE "${_anchor}" "regular_id\n    : tora_extra_names\n    | non_reserved_keywords_pre12c" _grammar "${_grammar}")
    string(APPEND _grammar "\n// Added by prepare.cmake from extra-names.txt\ntora_extra_names\n    : ${_alternatives}\n    ;\n")
  endif()
  file(WRITE ${OUT}/PlSql${_kind}.g4 "${_grammar}")
endforeach()
