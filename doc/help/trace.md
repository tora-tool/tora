# SGA Trace

**Database > Monitor > SGA Trace** lists the statements in the database's
shared pool (`V$SQLAREA`), to find the ones that cost the most. It works
with Oracle only.

## Using it {#using}
<!-- index: SGA; shared pool; top SQL; V$SQLAREA -->

- **Schema** shows the statements parsed by one schema (yours at first) or
  **Any**.
- **Type**: **SGA** for the statements in the shared pool, or **Long
  operations** for those running long.
- **Selection**: **All**, **Unfinished**, statements run or parsed only
  once, or the top statements by executions, sorts, disk reads, buffer
  gets or rows, in total or per execution or row.
- Type an SQL ID in the box and press Enter to find one statement.

**Fetch statements in SGA** (F5) reads the list again; the **Refresh** list
repeats it. Each row shows the statement's text, when it was first loaded,
who parsed it, and its parses, executions, sorts, disk reads, buffer gets
and rows. Choose a statement to see it in the
[SGA Statement](sgastatement.html) pane below.

**Auto update**, under Preferences > SGA Trace, reads the list again when
you choose another schema.
