# Statistics Manager

**Database > Optimize > Statistics Manager** gathers the statistics the
optimizer uses to choose plans. It works with Oracle, MySQL, MariaDB and
PostgreSQL.

## Analyzing {#analyze}
<!-- index: statistics; analyze; optimizer statistics -->

On the **Analyze** tab:

1. Choose which objects to list: a schema or **All**; with Oracle and
   PostgreSQL, **Tables** or **Indexes**; with Oracle also **All**, **Not
   analyzed** or **Analyzed**.
2. Choose the **Operation**. For Oracle: **Compute statistics**, **Estimate
   statistics** (with a **Sample** percentage), **Delete statistics** or
   **Validate references**, for **All**, the **Table**, its **Indexed
   columns** or **Local indexes**. For PostgreSQL: **Analyze**, **Vacuum**,
   **Vacuum and analyze**, **Vacuum full (rewrites the table, locking
   it)** or **Reindex (indexes)**. For MySQL and MariaDB: **Analyze
   table** or **Optimize table**.
3. Select the objects and press **Start analyzing**. **Parallel** sets how
   many run at once; **Stop current run** stops.

**Display SQL** shows the statements before you run them. Analyzing starts
at once, without asking.

With PostgreSQL the list has a **May maintain** column: the server skips,
with only a warning, a table that you neither own nor may maintain, so
such tables are left out of the run and named.

For Oracle, the Statistics Manager uses the `ANALYZE` statement. Oracle
recommends `DBMS_STATS` for optimizer statistics; run it in a SQL Editor,
for example `exec dbms_stats.gather_schema_stats('HR')`.

## Other tabs {#others}

With Oracle there are two more tabs: **Explain plans**, the plans kept in
the plan table, and **Worksheet statistics**, the statistics saved from
the SQL Editor.
