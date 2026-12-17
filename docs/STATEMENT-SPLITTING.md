# Where a statement ends

Design note. Nothing here is built yet; it is written to be reviewed before
any code.

Execute (F9), Step, Explain, Format, the statement margin, Run Script (F5)
and the assistant's `run_script` all need the same answer to one question:
where does the statement at this place begin and end. Today the answer
comes from `src/core/toscriptsplit.cpp`, a scanner written by hand that
reads the text character by character and knows, for three databases, what
a string, a quoted name and a comment look like. Each review round found
another form it read wrongly (a `q'[...]'` text, `#` comments, nested
comments, `NO_BACKSLASH_ESCAPES`, executable comments), and its rule for
the end of a PL/SQL block counts `BEGIN`, `CASE` and `END`, which fails on
text that is half typed.

This note moves the question onto the lexers of the three grammars TOra
already ships (`extlibs/plsql-grammar`, `extlibs/mysql-grammar`,
`extlibs/postgresql-grammar`), states the rules once for every caller, and
gives the measurements the rules rest on.

## Rules

### What the lexer decides, and what it does not

The grammar's lexer says what is a string, a quoted name, a comment, a
dollar-quoted text, a `q'..'` text or an executable comment. No code of
TOra's own looks inside those tokens for an end of statement.

The lexers as vendored are not good enough for this, and are corrected at
build time by the files that already carry TOra's changes to the grammars
(`tora-changes.cmake`, `prepare.cmake`); the vendored files stay as they
are. Found by the reviewer's probes and checked against the grammar files:

- **Oracle: `nq'[...]'`** is not known; the lexer reads `nq` as a name and
  shows the semicolons and slashes inside the text. A rule is added beside
  the one for `q'[...]'`.
- **Unfinished forms.** A quote, a quoted name or a `/*` that is never
  closed gives single-character tokens and no error in the Oracle lexer,
  and everything behind it is read as code. Each lexer gets rules that
  take an unclosed string, quoted name, block comment or dollar quote to
  the end of the text as one token of a kind of its own. The cutter treats
  that token as the *open tail*: it belongs to the statement it begins in,
  nothing inside it is an end, and no client command is seen in it. (The
  scanner does the same today.)
- **MySQL strings and the backslash.** The string rules let the match end
  at a quote that the backslash before it escapes, when the text would
  otherwise stay open: `select 'C:\'; select 2;` shows three semicolons
  in every mode, though with escapes on the string never closes. The rules
  are rewritten so that with escapes on a backslash always takes the next
  character, and the open tail above then applies.
- **Executable comments.** `/*!40101 ... */` is code for a server of that
  version or later and a comment otherwise; `/*M!100100 ... */` is code on
  MariaDB only and is read as a plain comment today. The provider and the
  server's version are given to the lexer; where the content is code its
  tokens count, and the comment's whole span stays with its statement.

The session's `ANSI_QUOTES` and `NO_BACKSLASH_ESCAPES` are given to the
MySQL lexer as now. A session whose modes are not known is read all four
ways; the readings are compared by their ranges *and* by where a text is
left open, and a text they disagree on is refused, as now.

**The check on all of this** is a differential, kept as a test: for every
position of the fixtures and the corpora, whether the alpha.12 scanner
says "inside a text, a quoted name or a comment" and whether the corrected
lexer says so, for Oracle, PostgreSQL, and MySQL and MariaDB in each of
the four modes. Every position where they differ is listed and is either a
named fault of the scanner or a fault to fix in the lexer.

Three things no lexer gives, and they stay rules of ours:

1. **Commands of the client**, which are lines, not SQL: SQL\*Plus
   commands (`SET`, `PROMPT`, `REM`, `EXEC`, `@file`, ...), the MySQL
   client's `DELIMITER`, psql's backslash commands. They are recognized
   only where a statement could begin, before the lexer reads that line
   (`PROMPT don't` must not open a string). The lexer then continues behind
   the line.
2. **The end of a unit of PL/SQL**, below.
3. **A blank line**, below.

### Oracle

- A SQL statement ends at a `;` outside brackets, or at a line holding only
  `/`.
- A **unit** begins with `BEGIN`, `DECLARE`, a `<<label>>`, `WITH FUNCTION`
  or `WITH PROCEDURE` (with the query that follows it), or `CREATE [OR
  REPLACE] [EDITIONABLE | NONEDITIONABLE] [[NO] FORCE]` followed by
  `PACKAGE`, `PROCEDURE`, `FUNCTION`, `TRIGGER`, `TYPE` or `LIBRARY`: the
  forms the scanner knows today. A unit ends at **the next line holding
  only `/`**, or at the end of the text. Nothing is counted: not `BEGIN`,
  not `END`, not `CASE`. Spaces and tabs around the slash, and either kind
  of line end, are allowed. A slash inside a string, a quoted name or a
  comment is part of that token and is never seen.
- `EXEC[UTE] call` is one line (with SQL\*Plus's `-` continuation) and is
  sent as `BEGIN call; END;`, as now.
- A unit with no slash behind it runs on over whatever follows. This is
  what SQL\*Plus does with the same text, and it is the one place where
  this design gives up something the scanner does today (it ends a block at
  the `END;` it counted, when a blank line or the end of the text follows).
  An anonymous block sent with later statements is refused by the database
  and nothing runs. A `CREATE` of a procedure, function, package, trigger
  or type is different: the database stores it **with compilation errors**,
  so an object that was valid is replaced by an invalid one. Nothing is
  ever retried with a shorter text. What the user is shown is in "What the
  user sees".

### PostgreSQL

psql's rule, on the lexer's tokens: a statement ends at a `;` outside
brackets. Inside `CREATE [OR REPLACE] FUNCTION | PROCEDURE` a body written
`BEGIN ATOMIC ... END` keeps its semicolons: psql counts `BEGIN` and `CASE`
against `END` there and only there, and so does this. Dollar-quoted bodies
are one token. A backslash command ends at the end of its line.

### MySQL and MariaDB

- A statement ends at `;`, or, after `DELIMITER x`, at `x` and only at `x`.
  The delimiter is looked for in the text outside strings, quoted names and
  comments (it need not be a token: `end$$` ends at `$$`).
- Without a `DELIMITER`, a routine, trigger or event whose body is a
  compound statement is kept whole, as now, by counting the compound
  statement's words on tokens. (The server takes the whole text; the
  client program would cut it at the first `;`, which helps nobody.) This
  is the only counting left, and it is the scanner's present behavior
  carried over. A transaction's `BEGIN` is no compound statement;
  MariaDB's `BEGIN NOT ATOMIC` is one. A compound statement whose end is
  not found runs to the end of the text; no part of it is sent alone.
- The session's SQL modes: read at login and again after every statement
  that names `sql_mode`, as now, and in addition after every `CALL`,
  `EXECUTE` and `SOURCE`, which can change the mode without naming it.
  Reading the mode from the connection's status flags instead was looked
  at: it needs the client library's headers at build time on all three
  platforms for one flag, and gives nothing for `ANSI_QUOTES`. Not taken.

### Blank lines

The preference has two values, shown as two radio buttons under **Edit >
Preferences > Editor Settings**, Syntax tab, with a link to the help
section below:

- **Blank lines can end a statement** (default)
- **Only ; and / end a statement**

It is the present option under a truer name; a saved value keeps its
meaning.

With the second value a blank line is never an end. With the first, a
blank line is a *candidate*, and only between the hard ends above (never
inside a unit, a string, a comment or brackets). Read from the last end,
`left` is the text before the blank line, `next` the text from the blank
line to the following candidate or hard end. The blank line ends the
statement only when all of these hold:

- **A.** `left` is one complete statement: the grammar's parser accepts it
  whole, with no error and no recovery.
- **B.** `next` begins with a word that starts a statement in this dialect
  (a fixed list per dialect: `SELECT`, `WITH`, `INSERT`, `UPDATE`,
  `DELETE`, `MERGE`, `CREATE`, `ALTER`, `DROP`, `GRANT`, `COMMIT`, ...; a
  name is never enough), and the parser finds no error in `next` before its
  end.
- **C.** `left` and `next` together are not the beginning of one
  statement: the parser finds an error in the joined text before its end,
  *and* no longer run of the text (`left` with what follows through the
  next blank lines, up to the hard end or eight of them) is one complete
  statement. So a statement the parser accepts whole is never cut,
  however many blank lines it holds.

In every other case, and whenever the parser could not finish within its
limit, the blank line is part of the statement. **In doubt the text is
joined.** A join that was wrong sends two statements as one, which the
database refuses in nearly every case (not provably in all: the grammars
have gaps); a cut that was wrong would run half a statement (an `UPDATE`
without its `WHERE`), so every doubt goes to the join. "Could not finish"
covers a lexer error, the deadline and a text too long to parse; only an
error the parser reports before the end of the text counts as "this is
not one statement".

Examples, the option on (`|` marks a blank line):

| Text | Result | Decided by |
|---|---|---|
| `update t set a = 1` \| `where id = 7` | one statement | B: `WHERE` starts nothing |
| `delete from t where a = 1` \| `and b = 2` | one | B |
| `insert into t (a)` \| `select a from s` | one | A: `left` is not complete |
| `select a from t` \| `union all` \| `select a from s` | one | B at the first, A at the second |
| `with x as (select 1 from dual)` \| `select * from x` | one | A |
| `grant select on t to u` \| `with grant option` | one | B and C |
| `merge into t using s on (...)` \| `when matched then update set ...` \| `where ...` | one | B twice |
| `select 1 from dual` \| `select 2 from dual` | two | A, B, C |
| `select 1 from dual` \| `-- note` \| `select 2 from dual` | two; the comment belongs to neither | |

A comment is never `left` or `next` by itself; a comment standing apart
between two blank lines belongs to no statement, as now.

### SET SQLBLANKLINES

Oracle only. A `SET SQLBLANKLINES ON` or `OFF` line (`SQLBL` too, with or
without a `;`, any case) is a command of the client: it is recognized only
where a statement could begin, so never inside a string or a comment, and
it is never part of the statement before or after it.

- From an `ON` line down to the next such line, blank lines are part of
  SQL, whatever the preference says.
- An `OFF` line gives the text below it back to the user's preference. It
  does not switch cutting at blank lines on for someone who chose **Only ;
  and / end a statement**.

It acts on Execute, Step, Explain, Format and the margin; Run Script never
cuts at a blank line in the first place. It is read from the text each time, so an edit above the cursor
counts at once, two tabs never share it, and the saved preference is never
changed. A selection that is run is read by itself: a line outside the
selection does not act on it.

Required case: a script with `SET SQLBLANKLINES ON` above a `MERGE` that
holds blank lines; the cursor in the `MERGE`; Execute sends the whole
`MERGE` and nothing else (compared as the whole text sent).

### Two callers, one cutter

Execute, Step, Explain, Format and the margin read the same list of
ranges, made with the blank-line rule when the preference asks for it.

**Run Script (F5)**, the assistant's `run_script` and every script run
from a file cut by the same code at explicit ends only: `;`, a line
holding only `/`, the delimiter. A blank line never ends a statement
there, whatever the preference says, and `SET SQLBLANKLINES` changes
nothing for them (it is passed over as a command of the client).

The reasons. A script runs unattended, many statements in a row, where a
cut at a wrong place would run half a statement with nobody looking;
Execute sends one statement whose range is on screen first. A script with
its terminators gains nothing from the blank-line rule and would carry
its small risk. And the same file then means the same in TOra as in the
database's own client. Statements that only blank lines keep apart are
sent as one by Run Script and refused by the database, loudly, with the
text in Script Output; a semicolon is the remedy.

The cost: for text without terminators the margin shows what Execute
takes, not what Run Script sends. The help says so.

- The cursor on a blank line between two statements, or in a comment that
  belongs to none: nothing is sent ("Nothing to run"), as now.
- A selection is the user's own range: one selected statement is sent as
  selected, several are run in order and stop at an error, with their
  delimiters treated as now.
- A MySQL text whose readings disagree is refused, as now.
- **A script changes the session as it runs.** After a MySQL statement
  that may change `sql_mode` (`SET`, `CALL`, `EXECUTE`, an executable
  comment), Run Script reads the mode again and cuts the part not yet run
  afresh, from the same place in the text, as now; a mode that cannot be
  read stops the script. The ranges shown in the margin are those of the
  mode the tab had when they were made and are made again when it changes.

## What the user sees

- **The range.** The statement margin numbers the lines of each statement.
  The margin and what Execute, Step, Explain and Format take come from the
  same published list for the same text, so the margin always shows the
  decision they run. When Execute,
  Step or Explain takes a statement, exactly its characters are marked in
  the editor *before* it is sent (two statements on one line are told
  apart), and stay marked until the next edit or the next run. Nothing
  asks a question.
- **A block without its slash.** When a unit had no `/` line behind it and
  more text followed, and the database answers with an error *or* stores
  the unit with compilation errors, one line is added to the answer:
  *"No line holding only / follows this block; the text to line N was sent
  with it."* It states what was sent and does not claim to be the cause.
  The object's state (created with compilation errors) is reported as for
  any compile.
- **Help.** A section of its own in the SQL Editor page, linked from the
  preference:

  > **Where a statement ends**
  >
  > A statement ends at a semicolon. On Oracle, PL/SQL (a block, or the
  > `CREATE` of a procedure, function, package, trigger or type) holds
  > semicolons of its own, so it ends at a line holding only `/`:
  >
  > ```
  > begin
  >   null;
  > end;
  > /
  > select 1 from dual;
  > ```
  >
  > Without the `/` line, the block and everything below it are sent
  > together. For a block the database reports an error and runs nothing;
  > a procedure, function, package, trigger or type is stored with
  > compilation errors. The numbers in the margin show how far a statement reaches
  > before you run it.
  >
  > **Blank lines.** With **Blank lines can end a statement** (the default)
  > you can write statements one after another with blank lines between
  > them and no semicolons:
  >
  > ```
  > select * from departments
  >
  > select * from employees
  > ```
  >
  > TOra ends a statement at a blank line only when the text before it is a
  > complete statement and the text after it begins a new one. A blank line
  > in the middle of a statement does not cut it:
  >
  > ```
  > update employees set salary = salary * 1.1
  >
  > where department_id = 30
  > ```
  >
  > is one statement. When TOra cannot tell, it keeps the text together and
  > sends it as one statement, which the database then refuses with an
  > error; nothing is skipped silently (SQL\*Plus would drop the text
  > before the blank line without a word). A text with a blank line after
  > almost every word is beyond what TOra can sort out. End the first statement with a
  > semicolon to say where it ends.
  >
  > **Run Script (F5)** does not use blank lines at all: in a script only
  > `;`, a `/` line or the delimiter ends a statement, as in the
  > database's own client. Statements kept apart by blank lines alone are
  > sent together and the database refuses them; Script Output shows what
  > was sent. The numbers in the margin show what Execute takes.
  >
  > With **Only ; and / end a statement**, blank lines never end anything.
  >
  > On Oracle a line `SET SQLBLANKLINES ON` in the text does the same for
  > Execute from that line down, and `SET SQLBLANKLINES OFF` returns to
  > your preference.

## Measurements

Taken with a scratch program on the three grammars as built (kept outside
the repository, with its outputs). Texts: the SQL scripts of an Oracle
26ai home's `rdbms/admin` (1,336 files, 36 MB), the PostgreSQL regression
tests (245 files, 5 MB), the MySQL grammar's examples and the `sys` schema
(213 files, 0.9 MB). Statements are those the alpha.12 scanner cuts that
end in `;` and are no unit. The numbers are for the rule as written above
(word list in B, the longer runs in C), and with blank lines counted only
in white space outside every token: a first version of the program took a
blank line inside a block comment for one, which the review found.

**Lexers.** Oracle 30 MB/s, PostgreSQL 21, MySQL 20 over the corpus
files; 63 to 79 ms to make and fill the token stream of a dense text of
1 MB (the reviewer's figure). No incremental lexing is needed; it does not
belong on the window's thread either.

**Parsers refuse valid statements.** Oracle 2.3 % (1,590 of 70,551),
PostgreSQL 3.7 % (2,025 of 54,573; the regression tests hold statements
that are wrong on purpose), MySQL 2.3 % (26 of 1,136). The rule must be
safe when a complete statement is refused: it is, a refused `left` joins.

**Parser time.** Mean per parse: Oracle 1.3 ms, PostgreSQL 0.08 ms, MySQL
0.45 ms. Worst single parse: Oracle 2.4 s, PostgreSQL 32 ms, MySQL 28 ms.

**Real boundaries found.** Each pair of neighboring statements, the
semicolon replaced by a blank line:

| | Pairs | Cut at the blank line | Joined |
|---|---|---|---|
| Oracle | 62,605 | 60,661 (96.9 %) | 1,944 |
| PostgreSQL | 52,272 | 49,096 (93.9 %) | 3,176 |
| MySQL | 954 | 901 (94.4 %) | 53 |

No pair was cut anywhere else. (The MySQL figure is low by about three
points: the program's word check does not pass over `#` comments, which
the built rule will, reading tokens.)

**Wrong cuts in statements the grammar refuses.** A blank line put before
each token of each refused statement, one place at a time: Oracle 9 cuts
in 132,609 places, PostgreSQL 1 in 43,093, MySQL 0 in 418. All 9 on
Oracle are real ends where the script has no semicolon (`COMMENT ON ...`
followed by another `COMMENT ON`); the one on PostgreSQL is
`CREATE TABLE t()` | `WITH OIDS`, syntax the server no longer has. Without
the word list in B there were 42 on Oracle, 21 of them wrong
(`alter pluggable database open` | `restricted`): the list is needed.

**Wrong cuts in statements the grammar accepts.** A blank line before
*every* token at once, for a tenth of the accepted statements of up to 60
tokens: 0 cuts in 6,474 (Oracle), 5,102 (PostgreSQL) and 113 (MySQL).
Before C looked at longer runs there were 64 and 14
(`grant read on t to public` | `with` | `grant option`; `timestamp` |
`with` | `time zone`): a parser that meets the end of the text after
`with` reports its error at `with`, not at the end, so "an error before
the end" alone does not prove that two texts are not one statement.

**Known limit.** The same text behind another statement and a blank line
(`select 1`, then every token of the next statement on a line of its own
between blank lines): the one right cut was found in 4,237 of 6,474
(Oracle) and 960 of 5,102 (PostgreSQL); the text was joined whole in
2,192 and 2,965; and a cut fell at a wrong place in 37 (0.6 %) and 806
(16 %; none of 113 on MySQL). With one word to a segment B has nothing to
parse, and a first word read as an alias of the statement before
(`select 1 from dual` | `comment`) moves the start. One blank line inside
the second statement does not do this: B then has the rest of the line to
refuse. The limit is stated in the help as "a blank line after almost
every word".

**Blank lines inside real statements** are rare in these texts (117
statements); none was cut.

**A variant that was measured and not taken.** When the parser cannot
read `left` at all (an error before its end, not an unfinished
statement): cut anyway if `left` ends where a statement can end (not
after a comma, an operator, an open bracket, a period, or one of about
120 words such as `SET`, `WHERE`, `AND`, `ON`, `AS`, `INTO`) and `next`
passes B's word check. With the word check alone it finds 1,193 of the
1,944 lost Oracle boundaries (98.8 % in all), 1,571 of 3,176 on
PostgreSQL (96.9 %) and 18 of 53 on MySQL, and adds 309, 328 and 4 wrong
cuts in the 176,000 places of the refused statements. With B whole (the
word and the parser on `next`): 741, 888 and 3 found (98.1 %, 95.6 %,
94.7 %), and 17, 105 and 1 wrong cuts added. Examples of the wrong cuts:
`create user x no authentication account` | `lock`;
`insert into t (three)` | `values (4)`; `... begin atomic` | `select 1`.
The condition for taking it was no wrong cut. It is not taken; a longer
list of words would move the numbers, not the kind of error.

## Limits and threads

No lexing or parsing for this runs on the window's thread.

- **One list per text.** Every change of the editor's text gives it a new
  revision. A worker makes the list of ranges for a revision together with
  what it depends on: the dialect, the provider and server version, the
  session's modes, the preference. It publishes the list whole or not at
  all. The margin, Execute, Step, Explain and Format read the
  published list of the current revision and nothing else, so they cannot
  disagree. A reply for an older revision is dropped.
- The worker runs whether or not the margin is shown, and for texts above
  the margin's present limit of 2 MiB too (above it the blank-line rule is
  not applied: explicit ends only).
- **A press before the list is ready** (text just typed, a cold start):
  the editor shows that the statement is being found, the worker takes
  the range at the cursor first, and the statement is sent when the list
  arrives. The request is dropped, and nothing is sent, when the text, the
  cursor, the selection, the connection or the session's modes changed
  meanwhile, when the tab closes or on Stop. A second press while one
  waits does nothing.
- **Bounds.** For one requested range: 250 ms of parsing, and a count of
  tokens beside it (a parse stops at the deadline through its token
  stream; lexing is linear and measured). `left` or `next` over 20,000
  characters is not parsed. Each of these gives "joined".
- A join by deadline is kept for that revision, so the list stays what
  was shown; it is not carried to another revision or text. **Each time
  the deadline fires it is logged**, with the dialect and the sizes of the
  two texts.
- Parses of texts seen before are remembered in a table of bounded size
  (accepted, refused before the end, incomplete; never a timeout).

To be measured in the build and reported: cold and warm time from the
press to the send (p50, p95, p99), the longest stall of the window's
thread, a hidden margin, fast typing, a long right side, repeated presses,
a forced timeout.

## Code

- The cutter moves to `src/parsing` (it needs the grammars) and keeps the
  present interface (`toScriptSplit::split`, `splitUnrun`, `splitRest`,
  `bare`, `textModesAfter`, the `Statement` record), so the callers do not
  change. `Statement` gains what the messages need (ended by: semicolon,
  slash, delimiter, blank line, end of text; joined in doubt).
- The scanner as released in alpha.12 is kept under `tests/` as the
  reference and is not linked into TOra.
- The Oracle `unitOver` counter is deleted (code written for 4.x, not
  upstream's).

## Checks before it is called done

1. **Reference comparison.** A tool runs the old and the new cutter over
   the three corpora, whole files and statement by statement. Every
   difference is listed under the rule that causes it (slash rule; blank
   line rule; a token the scanner misread) or is a defect. The table goes
   into this note.
2. **Unit tests**: the present `tests/scriptsplittest.cpp` cases, with the
   expectations the slash rule changes listed one by one (the cases at
   "not inside a block, but behind its END" and below get a variant with a
   slash and a variant without); the table of examples above for each
   dialect and both preference values, with the range at the start,
   inside, behind and on the blank line; `SET SQLBLANKLINES` (in a string,
   in a comment, `ON` then `OFF`, an edit above the cursor, a selection);
   slashes (in a string, a quoted name, a comment, with spaces, with CR
   LF); `BEGIN ATOMIC`; `DELIMITER`; half-typed text.
3. **Cases after another lexer's tests.** The situations covered by the
   tests of method5/plsql_lexer (Jon Heller, LGPL, revision `2275f0da`)
   are written as fixtures of our own, with that credit in the fixtures'
   README. No text or code is copied.
4. **Smoke steps**, off screen, per database: the exact text each of
   Execute, Step, Explain and Format takes at given cursor places, and
   that nothing is sent from a blank separator; the required `MERGE` case;
   a text of 1 MB with the time Execute took.
5. Windows and macOS builds and unit tests (more test programs link the
   grammars).

## Order of work

1. The token reader and the hard ends for the three dialects behind the
   present interface; the reference comparison.
2. The blank-line rule, its table and deadline; the preference as two
   choices; `SET SQLBLANKLINES`.
3. The tint, the missing-slash line.
4. Help, changelog, smoke steps, the other platforms.

## Decisions

- Run Script cuts at explicit ends only (the reviewer's position, taken
  after the measurements; the first draft had it follow the editor).
- 250 ms as the first value of the deadline, logged when it fires.
- No parsing on the window's thread, a cold press waits for the worker.
