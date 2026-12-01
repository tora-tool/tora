# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Locates the Oracle Call Interface from a full client/database home or an Instant Client SDK.
# Honors OCI_ROOT, then the ORACLE_HOME environment variable.
# Defines the imported target OCI::OCI.
set(_oci_roots ${OCI_ROOT} $ENV{OCI_ROOT} $ENV{ORACLE_HOME})
find_path(OCI_INCLUDE_DIR NAMES oci.h
  HINTS ${_oci_roots} PATH_SUFFIXES rdbms/public sdk/include include oci/include
  PATHS /usr/include/oracle PATH_SUFFIXES client64 client)
# Windows: the import library oci.lib of the SDK
find_library(OCI_LIBRARY NAMES clntsh oci
  HINTS ${_oci_roots} PATH_SUFFIXES lib . sdk/lib/msvc oci/lib/msvc
  PATHS /usr/lib/oracle PATH_SUFFIXES client64/lib client/lib)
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
mark_as_advanced(OCI_INCLUDE_DIR OCI_LIBRARY OCI_XDK_INCLUDE_DIR OCI_XML_LIBRARY)
