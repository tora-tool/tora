# Rollback Segments

The Rollback Segments tool, under **Database > Administer**, managed
rollback segments: the storage for undo in databases that do not use
automatic undo management. Current databases manage undo themselves, and
the tool cannot be opened in this version of TOra; its menu entry is
grayed out.

<!-- index: rollback segments; undo -->

To look at undo, query `V$UNDOSTAT` and `DBA_UNDO_EXTENTS` in a SQL
Editor.

## Options {#options}

The Rollback Segments page in Preferences has the tool's settings: **Enable
snapshot too old detection**, **Disregard start extent**, **Exclude first
appearance**, **Must read buffers** and **Restart reexecuted statements**.
They have no effect while the tool cannot be opened.
