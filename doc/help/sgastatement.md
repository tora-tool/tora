# SGA Statement

The SGA Statement pane shows one statement that the database has run, as
Oracle holds it in its shared pool. It appears in [SGA Trace](trace.html),
[Sessions](session.html), [Temporary Objects](temporary.html) and others.

<!-- index: SGA Statement; actual plan; plan from cursor; bind values -->

| Tab | Shows |
|---|---|
| **SQL** | The statement's text. |
| **Execution plan** | The plan Oracle actually used, read from the cursor (`V$SQL_PLAN`), for the cursor's child number. |
| **Execution plan Text** | The same plan as text. |
| **Information** | Its figures from `V$SQLAREA`: executions, reads, gets, time. |
| **Plan History** | Its plans over time, from AWR (only with the Diagnostics Pack setting). |
| **Tables** | The tables it uses. |
| **Binds** | The values of its bind variables, as captured by Oracle. |

Unlike [Explain plan](explainplan.html), the plan here is the one Oracle
really used.
