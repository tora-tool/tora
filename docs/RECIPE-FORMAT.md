# The import recipe: format, version 1

Status: approved with changes, which are in this text (2026-12-10). It
belongs to `docs/ASSISTED-IMPORT-PLAN.md`; read that first for the why.

**A recipe holds real values of the user's data**: the pairs of a map, the
keys that matched nothing, the samples of every test. Sharing a recipe
shares them. The help says so where recipes are saved.

A recipe says how to make a corrected, loadable set of rows from files
the user brought in, without ever changing those files. It is written by
TOra. An agent proposes steps through TOra's tools; it never writes the
recipe file itself, and TOra does not trust a recipe file it did not
write (see "Approvals").

Words used here: a **source** is a sheet or text file the user brought
in, or a table read from the database. A **working table** is a source's
rows as the steps have shaped them so far. A **step** is one operation
from the closed list below. **Evidence** is what TOra measured when it
tested a step.

## 1. The file

| | |
|---|---|
| Name | `<name>.tora-recipe.json`, beside the files it reads |
| Encoding | UTF-8, no byte order mark, line ends LF |
| Layout | Pretty-printed, two spaces. Keys in the order this document lists them, the same on every write, so that two versions compare line by line. One step per block, a blank line between blocks is not used (JSON only) |
| Numbers | Integers only. Anything with a fraction is a string |
| Strictness | A reader refuses a key it does not know, a missing required key, and a `tora_recipe` higher than it supports. A typo never passes silently |
| Index | TOra's settings keep a list of the recipes it has written (path, name, fingerprint, last used). The file itself is the truth; the index only finds it |

## 2. Top level

Keys in this order. Required unless marked optional.

| Key | Type | Meaning |
|---|---|---|
| `tora_recipe` | integer | The format version: `1` |
| `name` | string | The user's name for it |
| `written_by` | string | The TOra version that last wrote it |
| `created`, `modified` | string | ISO 8601 with time zone offset |
| `sources` | array | See 3 |
| `steps` | array | See 5, in the order they apply |
| `load` | array | See 9; may be empty |
| `outputs` | array | See 10; may be empty |
| `replays` | array | See 11; optional |

## 3. Sources

Each source becomes one working table. Keys in this order.

| Key | Type | Meaning |
|---|---|---|
| `id` | string | Lower-case letters, digits, `_`; starts with a letter; at most 30. Unique in the recipe |
| `kind` | string | `xlsx`, `csv` or `table` |
| `file` | string | For `xlsx` and `csv`: the path relative to the recipe's folder, with `/`. An absolute path, a `..` part or a path that leaves the folder through a link is refused: everything a recipe reads or writes is inside its folder |
| `sha256`, `size` | string, integer | Of the file as first seen. See "The two rules" in the plan: a mismatch stops everything |
| `sheet` | string | `xlsx`: the sheet's name |
| `csv` | object | `csv`: `delimiter` (one character), `quote`, `encoding` (`UTF-8`, `UTF-16LE`, `UTF-16BE`, `windows-1252`) as detected or as the user set; and, as found in the file, for whoever writes a file like it: `byte_order_mark` (`yes`, `no`) and `line_ends` (`crlf`, `lf`, `cr`, `mixed`, `none`) |
| `table` | object | `table`: `schema`, `name`, `columns` (names): only the columns a `lookup` names as `key` or `take` are read, never the whole table. Read from the database by a read-only query when the recipe runs. `session`: `own` (default) or `rehearsal` (see 9.3). TOra counts the rows first and asks the user before reading more than 500,000 (a setting); the answer for tables that large is the temporary tables of stage 3 |
| `header_row` | integer | The row of the headings; 0 for none |
| `first_row`, `last_row` | integer | The block of data; `last_row` 0 for the end |
| `columns` | array | See 3.1 |

A title row, a note or a total line outside `first_row`..`last_row` needs
no step. Rows to leave out inside the block are a `skip_rows` step, so
that the user approves them.

### 3.1 Columns

| Key | Type | Meaning |
|---|---|---|
| `id` | string | `c1`, `c2`, ... in the order first seen. Never reused in a recipe, also not after a column is dropped. Columns made by steps continue the numbering |
| `position` | integer | From 1, in the source as first seen. For a person reading the recipe; nothing is addressed by it |
| `heading` | string | As in the file; empty without a heading row |
| `kind` | string | What most of its values were when first seen: `text`, `number`, `date`, `datetime`, `time`, `boolean`, `empty` |

**Steps name columns by `id` only.** When a recipe is used on another file
(11), its columns are found again by heading and kind, wherever they
stand.

### 3.2 The fingerprint of a source

For finding a saved recipe that may fit a new file. It is the list, sorted,
of `normalized heading` + `|` + `kind` for every column a step, a load
or an output of the recipe uses; without headings, `position` + `|` +
`kind`. Normalized: NFC, the invisible characters of 6.3 removed, runs
of spaces and punctuation made one space, trimmed, lower case.

A recipe is **offered** for a file when every entry of the fingerprint is
found in it. The file's name is shown as a hint and decides nothing. A
recipe is never applied without the user choosing it.

## 4. The scratch database

One SQLite file per import. TOra uses SQLite's own C API for it, not Qt's
driver, so that the authorizer of 6.5 is the same on every platform.

| | |
|---|---|
| Where | TOra's own data folder, in `import-scratch/`; never the project folder, never beside the user's files |
| Permissions | The file and folder for the user only (0600, 0700; on Windows the user's profile) |
| Lifetime | Deleted when the import window closes. Files left by a crash are deleted at the next start |
| Contents | The rows of the sources as text, the working tables, lineage. Nothing else of the user's |

### 4.1 How rows are held

For each source a table `src_<id>`, written once and never changed, and a
working table `w_<id>` that the steps change. Columns:

| Column | Meaning |
|---|---|
| `_row` | The row's number in its file (from 1), or the row's number in the result for `table` sources |
| `_from` | Lineage: `<source id>:<row>`; for a row made from several, joined with `+`, the row that gave the keys first (`orders:88+customers:12`) |
| `c<n>` | The value as text. SQL NULL for an empty cell. A text of no length stays a text of no length |
| `k<n>` | What the cell was in the file, one letter: `t` text, `n` number, `d` date, `m` date and time, `i` time, `b` boolean, `e` error value |

Typed cells of a workbook are written in fixed forms: a number as the
file holds its digits (`1250.75`, `1.23457E+17`); a date `YYYY-MM-DD`; a
date and time `YYYY-MM-DD HH:MM:SS` with a fraction when there is one; a
time `HH:MM:SS`; a boolean `true` or `false`; an error value as its text
(`#N/A`). Every value of a text file is `t`.

A step that changes a value sets its `k` to what it made (`date_format`
makes `d`). The first form of every value stays in `src_<id>`, which is
what "Changes" and undo read.

### 4.2 Undo and recompute

The working tables are always `src_*` with the approved steps applied in
order. Taking back a step, or approving one that is not last, recomputes
from `src_*`. After a recompute TOra tests every later approved step
again; one whose measurements differ from its evidence (5.4) loses its
approval and returns to Pending Changes, marked "changed by an earlier
step".

## 5. Steps

### 5.1 Common keys

In this order. A step has the common keys and the keys of its operation.

| Key | Written by | Meaning |
|---|---|---|
| `id` | TOra | `s1`, `s2`, ...; never reused |
| `op` | agent or user | One of section 6 |
| `on` | agent or user | The source id whose working table it acts on |
| operation keys | agent or user | See 6 |
| `where` | agent or user | Optional: which rows. See 5.2. Without it, every row |
| `note` | agent or user | Optional, at most 500 characters. Why. Shown to the user marked as the proposer's words, never as a finding of TOra's |
| `class` | TOra | `mechanical` or `judgment`, from the table in 6; what the agent says about it counts for nothing |
| `evidence` | TOra | See 5.4 |
| `approved` | TOra | See 5.5. A step without it is pending and is not applied |

### 5.2 `where`

A closed grammar; no expressions. One object of exactly one of these
forms:

| Form | True for a row when |
|---|---|
| `{"column": "c4", "is": "empty"}` | the value is NULL. Also `not_empty` |
| `{"column": "c4", "equals": "N/A"}` | the text is exactly that |
| `{"column": "c4", "in": ["N/A", "-"]}` | the text is one of them |
| `{"column": "c4", "format": "MMDDYYYY"}` | the text reads as a date in that format (5.3) |
| `{"column": "c4", "shape": "99.99.9999"}` | the text has that shape: `9` a digit, `A` a letter, anything else itself; runs are not shortened |
| `{"column": "c4", "was": "n"}` | the cell's kind `k` is that letter |
| `{"column": "c4", "matches": "^Sub.*"}` | the regular expression (7) matches |
| `{"rows": [6203, 11877]}` | `_row` is one of them; a range is `[from, to]` inside the list |
| `{"all": [ ... ]}`, `{"any": [ ... ]}`, `{"not": { ... }}` | as they say |

### 5.3 Date and number formats

**Dates.** The words TOra's import already reads: `YYYY`, `YY`, `MM`, `DD`,
`MON`, `MONTH`, `HH24`, `HH`, `MI`, `SS`, `FF`, `AM`; anything else stands
for itself. Formats without separators (`YYYYMMDD`, `MMDDYYYY`) take the
exact number of digits. A value "reads" in a format when it parses whole
and names a date that exists.

**Two-digit years.** Only with `two_digit_year`: the first year of the
hundred years the values fall in (`1950` reads `49` as 2049 and `50` as
1950). There is no default: a format with `YY` without it is refused.

**Numbers.** `decimal` (`.` or `,`), `thousands` (a string, may be empty, a
space, `'`), and the forms accepted, each named so that each is counted:
`currency` (a list of signs to drop), `parentheses` (`(123)` is -123),
`trailing_minus` (`123-`), `percent` (`keep` the number or make it a
`fraction`).

### 5.4 Evidence

What TOra measured when it tested the step on the working table as it was
then. Written when a step is proposed (from the test named), and again
when it is applied.

Common keys, in this order:

| Key | Meaning |
|---|---|
| `test` | The id of the test (`t17`): of this session, for the log; means nothing later |
| `at` | When |
| `rows_in` | Rows of the working table before |
| `rows_matched` | Rows the `where` chose (all rows without one) |
| `rows_changed` | Rows the step would change, or changed |
| `rows_failed` | Rows chosen that the step could not handle |
| `rows_out` | Rows after |
| `samples` | At most 20: `{"row": 88, "column": "c4", "before": "03152026", "after": "2026-03-15"}`. Failures first, then spread over the file, not the first 20 |
| operation keys | See each operation in 6 |

Under the policy `DisableAssistantRowData` the agent gets `before` and
`after` as shapes; the recipe file and the window hold the values.

### 5.5 Approvals

```json
"approved": {
  "at": "2026-12-10T14:02:11-05:00",
  "how": "one",
  "digest": "9f2c…",
  "sources": { "orders": "c0ffee…" }
}
```

| Key | Meaning |
|---|---|
| `how` | `one` (by itself), `group` (with other mechanical steps), `replay` (as part of a replay, 11) |
| `digest` | SHA-256 of the step in canonical form: the step's object without `note`, `evidence` and `approved`; keys sorted; no spaces; UTF-8 |
| `sources` | The `sha256` of every source the step reads, at the time |

An approval holds only while the digest matches the step and every hash
matches the source. A recipe opened later is therefore pending for a new
file by construction (that is replay, 11), and an edited step is pending
again.

A recipe file is plain text, and TOra cannot know who wrote an
`approved` block in it. So: TOra keeps the digest of every approval the
user gave in its own settings store. An `approved` block in a file that
TOra has no record of is ignored, the step is pending, and the window
says "approved elsewhere, not on this computer". Recipes shared between
people work; approvals do not travel.

For a `judgment` step with items (a `map`, a `lookup` with matches that
are not exact, a `drop_duplicates` that is not exact) every item carries
its own `approved` with the same keys, and the step applies only its
approved items. The window shows the items as a checklist: every item is
shown, every item can be declined, and several can be ticked and approved
at once. Nothing is ticked to begin with.

## 6. Operations

For each: its keys, its class, and the evidence it adds. `columns` is a
list of column ids; `column` one id. Every operation refuses a column id
the working table does not have.

### 6.1 Rows

| `op` | Keys | Class | Adds to the evidence |
|---|---|---|---|
| `skip_rows` | `where` (required), `why` (`title`, `note`, `subtotal`, `total`, `blank`, `repeat_heading`, `other`) | judgment | `rows`: every row number chosen (ranges), `by_why` |
| `drop_duplicates` | `columns` (the key; empty for whole rows), `keep` (`first`, `last`) | mechanical when the rows are the same in every column, else judgment | `groups`, `rows_dropped`, `exact` (true, false), and when not exact `conflicts`: for each group whose rows disagree its key, its rows and the columns that differ (at most 200). In the first stage such a step is approved as a whole; an item for each group comes with the fix-it file |

### 6.2 Columns

| `op` | Keys | Class | Adds |
|---|---|---|---|
| `keep_columns`, `drop_columns` | `columns` | mechanical | |
| `rename_column` | `column`, `heading` | mechanical | |
| `add_constant` | `heading`, `value`, `makes` | judgment | |
| `split_column` | `column`, `by` (`{"delimiter": ","}`, `{"pattern": "..."}` or `{"positions": [4, 6]}`), `headings`, `makes` | judgment | `parts`: how many rows gave how many parts |
| `join_columns` | `columns`, `separator`, `heading`, `makes` | mechanical | |
| `fill_down` | `column` | judgment | `runs`: how many runs of empty cells were filled, `longest` |

`makes` is the list of new column ids, given by TOra when the step is
proposed, so that later steps can name them.

### 6.3 Text

| `op` | Keys | Class | Adds |
|---|---|---|---|
| `trim` | `columns`, `what`: `ends`, or `ends_and_runs` (runs of spaces inside made one) | mechanical | |
| `clean_characters` | `columns`, and lists of the names below: `remove` and `to_space` for the invisible ones, `to_plain` for the look-alikes | mechanical for the invisible ones, judgment with a `to_plain` | `found`: for each name, how many values |
| `normalize` | `columns`, `form`: `NFC` | mechanical | |
| `change_case` | `columns`, `to`: `upper`, `lower` | judgment | |
| `replace_pattern` | `column`, `pattern`, `with` (7) | judgment | `pairs`: distinct before and after with counts, at most 200; `more_pairs` |

Names of characters. Invisible: `nbsp` (U+00A0), `narrow_nbsp` (U+202F),
`unicode_space` (U+2000 to U+200A, U+3000, U+1680, U+205F), `zero_width`
(U+200B to U+200D, U+2060), `bom` (U+FEFF), `soft_hyphen` (U+00AD),
`line_break` (CR, LF, U+2028, U+2029), `tab`, `control` (the other
characters below U+0020, and U+007F to U+009F). Look-alikes, changed to
their plain form: `curly_quotes`, `dashes` (U+2010 to U+2015 to `-`),
`unicode_minus` (U+2212), `fullwidth` (U+FF01 to U+FF5E to ASCII).

### 6.4 Values

| `op` | Keys | Class | Adds |
|---|---|---|---|
| `date_format` | `column`, `from` (a list of formats, tried in order), `to` (`YYYY-MM-DD` or `YYYY-MM-DD HH24:MI:SS`), `two_digit_year` (optional) | mechanical; judgment while `ambiguous_differ` is over 0 and `settled_by` is 0, or `time_dropped` is over 0 | `parsed`, `failed`, `earliest`, `latest`, `by_format` (count for each), `ambiguous` (values that read in more than one of: the `from` list, and the same formats with day and month exchanged), `ambiguous_differ` (of those, how many give another date), `settled_by`: for each format with ambiguous values, how many values of that same format read only that way (a day over 12), which is what settles the order for the rest. A format that begins with the year is not read with day and month exchanged: nobody writes year, day, month. `dates_already`: cells that were dates in the workbook and are left as they are. `time_dropped`: values read with a time of day other than midnight that the target `YYYY-MM-DD` does not keep |
| `serial_date` | `column`, `system` (`1900`, `1904`), `to` | mechanical | `parsed`, `failed`, `earliest`, `latest` |
| `number_format` | `column`, and the keys of 5.3 | mechanical; judgment while `could_be_either` is not 0 | `parsed`, `failed`, `by_form`, `could_be_either`: values like `1.234` that read with either decimal sign, `smallest`, `largest` |
| `empty_words` | `columns`, `words` | mechanical | `by_word` |
| `map` | `column`, `pairs`: `[{"from": "Jon Smith", "to": "Smith, John"}]`, each an item | judgment, by item | `by_pair` (rows for each), `unmapped_distinct` |
| `pad` | `column`, `width`, `with` (one character), `side` (`left`) | judgment | `by_length`: how many values of each length before |

`serial_date` reads a day number as a workbook's own date cells are read:
in the 1900 calendar 1 is 1 January 1900 and 60, the 29 February 1900
that never was, fails; a number below 1 is a time without a day and
fails. The time of day is rounded to the second, and a fraction that
reaches midnight gives the next day. To `YYYY-MM-DD` a number with a time
of day fails.

No operation sets one cell. A value enters the data only as the `to` of an
approved `map` pair, the `value` of an approved `add_constant`, or through
a `lookup`.

### 6.5 Tables

| `op` | Keys | Class | Adds |
|---|---|---|---|
| `stack` | `sources` (ids, in order), `into` (new id), `columns`: for each column of the result, the column of each source that feeds it (or null) | judgment | `rows_by_source`, `unfed`: result columns a source does not feed |
| `lookup` | `column` or `columns` (the key here), `from`: `{"source": "customers", "key": ["c2"], "take": ["c1"]}`, `compare` (see below), `unmatched`: `keep_empty`, `drop`, `matches` (items, see below), `makes` | mechanical while every row matches exactly one row; else judgment | `matched_exact`, `matched_by_item`, `unmatched_rows`, `unmatched_distinct` (the values, at most 200), `many`: keys here that match several rows there (stops the step: see below), `unused_there`: keys of `from` nothing here uses |
| `combine` | `into` (new id), `sql`, `reads` (source ids) | judgment | `rows_by_source`, `rows_out`, and for each pair of sources joined the same measurements as `lookup` when TOra can derive the keys from the query; else `keys`: `not derived` |

**`compare`** is a list of what is done to both sides before they are
compared, from: `trim`, `runs`, `case`, `invisible`, `nfc`,
`punctuation`. The values themselves are not changed. When the `from`
side is a `table` source, the evidence adds `dirty_there`: how many of
its key values only match after the comparison's cleaning.

**`matches`** are pairs the agent proposes for keys that match nothing
exactly: `{"here": "Jon Smith", "there": "Smith, John"}`. Each is an
item, approved by itself. TOra adds to each item how many rows it
covers.

**A key that matches several rows** stops a `lookup`: it is not applied,
and the evidence lists the keys. The way out is a `drop_duplicates` on
the `from` side, approved, or another key.

**`combine`** runs its SQL on a connection to the scratch database that
SQLite itself restricts, not by reading the text:

- opened read-only;
- an authorizer that allows only SELECT, reading the working tables named
  in `reads`, and SQLite's built-in scalar functions.
  ATTACH, PRAGMA, loading extensions and every write are denied by it. A
  read-only connection alone would still let a query ATTACH and read any
  other SQLite file on the disk; the authorizer is what prevents that;
- a row limit and a time limit, after which the query is interrupted.

The result must carry lineage, and TOra does not read the query's text to
find it: the query itself gives, for each table in `reads`, a column
`from_<id>` holding that table's `_from` (empty for a row an outer join
found no partner for). TOra checks every such value against the table's
real rows and refuses the step when one is not a row of it, or when a
result row names no row at all. An aggregate cannot carry these columns
truthfully, and aggregate functions are denied by the authorizer anyway.
The functions a query may call are a list of TOra's (trim, upper, lower,
substr, replace, coalesce and the like), not whatever the SQLite at hand
was built with. The query reads the working tables only, never `src_*`.

## 7. Regular expressions

Qt's (PCRE2), Unicode on, found anywhere in the value unless the pattern
anchors it (`^`, `$`). At most 500 characters. Each match runs with a
step limit; a pattern that hits it on any value fails the test and
cannot be proposed. `with` may use `\1` to `\9`.

## 8. Tests and proposals

The life of a step:

1. **Test.** The agent gives a step (the agent's keys of 5.1). TOra runs
   it on a copy of the affected rows, changes nothing, keeps the
   evidence under a test id, and returns it.
2. **Propose.** The agent names a test id. TOra refuses if the working
   table changed since the test (it says "test again"). The step, with
   TOra's evidence and its class, goes to Pending Changes. The agent
   cannot supply evidence.
3. **Approve or decline.** The user, in the window. Mechanical steps may
   be approved together; judgment steps one at a time. The items of a
   judgment step are a checklist: each shown, each declinable, several
   tickable and approved at once. A declined step or item leaves the
   recipe and stays in the log.
4. **Apply.** The agent (or the window) asks for the approved steps to be
   applied. TOra applies them in order, measures again, writes the
   evidence, and returns both sets of numbers. When they differ, the
   result says so in a key of its own (`differs_from_test`).

The user can also add, change and take back steps in the window without
any agent. The format is the same.

## 9. Load

The load reads the working tables in the scratch database, never an
output file. An array, in the order the loads run (parents first):

```json
{
  "id": "l1",
  "from": "customers",
  "table": { "schema": "", "name": "CUSTOMERS" },
  "mode": "insert",
  "keys": [ "CUSTOMER_ID" ],
  "columns": {
    "CUSTOMER_ID": { "column": "c1" },
    "NAME": { "column": "c2" },
    "CREATED_BY": { "constant": "import" },
    "ROW_ID": { "sequence": "CUSTOMERS_SEQ" }
  },
  "options": { "good_rows_only": "no", "commit": "end" },
  "evidence": { },
  "approved": { }
}
```

### 9.1 Rules

- `options` is what the user chose in the import window when the recipe
  was saved, kept so the next load starts from the same choices:
  `good_rows_only` (`yes`, `no`), `commit` (`end`, `every`, `none`) and,
  with `every`, the number of rows as `every`. It may be left out.

- `mode`: `insert`, `update`, `merge`, `delete`, as in Import Table Data.
- A table column that is not named gets its default or NULL.
- The mapping is proposed with evidence like a step (class judgment) and
  approved in Pending Changes: for each table column, the similarity of
  the headings, the kinds, how many values pass the import's check for
  that column, and for a column with a foreign key the match rate against
  the referenced table.
- Values are converted and checked by the import's checker, exactly as
  for a file. The working table's fixed forms are what it reads.
- Emptying a table first is not part of a recipe.

### 9.2 Rehearsal

Every load from a recipe is left uncommitted in the import window's
session. The window shows since when that session has held its locks and
warns after a time that is a setting, five minutes unless changed. Commit and Rollback are the user's buttons;
no tool reaches them.

### 9.3 Keys the database makes

When a parent table gives its rows a key on insert (an identity column, a
sequence in a trigger), the children need it. A `table` source with
`"session": "rehearsal"` is read in the rehearsal session after the loads
before it, so that it sees the uncommitted parents; a `lookup` then
brings the key into the child's working table. Steps that read such a
source are tested and applied only during a rehearsal.

## 10. Outputs

```json
{ "id": "o1", "kind": "corrected", "from": "orders", "file": "Orders 2026.corrected.xlsx" }
```

| `kind` | What | Stage |
|---|---|---|
| `corrected` | The working table as a workbook for the user | first |
| `fixit` | The failing rows, to correct in Excel and merge back | second |
| `results` | Summary, Good, Bad, Changes | second |

Rules for every output:

- `file` is relative to the recipe's folder under the rules of 3: no
  absolute path, no `..`.
- TOra refuses a `file` that is a source of this recipe, or any file it
  did not write itself (it marks its own in the workbook's properties).
- **Cells are text unless proven otherwise.** A column is written as
  numbers only when every value is a plain number of at most 15 digits
  without a leading zero; as dates only when every value is in a fixed
  date form. Everything else, IDs and values with leading zeros among
  them, is written as text, so that opening the copy in Excel damages
  nothing.
- The headings are the columns' headings; the row number of the original
  is the first column, named `Source row`.

## 11. Using a recipe again (replay)

1. TOra offers recipes whose fingerprint fits (3.2). The user chooses.
2. TOra finds each column again by normalized heading and kind (by
   position without headings), reads the new file into a fresh scratch
   database, and tests every step in order without applying any.
3. It shows a **drift report**: columns that are new, missing or changed
   in kind; for each step its numbers now beside its numbers then;
   formats and values not seen before; row counts far from last time.
4. **Nothing applies silently.** The user approves the replay as a whole,
   once. That covers the mechanical steps, and the items of judgment
   steps that were approved before and are identical now.
5. Everything else goes to Pending Changes one by one: `map` values and
   `lookup` keys not seen before, a `skip_rows` whose rows differ, any
   step that fails more rows than it did, any step that touches a column
   whose kind changed.
6. The recipe records the replay:

```json
"replays": [
  { "at": "2027-01-08T09:15:02-05:00", "sources": { "orders": "ab12…" },
    "approved": { "at": "…", "how": "replay", "digest": "…" },
    "new_pending": 7 }
]
```

## 12. Limits

| | |
|---|---|
| Sources in a recipe | 50 |
| Steps | 500 |
| Pairs in a `map`, matches in a `lookup` | 5,000 |
| Rows listed in a `skip_rows` evidence | all, as ranges |
| Samples in an evidence | 20 |
| `combine` | 60 seconds, 10 million rows out |

The query of a `combine` step may not count or add up (its rows have to
be traced to the rows they came from). The query the assistant checks
the work copy with is not part of a recipe: it runs under the same
guard, may use `count`, `sum`, `total`, `min`, `max`, `avg` and
`group_concat` as well, and changes nothing.

The block of data of a source (its row of headings, first and last row)
can be set anew after a look at the sheet, until a step works on the
source; after that its steps are declined first.

## 13. A complete small example

Two sources, five steps, two loads. Evidence and approvals shortened.

```json
{
  "tora_recipe": 1,
  "name": "Orders, monthly",
  "written_by": "4.0.0",
  "created": "2026-12-10T13:40:00-05:00",
  "modified": "2026-12-10T14:05:31-05:00",
  "sources": [
    {
      "id": "customers",
      "kind": "xlsx",
      "file": "customers.xlsx",
      "sha256": "…",
      "size": 18432,
      "sheet": "Customers",
      "header_row": 4,
      "first_row": 5,
      "last_row": 0,
      "columns": [
        { "id": "c1", "position": 1, "heading": "Cust No", "kind": "number" },
        { "id": "c2", "position": 2, "heading": "Customer Name", "kind": "text" }
      ]
    },
    {
      "id": "orders",
      "kind": "xlsx",
      "file": "orders.xlsx",
      "sha256": "…",
      "size": 51200,
      "sheet": "Orders",
      "header_row": 3,
      "first_row": 4,
      "last_row": 0,
      "columns": [
        { "id": "c1", "position": 1, "heading": "Order Ref", "kind": "text" },
        { "id": "c2", "position": 2, "heading": "Customer", "kind": "text" },
        { "id": "c3", "position": 3, "heading": "Ord. date", "kind": "text" },
        { "id": "c4", "position": 4, "heading": "Amount", "kind": "number" }
      ]
    }
  ],
  "steps": [
    {
      "id": "s1",
      "op": "skip_rows",
      "on": "orders",
      "where": { "column": "c1", "matches": "^(Subtotal|Total)\\b" },
      "why": "subtotal",
      "class": "judgment",
      "evidence": { "test": "t3", "rows_in": 312, "rows_matched": 13, "rows_out": 299, "rows": [ 31, 58, [ 311, 312 ] ] },
      "approved": { "at": "…", "how": "one", "digest": "…", "sources": { "orders": "…" } }
    },
    {
      "id": "s2",
      "op": "clean_characters",
      "on": "orders",
      "columns": [ "c2" ],
      "remove": [ "zero_width" ],
      "to_space": [ "nbsp" ],
      "class": "mechanical",
      "evidence": { "test": "t5", "rows_in": 299, "rows_changed": 17, "found": { "nbsp": { "values": 17, "rows": 17 } } },
      "approved": { "at": "…", "how": "group", "digest": "…", "sources": { "orders": "…" } }
    },
    {
      "id": "s3",
      "op": "date_format",
      "on": "orders",
      "column": "c3",
      "from": [ "YYYYMMDD", "MMDDYYYY" ],
      "to": "YYYY-MM-DD",
      "class": "mechanical",
      "evidence": { "test": "t8", "rows_in": 299, "parsed": 299, "failed": 0, "earliest": "2026-01-02", "latest": "2026-11-28",
                    "by_format": { "YYYYMMDD": 249, "MMDDYYYY": 50 }, "ambiguous": 6, "ambiguous_differ": 0 },
      "approved": { "at": "…", "how": "group", "digest": "…", "sources": { "orders": "…" } }
    },
    {
      "id": "s4",
      "op": "lookup",
      "on": "orders",
      "column": "c2",
      "from": { "source": "customers", "key": [ "c2" ], "take": [ "c1" ] },
      "compare": [ "trim", "runs", "case", "invisible" ],
      "unmatched": "keep_empty",
      "matches": [
        { "here": "Jon Smith Ltd", "there": "Smith, Jon Ltd", "rows": 4,
          "approved": { "at": "…", "how": "one", "digest": "…", "sources": { "orders": "…", "customers": "…" } } }
      ],
      "makes": [ "c5" ],
      "class": "judgment",
      "evidence": { "test": "t11", "rows_in": 299, "matched_exact": 291, "matched_by_item": 4, "unmatched_rows": 4,
                    "unmatched_distinct": [ "Quince Trading" ], "many": [ ], "unused_there": 3 },
      "approved": { "at": "…", "how": "one", "digest": "…", "sources": { "orders": "…", "customers": "…" } }
    }
  ],
  "load": [
    {
      "id": "l1",
      "from": "customers",
      "table": { "schema": "", "name": "CUSTOMERS" },
      "mode": "insert",
      "keys": [ "CUSTOMER_ID" ],
      "columns": { "CUSTOMER_ID": { "column": "c1" }, "NAME": { "column": "c2" } },
      "evidence": { },
      "approved": { }
    },
    {
      "id": "l2",
      "from": "orders",
      "table": { "schema": "", "name": "ORDERS" },
      "mode": "insert",
      "keys": [ "ORDER_REF" ],
      "columns": { "ORDER_REF": { "column": "c1" }, "CUSTOMER_ID": { "column": "c5" },
                   "ORDER_DATE": { "column": "c3" }, "AMOUNT": { "column": "c4" } },
      "evidence": { },
      "approved": { }
    }
  ],
  "outputs": [
    { "id": "o1", "kind": "corrected", "from": "orders", "file": "orders.corrected.xlsx" }
  ]
}
```

## 14. Decided in review

| Question | Decision |
|---|---|
| Do approvals travel with a shared recipe? | No. Each person approves on their own computer |
| `drop_columns`, `keep_columns` | mechanical |
| `combine` with GROUP BY, `lineage: none` | Refused in version 1 |
| How `combine` gets its lineage (found while building) | The query carries `from_<id>` columns and TOra verifies them; no rewriting of the user's SQL |
| Look-alike characters (found while building) | A key of their own, `to_plain`: they are changed, not removed |
| SQLite | Its C API directly, for the scratch database, with the same authorizer on all platforms. TOra links the system's SQLite (the project's rule is system libraries, not bundled ones): the distribution's on Linux, the SDK's on macOS, vcpkg's on Windows |
| The lock warning | A setting, five minutes by default |
