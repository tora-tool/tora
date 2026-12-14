# SQL Editor: a tab keeps its session after a statement that changes it

A note for review. It changes how a SQL Editor tab uses the session pool.

## How it was

A connection has a pool of sessions. A SQL Editor tab takes a session for
a statement and keeps it only while a transaction is open in it. With no
transaction open, and "Lock connection to this worksheet" off, the session
goes back to the pool when the statement is done, and the next statement
takes any free session of the pool (`toConnection::borrowSub` takes the
first of a set, in no particular order).

The result: a statement that sets something in its session and opens no
transaction had no effect on the statements after it, whenever the pool
held more than one free session.

```sql
alter session set nls_date_format = 'YYYY-MM-DD';
select to_char(sysdate) from dual;        -- may run in another session
```

The same for `SET search_path` on PostgreSQL, `USE` and `SET @x` on MySQL,
package state set by a PL/SQL block, temporary tables and prepared
statements. With one session in the pool it worked by chance; a second
tab, a background lookup or the assistant's own session was enough to
break it. Run Script already kept one session for the whole script, for
this reason.

## What changes

A tab keeps its session from the first statement that changes the state
of the session. From then on it behaves as if "Lock connection" had been
pressed: every statement of the tab runs in that session, also after a
commit or rollback.

Statements that make a tab keep its session (`src/core/tosessionstate`,
unit test `tests/sessionstatetest.cpp`):

| Database | Statements |
|---|---|
| Oracle | `ALTER SESSION`, `SET ROLE`, any anonymous PL/SQL block (`BEGIN`, `DECLARE`), `CALL` and `EXEC` |
| MySQL, MariaDB | `SET`, `USE`, `CREATE`/`DROP TEMPORARY TABLE`, `PREPARE`, `LOCK TABLES`, `BEGIN NOT ATOMIC`, `CALL`, and a statement that assigns a user variable (`@x :=`, `INTO @x`) |
| PostgreSQL | `SET`, `RESET`, `DISCARD`, `DO`, `PREPARE`, `LISTEN`, `LOAD`, `DECLARE` (a cursor), `CALL`, `CREATE TEMPORARY TABLE`/`VIEW`/`SEQUENCE`, and a query that calls `set_config` |

Any anonymous block counts, not only one that calls `DBMS_SESSION` or
`DBMS_APPLICATION_INFO`: a block can set package state through any call,
and that cannot be told from outside. This is on purpose simple.

The statement is judged by its first words, with comments and the text of
strings left out. Nothing is asked of the database.

## What the user sees

- The tab's toolbar says "This tab keeps its session", with a tooltip
  that says why.
- The "Lock connection to this worksheet" button shows as pressed. It
  still forces a session from the start, and pressing it again releases
  the session, as before.

## What does not change

- A tab that runs only queries and DML gives its session back as before,
  so the number of sessions a user holds does not grow for ordinary work.
- A session the server closed is dropped as before; the next statement
  takes a new one, and the message that says so is unchanged.
- The Schema Browser, the other tools and the assistant's own session are
  not touched.

## Cost

A tab that has run such a statement holds one session until it is closed
or released. A user with ten such tabs holds ten sessions. Before, they
held them only while transactions were open.

## Not covered

- A statement inside a stored procedure that changes the session, called
  from a query (`select f() from dual` where `f` sets package state).
- Rows in a global temporary table with `ON COMMIT PRESERVE ROWS`: the
  insert opens a transaction, which holds the session until the commit,
  and after the commit the tab gives it back.

For both, "Lock connection" is the answer, as it was.

## Tests

- `tests/sessionstatetest.cpp`: which statements count, per database.
- Smoke test, on each database: a setting is made in a tab, the test
  checks that the tab's session is not in the pool, a second statement
  reads the setting back, and the button releases the session.
