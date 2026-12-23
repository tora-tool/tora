# Backup Manager

**Database > Administer > Backup Manager** shows the state of the
database's backups and logs. It only reads; it does not take backups. It
works with Oracle only and needs DBA rights.

<!-- index: backup; archived logs; log switches; corrupted blocks -->

| Tab | Shows |
|---|---|
| **Redo Switches** | Log switches per day and hour: how busy the database's redo is. |
| **Archived Logs** | The archived redo logs. |
| **Last Backup** | The latest backup of each data file, and whether the database looks backed up hot or cold. |
| **Backup Progress** | Backups running now, and how far they are. |
| **Corrupted Blocks** | Corrupt blocks found by backups; the tab's title says how many. |

**Refresh** (F5) reads them again.
