# Where a statement ends

Design note. It is built: TOra cuts statements this way since 4.0.0-alpha.13,
and the cutter is frozen (see "Frozen"). The sections up to "Order of work"
were written before the code and say what was planned; the sections named "as
built" say what was made of it, and count where the two differ.

Execute (F9), Step, Explain, Format, the statement margin, Run Script (F5)
and the assistant's `run_script` all need the same answer to one question:
where does the statement at this place begin and end. Up to alpha.12 the
answer came from a scanner written by hand that read the text character by
character and knew, for three databases, what a string, a quoted name and a
comment look like. Each review round found
another form it read wrongly (a `q'[...]'` text, `#` comments, nested
comments, `NO_BACKSLASH_ESCAPES`, executable comments), and its rule for
the end of a PL/SQL block counted `BEGIN`, `CASE` and `END`, which failed on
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
  MariaDB only and is read as a plain comment today; MariaDB also takes
  MySQL's form, except for the versions 50700 to 99999, whose content it
  leaves a comment. The provider and the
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

- A SQL statement ends at a `;`, or at a line holding only `/`. Brackets
  are not counted: SQL\*Plus does not, no Oracle statement that is not a
  unit holds a semicolon inside brackets, and a bracket left open by a
  slip would otherwise take every statement below it along.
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
  MariaDB's `BEGIN NOT ATOMIC` is one. A routine's body is one
  statement, compound (`BEGIN`, `IF`, `CASE`, `LOOP`, `WHILE`,
  `REPEAT`) or plain; the routine ends at the `;` behind the `END` that
  closes it (behind the plain statement's own `;`), as the server reads
  it, a blank line below or not. A routine whose end is not found (an
  `END` that closes something else, or none before the end of the text)
  is refused, at the cursor and by Run Script: where the server would end
  it is not known, and the driver runs whatever follows it in the same
  text. Written between `DELIMITER` lines it runs as written.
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
  whole, with no error and no recovery, and its last token is one a
  statement can end with (not a period, a comma, an operator or an open
  bracket: the Oracle grammar accepts `delete from sys .`; and never an
  unquoted `EXPLAIN`, so no blank line directly behind that word is taken
  as an end, comments between them or not).
- **B.** `next` begins with a word that starts a statement in this dialect
  (a fixed list per dialect: `SELECT`, `WITH`, `INSERT`, `UPDATE`,
  `DELETE`, `MERGE`, `CREATE`, `ALTER`, `DROP`, `GRANT`, `COMMIT`, ...; a
  name is never enough; the word is taken by its token, so `audit$` is a
  name and not `AUDIT`), and the parser finds no error in `next` before
  its end.
- **C. Nothing else can be read over the blank line.** No run of the text
  that crosses it is one complete statement in which the word behind the
  blank line is a word of that statement. The runs tried begin at the
  start of `left`, at each blank line since that start that was not taken
  as an end, and at each of the last four lines of `left` that begins
  with a statement word; they end at each of the next eight candidates or
  the hard end. Besides, `left` and `next` joined must not be the
  beginning of one statement as far as the parser can tell.
- **D. Two readings.** Where a run of C from the start of `left` is a
  complete statement only because the word behind the blank line is read
  as a *name* in it (an alias, a table, a function:
  `select * from employees` | `commit`), the blank line is taken as the
  end, provided the right side by itself is a complete statement within
  the next eight candidates. Otherwise the text is joined; and when the
  eight candidates ran out before the hard end, everything from there to
  the hard end stays one range: the rule does not start guessing again
  in the middle of text it could not read. Ends found before it stand.
  Which grammar rules count as "a name" is a fixed list per grammar.

Words and lines are counted in tokens: the word behind a blank line is
the first token that is no comment, wherever the range shown begins, and
the "last four lines" of C are lines that hold such a token, so comment
lines between `EXPLAIN` and its statement do not push it out of view.

"Complete statement" is the one answer of the parser that is relied on.
"An error before the end" is only a hint: after
`grant ... to public with` and the end of the text the parser reports the
error at `with`. The hint is used only where C says "as far as the parser
can tell", and a hint that is wrong there joins.

In every other case, and whenever the parser could not finish within its
limit, the blank line is part of the statement. **In doubt the text is
joined.** A join that was wrong sends two statements as one, which the
database refuses in nearly every case (not provably in all: the grammars
have gaps); a cut that was wrong would run half a statement (an `UPDATE`
without its `WHERE`) or a statement without the word before it (a
`DELETE` without its `EXPLAIN`), so every doubt goes to the join. "Could
not finish" covers a lexer error, the deadline and a text too long to
parse.

**What is promised, and the bound.** A statement the parser accepts is
not cut at a blank line inside it when the place where it is complete
lies within eight further candidates. Past eight the rule does not look.
The review asked for a join whenever the bound keeps the rule from
looking further; that would join every blank line with more than eight
candidates below it, which is every line of the long worksheets of
unterminated statements the rule is there for. So the bound is a stated
limit, not a doubt, with the one exception in D: where a statement word
was read as a name and the window ran out, the rest is joined. Lists of
complete statements never meet that exception (the reviewer's check:
9, 99 and 499 ends found in worksheets of 10, 100 and 500 queries). A
statement holding nine or more blank lines behind the one in question,
whose parts each read as statements with no word taken as a name, can
still be cut. The help says it as "a blank line after almost every
word".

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
| `select * from employees` \| `commit` | two | D: `commit` could be an alias; it is a statement by itself |
| `select 1` \| `explain` \| `delete from t where id = 7` | two: `select 1`, and `explain delete ...` whole | D at the first; A at the second (`explain` alone is no statement) |
| `select 1` (line end) `explain` \| `delete from t where id = 7` | one | C: from the line `explain` on, a statement runs over the blank line |
| `select` \| `set` \| `('t')` | one | D: `set` alone is no statement |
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
its small risk. Statements that only blank lines keep apart are sent
together by Run Script; what the database answers is shown with the text
in Script Output. Nothing promises that it refuses them, and the
databases' own clients each treat such text in their own way (SQL\*Plus
may keep it in its buffer and run nothing): explicit ends are what
guarantees separate calls.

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
  > `;`, a `/` line or the delimiter ends a statement. Statements kept
  > apart by blank lines alone are sent together; Script Output shows what
  > was sent and what the database answered. End each with a semicolon to
  > have them run one by one. The numbers in the margin show what Execute
  > takes.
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
(word list in B, the runs of C, the two readings of D), and with blank lines counted only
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
| Oracle | 62,605 | 60,680 (96.9 %) | 1,925 |
| PostgreSQL | 52,272 | 49,336 (94.4 %) | 2,936 |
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

**A statement behind another, one blank line inside it.** `select 1`, a
blank line, then an accepted statement with a blank line before one of
its tokens, for every token of a tenth of the accepted statements of up
to 60 tokens: 67,924 places on Oracle, 55,522 on PostgreSQL, 1,739 on
MySQL. No cut inside the second statement in any of them. The blank line
between the two was taken as the end in 87 %, 91 % and 85 %; the rest
were joined. This is the test the first two drafts' rule fails: the
review's case, `SELECT 1` | `EXPLAIN` | `DELETE ...`, was cut before
`DELETE`, which left a bare `DELETE` as a range of its own. C's other
starts and D are the correction.

**A blank line before every token at once**, the same statements.
Standing alone: no cut in 5,102 (PostgreSQL) and 113 (MySQL), 13 in 6,474
on Oracle. Behind `select 1`: a cut at a wrong place in 125 of 5,102
(PostgreSQL), 13 of 6,474 (Oracle), 0 of 113 (MySQL); the others were cut
rightly or joined whole. This layout is past the bound stated with the
rule. The 13 on Oracle are one case: `delete from sys` | `.` | `audit$`
| `where ...`, where the grammar accepts the text up to the period as a
statement and the program's word check took `audit$` for `AUDIT`. The
two conditions that close it (last token of `left` in A, the word by its
token in B) are in the rule above and were not in the program: these 13
are not measured again. (With "an error before the end" taken as proof, as in the first
draft, 64 and 14 of the statements standing alone were cut, among them
`grant read on t to public` | `with` | `grant option`.)

**The reviewer's run of the three additions** (D's join to the hard end,
the word taken at its token, no end behind `EXPLAIN`), PostgreSQL, the
every-token layout behind `select 1`, 5,102 statements: wrong places 126
before and 0 after, exact ends 3,849 and 4,430, all 52,272 pairs decided
as before. Two cases it found in the rule before them, both now controls:
`EXPLAIN` on the line under a query, four comment lines, a blank line, a
`DELETE`; and `EXPLAIN` between blank lines before an `UPDATE` whose
eight or more assignments each stand between blank lines. A scratch
program's numbers; the built rule is measured again over all three
corpora before it is called done.

These counts are of made-up layouts, every place tried once. They say
where the rule can fail, not how often a user would meet it.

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
   inside, behind and on the blank line; `EXPLAIN` on a line between
   blank lines before a `DELETE`, an `INSERT` and an `UPDATE`, behind a
   `SELECT` with and without its semicolon, under both preference values,
   with the exact ranges Execute and Step take at each line and the check
   that no range is the bare write; the same with four comment lines (and
   one block comment of four lines) between `EXPLAIN` and the write, and
   with an `UPDATE` of eight, nine and twelve assignments between blank
   lines; a quoted alias in the place of the word; 500 queries with blank
   lines between them (499 ends); a forced timeout; `SET SQLBLANKLINES` (in a string,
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

## Step 1 as built: the reference comparison

`tests/scriptsplitcompare` runs the scanner of alpha.12
(`tests/reference`) and the cutter on tokens over the same files and names
the first statement of each file that differs in text, lines, columns or
kind. Corpora: every `.sql` file of a 26ai `rdbms/admin`, the regression
scripts of PostgreSQL, and for MySQL the grammar's examples and the sys
schema, each read in the four modes.

| | files | statements | Run Script | at the cursor | at the cursor, blank lines end |
| --- | --- | --- | --- | --- | --- |
| Oracle | 2,023 | 231,450 | 0 differ | 0 | 17 |
| PostgreSQL | 245 | 57,710 | 14 | 14 | 14 |
| MySQL, four modes | 209 | 5,452 | 0 | 0 | 0 |

- **Slash rule** (Oracle, 17 files): a package or block with blank lines
  whose `END;` the counter took for the end of the unit, or missed
  (`$END`, a nested `END;`); the unit now runs to its slash.
- **Brackets and `BEGIN ATOMIC`** (PostgreSQL, 11 files): a rule's
  `DO ALSO (a; b)` and a routine's body written `BEGIN ATOMIC ... END`
  are whole; the scanner cut them at their first semicolon.
- **Backslash commands of psql in the middle of a line** (3 files, all
  tests of psql itself): `\;`, `\bind`, `\g`. The lexer reads such a
  command to the end of its line; the scanner cut at the semicolon of
  `\;`. Neither runs the command: TOra sends the range as it stands,
  the backslash command in it, and the server refuses it. Such a line
  is to be run in psql.
- No difference is left that is a fault of the lexer. Three were found by
  the comparison and corrected: a character no rule begins with took the
  character behind it along (a quote after a backslash in MySQL code, 23
  files of the sys schema with `NO_BACKSLASH_ESCAPES`); the token of a
  psql command held the line ends and blank lines behind it; a predicate
  at the beginning of a lexer rule made every token slow.

The mode `bare` compares the text with its comments removed and its texts
emptied, which the classifiers read. MySQL: no file differs. Oracle: 61
files, 43 of them a text in alternative quotes that holds a quote, which
the scanner's `bare` read as several texts; the rest are the same reading
written differently (a text with doubled quotes is one text now).
PostgreSQL: 44 files, all lines of psql commands, whose texts are no
longer emptied.

Both cutters over the Oracle corpus take 13 s together.

A bracket never closed takes what follows along, as in psql: its own
test script has one behind a `\if`, and everything below it is one
statement there.

Not in step 1 yet: the server's version for comments it may run (their
content is read as the statement's in every case, as before), and reading
the MySQL modes again after `CALL`, `EXECUTE` and `SOURCE`.

## Step 2 as built: the rule measured

The rule as built (`src/parsing/tostatementends.cpp`), not the prototype, run
by `tests/statementendsmeasure` over the three collections. Each statement
that holds no `;` and is no block or client command is taken; the cases are
made from them:

- pairs: two neighbors the grammar accepts, a blank line between them;
- inner: a blank line that was in a statement in the file;
- one: a query, a blank line, then an accepted statement with a blank line
  before one of its tokens, each token in turn (every tenth statement, up to
  60 tokens);
- dense: the same with a blank line before every token at once;
- refused: a statement the grammar refuses, a blank line before one of its
  tokens, each in turn.

| | Oracle | PostgreSQL | MySQL |
|---|---|---|---|
| statements taken / accepted by the grammar | 80,009 / 78,177 | 54,165 / 52,214 | 1,136 / 1,110 |
| pairs: cut / joined / cut inside | 67,862 / 1,679 / 0 | 46,552 / 2,598 / 0 | 911 / 24 / 0 |
| inner: cases / cut | 367 / 0 | 1,407 / 0 | 84 / 0 |
| one: cases / end behind the query found / end inside | 73,437 / 63,732 / 0 | 54,380 / 50,359 / 0 | 1,539 / 1,514 / 0 |
| dense: cases / exact / end inside | 7,191 / 7,191 / 0 | 4,982 / 4,332 / 0 | 91 / 91 / 0 |
| refused: cases / an end taken | 139,589 / 12 | 40,558 / 1 | 420 / 0 |
| blank lines the 250 ms ran out on (joined) | 152 | 0 | 0 |

No end was taken inside a statement the grammar accepts. The twelve Oracle
ends inside "refused" statements are right: each is two statements in a file
of the collection whose first has no terminator (`comment on table ... is
'...'`, a blank line, `create or replace public synonym ...`; `DROP TABLE a`
with `DROP TABLE b;` on the next line), which is why the grammar refused the
whole. The one in PostgreSQL is a wrong cut in text the server refuses as
well: `CREATE TABLE withoid()`, a blank line, `WITH OIDS`, a clause removed
in PostgreSQL 12, so that the second line reads as the start of a `WITH`
statement. A clause the grammar does not know that begins with a statement
word, behind a blank line, is cut off: a stated limit.

## Step 2 as built: the cutter and the editor

**In the cutter** (`toScriptSplit::splitUnrun` with `blankEnds`). The text
is cut once at the ends that are written out and at every blank line that
stands outside a text, a comment and a block; each piece knows where it
stands and whether a blank line ended it. The pieces between two written
ends then go to `toStatementEnds::decide`, and those it does not part are
one statement again (`Statement::joined`). A slash or a semicolon on a
line of its own behind a blank line is the written end of what stands
above. For MySQL with the mode unknown this is done in each of the four
readings, as the cutting itself.

*A line that looks like a command of SQL\*Plus* (`SET`, `START`,
`CONNECT`, `COLUMN`, ...) behind a blank line that may be no end is a
command only when the grammar does not read it on from what stands above:
the pieces before it and the line, as one text, must be neither a
statement nor the beginning of one (`toStatementEnds::readsOn`). So
`update t`, a blank line, `set a = 1` is one statement, and `select 1 from
dual`, a blank line, `set serveroutput on` is a query and a command.
`REM`, `PROMPT` and `@` have no reading as SQL and are always commands.
When the time runs out the line is a command, as before.

*`SET SQLBLANKLINES ON|OFF`* (`SQLBL` too, with or without a semicolon) is
read as the text is cut, each time: `ON` makes no blank line below it a
candidate, `OFF` gives them back to the preference. Run Script does not
look at it: it never cuts at blank lines.

*Compared with the cuts of 4.0.0-alpha.12* (every blank line an end) over
the collections, the files that differ: Oracle 21 of 2,023 (17 the slash
rule; the others text the grammar refuses, which stays together: an
`oradebug` script, Java source, statements with no terminator at all),
PostgreSQL 57 of 245 and MySQL 3 of 209 (statements with blank lines in
them, now whole; `COPY` data and commands of the clients, which stay
together). All of Oracle's 2,023 files are cut in 3.3 s on 30 threads
(35 s of processor time).

**In the editor.** `toSqlText` keeps one list of statements for the text
as it stands (`statements()`, valid while `statementsKnown()`): the
worker thread cuts the text 250 ms after its last change, or at once when
something waits, for the dialect of the connection, the session's text
mode and the preference; a change of any of these makes the list unknown.
A newer request makes the worker give up the one it works on. The margin
numbers, Execute, Step, Explain, Check Syntax, Show SQL ID and Format all
read this list; nothing is lexed or parsed on the thread of the window.
An action that finds the list unknown says "Finding the statement at the
cursor..." and runs when the worker has answered, unless the text, the
cursor or the selection has changed by then (compared at the answer: the
editor reports such changes only at its next drawing) or Stop was
pressed. The worksheet counts as working meanwhile. The outline and the
query model skip a turn while the list is unknown; the assistant's read
of the statement at the cursor waits for it. A text over 2 MiB is cut at
written ends only.

Each time the 250 ms run out on a blank line the application log gets a
line with the line's number, the dialect and the sizes of the two texts.

**The range.** Execute, Step and Explain select exactly the statement they
take before it is sent, as they did; with the list this is the range the
margin shows. No separate mark was added.

**A block without its slash.** A unit of Oracle that runs to the end of
the text with no `/` line is parsed on the worker thread, within the
limits of one blank line: unless the grammar takes it for one unit it is
marked (`Statement::noSlash`), and when the database answers such a
statement with an error (a unit stored with compilation errors answers
ORA-24344) the line in Messages ends with "No line holding only / follows
this block; the text to line N was sent with it."

## Step 2 after its review

What the review of step 2 changed, each with tests that fail without it.

**The cutter reads on through a blank line that may be an end.** The first
build closed the statement at such a line and began anew, so what was
known of it was lost: a routine's body, an open bracket, the beginning of
a unit, and the semicolons behind the line became ends. Now the line is
only noted. The statement is read on with all that is known of it, and
when a written end comes the pieces between the noted lines go to the
grammar's rule as before. From this follows:

- A unit (Oracle, MySQL) is whole whatever blank lines stand in its first
  words (`create or replace`, blank line, `procedure ...`).
- A unit or a routine that begins behind a blank line of a statement
  without an end (`select ...`, blank line, `begin ... end;`) is found by
  the first words behind each noted line; what stands above is closed
  there and the reading begins again at the unit. For the rule such a
  piece begins a statement whatever the grammar makes of its text (the
  PostgreSQL grammar does not read `BEGIN ATOMIC`).
- PostgreSQL: a blank line inside brackets or a `BEGIN ATOMIC` body is no
  end, whether what is open is closed further down or not (see "Step 2
  after its second review").
- A command of the client is no part of a statement: what stands above it
  ends there (`select 1`, blank line, `DELIMITER //`).
- A line that may be a command or the next line of a statement (`SET ...`)
  is tried as the next line of the text above from its beginning and from
  each of its last four pieces, so a statement without an end further up
  does not make a command of it. No answer in time: no command, and the
  line is logged as any other.
- Comments alone between two blank lines belong to no statement.
- MariaDB's `BEGIN NOT ATOMIC` without a `DELIMITER` is kept whole like a
  routine.

**The editor.**

- An action that waits for the statements runs only where it was asked:
  the worksheet counts every change of its connection or schema and its
  closing, drops what waits at each, and the action checks the count when
  the statements arrive. The editor checks the text's revision, the
  reading (dialect, modes, preference) the action was asked under, the
  cursor and the selection.
- While one waits, Stop is enabled and stops that action alone; what ran
  before is left as it is. A second key, a selection run or Run Script
  while one waits does nothing.
- An answer of the worker for a text or a reading that is no more is not
  drawn in the margin.
- The statement at the cursor comes from the published list under every
  highlighter. The Native Oracle highlighter's own analyzer cut statements
  for itself and chose the first of two on a line; it now only colors.
- An editor that goes tells its worker to give up before it waits for it.

Not covered by a test: a second connection of the same provider (the
connection is set to the same one, which runs the same code); the
worksheet's close while its Save or transaction question is open; the
time a close takes on a very long text.

## Step 2 after its second review

**No recovery at an open bracket.** The build before this one looked again
at the first blank line inside a bracket or body that was still open at
the end of the text, and read on from there with nothing open. That line
could belong to another construct than the open one: with a routine whose
body was closed and a half-typed `SELECT count(1` below it, the reading
began again inside the routine and its `DELETE` stood alone. The recovery
is gone. A blank line inside brackets or a body is never noted: the text
above such a line holds an open bracket, so it is no complete statement
and rule A would refuse the line anyway. What follows:

- A bracket left open takes the text below it, to the end of the text or
  to where it is closed, for Execute as for Run Script and psql. The
  margin shows the one range. This is a stated limit, and the help says so.
- `SELECT count(1`, blank line, `SELECT 2;`, blank line, `SELECT 3;` is one
  range, as is the same without semicolons.
- A blank line above the open bracket stays a possible end, and the rule
  judges it: `SELECT 0;`, blank line, `SELECT count(1` are two; without
  the semicolon and with text below that the rule cannot read as the
  beginning of a statement, they stay joined.
- The unit test types thirteen texts (a routine, a rule, each with and
  without its end, with `SELECT 3;`, `SELECT count(1` and `SELECT
  count(1);` below) character by character and asks at every length that
  no statement of the body is a statement by itself.

**Giving up.** The cutter looks at the flag before every token and returns
at once; what it returns then is not published. The rule's preparation
counted the code points of the text before each piece from the beginning,
twice for each piece, before it first looked at the flag: one forward pass
now. The cutter went through all noted lines at each blank line to see
whether a unit began behind one: lines whose first words are all read are
passed over. Parses from before an accepted end are dropped. MySQL: whether
a routine's body is closed was read from the routine's first character at
each of its blank lines; it is counted as the tokens come.

Measured with the reviewer's program (1,000,000 characters, PostgreSQL,
the flag raised from another thread):

| Text | Given up at 10 ms, 400 ms, 3 s: returns after | Not given up |
|---|---|---|
| 100,000 `select 1;` | 10 ms | 114 ms |
| 10,000 `select 1 /* ... */`, blank lines | 10, 401, 3,001 ms | 3.6 s |
| 100,000 `select 1`, blank lines | 10, 400, 3,002 ms | 18.6 s |

The time not given up is linear in the number of blank lines to judge:
about 0.15 to 0.35 ms each, a dozen parses. A routine of 25,000 statements
and blank lines (1 MB): MySQL 122 ms (4,000 took 23 s before), Oracle 59,
PostgreSQL 57. In the editor (smoke step, a million characters, margin on
and off): the statement of a small text that replaces the long one is
there after 1 to 2 ms, the window closes in 5 to 9 ms; the build before
took over 5 s and 35 s. Not done: keeping the decisions of an earlier
revision for the unchanged part of a text, which would make the full time
matter less while typing in a long worksheet.

**Commands of the client without styles.** With the Native highlighter or
none, the analyzer had no styles to read the first word of a command by,
and Execute on `SET DEFINE OFF` answered that there was nothing to run.
The first word is taken from the text there. The smoke step for `SET
DEFINE` runs under the three highlighters.

**Every range compared.** The comparison with the build before is of every
range of every file now (position, lines, kind, the text's hash), not of
the first difference: 2,023 Oracle, 209 MySQL and 245 PostgreSQL files, as
a script, explicit ends and with blank lines. One file differs, psql's own
test `psql.sql` with blank lines: it holds `(bogus` inside a `\if` branch
that psql does not read, and the text below it is one range now, as it is
with explicit ends.

**END as a name** (third review; in every build since the bodies were
counted). A token spelled END closed a body wherever it stood, so `SELECT
1 AS end;` or `t.end` in a routine's body ended the body, and the
statements below were cut at their semicolons (PostgreSQL, in every mode)
or at the next blank line (MySQL). Now:

- END, CASE and BEGIN directly behind `.` or `AS`, comments passed over,
  are names.
- What is open is kept by kind. An END closes a CASE wherever it stands. It
  closes a body only where a statement could begin: behind a semicolon, or
  behind BEGIN or ATOMIC for an empty body. Anywhere else it is a label
  without AS (`select 1 end`), which both databases accept.
- PostgreSQL: a body opens at BEGIN directly followed by ATOMIC, comments
  passed over, and nowhere else. BEGIN alone is a name there: a parameter
  (`f(begin integer)`), a function (`begin()`), a column. Since the bodies
  were first counted, any BEGIN in a routine's text opened one, and a
  routine with such a name and its body in dollar quotes took every
  statement below it; the last release did not. A BEGIN ATOMIC inside a
  body is counted as a body of its own, though the server refuses it:
  what is typed or pasted there must not let the outer body end early.

Stated limit: a column named `end` written bare inside a CASE (`case when
end = 1 ...`, MySQL, where the word is not reserved) is taken for that
CASE's END. The body then seems to close early or late; quoting the name
avoids it.

**Giving up between groups.** With many short groups (`select 1`, blank
line, `select 2;`, 100,000 times, 2 MB) the flag was seen inside each
group's rule but the joining went on to prepare every group left: about
310 ms more. The joining looks at the flag before each group, and a cut
that was given up answers with no statements at all, so no caller can
take a part for the whole. The unit test gives up three long texts under
way and asks for the answer within 100 ms; the fourth, with semicolons, is
over before it can be given up and is checked as whole.

## The generator

`tests/f9generatortest.cpp` (ctest `f9generator`) puts scripts together
from statements chosen at random, so that where each statement begins
and ends is known: plain statements and blocks or routines, names spelled
as keywords (`begin`, `end`, `case`, `atomic`, `if`, `loop` ...) quoted
or behind `AS` and `.`, texts and comments holding `;` and those words,
nested blocks, comments and blank lines inside and between statements,
two statements on one line. For Oracle, PostgreSQL and MySQL it checks:

- with every end written: Run Script and the statements at the cursor in
  both choices give exactly the statements put in; every line, at its
  start, at each statement that begins on it and at its end, chooses the
  statement whose code is there (lines of none: no statement or the one
  next to them); Step goes from each to the next;
- with the `;` of a statement left out and a blank line below it: under
  a plain statement, Run Script and "only ; and /" join the two, and
  "blank lines can end" cuts at the blank line or joins (never anything
  else); under a block or routine, the text above is refused (marked) by
  Run Script and "only ; and /" and never sent with the block.

The cursor and Step are checked on the functions the editor uses
(`toScriptSplit::at`, `toScriptSplit::after`). A failure prints the seed
and the script. 24 seeds of 3,000 scripts per dialect pass (216,000
scripts with every end written, 108,000 with a `;` left out); ctest runs
one seed of 400.

What it found, each now also a unit test in `scriptsplittest`:

- **MySQL**: a routine written without `DELIMITER` was not ended at the
  `END;` of its body but at the next blank line, and without one ran to
  the end of the text, taking every statement below it. With "only ; and
  /" the default, F9 on a statement below such a routine sent the routine
  and all below it as one text, which the driver runs statement by
  statement. The routine now ends at the `;` behind the `END` that closes
  its body. An empty `BEGIN NOT ATOMIC END` closes too.
- **MySQL, blank lines can end**: a block behind a blank line did not end
  the text above when the grammar does not know the block (`BEGIN NOT
  ATOMIC`); the two were sent as one. The rule that a block or routine
  behind a blank line ends the text above now holds in both choices; in
  this one the text above is sent as it is, unmarked, and never joined
  with the block again.
- **Oracle, blank lines can end**: `UPDATE t`, a blank line and `SET a`
  on the next line was cut as an SQL*Plus `SET`, the rest of the UPDATE
  sent alone. The grammar reads `UPDATE t SET a` as `t` with the alias
  `SET`, so the line alone did not show that it reads on. A line behind a
  blank line is now a command only when the text above is a whole
  statement.

Also generated, since the second round: MySQL `DELIMITER` lines (`//`,
`$$`, `;;`) with what follows them ended by the new delimiter; Oracle
triggers (row, with `WHEN`, compound), packages and their bodies, object
types and type bodies, functions; `MERGE`; `CREATE VIEW ... WITH READ
ONLY`; `SET SQLBLANKLINES ON` and `OFF`, with blank lines before any word
while it is on; psql commands; MySQL executable comments; tabs; Windows
line ends; the cursor on every line of the scripts with a `;` left out.
Under `SET SQLBLANKLINES ON` a blank line ends nothing in either choice:
two statements with only a blank line between them are one, a block
below is refused as with "only ; and /". The second round found no wrong
cut. Three of its new shapes were checked by breaking what reads them
(`DELIMITER` not read: 862 of 9,000 MySQL scripts fail; `SQLBLANKLINES`
not read: 475 Oracle; a `/` line with a Windows line end not read: 434
Oracle); the psql commands and executable comments were not, and the
psql commands were in fact not checked (see the third round).

The third round, after a review found what the second missed:

- A routine's body in MySQL is one statement, and the generator made it
  a `BEGIN` block only. A body that is one `IF`, `WHILE`, `REPEAT`,
  labeled `LOOP` or `CASE` was read as ending at its first `;`, so a
  statement inside it could be chosen and run alone. The cut now keeps
  every compound statement open to its own `END IF`, `END WHILE` and so
  on. Which `IF`, `REPEAT` and `CASE` begin one is read from where they
  stand, as the grammar has it: no statement begins with a function, so
  where a statement can begin (behind `;`, `BEGIN`, `THEN`, `ELSE`,
  `DO`, `LOOP`, `REPEAT`, a label, or first in the body, outside
  brackets) they are compound statements, and anywhere else functions
  or a `CASE` expression, which a plain `END` closes. In a `CASE`
  expression `THEN` and `ELSE` are followed by values. A comma does not
  decide it (a first attempt took one for a function, and a row
  comparison, `IF (1, 2) IN ((3, 4)) THEN`, then ended the routine at
  its first semicolon). `IF` behind an object (`DROP TABLE IF EXISTS`)
  is no statement. The routine ends at a `;` only right behind the `END`
  of its body (and its kind and label); text behind that `END` with no
  `;` between is part of the same statement, as the server would read
  it. A body whose compound statements do not all close (an `END` that
  closes something other than what is open, or none before the end of
  the text) is refused: where the server ends it is not known. Written
  between `DELIMITER` lines it runs. The generator makes bodies of every
  kind with conditions chosen apart from them (row comparisons, functions
  spelled as compound statements, `CASE` expressions, `EXISTS`), and
  plain ones whose functions are spelled `IF(...)` and `REPEAT(...)`.
- A `DELIMITER` line below a statement with no end written was read as
  SQL under "only ; and /", so the routine below it was cut at its own
  semicolons. It is the client's whatever stands above it (but in a
  routine), and the statement above is refused as above a block; where
  blank lines may end and one does, it stands alone. An executable
  comment above it counts as code (it had been dropped unseen).
- A statement's text is compared exactly as written, besides its code
  (names and texts are masked there), and whether it is a command of the
  client; the scripts with a `;` left out check Step, the refusal flags
  and a `DELIMITER` block below.

Each of these was checked by breaking it (generator failures of 9,000
scripts per dialect, unit test failures): the old body reading 1,012
and 23; `DELIMITER` not read under an open statement 276 and 15; a psql
command not flagged as one 951 and 2; an executable comment not counted
17 and 1; the first attempt's comma rule against the conditions 48 and
6. 32 seeds of 3,000 scripts per dialect pass.

Not in it yet: the mode of a MySQL session changed in the script (unit
tests only), psql's `\g` and `\;` in mid-line (sent as they stand).

## Frozen

The cutter was frozen at `0ba7cc99` after two review rounds that found no
case of a statement sent cut short, text that runs as more than one
statement the user did not choose, or a statement run other than the one
at the cursor or in the selection. From here a change to the cutter needs
a failing case of one of those three kinds; anything else is recorded as a
known limit or goes to the list after the beta. The generator runs with
every test build and keeps the frozen behavior.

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
