# Ideas for 4.1

Proposals that came up while 4.0 was being stabilized and were left out of
it. Nothing here is decided or scheduled; each entry says what it would
change and what makes it more than a small fix.

## Auto commit: ask when it is switched on, then commit after every statement

Today, with "Auto commit" on, TOra commits after a statement that changes
rows. To know which statements those are it reads the statement: its first
word, and for a `WITH` the statement after its queries and the beginning of
each query (`src/parsing/tosqlwrites`).

The proposal: when the option is switched on while changes wait for a
commit, ask first: **Commit**, **Roll back** or **Cancel**. From then on
nothing waits, so TOra can commit after every statement and need not read
statements at all for this.

What it takes:

- The option is one check box in Preferences, but the work that waits at
  that moment is spread over every open connection, each SQL Editor tab's
  own session and the Data tabs. The question has to find all of it, say
  where it is, and settle it; Cancel has to take the tick back.
- "After every statement" needs exceptions, or it breaks what users rely
  on: a transaction the user opened (`BEGIN`, `START TRANSACTION`, `SET
  TRANSACTION`), `SELECT ... FOR UPDATE` and `LOCK TABLE` (a commit gives
  the lock up at once), and savepoints. SQL*Plus with autocommit on commits
  after `INSERT`, `UPDATE`, `DELETE`, `MERGE` and PL/SQL blocks only.
- With the option on, work can still come to wait through the Data tab's
  Post, the assistant's statements and the debugger: each needs its rule.
- Tests for each of these on Oracle, MySQL, MariaDB and PostgreSQL.

Estimated at two to three days.
