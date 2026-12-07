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
#   utils/mac/notarize.sh path/to/TOra.app keychain-profile output.zip
#
# The keychain profile is the name under which the Apple account's
# app-specific password was stored once on this Mac:
#
#   xcrun notarytool store-credentials <profile> --apple-id <account> --team-id <TEAMID>
#
# Without the ticket a downloaded TOra is refused by Gatekeeper on a Mac
# that cannot ask Apple at that moment.
set -eu
app=$1
profile=$2
out=$3
[ -d "$app/Contents" ] || { echo "$app is not an application" >&2; exit 1; }
codesign --verify --strict "$app"
if codesign -d --verbose=2 "$app" 2>&1 | grep -q '^Signature=adhoc'; then
    echo "$app is signed ad hoc: sign it with a Developer ID first" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ditto -c -k --keepParent "$app" "$work/submit.zip"
if ! xcrun notarytool submit "$work/submit.zip" --keychain-profile "$profile" --wait --output-format json > "$work/result.json"; then
    cat "$work/result.json" >&2
    exit 1
fi
id=$(sed -n 's/.*"id" *: *"\([^"]*\)".*/\1/p' "$work/result.json" | head -1)
status=$(sed -n 's/.*"status" *: *"\([^"]*\)".*/\1/p' "$work/result.json" | head -1)
echo "notary service: $status ($id)"
if [ "$status" != "Accepted" ]; then
    xcrun notarytool log "$id" --keychain-profile "$profile" >&2 || true
    exit 1
fi
xcrun stapler staple "$app"
xcrun stapler validate "$app"
spctl --assess --type execute --verbose=2 "$app"
rm -f "$out"
ditto -c -k --keepParent "$app" "$out"
echo "made $out"
