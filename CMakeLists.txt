cmake_minimum_required(VERSION 3.25)

project(TOra
  VERSION 4.0.0
  DESCRIPTION "Toolkit for Oracle"
  HOMEPAGE_URL "https://github.com/tora-tool/tora"
  LANGUAGES CXX)

# What follows the number in the version TOra shows, for a pre-release. The
# git tag of a release is "v" + number + suffix, here v4.0.0-alpha.1.
set(TORA_VERSION_SUFFIX "-alpha.1")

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

# Version header consumed by src/core/toraversion.h, refreshed on every build
find_package(Git QUIET)
add_custom_target(tora_gitrevision ALL
  COMMAND ${CMAKE_COMMAND}
    -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
    -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/gitrevision.h
    -DPROJECT_VERSION=${PROJECT_VERSION}
    -DPROJECT_VERSION_SUFFIX=${TORA_VERSION_SUFFIX}
    -DPROJECT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    -DPROJECT_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
    -DGIT_EXECUTABLE=${GIT_EXECUTABLE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/gitrevision.cmake
  BYPRODUCTS ${CMAKE_CURRENT_BINARY_DIR}/gitrevision.h
  COMMENT "Checking the git revision"
  VERBATIM)

add_subdirectory(extlibs)
add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
