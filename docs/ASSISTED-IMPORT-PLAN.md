# Assisted import: TOra adapts to the spreadsheet

Status: approved with changes (2026-12-10), work in progress. This is to
be the headline of the 4.0 beta, built in stages (see "Stages"). No engine
code exists yet. The recipe format is specified in
`docs/RECIPE-FORMAT.md`; the fixtures are in `tests/import/assisted`.
Where this plan disagreed with the first review it says so under "Where
this plan differs from the review"; the review accepted all six points.

## The two rules

Both are enforced by TOra's code, not by what the agent is told.

1. **Originals are never changed.** A file the user brought in is opened
   read-only. TOra's tools refuse to write to it. Everything TOra produces
   goes to new files beside it. TOra records a hash of each original when
   it first sees it and compares before every step and before every load:
   a file that changed, by anyone, stops the work and is reported.
2. **Nothing changes without the user's approval, given in TOra.** A
   proposed change goes to a Pending Changes list in the import window,
   with its evidence. The apply tool applies only what the user approved
   there. TOra never accepts the agent's word that the user agreed. Every
   approval is logged with what exactly was approved.

## The idea

Loading spreadsheets into a database is hard because real files are never
clean, and for thirty years tools have answered that by demanding a clean
file. TOra has an assistant: the user's own agent, such as Claude Code,
working through tools TOra gives it. This plan gives the assistant the
tools to work an import as a careful colleague would: look at the files,
work out what they hold and how they relate, propose each repair with
evidence, write a corrected copy, load it in rehearsal and check its own
work. The user can say "fix my work file", answers questions, approves,
and keeps the commit.

## What exists today

Read this first if you do not know TOra.

- **TOra** is an open source (GPL) database client, Qt 6 and C++20, for
  Oracle, MySQL, MariaDB and PostgreSQL.
- **The assistant.** TOra runs an MCP server; the user's agent connects
  and gets tools (`src/assistant/toassistanttools.cpp`): the schema from a
  local index, read-only queries, the editor, compiling, statements in the
  user's session, TOra's own interface. Standing rules:
  - The agent never commits and never rolls back.
  - Each connection has a type (Development, Test, Production);
    Production shows the user every change before it runs.
  - TOra's own questions to the user carry a mark that makes them
    unanswerable by the agent.
  - The agent's own file tools work in one project folder.
- **Import Table Data** (`docs/IMPORT-PLAN.md`, built 2026-12-10): one
  window that loads a CSV file, an `.xlsx` workbook or the clipboard into
  one table. Streaming readers, a checker that tests every value against
  the table's columns, Insert/Update/Merge/Delete with bind variables, an
  engine on a worker thread with its own session, a reject file, and a
  load left uncommitted for the user to commit or roll back.
- **SQLite** is already in TOra: the local index of the schema is a
  SQLite file.
- **Policies.** An administrator's policy file can switch features off
  (`DisablePasswordSaving` today).

## Principle: the model proposes, TOra proves and applies

The model never changes data. It reads what TOra measured, and writes
proposals: a recipe step, a mapping, a join. TOra tests each proposal on
the rows it affects, shows the user TOra's own numbers, applies what the
user approved, and measures again.

- **Scale.** The model reads a profile, not a million rows.
- **Repeatability.** The recipe is kept; the next file of that shape goes
  through it again.
- **Undo for free.** Because originals never change, the corrected copy
  is always "originals plus approved steps". Taking back any step, at any
  time, is recomputing without it.

## The conversation

The user says what they want in their own words. The assistant works on
the copy, proposes each change with its evidence, asks, and applies only
after approval. The style to aim for:

> Most dates in column D are YYYYMMDD (14,212 rows). 500 rows are
> MMDDYYYY, for example row 88: 03152026. TOra read all 500 that way: all
> valid, January 2024 to November 2026, the same range as the rest. 61
> could also be DDMMYYYY, but the other 439 cannot, so MMDDYYYY fits all
> 500. Convert them to YYYYMMDD in our work copy?

Every number in that paragraph came from a tool.

## Anti-guessing rules

In the agent's briefing, and backed by the structure of the tools so that
most of them cannot be broken, only followed badly.

| Rule | How TOra backs it |
|---|---|
| 1. Every count, row number and example comes from a tool result | A proposal must name the test result it rests on. The Pending Changes list shows the numbers of that result, taken by TOra, not the agent's text |
| 2. Never fill a missing or unreadable value with a plausible guess: flag it. Values come only from an approved rule or from the user | No operation sets a value in a single cell. A map step lists its pairs, and every pair is shown for approval |
| 3. Classify changes: mechanical (may be approved as a group), judgment such as fuzzy name matches (one by one, never automatic), unknown (ask, with the evidence) | The class belongs to the operation, not to the agent's say: a format conversion is mechanical, a value map is judgment. The window allows group approval only for mechanical ones |
| 4. Changes apply only as recipe steps | There is no tool that edits a cell |
| 5. After applying, TOra recomputes; the assistant reports TOra's numbers and says when they differ from what it predicted | The apply tool returns the new measurements beside the tested ones |
| 6. "I don't know" is a correct answer. Some damage cannot be undone (IDs Excel cut to 15 digits): say so, never reconstruct | The catalog below marks such findings unrecoverable, and no operation exists to "repair" them |

## Capabilities

### 1. Profile

Computed by TOra over the whole file: where the block of data is (heading
row, first and last data row, title, note, subtotal and total rows), and
for each column the counts, the mix of kinds and formats, lengths, common
values, values outside the majority, uniqueness, and every finding of the
value-problem catalog.

### 2. Value-problem catalog

Each entry is a detector in the profile, and a test that proves a fix on
the affected rows before it may be offered. Each finding is classed
mechanical, needs approval one by one, or unrecoverable.

| Problem | Detection and test | Class |
|---|---|---|
| Mixed date formats in a column | Logic first: a part over 12 settles the order; then the range and ordering of the result, related columns, a saved recipe. The date test returns parsed and failed counts, earliest and latest, how many are ambiguous, samples. Asked only when still undecided. The two-digit-year rule is stated | mechanical once decided |
| Excel serial dates as numbers | 1900 and 1904 systems | mechanical |
| Long IDs in scientific notation, or with more than 15 digits ending in zeros | Flagged as possibly cut by Excel | unrecoverable |
| Text in numeric columns: N/A, -, TBD, currency, separators, (123), trailing minus, percents | Each form counted; European decimals where 1.234 could be either are flagged | mechanical per form; the ambiguous ones by approval |
| Lost leading zeros | Only with a confirmed width | by approval |
| Boolean variants | By an approved map | by approval |
| Excel errors (#N/A, #REF!) | Flag only | unrecoverable |
| Invisible characters: NBSP, narrow NBSP, other Unicode spaces, zero-width, BOM, soft hyphen, line breaks in cells, control characters | Named, with counts and rows; shown in the preview as [NBSP] | mechanical |
| Look-alikes: curly quotes, dashes, Unicode minus, full-width digits | Named, with counts | by approval |
| Unicode composition | NFC normalization | mechanical |
| Mojibake from a wrong CSV encoding | Detected at the file level; fixed by reading again in the right encoding | mechanical |
| Blanks under merged cells | Fill down | by approval |
| Mixed units in a column | By a rule the user states | by approval |

Lookups against the database normalize both sides the same way and report
when the database's own values are dirty too.

### 3. Mapping by meaning

Which file column feeds which table column is decided from the similarity
of headings together with evidence from the content: types, formats, and
the match rate against the target column or a table it references. It
works without a heading row, and the order of columns never matters.
Extra columns are listed as skipped. A required column with no source
prompts for a constant, the default, or another sheet. Split and merged
columns become recipe steps. Each match states its evidence; uncertain
ones are asked.

### 4. Combine

Joining sheets and workbooks on a key into one loadable file. The first
report gives the match rate both ways with the unmatched keys listed, the
key normalization applied, duplicate keys on either side (stop and ask
which wins), and conflicting columns of the same name (ask). For
unmatched rows the user chooses: drop, keep with blanks, or a fix-it
file. The join is a recipe step, written as SQL.

### 5. Outputs

- **The corrected copy.**
- **A fix-it file:** only the failing rows, with their original row
  numbers, a "problem" column, and the bad cells highlighted. The user
  fixes it in Excel; TOra merges it back and checks again.
- **A results workbook:** Summary, Good, Bad, and Changes (every
  alteration and the step that made it).

### 6. Rehearsal

Load uncommitted, check (counts, totals against the sheet's own total
line, duplicates against existing rows), report. The window shows how
long the rehearsal has held its locks and warns after a few minutes.
Commit and Rollback stay with the user.

### 7. Later

The diagram of files and their links; a template the user's colleagues
fill in ("give me a spreadsheet for this table"); creating missing parent
rows (the first version reports them).

## The recipe

The central artifact, and the first thing to specify in full.

### What it is

A JSON document (TOra has JSON in Qt; no new dependency), readable by a
person, versioned, saved beside the files with an index in TOra's
settings. It holds everything needed to make the corrected copy from the
originals again, and nothing else.

```json
{
  "tora_recipe": 1,
  "sources": [
    { "id": "orders", "file": "Orders 2026.xlsx", "sha256": "…",
      "sheet": "Q1-Q3", "header_row": 4, "first_row": 5, "last_row": 14716,
      "skip_rows": [ { "rows": [6203, 11877], "why": "subtotal" } ],
      "columns": [ { "id": "c4", "letter": "D", "heading": "Ord. date" } ] }
  ],
  "steps": [
    { "id": "s3", "op": "date_format", "source": "orders", "column": "c4",
      "where": { "matches": "MMDDYYYY" }, "from": "MMDDYYYY", "to": "YYYY-MM-DD",
      "class": "mechanical",
      "evidence": { "test": "t17", "rows": 500, "parsed": 500, "failed": 0,
                    "earliest": "2024-01-03", "latest": "2026-11-28", "ambiguous": 61 },
      "approved": { "at": "2026-12-10T14:02:11", "digest": "…" } }
  ],
  "outputs": [ { "from": "orders", "file": "Orders 2026.corrected.xlsx" } ],
  "mapping": { "table": "ORDERS", "columns": { "ORDER_DATE": "c4" } }
}
```

### Design points

1. **Columns have ids, not positions.** A step names `c4`, and the source
   records that `c4` is the column headed "Ord. date" with a fingerprint
   of its content. When next month's file has the columns in another
   order, the recipe still fits; when a column is gone or new, TOra says
   so before anything runs.
2. **Evidence and approval are written by TOra only.** The agent proposes
   `op`, its parameters and the test it rests on. TOra fills in the
   evidence from that test and, on the user's approval, the approval with
   a digest of the step. A step whose content no longer matches its
   digest is unapproved again.
3. **Every row keeps where it came from.** Source id and original row
   number travel with each row through every step. That is what makes the
   Changes sheet, the fix-it merge and "why does this cell say that?"
   possible.
4. **Steps are a closed list of operations** (version 1 below). SQL
   appears in one place only: a `combine` step, run in the scratch
   database. That it can only SELECT from the import's own tables is
   enforced by SQLite itself (a read-only connection with an authorizer),
   not by reading the text of the query.
5. **Replay on a new file.** Nothing applies silently. TOra tests every
   step on the new file and shows a drift report: new or missing columns,
   each step's numbers now beside its numbers then, formats and values not
   seen before. The user approves the replay as a whole, once; new map
   values and anything outside what was seen before go to Pending Changes
   one by one.

### Operations of version 1

| Kind | Operations |
|---|---|
| Rows | skip rows (by number, by condition), drop duplicates on columns |
| Columns | keep, drop, rename, add a constant, split, join, fill down |
| Text | trim, case, remove or replace named invisible characters, normalize (NFC), replace by pattern |
| Values | date format (a list of from-formats, one to-format), number format, map (pairs, judgment), pad to width |
| Tables | combine (join on keys, SQL), stack (append sources of the same shape), lookup (bring a key from another source or from a database table) |

### How it runs

Each source is loaded once, as text with its source id and row number,
into a scratch SQLite database private to the import. Operations run
there, in TOra's code, step by step. The load reads from the scratch
database directly, not from a file written in between. The corrected
copy is an output for the user: an `.xlsx` workbook in which IDs and
values with leading zeros are text. This
gives one engine for single-file cleanup and for combining, handles files
far larger than memory, and lets a test of a proposed step run on just
the affected rows.

When the work is mostly against data already in the target database, the
assistant may offer a temporary table there instead (Oracle private
temporary tables from 18c, PostgreSQL TEMP, MySQL and MariaDB TEMPORARY).
It asks first, says why, and checks the privilege. All three are visible
only to the session that made them, so everything that touches them runs
in the rehearsal session of the import window.

## The tools the assistant gets

| Tool | Does |
|---|---|
| profile a source | the profile and the catalog's findings |
| test a step | runs a proposed step on the affected rows, changes nothing, returns the measurements and an id |
| propose a step | adds it to Pending Changes, naming the test it rests on |
| read pending | what is proposed, approved, declined |
| apply approved | applies what the user approved; returns new measurements |
| match columns | match rate between columns of sources, or of a source column against a table column |
| set up the load | table, mapping and mode in the import window; returns the check |
| rehearse | loads uncommitted |
| query the rehearsal | a SELECT in the rehearsal session |
| write outputs | corrected copy, fix-it file, results workbook |

There is no tool to approve, to commit, to edit a cell, or to write to a
source.

## Privacy

No rules by connection type and no repeated questions: it is the user's
own agent, and what it sees is their choice.

One administrator policy, `DisableAssistantRowData`, for organizations
that need it. With it set, TOra's tools give the agent shapes and counts
only ("A9-999: 412 rows"), never values, and the Pending Changes list
still shows the user the real evidence. Two things to be clear about in
its help text: the assistant is noticeably weaker under it (fuzzy matches
of names cannot be proposed without seeing names), and it governs TOra's
tools only. An agent can still read a file in its own project folder with
its own file tools; an organization that needs the guarantee must also
keep data files out of that folder or switch that tool off in the agent.

## Where this plan differs from the review

1. **"The file tools refuse writes to any file the user brought in."**
   TOra can make its own tools refuse, and will. It cannot stop the
   agent's own Write tool, or Excel, or the user. Hence the hash check in
   rule 1: any change to an original is detected and stops the work,
   whoever made it.
2. **"Anti-guessing rules tested by smoke steps."** A smoke step cannot
   test how a model behaves. What it can test is the enforcement: apply
   refuses the unapproved, a changed step loses its approval, a proposal
   without a test is refused, the list shows TOra's numbers. The table of
   rules above says which mechanism backs which rule. How a real agent
   behaves on the fixtures is checked by running the demo, by hand.
3. **Fix-it file merged back "by row number".** A user who sorts or
   deletes rows in Excel breaks that silently. The fix-it file carries
   the source id, row number and a digest of the original row in a locked
   column; TOra refuses to merge a row whose identity does not check out,
   and says which.
4. **Temporary tables in the target database** are session-private in all
   three databases, which constrains the design (see "How it runs"). They
   are also the part most likely to surprise a DBA. Proposed for the
   second slice, after the scratch database has proven the idea.
5. **Scope of the first slice.** The review's list is right as the
   destination and too much as the first step. The first slice below
   takes a subset of the catalog and one output.
6. **Release naming.** Which release this belongs to is the maintainer's
   decision and is left out of this plan.

## First steps

1. **The recipe format specification**: written, `docs/RECIPE-FORMAT.md`.
   To be reviewed before anything is built.
2. **The fixture set**: customers and orders, deliberately messy. Title
   rows, reordered and renamed columns, mixed date formats, NBSPs, N/A,
   subtotal rows, an ID in scientific notation, near-duplicate customer
   names, a total line. It is the test suite and the demo. Generic data
   only. Built: `tests/import/assisted`, with `expected.json` saying what
   was planted in which rows.
3. **The first slice.**

### First slice

In: the scratch database and recipe engine; profile; the catalog entries
for dates, text in numeric columns, invisible characters, subtotal and
title rows, and truncated IDs; test, propose, pending, apply; Pending
Changes in the import window; mapping by meaning; combine of two sources;
lookup of names to keys; rehearsal with the lock timer; the corrected
copy; both rules and the hash check.

Not in: temporary tables in the target database, the fix-it file and its
merge, the results workbook, look-alikes, mojibake, units, saved-recipe
replay, the diagram, templates.

### What the demo should show

The fixtures, one sentence from the user ("load these two into the order
tables"), and then, in order:

1. What it found, in one screen: the block of data, the rows it will
   skip and why, the link between the sheets.
2. A mechanical group approved in one click: 500 dates, with the evidence
   paragraph above.
3. A judgment asked one by one: "Jon Smith" and "Smith, John".
4. **A refusal.** The ID in scientific notation: "Excel cut this to 15
   digits. I cannot recover it; here are the 3 rows." This is the moment
   that earns trust, and the one no other tool has.
5. An undo: the user takes back one approved step, and the copy is
   recomputed.
6. The rehearsal: both tables loaded, keys carried, the sheet's total
   line equal to the loaded total, nothing committed.
7. The user presses Commit.

## Decided

| Question | Decision |
|---|---|
| Recipes or staging first | Recipes first. A scratch SQLite database for combining; temporary tables in the target database later, offered with a reason and a privilege check |
| Scripts | Fixed operations only; SQL only inside the scratch database. No shell scripts |
| A view of the files' model | The conversation first; the diagram later |
| Privacy | No rules by connection type. One administrator policy, `DisableAssistantRowData` |
| The recipe's form | JSON, pretty-printed, stable key order, one step per block. Saved beside the files, with an index in settings |
| Which recipe fits a file | Offered on a match of the column fingerprint; the file's name is a hint only; never applied without the user choosing it |
| Pending Changes | A tab of its own beside the failures list, selected automatically during an assisted import |
| The scratch database | In TOra's data folder, never the project folder; for the user only; deleted when the import window closes; swept at startup after a crash |
| Missing parent rows | Reported, not created, in the first version |

## Stages

1. The first slice above.
2. The fix-it file and the results workbook.
3. Temporary tables in the target database, and replay of saved recipes.

### Stage 1 as built

Built and tested on Linux (see the commits "Assisted import: ..."):

| Piece | Where |
|---|---|
| Scratch database, restricted query | `src/core/toimportscratch` |
| Recipe file: strict reader, stable writer, digests | `src/core/toimportrecipe` |
| Steps: test and apply are the same code, measured | `src/core/toimportsteps` |
| The two rules | `src/core/toimportsession` |
| Profile and value-problem findings | `src/core/toimportprofile` |
| Pending Changes, the user's hand | `src/tools/toimportpending`, `toimportassist` |
| The assistant's tools (`import_*`, eleven) | `src/assistant/toassistanttools`, `src/tools/toimportassisttools` |
| Loading from the work copy | `src/core/toimportscratchreader`, the import window |

How the second rule is held, in code: approving, declining and taking
back need an object (`toImportUser`) that only the Pending Changes widget
can make, in the handlers of its own buttons; a test fails the build's
checks when another source file names it. The widget is marked so that
the assistant's tools for the controls of a window pass it over. An
approval counts when TOra's own settings hold its digest, whatever the
recipe file says.

Differences from the plan and the specification, each said to the
reviewer:

- SQLite is the system's library (3.37 or newer), not a bundled copy: the
  project builds against system libraries.
- The query of a combine step may call a fixed list of scalar functions
  and no aggregate. The assistant's own checking query
  (`import_query`) may count and add up as well; it reads the working
  tables and nothing else.
- A combine query gives its lineage itself (`from_<id>` columns), and
  TOra verifies it against the rows.
- `split_column`, `fill_down` and `stack` are in the format and not built
  yet; they are refused by name.
- Only `import_save` is marked as writing: the other tools work on TOra's
  copy and on a list only the user approves from, so an agent need not
  ask its user before each look.
- The assistant sets up a load (`import_set_target`) and reads its check.
  It does not press Load: a load by the assistant, with TOra's question on
  Production connections, is left for stage 2 with the rehearsal report.
- The fix-it file, the results workbook, the corrected copy as a
  workbook, mapping by meaning beyond headings, and `table` sources are
  not built.

Open point: after an earlier step changes, a later applied step loses
its approval when any number it measures differs, the count of rows
among them. That is strict and can ask the user again for a step whose
own work did not change. An alternative is to compare what the step did
(rows changed, failed, samples) and not the size of its table.
