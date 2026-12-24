cmake_minimum_required(VERSION 3.25)

project(TOra
  VERSION 4.0.0
  DESCRIPTION "Toolkit for Oracle"
  HOMEPAGE_URL "https://github.com/tora-tool/tora"
  LANGUAGES CXX)

# What follows the number in the version TOra shows, for a pre-release. The
# git tag of a release is "v" + number + suffix, here v4.0.0-alpha.14.
set(TORA_VERSION_SUFFIX "-alpha.14")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# On Windows each of TOra's own binaries says what it is: product "TOra", the
# version, a description (cmake/version.rc.in). The service that signs the
# releases signs a file as TOra's only if it says so.
function(tora_version_resource target file description)
  if(NOT WIN32)
    return()
  endif()
  get_target_property(_type ${target} TYPE)
  if(_type STREQUAL "EXECUTABLE")
    set(TORA_RC_FILETYPE VFT_APP)
  else()
    set(TORA_RC_FILETYPE VFT_DLL)
  endif()
  if(TORA_VERSION_SUFFIX)
    set(TORA_RC_FILEFLAGS VS_FF_PRERELEASE)
  else()
    set(TORA_RC_FILEFLAGS 0)
  endif()
  set(TORA_RC_NAME ${target})
  set(TORA_RC_FILE ${file})
  set(TORA_RC_DESCRIPTION ${description})
  configure_file(${PROJECT_SOURCE_DIR}/cmake/version.rc.in
    ${PROJECT_BINARY_DIR}/version-${target}.rc @ONLY)
  target_sources(${target} PRIVATE ${PROJECT_BINARY_DIR}/version-${target}.rc)
endfunction()
include(GNUInstallDirs)

# The build tree is laid out like an installation, so that the executable finds
# its plugins the same way in both.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR})
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_LIBDIR}/tora)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
  # Sources are UTF-8; the generated PL/SQL parser needs more sections than an
  # object file has by default.
  add_compile_options(/utf-8 /bigobj /permissive- /Zc:__cplusplus)
  # C4661: an exported class derived from toSingleton<T> makes MSVC look for
  # Instance() in every file. It is defined in one file on purpose, see
  # src/core/tosingleton.h.
  add_compile_options(/wd4661)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS _USE_MATH_DEFINES)
endif()
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(TORA_ENABLE_ORACLE "Build the Oracle connection provider (needs OCI)" ON)

# Experimental features, as TOra 3's USE_EXPERIMENTAL: the Logging docklet
# (TLOG channels, among them the Oracle client search) and the Bind Values
# docklet, and the code under #ifdef TORA_EXPERIMENTAL. Off for releases;
# always on in Debug builds. For every target: TLOG's inline functions in
# core/tologger.h must be the same in the program and its providers.
option(TORA_EXPERIMENTAL "Build TOra's experimental features (always on in Debug builds)" OFF)
if(TORA_EXPERIMENTAL OR CMAKE_BUILD_TYPE STREQUAL "Debug")
  set(TORA_BUILD_EXPERIMENTAL ON)
  add_compile_definitions(TORA_EXPERIMENTAL)
  message(STATUS "Experimental features: on")
else()
  set(TORA_BUILD_EXPERIMENTAL OFF)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Network PrintSupport Sql Xml)
find_package(Qt6 6.4 QUIET COMPONENTS LinguistTools)
find_package(QScintilla REQUIRED)
# Saved passwords go to the keychain of the system and nowhere else
# (docs/KEYCHAIN-PLAN.md): 0.14 is the first with isAvailable()
find_package(Qt6Keychain 0.14 REQUIRED)
# As a static library (utils/windows/qtkeychain.ps1) its header must not
# declare the classes as imported from a DLL
get_target_property(_keychain_type Qt6Keychain::Qt6Keychain TYPE)
if(_keychain_type STREQUAL "STATIC_LIBRARY")
  add_compile_definitions(QT6KEYCHAIN_STATIC_DEFINE)
endif()
# The export of saved connections encrypts their passwords under a primary
# password (src/core/toconnectionfile.h)
find_package(OpenSSL REQUIRED COMPONENTS Crypto)
# Linux: whether a keychain can be reached is asked of the session bus
if(UNIX AND NOT APPLE)
  find_package(Qt6 6.4 REQUIRED COMPONENTS DBus)
endif()
# The terminal of the assistant dock: QTermWidget on Linux and macOS; Windows
# has a terminal of TOra's own (src/CMakeLists.txt). A build without either
# opens the agent in a terminal window of the system instead.
find_package(qtermwidget6 QUIET)

# zlib: the import of table data reads Excel workbooks, which are zip files.
find_package(ZLIB REQUIRED)
# The scratch database of the assisted import uses SQLite's own C API (an
# authorizer, which Qt's driver does not reach).
find_package(SQLite3 3.37 REQUIRED)
# CMake 4.3 renamed the target; older ones know only the first name.
if(TARGET SQLite3::SQLite3)
  set(TORA_SQLITE SQLite3::SQLite3)
else()
  set(TORA_SQLITE SQLite::SQLite3)
endif()

# Excel workbooks (.xlsx) for the export of result grids: optional. Without
# the library the export offers its other formats.
# pkg-config where there is one (Linux, Homebrew), else the header and the
# library in the prefixes CMake searches (vcpkg on Windows).
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(XLSXWRITER IMPORTED_TARGET xlsxwriter)
endif()
if(XLSXWRITER_FOUND)
  set(TORA_XLSXWRITER PkgConfig::XLSXWRITER)
  list(FILTER XLSXWRITER_LINK_LIBRARIES INCLUDE REGEX "xlsxwriter")
  list(GET XLSXWRITER_LINK_LIBRARIES 0 XLSXWRITER_LIBRARY)
else()
  find_path(XLSXWRITER_INCLUDE_DIR xlsxwriter.h)
  find_library(XLSXWRITER_LIBRARY NAMES xlsxwriter libxlsxwriter)
  if(XLSXWRITER_INCLUDE_DIR AND XLSXWRITER_LIBRARY)
    add_library(tora_xlsxwriter UNKNOWN IMPORTED)
    set_target_properties(tora_xlsxwriter PROPERTIES IMPORTED_LOCATION "${XLSXWRITER_LIBRARY}"
                          INTERFACE_INCLUDE_DIRECTORIES "${XLSXWRITER_INCLUDE_DIR}")
    set(TORA_XLSXWRITER tora_xlsxwriter)
    set(XLSXWRITER_FOUND TRUE)
  endif()
endif()
if(XLSXWRITER_FOUND)
  message(STATUS "libxlsxwriter: ${TORA_XLSXWRITER}, Excel workbooks in the export")
else()
  message(STATUS "libxlsxwriter: not found, the export offers no Excel workbook")
endif()
# libpq, PostgreSQL's client library (Qt's driver uses it too): optional.
# With it a PostgreSQL session knows its transaction state without asking
# the server, and Stop cancels through the protocol; without it TOra keeps
# count itself and stops a statement with pg_cancel_backend().
find_package(PostgreSQL QUIET)
if(PostgreSQL_FOUND)
  message(STATUS "PostgreSQL client library (libpq): ${PostgreSQL_LIBRARIES}")
else()
  message(STATUS "PostgreSQL client library (libpq): not found, PostgreSQL sessions work without it in a reduced way")
endif()
# ANTLR 4: the tool generates the SQL lexers at build time, the runtime is linked in.
# The tool is the antlr4 command of a distribution package (antlr with Homebrew) or, where there is
# none, the jar from antlr.org run with Java. It has to be of the runtime's version.
find_package(antlr4-runtime 4.10 REQUIRED CONFIG)
set(ANTLR4_JAR "" CACHE FILEPATH "The ANTLR 4 tool as a jar; empty to use the antlr4 command")
if(ANTLR4_JAR)
  find_package(Java REQUIRED COMPONENTS Runtime)
  set(ANTLR4_COMMAND ${Java_JAVA_EXECUTABLE} -jar ${ANTLR4_JAR})
else()
  find_program(ANTLR4_EXECUTABLE NAMES antlr4 antlr REQUIRED)
  set(ANTLR4_COMMAND ${ANTLR4_EXECUTABLE})
endif()
# The runtime as a shared library where there is one, else the static one
add_library(tora_antlr4_runtime INTERFACE)
if(TARGET antlr4_shared)
  target_link_libraries(tora_antlr4_runtime INTERFACE antlr4_shared)
else()
  target_link_libraries(tora_antlr4_runtime INTERFACE antlr4_static)
endif()
# ANTLR 4.10's CMake package (Ubuntu 24.04) gives its headers' place only in
# this variable, not with the targets
if(ANTLR4_INCLUDE_DIR)
  target_include_directories(tora_antlr4_runtime SYSTEM INTERFACE ${ANTLR4_INCLUDE_DIR})
endif()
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
