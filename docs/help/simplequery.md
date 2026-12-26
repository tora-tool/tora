# AWR Report and ER Schema

Two tools that each show one report about the database.

## AWR Report {#awr}
<!-- index: AWR; Automatic Workload Repository; Diagnostics Pack -->

**Database > Monitor > AWR Report** produces Oracle's Automatic Workload
Repository report for a period: the database's load, top statements and
waits between two snapshots.

AWR is part of Oracle's **Diagnostics Pack**, which is licensed separately.
TOra offers the tool only when **Licensed for Oracle Diagnostics Pack** is
checked under **Preferences > Global Settings** (it takes effect at the
next start).

1. Choose the instance (**Inst**).
2. Choose the start date and first snapshot, and the end date and last
   snapshot.
3. Press **Generate report**. The report opens in a tab of its own; each
   report you generate adds a tab.

## ER Schema {#er}
<!-- index: ER diagram; entity relationship; foreign keys diagram -->

**Database > Report > ER Schema** draws the tables of the connection's
schema as a diagram, with an arrow for each foreign key. Press **Draw the
schema** to draw it. It is drawn with Graphviz,
which comes with TOra on Windows and macOS and is a package of the
distribution on Linux. To use another one, set its folder under
**Preferences > Global Settings**, **GraphViz Path**.

The diagram covers the schema you logged in to; choosing another schema is
not possible yet.
