# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.


# PostgreSQL parser generated from the grammar of grammars-v4, see README.md,
# in the namespace toPgGrammar like the MySQL one. Included as
# "pggrammar/PostgreSQLParser.h".
set(_gen ${CMAKE_CURRENT_BINARY_DIR}/generated/pggrammar)
set(_base PostgreSQLLexerBase.cpp PostgreSQLLexerBase.h PostgreSQLParserBase.cpp PostgreSQLParserBase.h)
set(_grammars ${CMAKE_CURRENT_SOURCE_DIR}/PostgreSQLLexer.g4 ${CMAKE_CURRENT_SOURCE_DIR}/PostgreSQLParser.g4)
list(TRANSFORM _base PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE _baseSources)
set(_generated
  ${_gen}/PostgreSQLLexer.cpp ${_gen}/PostgreSQLLexer.h
  ${_gen}/PostgreSQLParser.cpp ${_gen}/PostgreSQLParser.h)
list(TRANSFORM _base PREPEND ${_gen}/ OUTPUT_VARIABLE _baseCopies)

add_custom_command(
  OUTPUT ${_generated} ${_baseCopies}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${_gen} -P ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake
  COMMAND ${ANTLR4_COMMAND} -Dlanguage=Cpp -package toPgGrammar -no-listener -no-visitor -Xexact-output-dir -o ${_gen} -lib ${_gen}
          ${_gen}/PostgreSQLLexer.g4 ${_gen}/PostgreSQLParser.g4
  DEPENDS ${_grammars} ${_baseSources} ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake ${CMAKE_CURRENT_SOURCE_DIR}/tora-changes.cmake
  COMMENT "Generating the PostgreSQL parser with ANTLR 4"
  VERBATIM)

add_library(pggrammar STATIC ${_generated} ${_baseCopies})
target_include_directories(pggrammar SYSTEM PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(pggrammar PUBLIC tora_antlr4_runtime)
set_target_properties(pggrammar PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
# As the PL/SQL parser: a generated source of several megabytes, whose
# debug information costs much memory and is of no use
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(pggrammar PRIVATE -g0 -w)
endif()
