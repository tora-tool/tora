# Invalid Objects

**Database > Diagnose > Invalid Objects** lists every object you can see
whose status is not VALID: code that no longer compiles, views whose
tables changed, unusable indexes.

## Using it {#using}
<!-- index: invalid objects; recompile -->

The list shows each object's owner, name, type and status. Choose one to
see its source on the right, with the lines in error marked and the first
error in view.

**Recompile all invalid** compiles every object of the list in turn, with
a progress window you can cancel: `ALTER … COMPILE` for code (`COMPILE
BODY` for package and type bodies), `ALTER INDEX … REBUILD` for indexes.
Objects that still fail stay in the list with their errors. **Refresh
list** (F5) reads the list again.

Recompiling changes the database and does not ask first.
