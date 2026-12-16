# Contributing to TOra

Thank you for your interest. Bug reports, fixes, features, translations and
corrections to the help are all welcome.

TOra 4 is developed on the **`tora4`** branch of
[tora-tool/tora](https://github.com/tora-tool/tora). `master` holds the
older 3.x code and takes no new work. The maintainers are Mark Williams and
Ivan Březina.

## Before you start

- **A bug:** open an issue with the
  [bug report form](https://github.com/tora-tool/tora/issues/new?template=bug_report.yml)
  first, unless the fix is small and obvious. Help > Report a Bug in TOra
  fills in the versions for you.
- **A feature or a larger change:** open a
  [feature request](https://github.com/tora-tool/tora/issues/new?template=feature_request.yml)
  and describe what you have in mind before writing much code. Some areas
  have a written plan in [`docs/`](docs/) (the debugger, the import of table
  data, saved passwords); a change there should fit it or say why not.
- **A security problem:** never in a public issue. See
  [SECURITY.md](SECURITY.md).

## Building

The steps for Linux, macOS and Windows are in the README under
[Building from source](README.md#building-from-source). You need an Oracle
client with its headers (a full client, or an Instant Client with its SDK);
nothing from Oracle is part of this repository.

## Testing

Every change is tested before it is merged, and every fix comes with a test
that fails without it.

**Unit tests** need no database:

```sh
(cd build && ctest -j 8)
```

They cover the lexers, the statement parser, the formatter, completion, the
script splitter, the import readers and more (`tests/`).

**The smoke test** drives the running program against a live database: it
connects, opens every tool, runs and explains queries, edits table data,
imports files, and prints one line per step. It runs off screen with a
profile of its own, so your settings are not touched.

```sh
export TORA_TEST_USER=hr TORA_TEST_PASS=... TORA_TEST_DSN=localhost:1521/FREEPDB1
utils/smoke-test.sh                     # Oracle

export TORA_TEST_MYSQL_USER=... TORA_TEST_MYSQL_PASS=... TORA_TEST_MYSQL_DSN=localhost:3306/test
utils/smoke-test.sh mysql               # MySQL or MariaDB

export TORA_TEST_PG_USER=... TORA_TEST_PG_PASS=... TORA_TEST_PG_DSN=localhost:5432/test
utils/smoke-test.sh postgres            # PostgreSQL

utils/smoke-all.sh                      # all that have a login, at the same time
```

Without the variables a suite is skipped and says so. A test account with
its own schema is enough: Oracle Database Free in a container (for example
`gvenzl/oracle-free`, with the HR sample schema in `FREEPDB1`) and the
official MySQL, MariaDB and PostgreSQL images all work. The test makes its
own objects, named `TORA_...`, and drops them again. The steps that edit
table data also want a small table of the account's own, named in
`TORA_TEST_EDIT_TABLE` (columns `ID` number primary key and `NAME`
varchar(40) not null, rows 1 `one`, 2 `two`, 3 `three`); without it they
are left out. Never point the test at a schema whose data matters, and never run it twice at once against the same database: its tables have fixed names. A suite takes five to ten minutes; `TORA_TEST_TIMES=1` adds each step's time to the output. Steps that need more rights, such as the PL/SQL
debugger's (`DEBUG CONNECT SESSION`), are skipped with a note when the
account lacks them.

When you change behavior, add a step to the smoke test
(`src/main/tosmoketest.cpp`) or a unit test that shows it. A fix without a
test that fails before it is not finished.

Say in the pull request what you ran, on which platforms and against which
databases. The CI builds and tests Linux on every pull request; the
maintainers run Windows and macOS.

## Code

- **Qt 6 and C++20.** No Qt 5 code paths and no Core5Compat. Connections use
  function pointers, not the `SIGNAL()`/`SLOT()` strings.
- **System libraries.** Use the operating system's packages (vcpkg or
  Homebrew on Windows and macOS) rather than adding bundled copies.
- **No database calls on the UI thread.** Anything that can wait on the
  network runs on a worker thread and reports back through signals; the
  window stays responsive and can always cancel.
- **Keep changes focused.** Do not reformat or rename code you are not
  otherwise changing; it hides the real change from review. Upstream code
  is fixed where it is wrong, not rewritten wholesale. Do not delete
  existing features without asking first: some are only built with
  `-DTORA_EXPERIMENTAL=ON`.
- **Nothing tied to your own setup.** No paths to your client, host names,
  user names or schemas in code, defaults, tests, documentation or
  screenshots. Examples use HR on `FREEPDB1`.
- **Never add Oracle's files** (headers, libraries, Instant Client) to the
  repository.
- **US spelling** in code comments, messages, documentation and commit
  messages.
- **Text the user reads** is plain and short: say what happened and what to
  do next.

## Commits and pull requests

- Open pull requests against `tora4`, one topic each.
- Before you open one, build it and run the unit tests (`ctest`), and the
  smoke test against the databases your change touches. A pull request
  that does not compile is not reviewed.
- Commit subjects are short and plain, saying what changed for the user,
  for example `Export: a CSV file keeps the row numbers`. The body, if any,
  says why and what was tried.
- Keep a pull request up to date by rebasing on `tora4`.
- Contributions made with the help of an AI assistant are welcome. You are
  responsible for them as for any other: you have read the code, built it
  and run the tests yourself.

## License

TOra is distributed under the GNU General Public License version 3, with an
exception that permits linking with Oracle's client libraries (see
[COPYING](COPYING) and [LICENSING-NOTES.md](LICENSING-NOTES.md)). By
contributing you agree that your work is distributed under the same terms.

A new source file starts with this header, with your name:

```cpp
// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) <year> <your name>
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
```

An existing file keeps its header; add your copyright line below the others
if your change is substantial. Files in `extlibs/trotl` keep trotl's BSD
license.
