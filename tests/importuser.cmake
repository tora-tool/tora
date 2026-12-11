# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# Only the Pending Changes list of the import window (and the session's own
# test) can make the user's hand: no other source file may name how it is
# made. Run as: cmake -DSRC=<folder of the sources> -P importuser.cmake
file(GLOB_RECURSE files "${SRC}/*.cpp" "${SRC}/*.h")
set(found "")
foreach(file IN LISTS files)
    if(file MATCHES "core/toimportsession\\.h$" OR file MATCHES "tools/toimportpending\\.(h|cpp)$")
        continue()
    endif()
    file(STRINGS "${file}" lines REGEX "toImportUserForTests|toImportUser\\(\\)")
    if(lines)
        list(APPEND found "${file}")
    endif()
endforeach()
if(found)
    message(FATAL_ERROR "these files name how the user's hand is made: ${found}")
endif()
list(LENGTH files count)
message(STATUS "ok, ${count} files read")
