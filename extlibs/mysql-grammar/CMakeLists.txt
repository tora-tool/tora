# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# MySQL parser generated from Oracle's ANTLR grammar, see README.md
# in a folder and a namespace of their own: TOra has an editor lexer called
# MySQLLexer. Included as "mysqlgrammar/MySQLParser.h".
set(_gen ${CMAKE_CURRENT_BINARY_DIR}/generated/mysqlgrammar)
set(_base MySQLLexerBase.cpp MySQLLexerBase.h MySQLParserBase.cpp MySQLParserBase.h SqlMode.h SqlModes.cpp SqlModes.h)
set(_grammars ${CMAKE_CURRENT_SOURCE_DIR}/MySQLLexer.g4 ${CMAKE_CURRENT_SOURCE_DIR}/MySQLParser.g4)
list(TRANSFORM _base PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/ OUTPUT_VARIABLE _baseSources)
set(_generated
  ${_gen}/MySQLLexer.cpp ${_gen}/MySQLLexer.h
  ${_gen}/MySQLParser.cpp ${_gen}/MySQLParser.h)
list(TRANSFORM _base PREPEND ${_gen}/ OUTPUT_VARIABLE _baseCopies)

add_custom_command(
  OUTPUT ${_generated} ${_baseCopies}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${_gen} -P ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake ${CMAKE_CURRENT_SOURCE_DIR}/tora-lexer-changes.cmake
  COMMAND ${ANTLR4_COMMAND} -Dlanguage=Cpp -package toMySqlGrammar -no-listener -no-visitor -Xexact-output-dir -o ${_gen} -lib ${_gen}
          ${_gen}/MySQLLexer.g4 ${_gen}/MySQLParser.g4
  DEPENDS ${_grammars} ${_baseSources} ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake ${CMAKE_CURRENT_SOURCE_DIR}/tora-lexer-changes.cmake
  COMMENT "Generating the MySQL parser with ANTLR 4"
  VERBATIM)

add_library(mysqlgrammar STATIC ${_generated} ${_baseCopies})
target_include_directories(mysqlgrammar SYSTEM PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/generated)
target_link_libraries(mysqlgrammar PUBLIC tora_antlr4_runtime)
set_target_properties(mysqlgrammar PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
# As the PL/SQL parser: a generated source of several megabytes, whose
# debug information costs much memory and is of no use
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(mysqlgrammar PRIVATE -g0 -w)
endif()
