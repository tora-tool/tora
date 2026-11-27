cmake_minimum_required(VERSION 3.25)

project(TOra
  VERSION 3.2.0
  DESCRIPTION "Toolkit for Oracle"
  HOMEPAGE_URL "https://github.com/tora-tool/tora"
  LANGUAGES CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(GNUInstallDirs)

# The build tree is laid out like an installation, so that the executable finds
# its plugins the same way in both.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_LIBDIR}/tora)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TORA_ENABLE_ORACLE "Build the Oracle connection provider (needs OCI)" ON)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core Gui Widgets Network PrintSupport Sql Xml)
find_package(Qt6 6.6 QUIET COMPONENTS LinguistTools)
find_package(QScintilla REQUIRED)
find_package(Boost 1.74 REQUIRED CONFIG)
# ANTLR 4: the tool generates the SQL lexers at build time, the runtime is linked in
find_package(antlr4-runtime 4.10 REQUIRED CONFIG)
find_program(ANTLR4_EXECUTABLE NAMES antlr4 REQUIRED)
if(TORA_ENABLE_ORACLE)
  find_package(OCI REQUIRED)
endif()

# Version header consumed by src/core/toraversion.h
find_package(Git QUIET)
set(TORA_GIT_DESCRIBE "v${PROJECT_VERSION}")
set(TORA_GIT_SHA1 "") 
set(TORA_GIT_COUNT "0")
set(TORA_GIT_BRANCH "")
if(Git_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
  foreach(_q "DESCRIBE;describe;--long;--tags;--dirty;--always" "SHA1;rev-parse;--short;HEAD"
             "BRANCH;rev-parse;--abbrev-ref;HEAD" "COUNT;rev-list;--count;HEAD")
    list(POP_FRONT _q _name)
    execute_process(COMMAND "${GIT_EXECUTABLE}" ${_q} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
      OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    if(_rc EQUAL 0)
      set(TORA_GIT_${_name} "${_out}")
    endif()
  endforeach()
endif()
set(TORA_BUILD_TAG "$ENV{BUILD_TAG}")
configure_file(cmake/gitrevision.h.in "${CMAKE_CURRENT_BINARY_DIR}/gitrevision.h" @ONLY)

add_subdirectory(extlibs)
add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
