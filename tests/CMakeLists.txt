# Lexer regression tests.
#
# Every <name>.sql under lexers/<dialect> is tokenized and the result compared
# with <name>.tokens next to it. The expected files were checked against the
# ANTLR 3 lexers this port replaced; where they differ on purpose the commit
# that added the case says why. To add a case, write the .sql
# file, run the dump tool on it and review the output before saving it:
#
#   build/tests/lexerdump_PLSQLGuiLexer < case.sql > case.tokens

function(tora_lexer_tests lexer dialect)
  set(_gen ${PROJECT_BINARY_DIR}/src/antlr4)
  add_executable(lexerdump_${lexer} lexerdump.cpp ${_gen}/${lexer}.cpp)
  set_source_files_properties(${_gen}/${lexer}.cpp PROPERTIES GENERATED ON)
  add_dependencies(lexerdump_${lexer} tora_antlr4)
  target_compile_definitions(lexerdump_${lexer} PRIVATE LEXER_HEADER="${lexer}.h" LEXER_CLASS=${lexer})
  target_include_directories(lexerdump_${lexer} PRIVATE ${_gen} ${PROJECT_SOURCE_DIR}/src)
  target_link_libraries(lexerdump_${lexer} PRIVATE antlr4_shared)
  set_target_properties(lexerdump_${lexer} PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)

  file(GLOB _cases CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/lexers/${dialect}/*.sql)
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
