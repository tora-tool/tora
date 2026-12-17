# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Oracle SQL and PL/SQL parser generated from the ANTLR grammar, see README.md
set(_gen ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(_grammars ${CMAKE_CURRENT_SOURCE_DIR}/PlSqlLexer.g4 ${CMAKE_CURRENT_SOURCE_DIR}/PlSqlParser.g4)
set(_generated
  ${_gen}/PlSqlLexer.cpp ${_gen}/PlSqlLexer.h
  ${_gen}/PlSqlParser.cpp ${_gen}/PlSqlParser.h)

add_custom_command(
  OUTPUT ${_generated}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
  COMMAND ${CMAKE_COMMAND} -DIN=${CMAKE_CURRENT_SOURCE_DIR} -DOUT=${_gen} -P ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake
  COMMAND ${ANTLR4_COMMAND} -Dlanguage=Cpp -no-listener -no-visitor -Xexact-output-dir -o ${_gen} -lib ${_gen}
          ${_gen}/PlSqlLexer.g4 ${_gen}/PlSqlParser.g4
  DEPENDS ${_grammars} ${CMAKE_CURRENT_SOURCE_DIR}/prepare.cmake ${CMAKE_CURRENT_SOURCE_DIR}/extra-names.txt ${CMAKE_CURRENT_SOURCE_DIR}/tora-changes.cmake ${CMAKE_CURRENT_SOURCE_DIR}/tora-lexer-changes.cmake
  COMMENT "Generating the PL/SQL parser with ANTLR 4"
  VERBATIM)

add_library(plsqlgrammar STATIC ${_generated} PlSqlParserBase.cpp PlSqlLexerBase.h PlSqlParserBase.h)
target_include_directories(plsqlgrammar SYSTEM PUBLIC ${_gen} ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(plsqlgrammar PUBLIC tora_antlr4_runtime)
set_target_properties(plsqlgrammar PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF POSITION_INDEPENDENT_CODE ON)
# The generated parser is one 11 MB source file. Debug information for it
# takes gigabytes of memory to produce and is of no use.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(plsqlgrammar PRIVATE -g0 -w)
endif()
