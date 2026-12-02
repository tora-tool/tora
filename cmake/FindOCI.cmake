# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Locates the Oracle Call Interface from a full client/database home or an Instant Client SDK.
# Honors OCI_ROOT, then the ORACLE_HOME environment variable, then the places
# a client is installed to without either:
# - Linux: Oracle's Instant Client rpms, /usr/include/oracle/<version>/client64
#   and /usr/lib/oracle/<version>/client64/lib, the newest version first;
# - Windows: the Oracle homes in the registry (HKLM\SOFTWARE\ORACLE\KEY_*,
#   ORACLE_HOME), so Oracle XE or a client is found without ORACLE_HOME set;
# - macOS: MacPorts' Instant Client (/opt/local/lib/oracle) and Instant
#   Clients unpacked into ~/oracle/instantclient*.
# The last three follow FindOracle.cmake of Ivan Brezina's qt6 branch of
# tora-tool/tora, which searched fixed versions and registry keys.
# Defines the imported target OCI::OCI.
set(_oci_roots ${OCI_ROOT} $ENV{OCI_ROOT} $ENV{ORACLE_HOME})

if(CMAKE_HOST_WIN32)
  cmake_host_system_information(RESULT _oci_keys QUERY WINDOWS_REGISTRY "HKLM/SOFTWARE/ORACLE" SUBKEYS)
  foreach(_oci_key IN LISTS _oci_keys)
    if(_oci_key MATCHES "^KEY_")
      cmake_host_system_information(RESULT _oci_home QUERY WINDOWS_REGISTRY "HKLM/SOFTWARE/ORACLE/${_oci_key}" VALUE ORACLE_HOME)
      if(_oci_home)
        file(TO_CMAKE_PATH "${_oci_home}" _oci_home)
        list(APPEND _oci_roots "${_oci_home}")
      endif()
    endif()
  endforeach()
endif()

if(APPLE)
  file(GLOB _oci_mac LIST_DIRECTORIES true "$ENV{HOME}/oracle/instantclient*")
  list(SORT _oci_mac COMPARE NATURAL ORDER DESCENDING)
  list(APPEND _oci_roots ${_oci_mac} /opt/local/lib/oracle)
endif()

# Oracle's rpms: one folder per version, the newest first
file(GLOB _oci_rpm_include LIST_DIRECTORIES true /usr/include/oracle/*/client64 /usr/include/oracle/*/client)
file(GLOB _oci_rpm_lib LIST_DIRECTORIES true /usr/lib/oracle/*/client64/lib /usr/lib/oracle/*/client/lib)
list(SORT _oci_rpm_include COMPARE NATURAL ORDER DESCENDING)
list(SORT _oci_rpm_lib COMPARE NATURAL ORDER DESCENDING)

find_path(OCI_INCLUDE_DIR NAMES oci.h
  HINTS ${_oci_roots} PATH_SUFFIXES rdbms/public sdk/include include oci/include
  PATHS ${_oci_rpm_include})
# Windows: the import library oci.lib of the SDK
find_library(OCI_LIBRARY NAMES clntsh oci
  HINTS ${_oci_roots} PATH_SUFFIXES lib . sdk/lib/msvc oci/lib/msvc
  PATHS ${_oci_rpm_lib})
include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(OCI REQUIRED_VARS OCI_LIBRARY OCI_INCLUDE_DIR)
if(OCI_FOUND AND NOT TARGET OCI::OCI)
  add_library(OCI::OCI UNKNOWN IMPORTED)
  set_target_properties(OCI::OCI PROPERTIES
    IMPORTED_LOCATION "${OCI_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${OCI_INCLUDE_DIR}")
endif()
# Optional XMLTYPE support from the XDK, which only a full client or database home ships.
find_path(OCI_XDK_INCLUDE_DIR NAMES xml.h HINTS ${_oci_roots} PATH_SUFFIXES xdk/include)
find_library(OCI_XML_LIBRARY NAMES libxml.a xml HINTS ${_oci_roots} PATH_SUFFIXES lib)
if(OCI_FOUND AND OCI_XDK_INCLUDE_DIR AND OCI_XML_LIBRARY AND NOT TARGET OCI::XML)
  add_library(OCI::XML UNKNOWN IMPORTED)
  set_target_properties(OCI::XML PROPERTIES
    IMPORTED_LOCATION "${OCI_XML_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${OCI_XDK_INCLUDE_DIR}"
    INTERFACE_COMPILE_DEFINITIONS "ORACLE_HAS_XML"
    INTERFACE_LINK_LIBRARIES "OCI::OCI")
endif()
unset(_oci_roots)
unset(_oci_keys)
unset(_oci_key)
unset(_oci_home)
unset(_oci_mac)
unset(_oci_rpm_include)
unset(_oci_rpm_lib)
mark_as_advanced(OCI_INCLUDE_DIR OCI_LIBRARY OCI_XDK_INCLUDE_DIR OCI_XML_LIBRARY)
