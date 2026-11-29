#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Signs TOra.app ad hoc, without which macOS on Apple silicon runs nothing.
#
#   utils/mac/sign-bundle.sh path/to/TOra.app
#
# Not "codesign --deep": an Oracle Instant Client inside the application
# (Contents/Resources/instantclient, in a build for testers) keeps the
# signature Oracle gave it and is not touched: it is in Resources, where
# files are sealed as they are, because its folder holds more than code. Everything else is signed
# from the inside out, then the application itself.
set -eu
app=$1
[ -d "$app/Contents" ] || { echo "$app is not an application" >&2; exit 1; }

sign() { codesign --force --sign - "$1"; }

# libraries and plugins that are single files
find "$app/Contents" -type f \( -name '*.dylib' -o -name '*.so' \) ! -path '*/Resources/instantclient*/*' ! -path '*.framework/*' | while read -r file; do
    sign "$file"
done
# what else can be run, apart from the program itself
find "$app/Contents/MacOS" "$app/Contents/PlugIns" -type f -perm -u+x ! -name '*.dylib' ! -name '*.so' 2>/dev/null | while read -r file; do
    [ "$file" = "$app/Contents/MacOS/TOra" ] || sign "$file"
done
# frameworks, each as a whole
find "$app/Contents/Frameworks" -maxdepth 1 -name '*.framework' 2>/dev/null | while read -r framework; do
    sign "$framework"
done
sign "$app"
codesign --verify --strict "$app"
echo "signed $app"
