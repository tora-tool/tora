include(sources.cmake)

qt_add_executable(tora
  main/main.cpp
  ${TORA_SOURCES} ${TORA_HEADERS} ${TORA_FORMS}
  tora.qrc icons.qrc icons/classic/icons.qrc)

# Generate a C++ lexer from an ANTLR 4 grammar in parsing/grammar and add it to tora
function(tora_antlr4_lexer name)
  set(_grammar ${CMAKE_CURRENT_SOURCE_DIR}/parsing/grammar/${name}.g4)
  set(_out ${CMAKE_CURRENT_BINARY_DIR}/antlr4)
  add_custom_command(
    OUTPUT ${_out}/${name}.cpp ${_out}/${name}.h
    COMMAND ${ANTLR4_COMMAND} -Dlanguage=Cpp -no-listener -no-visitor -Xexact-output-dir -o ${_out} ${_grammar}
    DEPENDS ${_grammar}
    COMMENT "Generating ${name} with ANTLR 4"
    VERBATIM)
  set_source_files_properties(${_out}/${name}.cpp ${_out}/${name}.h PROPERTIES SKIP_AUTOGEN ON)
  target_sources(tora PRIVATE ${_out}/${name}.cpp ${_out}/${name}.h)
  set(TORA_ANTLR4_GENERATED ${TORA_ANTLR4_GENERATED} ${_out}/${name}.cpp ${_out}/${name}.h PARENT_SCOPE)
endfunction()

tora_antlr4_lexer(PLSQLGuiLexer)
tora_antlr4_lexer(MySQLGuiLexer)
tora_antlr4_lexer(MySQLLexer)
tora_antlr4_lexer(PostgreSQLGuiLexer)
target_include_directories(tora PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/antlr4)
# Lets the tests wait for the generated lexers without depending on tora itself
add_custom_target(tora_antlr4 DEPENDS ${TORA_ANTLR4_GENERATED})
add_dependencies(tora tora_gitrevision)

if(TORA_ENABLE_ORACLE)
  target_sources(tora PRIVATE ${TORA_ORACLE_SOURCES} ${TORA_ORACLE_HEADERS} ${TORA_ORACLE_FORMS})
  # The Oracle client finder reads OCI headers but loads the client library at run time.
  target_include_directories(tora PRIVATE $<TARGET_PROPERTY:OCI::OCI,INTERFACE_INCLUDE_DIRECTORIES>)
else()
  target_compile_definitions(tora PRIVATE TO_NO_ORACLE)
endif()

# Forms live in several directories and are included by bare file name.
file(GLOB _form_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*")
set_target_properties(tora PROPERTIES
  AUTOUIC_SEARCH_PATHS "${_form_dirs}"
  ENABLE_EXPORTS ON
  # no console window on Windows
  WIN32_EXECUTABLE ON
  BUILD_RPATH "$ORIGIN"
  INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}/tora")

target_include_directories(tora PRIVATE
  ${PROJECT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${PROJECT_BINARY_DIR})

file(RELATIVE_PATH _bin_to_prefix "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR}" "${CMAKE_BINARY_DIR}")
string(REGEX REPLACE "/$" "" _bin_to_prefix "${_bin_to_prefix}")
target_compile_definitions(tora PRIVATE
  HAVE_GITREVISION_H=1
  EXPLICIT_EXPORT
  # Both are relative to the directory of the executable
  PROVIDERS_RELATIVE_PATH="${_bin_to_prefix}/${CMAKE_INSTALL_LIBDIR}/tora"
  SHARE_RELATIVE_PATH="${_bin_to_prefix}/${CMAKE_INSTALL_DATADIR}/tora"
  $<$<NOT:$<CONFIG:Debug>>:TOBUILDTYPE_RELEASE=1 QT_NO_DEBUG_OUTPUT>)

target_link_libraries(tora PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::PrintSupport Qt6::Sql Qt6::Xml
  QScintilla::QScintilla
  ermodel
  tora_antlr4_runtime
  plsqlgrammar
  ${CMAKE_DL_LIBS})

if(qtermwidget6_FOUND)
  target_link_libraries(tora PRIVATE qtermwidget6)
  target_compile_definitions(tora PRIVATE TORA_HAVE_QTERMWIDGET)
endif()

if(TORA_ENABLE_ORACLE)
  # The Oracle provider is a plugin loaded at run time; it resolves core symbols from the executable.
  add_library(poracle MODULE
    connection/tooracleprovider.cpp
    connection/tooracletraits.cpp
    connection/tooracleconnection.cpp
    connection/tooraclequery.cpp
    connection/tooracledatatype.cpp)
  # The provider uses the Oracle settings page, whose form header uic generates for tora
  target_include_directories(poracle PRIVATE ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_BINARY_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}/tora_autogen/include)
  target_compile_definitions(poracle PRIVATE HAVE_GITREVISION_H=1)
  # QScintilla for its headers, which the editor classes the provider sees include;
  # they are not always where Qt's are
  target_link_libraries(poracle PRIVATE tora trotl Qt6::Core Qt6::Widgets QScintilla::QScintilla)
  add_dependencies(poracle tora_gitrevision)
  set_target_properties(poracle PROPERTIES PREFIX "lib" BUILD_RPATH "$ORIGIN" INSTALL_RPATH "$ORIGIN")
  install(TARGETS poracle LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/tora)
endif()

install(TARGETS tora RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX AND NOT APPLE)
  install(FILES tora.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()
