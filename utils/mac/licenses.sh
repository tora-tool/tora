#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Puts the license texts of the libraries that go into TOra.app beside Qt
# into it: those behind Qt's database drivers (MariaDB Connector/C, libpq
# and what those two use), and those TOra links itself (QtKeychain,
# OpenSSL).
#
#   utils/mac/licenses.sh path/to/TOra.app driver.dylib... +library.dylib...
#
# A name with "+" in front is a library whose own texts are wanted as well
# as those of what it names.
# The drivers are named as they are on the build machine, before
# macdeployqt copied them: from each, the libraries it names are followed
# (not the system's, not Qt's), and for each one the texts at the top of
# the folder it was installed in (Homebrew: its keg) are copied to
# Contents/Resources/licenses/<name of that folder>.
set -eu
app=$1
shift
out="$app/Contents/Resources/licenses"
rm -rf "$out"
mkdir -p "$out"

seen=""
follow() {
    for library in $(otool -L "$1" | tail -n +2 | awk '{print $1}'); do
        case "$library" in
            /usr/lib/*|/System/*|@*|*/Qt*.framework/*) continue ;;
        esac
        [ -e "$library" ] || continue
        real=$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$library")
        case " $seen " in *" $real "*) continue ;; esac
        seen="$seen $real"
        texts "$real"
        follow "$real"
    done
}
# the texts of the library $1, a real path
texts() {
    # <prefix>/lib/libname.dylib: the texts are in <prefix>
    prefix=$(dirname "$(dirname "$1")")
    name=$(basename "$(dirname "$prefix")")
    case "$name" in Cellar|opt|local|usr|"") name=$(basename "$prefix") ;; esac
    # any case: libxlsxwriter's is License.txt
    for text in "$prefix"/[Cc][Oo][Pp][Yy][Ii][Nn][Gg]* "$prefix"/[Cc][Oo][Pp][Yy][Rr][Ii][Gg][Hh][Tt]* \
                "$prefix"/[Ll][Ii][Cc][Ee][Nn][Ss][Ee]* "$prefix"/[Nn][Oo][Tt][Ii][Cc][Ee]*; do
        [ -f "$text" ] || continue
        mkdir -p "$out/$name"
        cp "$text" "$out/$name/"
    done
}
for driver in "$@"; do
    case "$driver" in
        +*)
            driver=${driver#+}
            [ -e "$driver" ] || continue
            real=$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$driver")
            seen="$seen $real"
            texts "$real"
            follow "$real"
            ;;
        *)
            [ -e "$driver" ] && follow "$driver"
            ;;
    esac
done
echo "license texts in $out: $(ls "$out" | tr '\n' ' ')"
