#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Runs the smoke test against every database a login is set for, all at the
# same time: the suites share nothing but the machine. One line for each at
# the end, and the steps that failed.
#
#   utils/smoke-all.sh [path to tora]
#
# The logins are those of utils/smoke-test.sh (TORA_TEST_*, TORA_TEST_MYSQL_*,
# TORA_TEST_PG_*). Never start two runs against the same database: the test
# makes and drops tables of fixed names there.
set -u
tora=${1:-build/bin/tora}
here=$(dirname "$0")
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
started=
[ -n "${TORA_TEST_USER:-}" ] && { "$here/smoke-test.sh" "$tora" > "$out/oracle" 2>&1 & started="$started oracle"; }
[ -n "${TORA_TEST_MYSQL_USER:-}" ] && { "$here/smoke-test.sh" mysql "$tora" > "$out/mysql" 2>&1 & started="$started mysql"; }
[ -n "${TORA_TEST_PG_USER:-}" ] && { "$here/smoke-test.sh" postgres "$tora" > "$out/postgres" 2>&1 & started="$started postgres"; }
if [ -z "$started" ]; then
    echo "no login is set: see utils/smoke-test.sh"
    exit 77
fi
wait
failed=0
for each in $started; do
    last=$(tail -n 1 "$out/$each")
    echo "$each: $last"
    grep -a '^FAIL' "$out/$each"
    case $last in
        "0 of "*" steps failed") ;;
        *) failed=1 ;;
    esac
done
exit $failed
