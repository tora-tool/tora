# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# The helper that renders TOra's icons for the contact sheets; see README.md.
# Built on its own, outside TOra's build:
#   cmake -S utils/icons/classic -B <dir> -G Ninja && ninja -C <dir>
cmake_minimum_required(VERSION 3.20)
project(iconrender CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTORCC ON)
find_package(Qt6 REQUIRED COMPONENTS Gui)
set(TORA_SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../../src)
add_executable(iconrender render.cpp ${TORA_SRC}/core/toicons.cpp
  ${TORA_SRC}/icons/classic/icons.qrc)
target_include_directories(iconrender PRIVATE ${TORA_SRC})
target_link_libraries(iconrender PRIVATE Qt6::Gui)
