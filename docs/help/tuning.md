# Server Tuning

**Database > Monitor > Server Tuning** shows how the database is doing:
its load, what it waits for, its I/O and its key ratios. It works with
Oracle and needs to read `V$` views.

## The tabs {#tabs}
<!-- index: server tuning; wait events; blocking locks; hit ratios -->

| Tab | Shows |
|---|---|
| **Overview** | The main figures at a glance, with charts. |
| **Charts** | Physical and logical I/O, waits, clients, cache misses, executions and redo over time. See [Using charts](charts.html). |
| **Wait events** | What the database waits for, and how long. |
| **File I/O** | Reads and writes per data file. |
| **Indicators** | Key ratios, and contention of shared servers, rollback and redo. |
| **Statistics** | The system statistics. |
| **Parameters** | The parameters; they can be changed, as in [Current Session](current.html#parameters). |
| **Blocking locks** | Who blocks whom. |
| **Library Cache**, **Control Files**, **Options**, **Licenses** | What their names say. |

Only the tab in front is read, when you switch to it, and again with
**Refresh** (F5) or the **Refresh** list.

The **Overview**, **Charts**, **Wait events** and **File I/O** tabs gather
their figures in the background, and are off at first: turn them on with
**Enable and disable tuning tabs** on the toolbar.

## Preferences {#preferences}

**Preferences > Server Tuning**, **Enabled background views**, lists the
tabs that gather figures in the background.

## Known problems in this alpha {#knownproblems}

- The Server Tuning preferences are not saved; turn the tabs on from the
  toolbar instead.
- **File I/O** is not read again after it opens.
