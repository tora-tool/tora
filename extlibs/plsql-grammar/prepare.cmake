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

# For tora-changes.cmake: replace a text that must occur exactly once, append rules
function(tora_change _old _new)
  string(FIND "${_grammar}" "${_old}" _first)
  string(FIND "${_grammar}" "${_old}" _last REVERSE)
  if(_first EQUAL -1 OR NOT _first EQUAL _last)
    message(FATAL_ERROR "tora-changes.cmake, tora-lexer-changes.cmake: this text is not in the grammar exactly once; see README.md of extlibs/plsql-grammar:\n${_old}")
  endif()
  string(REPLACE "${_old}" "${_new}" _grammar "${_grammar}")
  set(_grammar "${_grammar}" PARENT_SCOPE)
endfunction()
function(tora_add _rules)
  set(_grammar "${_grammar}\n// Added by tora-changes.cmake\n${_rules}" PARENT_SCOPE)
endfunction()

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
    # TOra's changes to the rules, see README.md
    include(${IN}/tora-changes.cmake)
  else()
    # TOra's changes to the tokens, see README.md, "Change 3"
    include(${IN}/tora-lexer-changes.cmake)
  endif()
  file(WRITE ${OUT}/PlSql${_kind}.g4 "${_grammar}")
endforeach()
