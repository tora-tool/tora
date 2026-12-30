# Schema extraction, compare and search

**Database > Compare > DB Extraction/Compare/Search** writes the DDL of a
schema's objects as a script, or compares two schemas or databases.

## Choosing what to extract or compare {#choosing}
<!-- index: extract DDL; schema script; compare schemas -->

The **Configuration** tab has two panels, **Source** and **Destination**,
each with a **Connection**, a **Schema** (or **All**) and a tree of the
objects to **Include**: tables, materialized views, views, types,
sequences, packages, functions, procedures, triggers, synonyms, database
links, and, with DBA rights, tablespaces, roles and users.

Choose the mode under **Options**:

- **Extract** writes a script that creates the chosen objects of the
  source.
- **Compare** compares source and destination and lists, on the
  **Difference** tab, what is only in one of them.

Then press **Perform defined extraction**.

## Options {#options}
<!-- index: DBMS_METADATA; extraction options -->

| Option | Adds to the script |
|---|---|
| **Include DDL**, **Include comments** | The objects themselves, and their comments. |
| **Include code specification** | The specification of packages and types. |
| **Include storage**, **parallel**, **partition specification** | The physical settings of tables and indexes. |
| **Include indexes**, **grants**, **constraints** | What belongs to the tables. |
| **Generate prompts**, **Generate header** | `PROMPT` lines and a header (Extract only). |
| **Include content of tables** | `INSERT` statements for the rows, committed every **Commit distance** rows (0: once per table; Extract only). The values are written as the **SQL** format of Copy As and Export writes them, a LOB with its content, and a column that is `INVISIBLE` is included. A BLOB of more than 2,000 bytes cannot be written as a value: it is `NULL` with a comment, and a line after the table's rows says how many there were. |
| **Generated schema** | Writes the objects with the same schema, none, or another name. |

Whether TOra uses Oracle's `DBMS_METADATA` to write the DDL is set in
Preferences, on the Oracle provider's page (**Use DBMS_METADATA**).

## Output {#output}

Under **Output**: show the script on the **Result** tab, write it to one
**Output file**, or to an **Output dir** with a file per object and a
`script.sql` that runs them all with `@` lines.

## Known problems in this alpha {#knownproblems}

- **Search** and **Report** cannot be chosen yet.
- **Compare** lists the differences but writes no script to make one schema
  like the other. Objects only the source has are listed under **Dropped**.
- **Execute** with no object selected does nothing and says nothing.
