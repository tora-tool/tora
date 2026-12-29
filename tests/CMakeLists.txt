# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Lexer and parser regression tests.
#
# Lexers:
#
# Every <name>.sql under lexers/<dialect> is tokenized and the result compared
# with <name>.tokens next to it. The expected files were checked against the
# ANTLR 3 lexers this port replaced; where they differ on purpose the commit
# that added the case says why. To add a case, write the .sql
# file, run the dump tool on it and review the output before saving it:
#
#   build/tests/lexerdump_PLSQLGuiLexer < case.sql > case.tokens

# The tools compile sources of tora itself. Tell tora_export.h, so that on
# Windows it does not take their symbols for imports from tora.exe.
add_compile_definitions(tora_EXPORTS)

function(tora_lexer_tests lexer dialect)
  set(_gen ${PROJECT_BINARY_DIR}/src/antlr4)
  add_executable(lexerdump_${lexer} lexerdump.cpp ${_gen}/${lexer}.cpp)
  set_source_files_properties(${_gen}/${lexer}.cpp PROPERTIES GENERATED ON)
  add_dependencies(lexerdump_${lexer} tora_antlr4)
  target_compile_definitions(lexerdump_${lexer} PRIVATE LEXER_HEADER="${lexer}.h" LEXER_CLASS=${lexer})
  target_include_directories(lexerdump_${lexer} PRIVATE ${_gen} ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(lexerdump_${lexer} PRIVATE tora_antlr4_runtime)
  set_target_properties(lexerdump_${lexer} PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

  file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lexers/${dialect}/*.sql)
  if(NOT _cases)
    message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/lexers/${dialect}")
  endif()
  foreach(_case IN LISTS _cases)
    get_filename_component(_name ${_case} NAME_WE)
    string(REGEX REPLACE "\\.sql$" ".tokens" _expected ${_case})
    add_test(NAME lexer.${dialect}.${_name}
      COMMAND ${CMAKE_COMMAND}
        -DDUMP=$<TARGET_FILE:lexerdump_${lexer}>
        -DINPUT=${_case}
        -DEXPECTED=${_expected}
        -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/${dialect}.${_name}.tokens
        -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
  endforeach()
endfunction()

tora_lexer_tests(PLSQLGuiLexer oracle)
tora_lexer_tests(MySQLGuiLexer mysql)
tora_lexer_tests(MySQLLexer mysqlplain)
tora_lexer_tests(PostgreSQLGuiLexer postgresql)

# Parser: every <name>.sql under parser is parsed and its token tree compared
# with <name>.tree next to it. The trees for queries follow the shape the
# ANTLR 3 parser gave them. To add a case, write the .sql file, run the dump
# tool on it and review the output before saving it:
#
#   build/bin/parserdump < case.sql > case.tree
add_executable(parserdump parserdump.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqllexer.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparseoracle.cpp)
target_include_directories(parserdump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(parserdump PRIVATE Qt6::Core plsqlgrammar)
set_target_properties(parserdump PROPERTIES AUTOUIC OFF AUTORCC OFF)

# The tree the MySQL grammar makes of a text, for looking at
#   build/bin/mysqlparserdump [--version=80013] < case.sql
add_executable(mysqlparserdump mysqlparserdump.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlparse.cpp)
target_include_directories(mysqlparserdump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(mysqlparserdump PRIVATE Qt6::Core mysqlgrammar)
set_target_properties(mysqlparserdump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# The tree the PostgreSQL grammar makes of a text, for looking at
#   build/bin/pgparserdump < case.sql
add_executable(pgparserdump pgparserdump.cpp)
target_include_directories(pgparserdump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(pgparserdump PRIVATE Qt6::Core pggrammar)
set_target_properties(pgparserdump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/parser/*.sql)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/parser")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.sql$" ".tree" _expected ${_case})
  add_test(NAME parser.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:parserdump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/parser.${_name}.tree
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# Query graph: every <name>.sql under graph is parsed and what the QueryModel
# panel would draw for it compared with <name>.graph next to it.
add_executable(graphdump graphdump.cpp
  ${PROJECT_SOURCE_DIR}/src/docklets/toastwalk.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqllexer.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparseoracle.cpp
  # where toastwalk.cpp's TLOG lines go in Debug and experimental builds
  ${PROJECT_SOURCE_DIR}/src/core/tolog.h
  ${PROJECT_SOURCE_DIR}/src/core/tolog.cpp
  ${PROJECT_SOURCE_DIR}/src/core/topasswordmask.cpp)
# The stub of dotgraph.h has to be found before the real one
target_include_directories(graphdump BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/stubs)
target_include_directories(graphdump PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR})
target_link_libraries(graphdump PRIVATE Qt6::Core plsqlgrammar)
set_target_properties(graphdump PROPERTIES AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/graph/*.sql)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/graph")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.sql$" ".graph" _expected ${_case})
  add_test(NAME graph.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:graphdump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/graph.${_name}.graph
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# Outline: every <name>.sql under outline is parsed and what the Outline panel
# would list for it compared with <name>.outline next to it.
add_executable(outlinedump outlinedump.cpp
  ${PROJECT_SOURCE_DIR}/src/docklets/tooutlinewalk.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparse.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqllexer.h
  ${PROJECT_SOURCE_DIR}/src/parsing/tsqlparseoracle.cpp)
target_include_directories(outlinedump PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR})
target_link_libraries(outlinedump PRIVATE Qt6::Core plsqlgrammar)
set_target_properties(outlinedump PROPERTIES AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/outline/*.sql)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/outline")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.sql$" ".outline" _expected ${_case})
  add_test(NAME outline.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:outlinedump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/outline.${_name}.outline
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# Diff: every <name>.txt under diff holds two texts separated by a line "=====";
# their comparison is compared with <name>.diff next to it.
add_executable(diffdump diffdump.cpp ${PROJECT_SOURCE_DIR}/src/core/todiff.cpp)
target_include_directories(diffdump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(diffdump PRIVATE Qt6::Core)
set_target_properties(diffdump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/diff/*.txt)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/diff")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.txt$" ".diff" _expected ${_case})
  add_test(NAME diff.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:diffdump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/diff.${_name}.diff
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# Formatter: every <name>.sql under format is laid out and the result compared
# with <name>.out next to it. The tool also lays the result out again and
# says so if that changes it.
add_executable(formatdump formatdump.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tosqlformat.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tosqlformatmysql.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlparse.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tosqlformatpostgres.cpp)
target_include_directories(formatdump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(formatdump PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(formatdump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/format/*.sql)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/format")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.sql$" ".out" _expected ${_case})
  add_test(NAME format.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:formatdump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/format.${_name}.out
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# Code completion: every <name>.txt under complete describes a database and
# holds statements with the cursor marked; what is offered at each is compared
# with <name>.offers next to it.
add_executable(completedump completedump.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tosqlcomplete.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlnames.cpp ${PROJECT_SOURCE_DIR}/src/parsing/topgnames.cpp)
target_include_directories(completedump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(completedump PRIVATE Qt6::Core plsqlgrammar)
set_target_properties(completedump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/complete/*.txt)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/complete")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.txt$" ".offers" _expected ${_case})
  add_test(NAME complete.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:completedump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/complete.${_name}.offers
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# MySQL plans: every <name>.json under mysqlplan is what EXPLAIN FORMAT=JSON
# gave on MySQL 8.4; the rows the plan tree shows are compared with
# <name>.rows next to it.
add_executable(mysqlplandump mysqlplandump.cpp ${PROJECT_SOURCE_DIR}/src/core/tomysqlplan.cpp)
target_include_directories(mysqlplandump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(mysqlplandump PRIVATE Qt6::Core)
set_target_properties(mysqlplandump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
file(GLOB _plans CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/mysqlplan/*.json)
foreach(_plan IN LISTS _plans)
  get_filename_component(_name ${_plan} NAME_WE)
  string(REGEX REPLACE "\\.json$" ".rows" _expected ${_plan})
  add_test(NAME mysqlplan.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:mysqlplandump>
      -DINPUT=${_plan}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/mysqlplan.${_name}.rows
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# PostgreSQL plans: every <name>.json under pgplan is what EXPLAIN (FORMAT
# JSON) gave on PostgreSQL 18; the rows the plan tree shows are compared
# with <name>.rows next to it.
add_executable(pgplandump pgplandump.cpp ${PROJECT_SOURCE_DIR}/src/core/topgplan.cpp)
target_include_directories(pgplandump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(pgplandump PRIVATE Qt6::Core)
set_target_properties(pgplandump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
file(GLOB _plans CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/pgplan/*.json)
foreach(_plan IN LISTS _plans)
  get_filename_component(_name ${_plan} NAME_WE)
  string(REGEX REPLACE "\\.json$" ".rows" _expected ${_plan})
  add_test(NAME pgplan.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:pgplandump>
      -DINPUT=${_plan}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/pgplan.${_name}.rows
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# A script cut into statements by the rules of SQL*Plus, as Run Script does
# it: a package body with blank lines, a script that mixes SQL, a block and
# a CREATE ended by "/".
# The cutter of scripts reads the tokens of the three grammars
set(TORA_SCRIPTSPLIT_SOURCES ${PROJECT_SOURCE_DIR}/src/parsing/toscriptsplit.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tosqltokens.cpp
    ${PROJECT_SOURCE_DIR}/src/parsing/tostatementends.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlparse.cpp)
add_executable(scriptsplittest scriptsplittest.cpp ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(scriptsplittest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(scriptsplittest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(scriptsplittest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME scriptsplit COMMAND scriptsplittest)

add_executable(f9generatortest f9generatortest.cpp ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(f9generatortest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(f9generatortest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(f9generatortest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME f9generator COMMAND f9generatortest)

add_executable(sqltokenstest sqltokenstest.cpp ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(sqltokenstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sqltokenstest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(sqltokenstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sqltokens COMMAND sqltokenstest)

add_executable(statementendstest statementendstest.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tostatementends.cpp
    ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlparse.cpp)
target_include_directories(statementendstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(statementendstest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(statementendstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME statementends COMMAND statementendstest)

# Statements that change their session's state: after one a SQL Editor tab
# keeps its session.
add_executable(sessionstatetest sessionstatetest.cpp ${PROJECT_SOURCE_DIR}/src/core/tosessionstate.cpp
               ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(sessionstatetest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sessionstatetest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(sessionstatetest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sessionstate COMMAND sessionstatetest)

# PostgreSQL: which statements only read and which need a transaction opened
# before them, read from tokens (strings, comments, EXPLAIN's options).
add_executable(pgstatementtest pgstatementtest.cpp ${PROJECT_SOURCE_DIR}/src/core/topgstatement.cpp)
target_include_directories(pgstatementtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(pgstatementtest PRIVATE Qt6::Core)
set_target_properties(pgstatementtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME pgstatement COMMAND pgstatementtest)

# Whether a WITH writes: the tokens come from the grammars of the databases
add_executable(sqlwritestest sqlwritestest.cpp ${PROJECT_SOURCE_DIR}/src/parsing/tosqlwrites.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tomysqlparse.cpp ${PROJECT_SOURCE_DIR}/src/core/topgstatement.cpp)
target_include_directories(sqlwritestest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sqlwritestest PRIVATE Qt6::Core mysqlgrammar pggrammar)
set_target_properties(sqlwritestest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sqlwrites COMMAND sqlwritestest)

# MySQL, MariaDB: what a run of statements leaves of the session's
# transaction, read past comments and strings.
add_executable(mysqlstatementtest mysqlstatementtest.cpp ${PROJECT_SOURCE_DIR}/src/core/tomysqlstatement.cpp
               ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(mysqlstatementtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(mysqlstatementtest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(mysqlstatementtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME mysqlstatement COMMAND mysqlstatementtest)

# Substitution variables (&name): names asked for, the text replaced, SET
# DEFINE, DEFINE, UNDEFINE, ACCEPT.
add_executable(substitutiontest substitutiontest.cpp ${PROJECT_SOURCE_DIR}/src/core/tosubstitution.cpp)
target_include_directories(substitutiontest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(substitutiontest PRIVATE Qt6::Core)
set_target_properties(substitutiontest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME substitution COMMAND substitutiontest)

# JSON laid out for the cell editor: nothing of the value changed.
add_executable(jsonprettytest jsonprettytest.cpp ${PROJECT_SOURCE_DIR}/src/core/tojsonpretty.cpp)
target_include_directories(jsonprettytest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(jsonprettytest PRIVATE Qt6::Core)
set_target_properties(jsonprettytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME jsonpretty COMMAND jsonprettytest)

add_executable(bugreporttest bugreporttest.cpp ${PROJECT_SOURCE_DIR}/src/core/tobugreport.cpp)
target_include_directories(bugreporttest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(bugreporttest PRIVATE Qt6::Core)
set_target_properties(bugreporttest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME bugreport COMMAND bugreporttest)

# No password in a message
add_executable(passwordmasktest passwordmasktest.cpp ${PROJECT_SOURCE_DIR}/src/core/topasswordmask.cpp)
target_include_directories(passwordmasktest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(passwordmasktest PRIVATE Qt6::Core)
set_target_properties(passwordmasktest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME passwordmask COMMAND passwordmasktest)

# Saved passwords: the store in front of the keychain
add_executable(passwordstoretest passwordstoretest.cpp ${PROJECT_SOURCE_DIR}/src/core/topasswordstore.cpp)
target_include_directories(passwordstoretest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(passwordstoretest PRIVATE Qt6::Core)
set_target_properties(passwordstoretest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME passwordstore COMMAND passwordstoretest)

# Saved passwords: the move from the settings into the keychain
add_executable(savedpasswordstest savedpasswordstest.cpp ${PROJECT_SOURCE_DIR}/src/core/tosavedpasswords.cpp
               ${PROJECT_SOURCE_DIR}/src/core/topasswordstore.cpp ${PROJECT_SOURCE_DIR}/src/core/topolicy.cpp)
target_include_directories(savedpasswordstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(savedpasswordstest PRIVATE Qt6::Core Qt6::Widgets)
set_target_properties(savedpasswordstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME savedpasswords COMMAND savedpasswordstest)

# The file saved connections are exported to and imported from
add_executable(connectionfiletest connectionfiletest.cpp ${PROJECT_SOURCE_DIR}/src/core/toconnectionfile.cpp)
target_include_directories(connectionfiletest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(connectionfiletest PRIVATE Qt6::Core OpenSSL::Crypto)
set_target_properties(connectionfiletest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME connectionfile COMMAND connectionfiletest)

# Export as SQL: values as literals
add_executable(sqlliteraltest sqlliteraltest.cpp ${PROJECT_SOURCE_DIR}/src/core/tosqlliteral.cpp)
target_include_directories(sqlliteraltest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sqlliteraltest PRIVATE Qt6::Core)
set_target_properties(sqlliteraltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sqlliteral COMMAND sqlliteraltest)

# The words for what a statement did ("1320 rows deleted."), as Toad says it
add_executable(rowsmessagetest rowsmessagetest.cpp ${PROJECT_SOURCE_DIR}/src/core/torowsmessage.cpp)
target_include_directories(rowsmessagetest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(rowsmessagetest PRIVATE Qt6::Core)
set_target_properties(rowsmessagetest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME rowsmessage COMMAND rowsmessagetest)

# TOra's actions, by which the assistant knows what a user can do: the
# program itself is started, without a window on a screen and with a
# settings folder of its own, lists the actions of its menus and toolbars
# and fails if one has no name or two have the same.
add_test(NAME actions COMMAND tora --check-actions)
set_tests_properties(actions PROPERTIES
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;HOME=${CMAKE_CURRENT_BINARY_DIR}/actions-home;XDG_CONFIG_HOME=${CMAKE_CURRENT_BINARY_DIR}/actions-home/config;XDG_DATA_HOME=${CMAKE_CURRENT_BINARY_DIR}/actions-home/data;APPDATA=${CMAKE_CURRENT_BINARY_DIR}/actions-home;LOCALAPPDATA=${CMAKE_CURRENT_BINARY_DIR}/actions-home"
  TIMEOUT 120)

# The conditions the sort and filter dialog of the Data tab writes.
qt_wrap_cpp(_datafilter_moc ${PROJECT_SOURCE_DIR}/src/result/todatafilter.h)
add_executable(datafiltertest datafiltertest.cpp ${_datafilter_moc} ${PROJECT_SOURCE_DIR}/src/result/todatafilter.cpp)
target_include_directories(datafiltertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(datafiltertest PRIVATE Qt6::Core Qt6::Widgets)
set_target_properties(datafiltertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME datafilter COMMAND datafiltertest)

# The words on toolbar buttons: one or two for every icon.
add_executable(toolbarlabelstest toolbarlabelstest.cpp ${PROJECT_SOURCE_DIR}/src/core/totoolbarlabels.cpp)
target_include_directories(toolbarlabelstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(toolbarlabelstest PRIVATE ICON_DIR="${PROJECT_SOURCE_DIR}/src/icons/classic")
target_link_libraries(toolbarlabelstest PRIVATE Qt6::Core)
set_target_properties(toolbarlabelstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME toolbarlabels COMMAND toolbarlabelstest)

# What the filter field over the Schema Browser's lists makes of its text.
add_executable(namefiltertest namefiltertest.cpp ${PROJECT_SOURCE_DIR}/src/core/tonamefilter.cpp)
target_include_directories(namefiltertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(namefiltertest PRIVATE Qt6::Core)
set_target_properties(namefiltertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME namefilter COMMAND namefiltertest)

# The local index of a database's structure: what is put in, read back, and
# searched, on a file in a temporary directory.
add_executable(metadataindextest metadataindextest.cpp
  ${PROJECT_SOURCE_DIR}/src/core/tometadataindex.cpp ${PROJECT_SOURCE_DIR}/src/core/tometadataindexrows.cpp)
target_include_directories(metadataindextest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(metadataindextest PRIVATE Qt6::Core Qt6::Sql)
set_target_properties(metadataindextest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME metadataindex COMMAND metadataindextest)

# The tools of the AI assistant: which there are, what their statements may
# touch, and what each makes of the answers of a stand-in for the database.
add_executable(assistanttoolstest assistanttoolstest.cpp
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistanttools.cpp ${PROJECT_SOURCE_DIR}/src/core/torowsmessage.cpp ${TORA_SCRIPTSPLIT_SOURCES} ${PROJECT_SOURCE_DIR}/src/core/tometadataindex.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/topgnames.cpp ${PROJECT_SOURCE_DIR}/src/core/tosubstitution.cpp
  ${PROJECT_SOURCE_DIR}/src/core/topgstatement.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tosqlwrites.cpp)
target_include_directories(assistanttoolstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistanttoolstest PRIVATE Qt6::Core Qt6::Sql mysqlgrammar pggrammar plsqlgrammar)
set_target_properties(assistanttoolstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistanttools COMMAND assistanttoolstest)

# What a statement of the assistant's could lose for good: what is asked
# about on Development and Test connections, and what is not.
add_executable(assistantlosstest assistantlosstest.cpp ${PROJECT_SOURCE_DIR}/src/assistant/toassistantloss.cpp
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistanttools.cpp ${PROJECT_SOURCE_DIR}/src/core/torowsmessage.cpp ${TORA_SCRIPTSPLIT_SOURCES} ${PROJECT_SOURCE_DIR}/src/core/tometadataindex.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/topgnames.cpp ${PROJECT_SOURCE_DIR}/src/core/tosubstitution.cpp
  ${PROJECT_SOURCE_DIR}/src/core/topgstatement.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tosqlwrites.cpp)
target_include_directories(assistantlosstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantlosstest PRIVATE Qt6::Core Qt6::Sql mysqlgrammar pggrammar plsqlgrammar)
set_target_properties(assistantlosstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantloss COMMAND assistantlosstest)

# TOra's tools as a Model Context Protocol server, for whatever agent
# program the user has: the messages, and the same over the local socket.
qt_wrap_cpp(_mcp_moc ${PROJECT_SOURCE_DIR}/src/assistant/toassistantmcp.h)
add_executable(assistantmcptest assistantmcptest.cpp ${_mcp_moc}
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistantmcp.cpp
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistanttools.cpp ${PROJECT_SOURCE_DIR}/src/core/torowsmessage.cpp ${TORA_SCRIPTSPLIT_SOURCES} ${PROJECT_SOURCE_DIR}/src/core/tosubstitution.cpp
  ${PROJECT_SOURCE_DIR}/src/core/tometadataindex.cpp ${PROJECT_SOURCE_DIR}/src/parsing/topgnames.cpp
  ${PROJECT_SOURCE_DIR}/src/core/topgstatement.cpp
  ${PROJECT_SOURCE_DIR}/src/parsing/tosqlwrites.cpp)
target_include_directories(assistantmcptest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantmcptest PRIVATE Qt6::Core Qt6::Network Qt6::Sql mysqlgrammar pggrammar plsqlgrammar)
set_target_properties(assistantmcptest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantmcp COMMAND assistantmcptest)

# The log of what agents did through TOra's tools: lines, outcomes, the file of the day.
qt_wrap_cpp(_log_moc ${PROJECT_SOURCE_DIR}/src/assistant/toassistantlog.h)
add_executable(assistantlogtest assistantlogtest.cpp ${_log_moc} ${PROJECT_SOURCE_DIR}/src/assistant/toassistantlog.cpp ${PROJECT_SOURCE_DIR}/src/core/topasswordmask.cpp)
target_include_directories(assistantlogtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantlogtest PRIVATE Qt6::Core)
set_target_properties(assistantlogtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantlog COMMAND assistantlogtest)

# The conversations of the chat window as TOra keeps them.
add_executable(assistantchatstoretest assistantchatstoretest.cpp ${PROJECT_SOURCE_DIR}/src/assistant/toassistantchatstore.cpp)
target_include_directories(assistantchatstoretest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantchatstoretest PRIVATE Qt6::Core)
set_target_properties(assistantchatstoretest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantchatstore COMMAND assistantchatstoretest)

# The chat window's Markdown: whole answers, lists in lists, no raw HTML.
add_executable(assistantmarkdowntest assistantmarkdowntest.cpp ${PROJECT_SOURCE_DIR}/src/assistant/toassistantmarkdown.cpp)
target_include_directories(assistantmarkdowntest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantmarkdowntest PRIVATE Qt6::Gui)
set_target_properties(assistantmarkdowntest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantmarkdown COMMAND assistantmarkdowntest)
set_tests_properties(assistantmarkdown PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# The SCRAM-SHA-256 verifier of a PostgreSQL password.
add_executable(pgpasswordtest pgpasswordtest.cpp ${PROJECT_SOURCE_DIR}/src/core/topgpassword.cpp)
target_include_directories(pgpasswordtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(pgpasswordtest PRIVATE Qt6::Core Qt6::Network)
set_target_properties(pgpasswordtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME pgpassword COMMAND pgpasswordtest)

# The Excel workbook written for a grid of results, where the library for it is.
if(XLSXWRITER_FOUND)
  add_executable(xlsxtest xlsxtest.cpp ${PROJECT_SOURCE_DIR}/src/core/toxlsxwriter.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
  target_include_directories(xlsxtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_compile_definitions(xlsxtest PRIVATE TORA_HAVE_XLSXWRITER)
  target_link_libraries(xlsxtest PRIVATE Qt6::Core Qt6::Gui ${TORA_XLSXWRITER} ZLIB::ZLIB)
  set_target_properties(xlsxtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
  add_test(NAME xlsx COMMAND xlsxtest)
endif()

# The bytes of a text file: nothing lost to an encoding that cannot hold the text.
add_executable(textfiletest textfiletest.cpp ${PROJECT_SOURCE_DIR}/src/core/totextfile.cpp)
target_include_directories(textfiletest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(textfiletest PRIVATE Qt6::Core)
set_target_properties(textfiletest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME textfile COMMAND textfiletest)

# An export written in pieces: the bytes of the text written whole; the old
# file kept on a failure or Cancel; the clipboard's limit.
add_executable(exportsinktest exportsinktest.cpp ${PROJECT_SOURCE_DIR}/src/core/toexportsink.cpp ${PROJECT_SOURCE_DIR}/src/core/totextfile.cpp)
target_include_directories(exportsinktest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(exportsinktest PRIVATE Qt6::Core)
set_target_properties(exportsinktest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME exportsink COMMAND exportsinktest)

add_executable(valueordertest valueordertest.cpp)
target_include_directories(valueordertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(valueordertest PRIVATE Qt6::Core)
set_target_properties(valueordertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME valueorder COMMAND valueordertest)

add_executable(extentsummarytest extentsummarytest.cpp)
target_include_directories(extentsummarytest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(extentsummarytest PRIVATE Qt6::Core)
set_target_properties(extentsummarytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME extentsummary COMMAND extentsummarytest)

add_executable(storagesummarytest storagesummarytest.cpp)
target_include_directories(storagesummarytest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(storagesummarytest PRIVATE Qt6::Core)
set_target_properties(storagesummarytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME storagesummary COMMAND storagesummarytest)

# Windows: a library in the current folder is not loaded by its bare name
add_executable(ownlibrarytest ownlibrarytest.cpp ${PROJECT_SOURCE_DIR}/src/core/toownlibrary.cpp)
target_include_directories(ownlibrarytest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(ownlibrarytest PRIVATE Qt6::Core)
set_target_properties(ownlibrarytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME ownlibrary COMMAND ownlibrarytest)

# The order in which the Oracle clients found on a machine are tried
add_executable(graphviztest graphviztest.cpp)
target_include_directories(graphviztest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(graphviztest PRIVATE Qt6::Core)
set_target_properties(graphviztest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME graphviz COMMAND graphviztest)

add_executable(oracleclientordertest oracleclientordertest.cpp)
target_include_directories(oracleclientordertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(oracleclientordertest PRIVATE Qt6::Core)
set_target_properties(oracleclientordertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME oracleclientorder COMMAND oracleclientordertest)

add_executable(sqlsessionthreadtest sqlsessionthreadtest.cpp)
target_include_directories(sqlsessionthreadtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sqlsessionthreadtest PRIVATE Qt6::Core Qt6::Sql)
set_target_properties(sqlsessionthreadtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sqlsessionthread COMMAND sqlsessionthreadtest)
set_tests_properties(sqlsessionthread PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 15)

add_executable(connectionlabeltest connectionlabeltest.cpp)
target_include_directories(connectionlabeltest PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_BINARY_DIR}/src)
target_link_libraries(connectionlabeltest PRIVATE Qt6::Core)
set_target_properties(connectionlabeltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME connectionlabel COMMAND connectionlabeltest)

# The readers of the import of table data: zip files, workbooks, delimited text.
add_executable(zipreadertest zipreadertest.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(zipreadertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(zipreadertest PRIVATE Qt6::Core ZLIB::ZLIB)
set_target_properties(zipreadertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME zipreader COMMAND zipreadertest)

add_executable(xlsxreadertest xlsxreadertest.cpp ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(xlsxreadertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(xlsxreadertest PRIVATE Qt6::Core ZLIB::ZLIB)
if(XLSXWRITER_FOUND)
  # also read back: workbooks the library of the export writes
  target_compile_definitions(xlsxreadertest PRIVATE TORA_HAVE_XLSXWRITER)
  target_link_libraries(xlsxreadertest PRIVATE ${TORA_XLSXWRITER})
endif()
set_target_properties(xlsxreadertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME xlsxreader COMMAND xlsxreadertest ${CMAKE_CURRENT_SOURCE_DIR}/import)

# The copy of an import's rows, read back by the import's readers
add_executable(importcopytest importcopytest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportcopy.cpp ${PROJECT_SOURCE_DIR}/src/core/tocsvreader.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(importcopytest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importcopytest PRIVATE Qt6::Core ZLIB::ZLIB)
if(XLSXWRITER_FOUND)
  target_compile_definitions(importcopytest PRIVATE TORA_HAVE_XLSXWRITER)
  target_link_libraries(importcopytest PRIVATE ${TORA_XLSXWRITER})
endif()
set_target_properties(importcopytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importcopy COMMAND importcopytest)

add_executable(csvreadertest csvreadertest.cpp ${PROJECT_SOURCE_DIR}/src/core/tocsvreader.cpp)
target_include_directories(csvreadertest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(csvreadertest PRIVATE Qt6::Core)
set_target_properties(csvreadertest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME csvreader COMMAND csvreadertest)

# The import of table data between the file and the database: columns, values, mappings.
add_executable(importchecktest importchecktest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportcheck.cpp ${PROJECT_SOURCE_DIR}/src/core/tosqlliteral.cpp)
target_include_directories(importchecktest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importchecktest PRIVATE Qt6::Core)
set_target_properties(importchecktest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importcheck COMMAND importchecktest)

add_executable(importsqltest importsqltest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportsql.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportcheck.cpp ${PROJECT_SOURCE_DIR}/src/core/tosqlliteral.cpp)
target_include_directories(importsqltest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(importsqltest PRIVATE tora_EXPORTS)
target_link_libraries(importsqltest PRIVATE Qt6::Core)
set_target_properties(importsqltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importsql COMMAND importsqltest)

# Where the Oracle client's tnsnames.ora is looked for.
add_executable(oracletnstest oracletnstest.cpp ${PROJECT_SOURCE_DIR}/src/core/tooracletns.cpp)
target_include_directories(oracletnstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
# as in the program: the functions are this executable's own
target_compile_definitions(oracletnstest PRIVATE tora_EXPORTS)
target_link_libraries(oracletnstest PRIVATE Qt6::Core)
set_target_properties(oracletnstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME oracletns COMMAND oracletnstest)

# The tunnel a build for testers carries: its file, and the token kept out of the arguments.
qt_wrap_cpp(_tunnel_moc ${PROJECT_SOURCE_DIR}/src/core/totunnel.h)
add_executable(tunneltest tunneltest.cpp ${_tunnel_moc} ${PROJECT_SOURCE_DIR}/src/core/totunnel.cpp)
target_include_directories(tunneltest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(tunneltest PRIVATE tora_EXPORTS PROVIDERS_RELATIVE_PATH="../lib/tora")
target_link_libraries(tunneltest PRIVATE Qt6::Core Qt6::Network)
set_target_properties(tunneltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME tunnel COMMAND tunneltest)

# How the assistant dock starts Claude Code: interactively, with TOra's
# tools, without an API.
add_executable(assistantlaunchtest assistantlaunchtest.cpp ${PROJECT_SOURCE_DIR}/src/assistant/toassistantlaunch.cpp)
target_include_directories(assistantlaunchtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantlaunchtest PRIVATE Qt6::Core)
set_target_properties(assistantlaunchtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantlaunch COMMAND assistantlaunchtest)

# TOra's side of the Agent Client Protocol, against a stand-in for the agent.
qt_wrap_cpp(_acp_moc ${PROJECT_SOURCE_DIR}/src/assistant/toassistantacp.h ${PROJECT_SOURCE_DIR}/src/assistant/toassistantconversation.h
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistantclaudestream.h)
add_executable(assistantacptest assistantacptest.cpp ${_acp_moc} ${PROJECT_SOURCE_DIR}/src/assistant/toassistantacp.cpp
  ${PROJECT_SOURCE_DIR}/src/assistant/toassistantclaudestream.cpp)
target_include_directories(assistantacptest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(assistantacptest PRIVATE Qt6::Core)
set_target_properties(assistantacptest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME assistantacp COMMAND assistantacptest)

# The debugger's session object on the scripted engine (no database)
qt_wrap_cpp(_debug_moc ${PROJECT_SOURCE_DIR}/src/debugger/todebugengine.h ${PROJECT_SOURCE_DIR}/src/debugger/todebugenginefake.h
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugsession.h)
add_executable(debugsessiontest debugsessiontest.cpp ${_debug_moc} ${PROJECT_SOURCE_DIR}/src/debugger/todebugengine.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugenginefake.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugsession.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebuglog.cpp)
target_include_directories(debugsessiontest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(debugsessiontest PRIVATE Qt6::Core)
set_target_properties(debugsessiontest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME debugsession COMMAND debugsessiontest)

# What the debugger finds declared at a line of a unit's source
add_executable(debugscopetest debugscopetest.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugscope.cpp)
target_include_directories(debugscopetest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(debugscopetest PRIVATE Qt6::Core plsqlgrammar)
set_target_properties(debugscopetest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME debugscope COMMAND debugscopetest)

# What the DBMS_DEBUG engine knows of the package
add_executable(debugdbmstest debugdbmstest.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugdbms.cpp)
target_include_directories(debugdbmstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(debugdbmstest PRIVATE Qt6::Core)
set_target_properties(debugdbmstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME debugdbms COMMAND debugdbmstest)

# The JDWP engine's bytes: handshake, packets, bounds-checked readers
add_executable(jdwpwiretest jdwpwiretest.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpwire.cpp)
target_include_directories(jdwpwiretest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(jdwpwiretest PRIVATE Qt6::Core)
set_target_properties(jdwpwiretest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME jdwpwire COMMAND jdwpwiretest)

# The block a debug run executes and its binds
add_executable(debugcalltest debugcalltest.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugcall.cpp ${PROJECT_SOURCE_DIR}/src/debugger/todebugblock.cpp
               ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(debugcalltest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(debugcalltest PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(debugcalltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME debugcall COMMAND debugcalltest)

# Graphviz output: every <name>.xdot under dot is read as the QueryModel panel
# reads what the layout program wrote, and the graph built from it compared
# with <name>.dump. The <name>.txt files hold drawing operations, number lists
# and colors, one a line, for the parsers of those, and texts to be written
# as quoted strings.
# The expected files agree with what the Boost.Spirit grammar made of the same
# input before it was replaced, except where that grammar gave up: at the
# operation "t" (font characteristics), which made it drop the rest of a
# label, and at ports, which it took for part of the node name. It also left
# the backslash of \" in names and values; see quoted.txt for that.
add_executable(dotdump dotdump.cpp)
target_link_libraries(dotdump PRIVATE ermodel)
set_target_properties(dotdump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/dot/*.xdot ${CMAKE_CURRENT_SOURCE_DIR}/dot/*.txt)
if(NOT _cases)
  message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/dot")
endif()
foreach(_case IN LISTS _cases)
  get_filename_component(_name ${_case} NAME_WE)
  string(REGEX REPLACE "\\.[a-z]+$" ".dump" _expected ${_case})
  add_test(NAME dot.${_name}
    COMMAND ${CMAKE_COMMAND}
      -DDUMP=$<TARGET_FILE:dotdump>
      -DINPUT=${_case}
      -DEXPECTED=${_expected}
      -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/dot.${_name}.dump
      -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
endforeach()

# trotl's retry and cleanup rules for LOB calls, with made-up OCI results.
add_executable(lobretrytest lobretrytest.cpp)
target_include_directories(lobretrytest PRIVATE ${PROJECT_SOURCE_DIR}/extlibs/trotl/src)
set_target_properties(lobretrytest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME lobretry COMMAND lobretrytest)

# trotl's statement scanner: tests/trotl/<name>.txt holds statements separated
# by lines "@@"; what the scanner makes of them is compared with <name>.scan.
# The expected files were produced by the Boost.Spirit grammar the scanner
# replaced, so they pin its behavior, oddities included.
if(TORA_ENABLE_ORACLE)
  add_executable(scandump scandump.cpp ${PROJECT_SOURCE_DIR}/extlibs/trotl/src/trotl_parser.cpp)
  target_include_directories(scandump PRIVATE ${PROJECT_SOURCE_DIR}/extlibs/trotl/src
    $<TARGET_PROPERTY:OCI::OCI,INTERFACE_INCLUDE_DIRECTORIES>)
  target_compile_definitions(scandump PRIVATE EXPLICIT_EXPORT TROTL_MAKE_DLL)
  set_target_properties(scandump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

  file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/trotl/*.txt)
  if(NOT _cases)
    message(FATAL_ERROR "No test cases found in ${CMAKE_CURRENT_SOURCE_DIR}/trotl")
  endif()
  foreach(_case IN LISTS _cases)
    get_filename_component(_name ${_case} NAME_WE)
    string(REGEX REPLACE "\\.txt$" ".scan" _expected ${_case})
    add_test(NAME trotl.${_name}
      COMMAND ${CMAKE_COMMAND}
        -DDUMP=$<TARGET_FILE:scandump>
        -DINPUT=${_case}
        -DEXPECTED=${_expected}
        -DACTUAL=${CMAKE_CURRENT_BINARY_DIR}/trotl.${_name}.scan
        -P ${CMAKE_CURRENT_SOURCE_DIR}/comparetokens.cmake)
  endforeach()
endif()

# The JDWP engine's commands, replies and events
add_executable(jdwpprotocoltest jdwpprotocoltest.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpwire.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpprotocol.cpp)
target_include_directories(jdwpprotocoltest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(jdwpprotocoltest PRIVATE Qt6::Core)
set_target_properties(jdwpprotocoltest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME jdwpprotocol COMMAND jdwpprotocoltest)

# The JDWP engine's connection against a scripted VM on the loopback interface
qt_wrap_cpp(_jdwp_moc ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpconnection.h)
add_executable(jdwpconnectiontest jdwpconnectiontest.cpp ${_jdwp_moc}
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpwire.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpprotocol.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebugjdwpconnection.cpp
  ${PROJECT_SOURCE_DIR}/src/debugger/todebuglog.cpp)
target_include_directories(jdwpconnectiontest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(jdwpconnectiontest PRIVATE Qt6::Core Qt6::Network)
set_target_properties(jdwpconnectiontest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME jdwpconnection COMMAND jdwpconnectiontest)

# Help, Check for Updates: versions and GitHub's list of releases
add_executable(releasechecktest releasechecktest.cpp ${PROJECT_SOURCE_DIR}/src/core/toreleasecheck.cpp)
target_include_directories(releasechecktest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(releasechecktest PRIVATE Qt6::Core)
set_target_properties(releasechecktest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME releasecheck COMMAND releasechecktest)

# The scratch database of the assisted import: its file, a source read into
# it, and what the restricted query of a combine step may not do.
add_executable(importscratchtest importscratchtest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportscratch.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(importscratchtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importscratchtest PRIVATE Qt6::Core ZLIB::ZLIB ${TORA_SQLITE})
set_target_properties(importscratchtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importscratch COMMAND importscratchtest ${CMAKE_CURRENT_SOURCE_DIR}/import/assisted)

# The recipe of the assisted import: read strictly, written the same way
# every time, the digest of an approval, names of files.
add_executable(importrecipetest importrecipetest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportrecipe.cpp)
target_include_directories(importrecipetest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importrecipetest PRIVATE Qt6::Core)
set_target_properties(importrecipetest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importrecipe COMMAND importrecipetest)

# The steps of a recipe on the fixture files, against what was planted there.
add_executable(importstepstest importstepstest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportsteps.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportrecipe.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportscratch.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(importstepstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importstepstest PRIVATE Qt6::Core ZLIB::ZLIB ${TORA_SQLITE})
set_target_properties(importstepstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importsteps COMMAND importstepstest ${CMAKE_CURRENT_SOURCE_DIR}/import/assisted)

# The two rules of the assisted import: originals never changed, nothing
# applied that the user did not approve in TOra.
add_executable(importsessiontest importsessiontest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportsession.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportsteps.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportrecipe.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportscratch.cpp ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp
               ${PROJECT_SOURCE_DIR}/src/core/tocsvreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp)
target_include_directories(importsessiontest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importsessiontest PRIVATE Qt6::Core ZLIB::ZLIB ${TORA_SQLITE})
set_target_properties(importsessiontest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importsession COMMAND importsessiontest ${CMAKE_CURRENT_SOURCE_DIR}/import/assisted)

# Only the Pending Changes list of the import window (and the test above)
# can make the user's hand: no other source file names how it is made.
add_test(NAME importuser COMMAND ${CMAKE_COMMAND} -DSRC=${PROJECT_SOURCE_DIR}/src -P ${CMAKE_CURRENT_SOURCE_DIR}/importuser.cmake)

# The profile of the fixture files against what was planted in them.
add_executable(importprofiletest importprofiletest.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportprofile.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportsteps.cpp ${PROJECT_SOURCE_DIR}/src/core/toimportrecipe.cpp
               ${PROJECT_SOURCE_DIR}/src/core/toimportscratch.cpp ${PROJECT_SOURCE_DIR}/src/core/toxlsxreader.cpp
               ${PROJECT_SOURCE_DIR}/src/core/tozipreader.cpp ${PROJECT_SOURCE_DIR}/src/core/tocsvreader.cpp)
target_include_directories(importprofiletest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(importprofiletest PRIVATE Qt6::Core ZLIB::ZLIB ${TORA_SQLITE})
set_target_properties(importprofiletest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME importprofile COMMAND importprofiletest ${CMAKE_CURRENT_SOURCE_DIR}/import/assisted)

# The rows of a script's query as text, for the SQL Editor's Script Output.
add_executable(scriptoutputtest scriptoutputtest.cpp ${PROJECT_SOURCE_DIR}/src/core/toscriptoutput.cpp)
target_include_directories(scriptoutputtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(scriptoutputtest PRIVATE Qt6::Core)
set_target_properties(scriptoutputtest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME scriptoutput COMMAND scriptoutputtest)

# A dictionary view a login may not read, said in one sentence.
add_executable(missingrightstest missingrightstest.cpp ${PROJECT_SOURCE_DIR}/src/core/tomissingrights.cpp)
target_include_directories(missingrightstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(missingrightstest PRIVATE Qt6::Core)
set_target_properties(missingrightstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME missingrights COMMAND missingrightstest)

# The cutter beside the scanner released in 4.0.0-alpha.12, over files
# given on the command line (the corpora are no part of the repository)
# Measures the rule for blank lines over files; no test, see docs/STATEMENT-SPLITTING.md
add_executable(statementendsmeasure statementendsmeasure.cpp ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(statementendsmeasure PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(statementendsmeasure PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(statementendsmeasure PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

add_executable(scriptsplitcompare scriptsplitcompare.cpp reference/toscriptsplitreference.cpp ${TORA_SCRIPTSPLIT_SOURCES})
target_include_directories(scriptsplitcompare PRIVATE ${PROJECT_SOURCE_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/reference)
target_link_libraries(scriptsplitcompare PRIVATE Qt6::Core plsqlgrammar mysqlgrammar pggrammar)
set_target_properties(scriptsplitcompare PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

# The store of a result's rows: memory, files, values, damage, limits, cleanup.
add_executable(resultstoretest resultstoretest.cpp ${PROJECT_SOURCE_DIR}/src/core/toresultstore.cpp)
target_include_directories(resultstoretest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(resultstoretest PRIVATE Qt6::Core)
set_target_properties(resultstoretest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME resultstore COMMAND resultstoretest)

# Rows read through libpq against the values Qt's driver gives; needs a
# PostgreSQL login in TORA_TEST_PG_*, skipped without one.
if(PostgreSQL_FOUND)
  add_executable(pgrowstest pgrowstest.cpp ${PROJECT_SOURCE_DIR}/src/connection/topgrows.cpp)
  target_include_directories(pgrowstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(pgrowstest PRIVATE Qt6::Core Qt6::Sql PostgreSQL::PostgreSQL)
  set_target_properties(pgrowstest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
  add_test(NAME pgrows COMMAND pgrowstest)
  set_tests_properties(pgrows PROPERTIES SKIP_RETURN_CODE 77)
endif()

# The terminal of the Assistant panel on Windows: its screen (what a program
# writes, as cells) and what it sends for keys, with recordings of what real
# programs sent through a pseudo console (tests/terminal).
add_executable(terminalscreentest terminalscreentest.cpp ${PROJECT_SOURCE_DIR}/src/widgets/toterminalscreen.cpp
  ${PROJECT_SOURCE_DIR}/src/widgets/toterminalkeys.cpp)
target_include_directories(terminalscreentest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(terminalscreentest PRIVATE Qt6::Core Qt6::Gui)
set_target_properties(terminalscreentest PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME terminalscreen COMMAND terminalscreentest ${CMAKE_CURRENT_SOURCE_DIR}/terminal)

# Tools to look at the terminal without TOra around it; not tests, not installed.
if(WIN32)
  # A program under a pseudo console: output, input, and nothing left running
  # however it ends.
  add_executable(terminalprocesstest terminalprocesstest.cpp ${PROJECT_SOURCE_DIR}/src/widgets/toterminalconpty.cpp
    ${PROJECT_SOURCE_DIR}/src/widgets/toterminalconpty.h ${PROJECT_SOURCE_DIR}/src/widgets/toterminalscreen.cpp)
  target_include_directories(terminalprocesstest PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(terminalprocesstest PRIVATE Qt6::Core)
  set_target_properties(terminalprocesstest PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC OFF)
  add_test(NAME terminalprocess COMMAND terminalprocesstest)
  set_tests_properties(terminalprocess PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 300)

  add_executable(terminaldump terminaldump.cpp ${PROJECT_SOURCE_DIR}/src/widgets/toterminalconpty.cpp
    ${PROJECT_SOURCE_DIR}/src/widgets/toterminalconpty.h ${PROJECT_SOURCE_DIR}/src/widgets/toterminalscreen.cpp)
  target_include_directories(terminaldump PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(terminaldump PRIVATE Qt6::Core)
  set_target_properties(terminaldump PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC OFF)
elseif(UNIX AND NOT APPLE)
  add_executable(terminalviewtool terminalviewtool.cpp ${PROJECT_SOURCE_DIR}/src/widgets/toterminalview.cpp
    ${PROJECT_SOURCE_DIR}/src/widgets/toterminalview.h ${PROJECT_SOURCE_DIR}/src/widgets/toterminalscreen.cpp
    ${PROJECT_SOURCE_DIR}/src/widgets/toterminalkeys.cpp)
  target_include_directories(terminalviewtool PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(terminalviewtool PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets util)
  set_target_properties(terminalviewtool PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC OFF)
endif()

# The terminal's view without a program: keys, mouse, selection, paste, painting.
add_executable(terminalviewtest terminalviewtest.cpp ${PROJECT_SOURCE_DIR}/src/widgets/toterminalview.cpp
  ${PROJECT_SOURCE_DIR}/src/widgets/toterminalview.h ${PROJECT_SOURCE_DIR}/src/widgets/toterminalscreen.cpp
  ${PROJECT_SOURCE_DIR}/src/widgets/toterminalkeys.cpp)
target_include_directories(terminalviewtest PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(terminalviewtest PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
set_target_properties(terminalviewtest PROPERTIES AUTOMOC ON AUTOUIC OFF AUTORCC OFF)
add_test(NAME terminalview COMMAND terminalviewtest)
set_tests_properties(terminalview PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)

# Exercise the offline trace reader without an Oracle client or a live connection.
add_executable(sqltracedump sqltracedump.cpp ${PROJECT_SOURCE_DIR}/src/core/tosqltrace.cpp)
target_include_directories(sqltracedump PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(sqltracedump PRIVATE Qt6::Core)
set_target_properties(sqltracedump PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
add_test(NAME sqltrace.reader COMMAND sqltracedump --test ${CMAKE_CURRENT_SOURCE_DIR}/sqltrace)
