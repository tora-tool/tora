#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Mark Williams
#
# As a special exception, you have permission to link this program with the
# Oracle Client libraries and distribute executables, as long as you follow
# the requirements of the GNU GPL in regard to all of the software in the
# executable aside from Oracle client libraries.

# Runs TOra's smoke test off screen with a profile of its own, so that the
# user's settings are not touched: it connects, opens every tool, runs and
# explains a query, opens a table's data, and prints a line for each step.
#
#   utils/smoke-test.sh [mysql|postgres] [path to tora]
#
# The login is taken from the environment and never printed:
# TORA_TEST_USER, TORA_TEST_PASS, TORA_TEST_DSN (host:port/service); with
# "mysql", a MySQL server: TORA_TEST_MYSQL_USER, TORA_TEST_MYSQL_PASS,
# TORA_TEST_MYSQL_DSN (host:port/database); with "postgres", a PostgreSQL
# server: TORA_TEST_PG_USER, TORA_TEST_PG_PASS, TORA_TEST_PG_DSN
# (host:port/database). Without them the test is
# skipped: it says so and exits with 77, the code for a skipped test.
# TORA_TEST_EXPIRED_USER names an Oracle account for the step of an expired
# password: it needs CREATE SESSION only, and the test login must be able to
# alter it. Without it that step is left out.
# A run is ended after 900 seconds; TORA_SMOKE_TIMEOUT sets another limit
# (a build with sanitizers runs slower).
# TORA_SMOKE_ONLY=loss runs only the step for what the assistant could lose,
# TORA_SMOKE_ONLY=onestatement the one for its reading one statement at a time.
# Each makes tables and code named tora_loss_<eight digits>_... and drops them;
# after a crash or a timeout this script has TOra drop what is left of them.
set -eu
mode=
if [ "${1:-}" = mysql ] || [ "${1:-}" = postgres ]; then
    mode=$1
    shift
fi
tora=${1:-build/bin/tora}
profile=$(mktemp -d)
ran=
TORA_TEST_LOSS_TAG=tora_loss_$(od -An -N4 -tx1 /dev/urandom | tr -d ' \n')
export TORA_TEST_LOSS_TAG
finish()
{
    status=$?
    # (a run that came to its end, 0 or 1, has tidied up itself)
    if [ -n "$ran" ] && [ $status -gt 1 ] && [ $status -ne 77 ]; then
        said=$(TORA_SMOKE_ONLY=losscleanup XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" QT_QPA_PLATFORM=offscreen \
            timeout 120 "$tora" --smoke-test $mode 2> /dev/null | grep "left behind") \
            || said="not dropped: look for objects named $TORA_TEST_LOSS_TAG"
        echo "after the run was ended: $said"
    fi
    rm -rf "$profile"
    exit $status
}
trap finish EXIT
# A KDE desktop's colors (its kdeglobals) for a run with QT_QPA_PLATFORMTHEME=kde
if [ -n "${TORA_TEST_KDEGLOBALS:-}" ]; then
    mkdir -p "$profile/config"
    cp "$TORA_TEST_KDEGLOBALS" "$profile/config/kdeglobals"
fi
ran=yes
XDG_CONFIG_HOME="$profile/config" XDG_DATA_HOME="$profile/data" QT_QPA_PLATFORM=offscreen \
    timeout "${TORA_SMOKE_TIMEOUT:-900}" "$tora" --smoke-test $mode 2> "$profile/errors.txt"
