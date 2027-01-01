#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Has Apple's notary service check a TOra.app signed with a Developer ID
# (utils/mac/sign-bundle.sh), staples Apple's ticket to it, and makes the
# zip file of a release from the stapled application.
#
#   utils/mac/notarize.sh path/to/TOra.app output.zip
#
# The notary service is asked with an App Store Connect API key: a .p8 file
# and its two ids. They are read from the environment, or else from the
# settings file ~/.config/tora/notary.env (another file: TORA_NOTARY_ENV),
# one NAME=value a line:
#
#   TORA_NOTARY_KEY      full path of the AuthKey_<id>.p8 file
#   TORA_NOTARY_KEY_ID   the id of that key
#   TORA_NOTARY_ISSUER   the issuer id of the team's keys
#
# The key file and the settings file are the maintainer's alone (mode 600)
# and never part of the repository. With a key file notarytool reads no
# keychain, so this runs over a plain ssh login too.
#
# Without the ticket a downloaded TOra is refused by Gatekeeper on a Mac
# that cannot ask Apple at that moment.
set -eu
[ $# -eq 2 ] || { echo "usage: $0 path/to/TOra.app output.zip" >&2; exit 2; }
app=$1
out=$2

settings=${TORA_NOTARY_ENV:-$HOME/.config/tora/notary.env}
# a value from the settings file, for a name the environment does not give
setting()
{
    [ -r "$settings" ] || return 0
    sed -n "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "$settings" | tail -1 | sed 's/[[:space:]]*$//; s/^"\(.*\)"$/\1/'
}
key=${TORA_NOTARY_KEY:-$(setting TORA_NOTARY_KEY)}
key_id=${TORA_NOTARY_KEY_ID:-$(setting TORA_NOTARY_KEY_ID)}
issuer=${TORA_NOTARY_ISSUER:-$(setting TORA_NOTARY_ISSUER)}
for name in TORA_NOTARY_KEY TORA_NOTARY_KEY_ID TORA_NOTARY_ISSUER; do
    case $name in
        TORA_NOTARY_KEY) value=$key ;;
        TORA_NOTARY_KEY_ID) value=$key_id ;;
        *) value=$issuer ;;
    esac
    [ -n "$value" ] || { echo "$name is not set: give it in the environment or in $settings" >&2; exit 1; }
done
[ -r "$key" ] || { echo "the key file of TORA_NOTARY_KEY cannot be read: $key" >&2; exit 1; }

[ -d "$app/Contents" ] || { echo "$app is not an application" >&2; exit 1; }
codesign --verify --strict "$app"
if codesign -d --verbose=2 "$app" 2>&1 | grep -q '^Signature=adhoc'; then
    echo "$app is signed ad hoc: sign it with a Developer ID first" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ditto -c -k --keepParent "$app" "$work/submit.zip"
if ! xcrun notarytool submit "$work/submit.zip" --key "$key" --key-id "$key_id" --issuer "$issuer" --wait --output-format json > "$work/result.json"; then
    cat "$work/result.json" >&2
    exit 1
fi
id=$(sed -n 's/.*"id" *: *"\([^"]*\)".*/\1/p' "$work/result.json" | head -1)
status=$(sed -n 's/.*"status" *: *"\([^"]*\)".*/\1/p' "$work/result.json" | head -1)
echo "notary service: $status ($id)"
if [ "$status" != "Accepted" ]; then
    xcrun notarytool log "$id" --key "$key" --key-id "$key_id" --issuer "$issuer" >&2 || true
    exit 1
fi
xcrun stapler staple "$app"
xcrun stapler validate "$app"
spctl --assess --type execute --verbose=2 "$app"
rm -f "$out"
ditto -c -k --keepParent "$app" "$out"
echo "made $out"
