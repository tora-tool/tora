# Assisted import: the assistant works the files

Status: a plan for discussion. No code exists for it. Written 2026-12-10.

## The idea in one paragraph

Loading spreadsheets into a database is hard because real files are never
clean, and every existing tool answers that by demanding a clean file. TOra
has an assistant (the user's own agent, such as Claude Code, talking to
TOra through tools). The plan is to give that assistant the tools to work
an import the way a capable colleague would: look at a folder of files,
work out what they hold and how they relate, write corrected and combined
versions, load them across related tables, and check its own work, while
the user watches, steers in plain language and keeps the commit.

The user's part becomes: save the files, say what they want, approve.

## What exists today

Read this section first if you do not know TOra.

- **TOra** is a database client (Qt 6, C++20) for Oracle, MySQL, MariaDB
  and PostgreSQL.
- **The assistant.** TOra runs an MCP server; the user's agent connects to
  it and gets tools (`src/assistant/toassistanttools.cpp`). Tools read the
  schema from a local index, run read-only queries (`run_query`), write to
  the editor, compile code, run statements in the user's session, and
  operate TOra's interface. Standing rules of that design:
  - The agent never commits and never rolls back. The user does.
  - Each connection has a type: Development, Test or Production.
    Production shows the user every change before it runs.
  - The agent's own file tools work in one project folder.
  - Tools return JSON; a tool that cannot do its work returns
    `{"error": ...}`.
- **Import Table Data** (built 2026-12-10, see `docs/IMPORT-PLAN.md`): one
  window that loads a CSV file, an `.xlsx` workbook or the clipboard into
  one table. Its parts:
  - readers that stream CSV and `.xlsx` without holding the file
    (`src/core/tocsvreader`, `toxlsxreader`);
  - a checker that converts and tests every value against the table's
    columns as the dictionary defines them (`src/core/toimportcheck`);
  - statement building for Insert, Update, Merge and Delete, with bind
    variables (`src/core/toimportsql`);
  - an engine on a worker thread with its own session: check, load,
    cancel, reject file, commit choices, and a load that is left
    uncommitted for the user to commit or roll back
    (`src/tools/toimportengine`);
  - the window (`src/tools/toimportdata`).

  That window is a good gatekeeper: it finds what is wrong before anything
  is sent. It does not help fix it, it loads one file into one table, and
  the user does the mapping.

## Principle: the model proposes, the engine does

The model never changes data itself. It reads profiles and samples, and
writes instructions: a recipe for reshaping a file, a mapping, an order of
loads, a query. TOra's deterministic code carries those out over the whole
file, and the checker proves the result before a row is sent.

This is what makes it safe to be ambitious:

- **Scale.** A model cannot read a million rows. It does not need to: it
  reads a profile and writes a recipe; TOra runs the recipe.
- **Repeatability.** The recipe is saved. Next month's file goes through
  it without the model reading anything again.
- **Visibility.** Every step is something the user can see and undo:
  a file written beside the original, a mapping in the window, rows in an
  uncommitted session.

## What the user would see

1. They put files in the project folder (or open one in the import window)
   and tell the assistant what they want: "load these into the order
   tables", "combine the regional files and fix the dates".
2. The assistant reports what it found: which sheet holds what, which rows
   are titles and totals, how the sheets relate, what is wrong and what it
   proposes, grouped ("412 dates written DD.MM.YYYY", "N/A used for empty
   in 3 columns", "5 customer names have no match").
3. The user answers in words. The assistant writes corrected files beside
   the originals and says what changed, with row counts in and out.
4. The assistant loads in rehearsal: parents before children, nothing
   committed. It then checks the result (counts, totals against the
   sheet's own total line, duplicates against existing rows) and reports.
5. The user presses Commit or Rollback in TOra.

## Capabilities

### 1. Look at files

A profile of each sheet or text file, computed by TOra over the whole
file:

- where the block of data is: heading row, first and last data row, rows
  that look like titles, notes, subtotals and totals;
- for each column: how many values, how many empty, how many distinct;
  the mix of kinds (dates, numbers, text) and the formats seen with their
  counts; lengths; the most common values; values that do not fit the
  column's majority; leading zeros; spaces at the ends; whether it is
  unique (a candidate key).

### 2. Find relationships

- **Between sheets and files:** for each pair of columns, how much of one
  is contained in the other, and which side is unique. That gives parent
  and child, and "the same table split over several files".
- **Between a file and the database:** how many of a column's values exist
  in a given table column ("98% of column C are CUSTOMERS.ID"), and the
  reverse lookup the user really needs: the sheet says "Acme Corp", the
  table wants `CUSTOMER_ID` 4471.

The result is a model of the files, which TOra could draw with the
diagram widget it already has for schemas.

### 3. Reshape

A recipe: an ordered list of fixed operations that TOra runs over a whole
file to write a new one. The original is never changed.

Operations of the first version: keep, drop and rename columns; skip rows
by a condition; trim and change case; replace values by a map or a
pattern; read dates in a list of formats and write them in one; read
numbers with their signs and separators; split a column; join columns;
fill down (merged cells); add a constant; look up values in another file
(names to keys); stack several files; drop duplicates.

Each run reports rows in and out and, for each step, how many rows it
changed and samples of what it could not handle.

Fuzzy repairs ("Jon Smith", "Smith, John" and "J. Smith" are one
customer) are where the model earns its place: it reads the distinct
values, decides, and writes the decision as a replace map. The judgment is
the model's; the execution is a plain, visible lookup table.

### 4. Rehearse and check

- The assistant drives the import window: file, table, mapping, mode,
  check. It reads the check's result as the user sees it.
- It loads with "don't commit". The rows wait in the window's session.
- It may run queries in that same session to inspect what it loaded.
- Several loads in order, keys carried from parent to child.
- Commit and Rollback stay with the user, as everywhere in TOra.

### 5. Remember

A recipe and mapping saved with the reasoning behind them, keyed to the
shape of the file. The next file of that shape is offered the same
treatment, and the assistant reports what differs: a new column, a date
format not seen before.

### 6. The other direction

"Give me a spreadsheet my finance team can fill in for this table": a
template with headings, lists from the lookup tables and validation, so
that the file comes back nearly clean.

## An alternative to reshaping files: staging tables

Instead of writing corrected files, load each raw sheet as it is into a
scratch table (every column as text), and let the assistant do the cleanup
and the joins in SQL, then insert into the real tables from there.

For: SQL is where the model is strongest; the database does the work, so a
million rows cost the model nothing; "sheets as a data model" becomes real
tables the user can query; lookups against existing data are plain joins.

Against: it needs the right to create tables; the scratch tables have to
be named, found again and dropped; a production database may not be the
place for raw staging data.

The two can live together: recipes for cleanup that is about the file's
form, staging for work that is about relationships. Which comes first is
an open question below.

## Safety rules

1. The originals are never written to. Output goes to new files.
2. File access: the project folder, plus a file the user has opened in the
   import window themselves. Nothing else on disk.
3. What the model sees of the data depends on the connection type:
   samples and common values on Development and Test; on Production only
   shapes and counts ("A9-999: 412 rows") unless the user allows rows.
4. The agent never commits. Loads from the assistant are always left
   uncommitted.
5. On Production every load is shown to the user first, as every other
   change is.
6. Emptying a table (DELETE all, TRUNCATE) is never done for the
   assistant without TOra's own question to the user, on any connection.
7. Everything the assistant did is in the activity log TOra already keeps.

## Open questions

1. Recipes first, staging tables first, or both from the start?
2. Fixed operations only, or may the assistant also write a script
   (Python, SQL) where the operations run out? Scripts need the shell,
   which is off by default.
3. Does the model of the files get a view of its own in TOra (a diagram of
   sheets and links), or is the conversation enough for the first version?
4. Production: is "shapes and counts only" the right default, and how does
   the user lift it for one import?
5. Where do saved recipes live: beside the files, or in TOra's settings?
6. Creating missing parent rows ("2 customers are unknown: create them?"):
   in scope for the first version or not?

## A first slice

Small enough to build and judge, and already something no other tool does.

Two related sheets, customers and orders, with the usual mess. The
assistant profiles both, finds the link, proposes repairs, writes
corrected versions, and loads them into two tables with the customer keys
carried into the orders, in rehearsal. The user watches each step in the
import window and commits.

It needs:

| Piece | What |
|---|---|
| Profile | The file profile above, as pure code with tests |
| Links | Containment between columns of files; match rate of a file column against a table column |
| Recipe | The operations above over a whole file, as pure code with tests |
| Tools | For the assistant: profile a file, find links, run a recipe, open and set up the import window, read its check, load in rehearsal, query the rehearsal session |
| Guidance | The briefing that tells the agent how to work an import with these tools |
| Tests | Unit tests for profile and recipe; smoke steps that call the tools against all four databases |

Not in the first slice: staging tables, the diagram of files, saved
recipes, templates, creating parent rows.
