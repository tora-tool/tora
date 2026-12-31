# How changes to TOra are tested

TOra 4 is written with an AI coding agent under a maintainer's direction
(see the [README](../README.md)). No change goes in on the agent's word
that it works. This page says what stands between a change and a release,
and where to find the evidence for a given commit.

## Every fix has a test that fails without it

- A reported bug is reproduced on the current build before any code is
  touched. If it cannot be reproduced, it is closed and the report says so.
- The fix comes with a test of its own: a unit test (`tests/`, run with
  `ctest` at every build) or a step of the smoke test described below.
- That test is run twice: on a build without the fix, where it has to
  fail, and on a build with it. A test that passes both times proves
  nothing and is rewritten.
- Failure paths weigh as much as success: a statement the database
  refuses, Cancel, a timeout, a lost connection, closing the program. They
  are driven through the real buttons and dialogs, and judged by what
  another session finds in the database afterwards.
- One report, one fix, one commit. The commit message says what was wrong,
  what was changed, which tests ran on which databases with their counts,
  and, in a paragraph of its own, what was not checked.

So the evidence for a commit is in its message: `git log` shows a
"Tested" and a "Not checked" paragraph for every fix.

## The smoke test

The smoke test is part of the program: `tora --smoke-test` opens the real
windows and works them against a real database, as a user would. It has
about 600 steps on each of PostgreSQL, MySQL and MariaDB and about 750 on
Oracle, and it runs in each of TOra's three looks. Its source is
`src/main/tosmoketest*.cpp`. Logins come from `TORA_TEST_*` environment
variables, and tests that need a database are skipped when these are not
set. [RELEASING.md](../RELEASING.md) shows how to run it.

## An independent recheck of each commit

- A second AI session, which shares nothing with the one that wrote the
  fix, tests each commit. It writes its own cases before it reads the
  fix's tests or its commit message, and runs them on the build before the
  commit and after it, on all four databases.
- A separate reviewer session reads the diff of each commit.
- The session that writes a fix, the one that tests it and the one that
  reviews it are three different AI models, one of them from another
  vendor, so that one model's blind spot is not shared by all three.
- Each finding says whether it was run, read in the code or inferred, and
  whether it is new since the last release or was in it already. The
  author checks every finding in the code. A confirmed one is fixed, with
  a test of its own, or it is listed in the release's known issues.
- The maintainer decides design questions and what a release holds,
  reviews changes, and checks what only a person can judge on the screen
  ([HAND-CHECKS.md](HAND-CHECKS.md)).

## Before a release

- The full smoke test runs on the final commit against Oracle, MySQL,
  MariaDB and PostgreSQL, in all three looks.
- Every file to be published is installed the way a user installs it and
  tested from the installed copy, never from a build tree: the release
  test rule in [RELEASING.md](../RELEASING.md).
- Windows and macOS are checked for what differs there: installing and
  starting, the bundled database drivers and the Oracle client, keyboard
  and menus, system dialogs, saved passwords, the assistant panel, and
  appearance.
- The release notes list the known issues, separated into those the last
  release had as well and those that are new or worse.

## What this does not cover

- Between releases a fix is tested on Linux, in one look, with the part of
  the smoke test that concerns it. The other looks, Windows and macOS are
  covered by the runs before a release.
- The independent session does not always reach every commit before a
  release. A correction it has not tested is named in that release's known
  issues.
- Oracle 19c is the oldest version the tests run on. Day to day they run
  on a current Oracle release, and the independent session runs on 19c.
- Oracle 12.1 works, but it is not tested with each release. It was
  checked once, in December 2026 on 12.1.0.2: the SQL Editor, the Schema
  Browser, the Data tab, import, extraction and the PL/SQL debugger behaved
  there as on 19c.
- A test shows that the cases someone thought of work. What nobody thought
  of is found by the independent session, by testers of the alphas, and by
  users: please report it with the
  [bug report form](https://github.com/tora-tool/tora/issues/new?template=bug_report.yml).
