#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Signs TOra.app: ad hoc by default, without which macOS on Apple silicon
# runs nothing, or with a Developer ID for a release.
#
#   utils/mac/sign-bundle.sh path/to/TOra.app [identity]
#
# The identity is what "security find-identity -v -p codesigning" lists, for
# example "Developer ID Application: Name (TEAMID)"; it can also come from
# the environment as TORA_SIGN_IDENTITY. With one, the files are signed with
# the hardened runtime and a timestamp, as Apple's notary service wants
# them (utils/mac/notarize.sh), and the program gets the entitlements of
# utils/mac/tora.entitlements.
#
# Not "codesign --deep": an Oracle Instant Client inside the application
# (Contents/Resources/instantclient, in a build for testers) keeps the
# signature Oracle gave it and is not touched: it is in Resources, where
# files are sealed as they are, because its folder holds more than code. Everything else is signed
# from the inside out, then the application itself.
set -eu
app=$1
identity=${2:-${TORA_SIGN_IDENTITY:--}}
[ -d "$app/Contents" ] || { echo "$app is not an application" >&2; exit 1; }
here=$(cd "$(dirname "$0")" && pwd)

if [ "$identity" = "-" ]; then
    sign() { codesign --force --sign - "$1"; }
    sign_program() { sign "$1"; }
else
    sign() { codesign --force --options runtime --timestamp --sign "$identity" "$1"; }
    sign_program() { codesign --force --options runtime --timestamp --entitlements "$here/tora.entitlements" --sign "$identity" "$1"; }
fi

# libraries and plugins that are single files
find "$app/Contents" -type f \( -name '*.dylib' -o -name '*.so' \) ! -path '*/Resources/instantclient*/*' ! -path '*.framework/*' | while read -r file; do
    sign "$file"
done
# what else can be run, apart from the program itself
find "$app/Contents/MacOS" "$app/Contents/PlugIns" "$app/Contents/Resources/graphviz" -type f -perm -u+x ! -name '*.dylib' ! -name '*.so' 2>/dev/null | while read -r file; do
    [ "$file" = "$app/Contents/MacOS/TOra" ] || sign "$file"
done
# frameworks, each as a whole
find "$app/Contents/Frameworks" -maxdepth 1 -name '*.framework' 2>/dev/null | while read -r framework; do
    sign "$framework"
done
sign_program "$app"
codesign --verify --strict "$app"
if [ "$identity" = "-" ]; then echo "signed $app ad hoc"; else echo "signed $app as $identity"; fi
