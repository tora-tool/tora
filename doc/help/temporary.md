# Temporary Objects

**Database > Diagnose > Temporary Objects** shows who is using temporary
space, and for what: sorts, hash joins, temporary tables
(`V$TEMPSEG_USAGE`). It works with Oracle only.

<!-- index: temporary space; TEMP tablespace; sorts -->

Each row is a temporary segment: the session and user, the tablespace,
the kind of segment, the statement and the size (in the unit set under
Preferences, Global Settings, **Size Unit**). Choose one to see its
statement in the [SGA Statement](sgastatement.html) pane below. **Refresh
list** reads the list again.
