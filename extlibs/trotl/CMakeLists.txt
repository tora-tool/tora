# trotl: the C++ wrapper over OCI used by the Oracle connection provider.
add_library(trotl SHARED
  src/trotl_anydata.cpp
  src/trotl_collection.cpp
  src/trotl_conn.cpp
  src/trotl_convertor.cpp
  src/trotl_cursor.cpp
  src/trotl_date.cpp
  src/trotl_describe.cpp
  src/trotl_error.cpp
  src/trotl_int.cpp
  src/trotl_lob.cpp
  src/trotl_misc.cpp
  src/trotl_parser.cpp
  src/trotl_rid.cpp
  src/trotl_spatial.cpp
  src/trotl_stat.cpp
  src/trotl_string.cpp
  src/trotl_var.cpp
  src/trotl_xmltext.cpp)
if(TARGET OCI::XML AND (APPLE OR WIN32))
  target_sources(trotl PRIVATE src/trotl_xml.cpp)
  target_link_libraries(trotl PUBLIC OCI::XML)
endif()
target_include_directories(trotl PUBLIC src)
target_compile_definitions(trotl
  PRIVATE TROTL_MAKE_DLL
  PUBLIC EXPLICIT_EXPORT
  INTERFACE TROTL_DLL)
tora_version_resource(trotl trotl.dll "TOra: trotl, the C++ wrapper over the Oracle Call Interface")
if(UNIX AND NOT APPLE)
  # Linux: trotl works with the Oracle client that is there, of whatever
  # version (19 and later), not only with the one it was built against.
  # - It names the client "libclntsh.so", which every client has, not by the
  #   soname of the client it was built with (libclntsh.so.23.1): it is
  #   linked to an empty library of that name and without a soname, and the
  #   OCI functions stay undefined until the real client is loaded.
  # - TOra loads trotl through ~/.tora/poracle, where "instantclient" links
  #   to the client it found (connection/tooraclefind.cpp). trotl looks
  #   there with $ORIGIN/instantclient, as a DT_RPATH: unlike a RUNPATH it
  #   holds for the client's own libraries too (libnnz19.so, which a client
  #   without a search path of its own, like Instant Client 19, needs).
  # - No XMLTYPE support from the XDK: its static library belongs to one
  #   client version.
  add_library(trotl_clntsh_name SHARED stub/clntsh_stub.cpp)
  set_target_properties(trotl_clntsh_name PROPERTIES OUTPUT_NAME clntsh NO_SONAME ON
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/clntsh-name)
  add_dependencies(trotl trotl_clntsh_name)
  target_include_directories(trotl SYSTEM PUBLIC $<TARGET_PROPERTY:OCI::OCI,INTERFACE_INCLUDE_DIRECTORIES>)
  target_link_options(trotl PRIVATE -L${CMAKE_CURRENT_BINARY_DIR}/clntsh-name
    LINKER:--no-as-needed -lclntsh LINKER:--as-needed LINKER:--disable-new-dtags)
  set_target_properties(trotl PROPERTIES BUILD_WITH_INSTALL_RPATH ON INSTALL_RPATH "$ORIGIN/instantclient")
else()
  target_link_libraries(trotl PUBLIC OCI::OCI)
endif()
set_target_properties(trotl PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
# A DLL goes next to the executable, where Windows looks for it
install(TARGETS trotl
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/tora
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
