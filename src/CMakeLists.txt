include(sources.cmake)

qt_add_executable(tora
  main/main.cpp
  ${TORA_SOURCES} ${TORA_HEADERS} ${TORA_FORMS}
  tora.qrc icons.qrc icons/classic/icons.qrc icons/modern/icons.qrc icons/flow/icons.qrc)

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

# Every form connection must be checked by the compiler: the build fails if
# uic wrote one as a SIGNAL()/SLOT() string (see the script)
add_custom_command(TARGET tora POST_BUILD
  COMMAND ${CMAKE_COMMAND} -DAUTOGEN_DIR=${CMAKE_CURRENT_BINARY_DIR}/tora_autogen
    -P ${PROJECT_SOURCE_DIR}/cmake/checkformconnections.cmake
  COMMENT "Checking that no form connection is a string"
  VERBATIM)

# Forms live in several directories and are included by bare file name.
file(GLOB _form_dirs LIST_DIRECTORIES true CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*")
set_target_properties(tora PROPERTIES
  AUTOUIC_SEARCH_PATHS "${_form_dirs}"
  ENABLE_EXPORTS ON
  # no console window on Windows
  WIN32_EXECUTABLE ON
  BUILD_RPATH "$ORIGIN"
  INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}/tora")
if(APPLE)
  # "$ORIGIN" means nothing to macOS; what the bundle needs macdeployqt puts into it
  set_target_properties(tora PROPERTIES BUILD_RPATH "" INSTALL_RPATH "@executable_path/../Frameworks")
endif()

target_include_directories(tora PRIVATE
  ${PROJECT_SOURCE_DIR}
  ${CMAKE_CURRENT_SOURCE_DIR}
  ${PROJECT_BINARY_DIR})

file(RELATIVE_PATH _bin_to_prefix "${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR}" "${CMAKE_BINARY_DIR}")
string(REGEX REPLACE "/$" "" _bin_to_prefix "${_bin_to_prefix}")
if(WIN32)
  # the icon of tora.exe, as Explorer and the taskbar show it
  target_sources(tora PRIVATE tora.rc)
  tora_version_resource(tora tora.exe "TOra, a database client")
endif()
if(APPLE)
  # On macOS TOra is an application bundle, TOra.app. The providers are in
  # its PlugIns folder, beside the Qt plugins that macdeployqt puts there.
  set(_providers_path "../PlugIns")
  set(_share_path "../Resources")
  set(MACOSX_BUNDLE_ICON_FILE tora.icns)
  target_sources(tora PRIVATE icons/tora.icns)
  set_source_files_properties(icons/tora.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  set_target_properties(tora PROPERTIES
    MACOSX_BUNDLE ON
    OUTPUT_NAME TOra
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/cmake/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME TOra
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.tora-tool.tora
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_COPYRIGHT "GNU General Public License, version 3. See COPYING and AUTHORS.")
else()
  set(_providers_path "${_bin_to_prefix}/${CMAKE_INSTALL_LIBDIR}/tora")
  set(_share_path "${_bin_to_prefix}/${CMAKE_INSTALL_DATADIR}/tora")
endif()
# The PL/SQL debugger (docs/DEBUGGER-PLAN.md): so far the session object and
# the engine interface, without an engine. Its log is read in the Logging
# docklet, which is therefore in every build.
target_sources(tora PRIVATE
  debugger/todebugtypes.h
  debugger/todebuglog.h debugger/todebuglog.cpp
  debugger/todebugengine.h debugger/todebugengine.cpp
  debugger/todebugsession.h debugger/todebugsession.cpp
  debugger/todebugscope.h debugger/todebugscope.cpp
  debugger/todebugdbms.h debugger/todebugdbms.cpp
  debugger/todebugcall.h debugger/todebugcall.cpp
  debugger/todebugblock.h debugger/todebugblock.cpp
  debugger/todebugroutines.h debugger/todebugroutines.cpp
  debugger/todebugenginedbmsdebug.h debugger/todebugenginedbmsdebug.cpp
  debugger/todebugjdwpwire.h debugger/todebugjdwpwire.cpp
  debugger/todebugjdwpprotocol.h debugger/todebugjdwpprotocol.cpp
  debugger/todebugjdwpconnection.h debugger/todebugjdwpconnection.cpp
  debugger/todebugenginejdwp.h debugger/todebugenginejdwp.cpp
  debugger/todebugsettings.h debugger/todebugsettings.cpp
  debugger/todebugtest.h debugger/todebugtest.cpp
  debugger/todebugcalldialog.h debugger/todebugcalldialog.cpp
  debugger/todebugwindow.h debugger/todebugwindow.cpp
  docklets/tologging.h docklets/tologging.cpp)
# Experimental docklets (TORA_EXPERIMENTAL, see the top CMakeLists.txt)
if(TORA_BUILD_EXPERIMENTAL)
  target_sources(tora PRIVATE
    docklets/tobindvars.h docklets/tobindvars.cpp)
endif()

target_compile_definitions(tora PRIVATE
  HAVE_GITREVISION_H=1
  EXPLICIT_EXPORT
  # Both are relative to the directory of the executable
  PROVIDERS_RELATIVE_PATH="${_providers_path}"
  SHARE_RELATIVE_PATH="${_share_path}"
  $<$<NOT:$<CONFIG:Debug>>:TOBUILDTYPE_RELEASE=1 QT_NO_DEBUG_OUTPUT>)

target_link_libraries(tora PRIVATE
  Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network Qt6::PrintSupport Qt6::Sql Qt6::Xml
  QScintilla::QScintilla
  Qt6Keychain::Qt6Keychain
  OpenSSL::Crypto
  ZLIB::ZLIB
  ${TORA_SQLITE}
  ermodel
  tora_antlr4_runtime
  plsqlgrammar
  mysqlgrammar
  pggrammar
  ${CMAKE_DL_LIBS})

if(UNIX AND NOT APPLE)
  target_link_libraries(tora PRIVATE Qt6::DBus)
  target_compile_definitions(tora PRIVATE TORA_KEYCHAIN_DBUS)
endif()

if(XLSXWRITER_FOUND)
  target_link_libraries(tora PRIVATE ${TORA_XLSXWRITER})
  target_compile_definitions(tora PRIVATE TORA_HAVE_XLSXWRITER)
endif()

if(PostgreSQL_FOUND)
  target_sources(tora PRIVATE connection/topgrows.cpp connection/topgrows.h)
  target_link_libraries(tora PRIVATE PostgreSQL::PostgreSQL)
  target_compile_definitions(tora PRIVATE TORA_HAVE_LIBPQ)
endif()

if(qtermwidget6_FOUND)
  target_link_libraries(tora PRIVATE qtermwidget6)
  target_compile_definitions(tora PRIVATE TORA_HAVE_QTERMWIDGET)
endif()

# Windows has no QTermWidget: there the terminal is TOra's own, a view over a
# pseudo console (docs/WINDOWS-TERMINAL.md).
if(WIN32)
  target_sources(tora PRIVATE
    widgets/toterminalscreen.cpp widgets/toterminalscreen.h
    widgets/toterminalkeys.cpp widgets/toterminalkeys.h
    widgets/toterminalview.cpp widgets/toterminalview.h
    widgets/toterminalconpty.cpp widgets/toterminalconpty.h)
  target_compile_definitions(tora PRIVATE TORA_HAVE_CONPTY)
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
  if(APPLE)
    # Into the bundle, with nothing of this machine in them: no path to the
    # Oracle client they were built against. TOra loads the client itself,
    # by its full path, before it loads these (see tooraclefind.cpp).
    set_target_properties(poracle trotl PROPERTIES
      LIBRARY_OUTPUT_DIRECTORY $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns
      BUILD_WITH_INSTALL_RPATH ON
      INSTALL_RPATH "@loader_path")
  endif()
  tora_version_resource(poracle libporacle.dll "TOra: the Oracle connection provider")
  install(TARGETS poracle LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/tora)
endif()

install(TARGETS tora RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} BUNDLE DESTINATION .)

if(APPLE)
  # "ninja macdeploy" makes TOra.app complete: the Qt frameworks and plugins
  # and the other libraries it needs are copied in, for the providers too,
  # and the whole is signed ad hoc, without which macOS on Apple silicon
  # runs nothing. The Oracle client is not part of it, unless a build for
  # testers is asked for with -DTORA_BUNDLE_INSTANTCLIENT=<folder of an
  # Instant Client>: then that folder is copied into the application as
  # Contents/Resources/instantclient, unchanged and with Oracle's license
  # files, and TOra uses it before any other (connection/tooraclefind.cpp).
  # Oracle's terms decide who such a build may be given to.
  # For a release the whole is signed with a Developer ID instead:
  # -DTORA_MAC_SIGN_IDENTITY="Developer ID Application: Name (TEAMID)", as
  # "security find-identity -v -p codesigning" lists it. Apple's notary
  # service then takes it (utils/mac/notarize.sh).
  set(TORA_MAC_SIGN_IDENTITY "-" CACHE STRING "macOS: the identity TOra.app is signed with; - signs ad hoc")
  set(TORA_BUNDLE_INSTANTCLIENT "" CACHE PATH "macOS: the folder of an Oracle Instant Client to put into TOra.app (builds for testers)")
  get_target_property(_qmake Qt6::qmake IMPORTED_LOCATION)
  get_filename_component(_qt_bin ${_qmake} DIRECTORY)
  find_program(MACDEPLOYQT NAMES macdeployqt macdeployqt6 HINTS ${_qt_bin})
  if(MACDEPLOYQT)
    set(_deploy_plugins "")
    if(TORA_ENABLE_ORACLE)
      set(_deploy_plugins
        -executable=$<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/libporacle.so
        -executable=$<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/libtrotl.dylib)
      set(_deploy_depends poracle)
    endif()
    # TOra's icons are SVG, read through Qt's image plugin for that format.
    # macdeployqt brings the plugins of the modules a program links; TOra
    # links none of Qt SVG, so the plugin is put there first, and
    # macdeployqt then sees to what it needs.
    execute_process(COMMAND ${_qmake} -query QT_INSTALL_PLUGINS OUTPUT_VARIABLE _qt_plugins OUTPUT_STRIP_TRAILING_WHITESPACE)
    set(_svg_plugin ${_qt_plugins}/imageformats/libqsvg.dylib)
    if(NOT EXISTS ${_svg_plugin})
      message(FATAL_ERROR "The SVG image plugin of Qt is not at ${_svg_plugin}: TOra.app would have no icons. Install Qt SVG.")
    endif()
    # The terminal widget looks for its key bindings and color schemes in
    # the Resources of the bundle it is in.
    set(_terminal_data "")
    if(qtermwidget6_FOUND)
      get_filename_component(_terminal_share "${qtermwidget6_DIR}/../../../share/qtermwidget6" ABSOLUTE)
      if(NOT EXISTS ${_terminal_share}/kb-layouts)
        message(FATAL_ERROR "The key bindings of QTermWidget are not at ${_terminal_share}/kb-layouts")
      endif()
      set(_terminal_data
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${_terminal_share}/kb-layouts $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/kb-layouts
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${_terminal_share}/color-schemes $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/color-schemes)
    endif()
    set(_bundle_client "")
    if(TORA_BUNDLE_INSTANTCLIENT)
      if(NOT EXISTS ${TORA_BUNDLE_INSTANTCLIENT}/libclntsh.dylib)
        message(FATAL_ERROR "TORA_BUNDLE_INSTANTCLIENT: there is no libclntsh.dylib in ${TORA_BUNDLE_INSTANTCLIENT}")
      endif()
      # as it is: nothing of Oracle's is changed, its links between the libraries are relative already
      set(_bundle_client
        COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/instantclient
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources
        COMMAND cp -R ${TORA_BUNDLE_INSTANTCLIENT}/ $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/instantclient)
      message(STATUS "TOra.app will carry the Oracle Instant Client of ${TORA_BUNDLE_INSTANTCLIENT}")
    endif()
    # The same for a tunnel to the testers' database: a folder with
    # cloudflared and tunnel.env (see core/totunnel.h), which holds a secret
    # and is never among the sources.
    set(TORA_BUNDLE_TUNNEL "" CACHE PATH "macOS: a folder with cloudflared and tunnel.env to put into TOra.app (builds for testers)")
    set(_bundle_tunnel "")
    if(TORA_BUNDLE_TUNNEL)
      if(NOT EXISTS ${TORA_BUNDLE_TUNNEL}/cloudflared OR NOT EXISTS ${TORA_BUNDLE_TUNNEL}/tunnel.env)
        message(FATAL_ERROR "TORA_BUNDLE_TUNNEL: ${TORA_BUNDLE_TUNNEL} needs cloudflared and tunnel.env")
      endif()
      set(_bundle_tunnel
        COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/tunnel
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/tunnel
        COMMAND cp -p ${TORA_BUNDLE_TUNNEL}/cloudflared ${TORA_BUNDLE_TUNNEL}/tunnel.env $<TARGET_BUNDLE_CONTENT_DIR:tora>/Resources/tunnel/)
      message(STATUS "TOra.app will carry the tunnel of ${TORA_BUNDLE_TUNNEL}")
    endif()
    # Qt's MySQL driver (Homebrew: qt-mariadb) is built on MariaDB
    # Connector/C, which loads the ways to log in as plugins of its own,
    # caching_sha2_password among them: MySQL 8 uses it for every account.
    # macdeployqt brings the driver and the library; the plugins are put
    # into PlugIns/mariadb here, where TOra tells the library to look
    # (connection/toqmysqlprovider.cpp), and macdeployqt sees to what they need.
    set(_mariadb_copy "")
    set(_mariadb_plugins "")
    set(_mariadb_deploy "")
    if(EXISTS ${_qt_plugins}/sqldrivers/libqsqlmysql.dylib)
      execute_process(COMMAND otool -L ${_qt_plugins}/sqldrivers/libqsqlmysql.dylib OUTPUT_VARIABLE _mysql_links)
      if(_mysql_links MATCHES "[\t ]([^\n]*)/libmariadb[^\n/]*\\.dylib")
        file(REAL_PATH "${CMAKE_MATCH_1}" _mariadb_lib)
        file(GLOB _mariadb_plugins ${_mariadb_lib}/mariadb/plugin/*.so)
        foreach(_plugin IN LISTS _mariadb_plugins)
          get_filename_component(_plugin_name ${_plugin} NAME)
          list(APPEND _mariadb_copy COMMAND ${CMAKE_COMMAND} -E copy ${_plugin} $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/mariadb/${_plugin_name})
          list(APPEND _mariadb_deploy -executable=$<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/mariadb/${_plugin_name})
        endforeach()
        list(LENGTH _mariadb_plugins _mariadb_count)
        message(STATUS "TOra.app will carry Qt's MySQL driver with ${_mariadb_count} plugins of MariaDB Connector/C from ${_mariadb_lib}/mariadb/plugin")
      else()
        message(STATUS "TOra.app will carry Qt's MySQL driver; it is not built on MariaDB Connector/C")
      endif()
    else()
      message(STATUS "TOra.app will have no MySQL driver: Qt has none (Homebrew: qt-mariadb)")
    endif()
    if(NOT EXISTS ${_qt_plugins}/sqldrivers/libqsqlpsql.dylib)
      message(STATUS "TOra.app will have no PostgreSQL driver: Qt has none (Homebrew: qt-postgresql)")
    endif()
    # Graphviz's dot lays out the Query Model and the diagrams
    find_program(GRAPHVIZ_DOT dot)
    set(_bundle_graphviz "")
    if(GRAPHVIZ_DOT)
      set(_bundle_graphviz COMMAND ${PROJECT_SOURCE_DIR}/utils/mac/graphviz.sh $<TARGET_BUNDLE_DIR:tora> ${GRAPHVIZ_DOT})
      message(STATUS "TOra.app will carry Graphviz's dot from ${GRAPHVIZ_DOT}")
    else()
      message(STATUS "TOra.app will have no Graphviz: there is no dot (Homebrew: graphviz)")
    endif()
    add_custom_target(macdeploy
      ${_terminal_data}
      COMMAND ${CMAKE_COMMAND} -E rm -rf $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/mariadb
      COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/mariadb
      ${_mariadb_copy}
      COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/imageformats
      COMMAND ${CMAKE_COMMAND} -E copy ${_svg_plugin} $<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/imageformats/libqsvg.dylib
      COMMAND ${MACDEPLOYQT} $<TARGET_BUNDLE_DIR:tora> ${_deploy_plugins} ${_mariadb_deploy}
              -executable=$<TARGET_BUNDLE_CONTENT_DIR:tora>/PlugIns/imageformats/libqsvg.dylib -verbose=1
      # the license texts of the client libraries behind the two drivers,
      # and of QtKeychain, OpenSSL and libxlsxwriter, which TOra links itself
      COMMAND ${PROJECT_SOURCE_DIR}/utils/mac/licenses.sh $<TARGET_BUNDLE_DIR:tora>
              ${_qt_plugins}/sqldrivers/libqsqlmysql.dylib ${_qt_plugins}/sqldrivers/libqsqlpsql.dylib ${_mariadb_plugins}
              +$<TARGET_FILE:Qt6Keychain::Qt6Keychain> +${OPENSSL_CRYPTO_LIBRARY} $<$<BOOL:${XLSXWRITER_LIBRARY}>:+${XLSXWRITER_LIBRARY}>
      ${_bundle_graphviz}
      ${_bundle_client}
      ${_bundle_tunnel}
      COMMAND ${PROJECT_SOURCE_DIR}/utils/mac/sign-bundle.sh $<TARGET_BUNDLE_DIR:tora> ${TORA_MAC_SIGN_IDENTITY}
      DEPENDS tora ${_deploy_depends}
      COMMENT "Completing TOra.app with macdeployqt and signing it ad hoc"
      VERBATIM)
  endif()
endif()
if(UNIX AND NOT APPLE)
  install(FILES tora.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  # the icon the desktop file names (Icon=tora)
  install(FILES icons/tora.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES icons/tora.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/32x32/apps)
endif()
