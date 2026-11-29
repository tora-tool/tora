# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Writes gitrevision.h from the state of the git checkout. Run at build time,
# so that the version the application shows is that of the sources it was
# built from, not of the last configure run. The file is only rewritten when
# its contents change.
#
#   cmake -DSOURCE_DIR=... -DOUTPUT=... -DPROJECT_VERSION=... -DPROJECT_VERSION_SUFFIX=... -DPROJECT_VERSION_MAJOR=...
#         -DPROJECT_VERSION_MINOR=... -DCMAKE_BUILD_TYPE=... -DGIT_EXECUTABLE=... -P gitrevision.cmake
set(_release "v${PROJECT_VERSION}${PROJECT_VERSION_SUFFIX}")
set(TORA_GIT_DESCRIBE "${_release}")
set(TORA_GIT_SHA1 "")
set(TORA_GIT_COUNT "0")
set(TORA_GIT_BRANCH "")
if(GIT_EXECUTABLE AND EXISTS "${SOURCE_DIR}/.git")
  foreach(_q "DESCRIBE;describe;--tags;--dirty;--always" "SHA1;rev-parse;--short;HEAD"
             "BRANCH;rev-parse;--abbrev-ref;HEAD" "COUNT;rev-list;--count;HEAD")
    list(POP_FRONT _q _name)
    execute_process(COMMAND "${GIT_EXECUTABLE}" ${_q} WORKING_DIRECTORY "${SOURCE_DIR}"
      OUTPUT_VARIABLE _out OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE _rc)
    if(_rc EQUAL 0)
      set(TORA_GIT_${_name} "${_out}")
    endif()
  endforeach()
endif()
# git describe counts from the nearest tag. Where the tag of this release is
# missing, as in a clone made without tags, that would be an older version's.
string(FIND "${TORA_GIT_DESCRIBE}" "${_release}" _at)
if(NOT _at EQUAL 0)
  set(_dirty "")
  if(TORA_GIT_DESCRIBE MATCHES "-dirty$")
    set(_dirty "-dirty")
  endif()
  set(TORA_GIT_DESCRIBE "${_release}")
  if(TORA_GIT_SHA1)
    string(APPEND TORA_GIT_DESCRIBE "-g${TORA_GIT_SHA1}${_dirty}")
  endif()
endif()
set(TORA_BUILD_TAG "$ENV{BUILD_TAG}")
# The day only: the header, and what includes it, is then rebuilt at most once a day
string(TIMESTAMP TORA_BUILD_DATE "%Y-%m-%d")
configure_file("${SOURCE_DIR}/cmake/gitrevision.h.in" "${OUTPUT}" @ONLY)
