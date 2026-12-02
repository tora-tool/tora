# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Fails the build when a form connection was generated as a SIGNAL()/SLOT()
# string. Qt 6's uic writes the connections of a .ui file as typed connect()
# calls, which the compiler checks, but where it does not know the
# receiver's class (one of TOra's own widgets) it falls back to a string
# that is only checked when the program runs, and says nothing. Such a
# connection belongs in the C++ constructor of the form's class instead.
# Ivan Brezina asked for form connections that fail at compile time.
#
#   cmake -DAUTOGEN_DIR=<target>_autogen -P checkformconnections.cmake
if(NOT AUTOGEN_DIR)
  message(FATAL_ERROR "give -DAUTOGEN_DIR=<the target's _autogen folder>")
endif()
file(GLOB _forms "${AUTOGEN_DIR}/include*/ui_*.h")
if(NOT _forms)
  message(FATAL_ERROR "no generated forms (ui_*.h) under ${AUTOGEN_DIR}")
endif()
set(_found "")
foreach(_form IN LISTS _forms)
  file(STRINGS "${_form}" _lines REGEX "connect\\(.*(SIGNAL|SLOT)\\(")
  foreach(_line IN LISTS _lines)
    get_filename_component(_name "${_form}" NAME)
    string(STRIP "${_line}" _line)
    string(APPEND _found "\n  ${_name}: ${_line}")
  endforeach()
endforeach()
if(_found)
  message(FATAL_ERROR "A form connection is a SIGNAL()/SLOT() string, not checked when compiled:${_found}\n"
    "uic does not know the receiver's class: remove the connection from the .ui file and make it "
    "with connect() in the constructor of the form's class.")
endif()
