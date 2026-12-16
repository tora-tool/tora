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
start()
{
    name=$1
    shift
    "$here/smoke-test.sh" "$@" "$tora" > "$out/$name" 2>&1 &
    eval "pid_$name=$!"
    started="$started $name"
}
[ -n "${TORA_TEST_USER:-}" ] && start oracle
[ -n "${TORA_TEST_MYSQL_USER:-}" ] && start mysql mysql
[ -n "${TORA_TEST_PG_USER:-}" ] && start postgres postgres
if [ -z "$started" ]; then
    echo "no login is set: see utils/smoke-test.sh"
    exit 77
fi
# A run has passed when its process ended well and its last line counts
# steps, at least one, none of them failed: the summary is printed before
# the program closes down, and a crash after it is a failure too.
failed=0
for each in $started; do
    eval "pid=\$pid_$each"
    status=0
    wait "$pid" || status=$?
    last=$(tail -n 1 "$out/$each")
    grep -a '^FAIL' "$out/$each"
    steps=$(printf '%s\n' "$last" | sed -n 's/^0 of \([1-9][0-9]*\) steps failed$/\1/p')
    if [ "$status" -eq 0 ] && [ -n "$steps" ]; then
        echo "$each: $last"
    else
        echo "$each: FAILED (exit status $status): $last"
        failed=1
    fi
done
exit $failed
