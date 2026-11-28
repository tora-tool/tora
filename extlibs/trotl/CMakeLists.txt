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
  src/trotl_var.cpp)
if(TARGET OCI::XML)
  target_sources(trotl PRIVATE src/trotl_xml.cpp)
  target_link_libraries(trotl PUBLIC OCI::XML)
endif()
target_include_directories(trotl PUBLIC src)
target_compile_definitions(trotl
  PRIVATE TROTL_MAKE_DLL
  PUBLIC EXPLICIT_EXPORT
  INTERFACE TROTL_DLL)
target_link_libraries(trotl PUBLIC OCI::OCI Boost::headers)
set_target_properties(trotl PROPERTIES AUTOMOC OFF AUTOUIC OFF AUTORCC OFF)
# A DLL goes next to the executable, where Windows looks for it
install(TARGETS trotl
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/tora
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
