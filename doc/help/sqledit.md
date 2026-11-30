# SQL Dictionary Editor

TOra reads the database's dictionary with queries it keeps by name, one
version for each kind of database and, where they differ, for each version
of it. The **SQL Dictionary Editor** shows those queries and lets you
change them: to adapt TOra to a database it does not know, or to work
around a query that fails on yours. Most users never need it.

Open it with **Utilities > SQL Dictionary Editor** or **Edit > Edit SQL**.
Only one can be open at a time.

## Using it {#using}
<!-- index: SQL dictionary; TOra's queries -->

The tree on the left lists the queries by name (**Text Name**). Choose one
to see its **Name**, the **Database** it is for (the provider and version),
its **Description**, and its text in the editor below, where you can try
it as in a SQL Editor.

| Button | Does |
|---|---|
| **Load SQL dictionary file** | Reads queries from a file. |
| **Save modified SQL to dictionary file** | Writes your changed queries to a file. |
| **Save this entry in the dictionary** | Keeps your change of the query shown. |
| **Delete this version from the SQL dictionary** | Removes your version of it. |
| **Start new SQL definition** | Begins a new query. |

When you close it, TOra saves your changes in its own file of changed
queries, which it reads every time it starts.
