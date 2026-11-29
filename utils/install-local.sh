#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Installs the build into a directory of its own under the home directory, so
# that the TOra in daily use is not the one being rebuilt: a running program
# that loads its Oracle plugin after a rebuild gets a plugin that does not
# match it.
#
#   utils/install-local.sh [build directory] [prefix]
#
# Refuses while a TOra started from the prefix is running.
set -eu
build=${1:-build}
prefix=${2:-$HOME/.local/tora}

if pgrep -u "$(id -u)" -f "^$prefix/bin/tora( |\$)" > /dev/null; then
    echo "TOra from $prefix is running; close it first." >&2
    exit 1
fi
# Built first: a build made before the last commit carries the version of
# the commit before it, marked dirty, in its title bar
cmake --build "$build" > /dev/null
cmake --install "$build" --prefix "$prefix" > /dev/null
# which commit it is, for "is my copy the current one?"
git -C "$(dirname "$0")/.." describe --always --dirty > "$prefix/COMMIT" 2>/dev/null || true
echo "installed $(cat "$prefix/COMMIT" 2>/dev/null) to $prefix"
