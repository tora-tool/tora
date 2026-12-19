# Explain plan

The execution plan shows how Oracle means to run a statement: which tables
and indexes it reads, in which order, how it joins them, and what it
expects each step to cost.

In the SQL Editor, put the cursor in a statement and press **Ctrl+E**
(**F6** with TOra's keys), or use **Explain plan of current statement** on
the toolbar. The plan shows in the **Execution plan** tab. Opening that tab
also explains the last statement you ran.

## Focus in the Flow theme

Choose **Focus** on the SQL Editor toolbar to see the last completed plan
beside your SQL. Opening and closing Focus leaves the query alone. If you
have edited the SQL or changed statements, use **Explain** to get a new plan.

Choose an operation in the list or select its row in the plan tree. The
amber point marks the selected step. Up to two inputs appear on the left,
and the parent step appears on the right when present. The tree shows all
inputs and full details. Small panes show a text summary.

The row counts and costs are estimates. Cost is in the database optimizer's
own units. The ribbons show connections between steps. Their width and color
do not measure time or traffic.

## Reading the plan {#reading}
<!-- index: execution plan; cost; plan columns -->

The plan is a tree, fully expanded: each step's children are the steps
that feed it, and the innermost steps run first.

| Column | Shows |
|---|---|
| **Operation**, **Options** | What the step does, e.g. TABLE ACCESS with BY INDEX ROWID. |
| **Object name** | The table or index it uses. |
| **Mode** | The optimizer mode. |
| **Cost**, **%CPU** | The optimizer's estimate of the step's cost, and its CPU share. |
| **Rows**, **Bytes** | How many rows and bytes Oracle expects the step to return. |
| **Time** | The estimated time, as h:mm:ss. |
| **Access pred.**, **Filter pred.** | The conditions used to find rows, and to filter them. |
| **TEMP Space** | Temporary space the step expects to use. |
| **Startpartition**, **Endpartition** | The partitions read, for partitioned tables. |

These are estimates: Oracle has not run the statement. To see the plan
Oracle actually used for a statement it ran, open it in the
[SGA Statement](sgastatement.html) view.

## The plan table {#plantable}
<!-- index: PLAN_TABLE; plan table -->

TOra writes the plan into a plan table, `PLAN_TABLE`, which every Oracle
database provides to all users, and removes its rows afterwards. In **Preferences**, on the page of the
Oracle provider (such as **Oracle (Instant Client)**):

- **Explain plan table** names another table to use.
- **Keep plans** leaves the plans in the table.
- **shared PLAN_TABLE**: the table is shared by all users (the usual
  case); when it is not set and the table is missing, TOra offers to create
  it in your schema.

The plan is explained in a session of its own, which does not follow the
SQL Editor's current schema: qualify table names with their schema when
you explain a statement on another schema's tables.
