#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Puts Graphviz's dot into TOra.app, for the Query Model and the diagrams:
#
#   utils/mac/graphviz.sh path/to/TOra.app path/to/dot
#
# Contents/Resources/graphviz gets the program, the libraries it needs and
# the plugins behind "dot -Txdot": the dot layout, the core formats, and
# Quartz for the size of a text. TOra draws directed graphs only, so the
# other layouts and their libraries stay out. Everything finds the rest
# beside itself, and the list of the plugins (config8) is made here; TOra
# tells dot where it is with GVBINDIR (src/core/tographviz.h).
# To be run after licenses.sh, which starts that folder anew, and before
# sign-bundle.sh.
set -eu
app=$1
program=$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$2")
[ -d "$app/Contents" ] || { echo "$app is not an application" >&2; exit 1; }
# dot takes GVBINDIR only as a whole path
app=$(cd "$app" && pwd)
keg=$(dirname "$(dirname "$program")")
out="$app/Contents/Resources/graphviz"
rm -rf "$out"
mkdir -p "$out"

# $1 and, through otool, every library it names that is not the system's
take() {
    name=$(basename "$1")
    [ -e "$out/$name" ] && return
    cp -L "$1" "$out/$name"
    chmod u+w "$out/$name"
    for library in $(otool -L "$1" | tail -n +2 | awk '{print $1}'); do
        case "$library" in /usr/lib/*|/System/*) continue ;; esac
        [ "$(basename "$library")" = "$(basename "$1")" ] || take "$library"
    done
}
take "$program"
for plugin in core dot_layout quartz; do
    # by the name with the version, which is the one dot looks for
    file=$(find "$keg/lib/graphviz" -type f -name "libgvplugin_$plugin.*.dylib" | head -1)
    [ -n "$file" ] || { echo "no plugin $plugin in $keg/lib/graphviz" >&2; exit 1; }
    take "$file"
done

for file in "$out"/*; do
    for library in $(otool -L "$file" | tail -n +2 | awk '{print $1}'); do
        case "$library" in /usr/lib/*|/System/*) continue ;; esac
        install_name_tool -change "$library" "@loader_path/$(basename "$library")" "$file" 2>/dev/null
    done
    case "$file" in *.dylib) install_name_tool -id "@loader_path/$(basename "$file")" "$file" 2>/dev/null ;; esac
    # changed, so its signature is void: ad hoc until sign-bundle.sh, for the run below
    codesign --force --sign - "$file" 2>/dev/null
done
if otool -L "$out"/* | grep -E '^[[:space:]]' | awk '{print $1}' | grep -vE '^(/usr/lib/|/System/|@loader_path/)'; then
    echo "Graphviz in $app still names the libraries above" >&2
    exit 1
fi

GVBINDIR="$out" "$out/dot" -c
if grep -q "$app" "$out/config8"; then
    echo "the list of the plugins holds the folder of this build" >&2
    exit 1
fi
drawn=$(printf 'digraph g { a [label="Name"]; a -> b }\n' | env -i GVBINDIR="$out" "$out/dot" -Txdot)
case "$drawn" in *_draw_*) ;; *) echo "the copied dot draws nothing" >&2; exit 1 ;; esac

# the texts: Graphviz's own, and the LGPL of libltdl, which loads the plugins
licenses="$app/Contents/Resources/licenses"
mkdir -p "$licenses/graphviz" "$licenses/libltdl"
cp "$keg/COPYING" "$licenses/graphviz/"
ltdl=$(otool -L "$program" | awk '/libltdl/ {print $1}')
if [ -n "$ltdl" ]; then
    cp "$(dirname "$(dirname "$ltdl")")/share/libtool/COPYING.LIB" "$licenses/libltdl/"
else
    rmdir "$licenses/libltdl"
fi
echo "Graphviz in $out: $("$out/dot" -V 2>&1), $(du -sh "$out" | awk '{print $1}')"
