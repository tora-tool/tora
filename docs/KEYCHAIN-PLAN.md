# Saved passwords in the system's keychain: plan

Status: steps 1 to 6 of the order of work are built on the local branch
`keychain` (Linux). Left: Windows and macOS (7), README and notes (8).
Audit finding 14.

## Goal

TOra stops keeping saved passwords in its settings file. They go to the
keychain of the operating system, through QtKeychain:

| Platform | Store | Reached through |
|---|---|---|
| Linux | GNOME Keyring, KWallet, KeePassXC and any other Secret Service provider | libsecret (Secret Service over D-Bus); KWallet directly where no Secret Service answers |
| Windows | Credential Manager | the Windows credential API |
| macOS | the login keychain | the Security framework |

There is no fallback to the file, ever. Where no keychain is available TOra
does not save passwords and says why.

## What is there today

- A saved connection is a group `connections/history/<n>` of the settings
  (`TOra3.conf` on Linux and macOS, the registry on Windows). Its `password`
  key holds the password compressed and written as hex
  (`Utils::toObfuscate`): readable by anyone who can read the file. Since
  4.0.0-alpha.6 the file is its owner's alone on Linux and macOS.
- Read in `core/toconnectionmodel.cpp` (every password, when the connection
  dialog opens), written in `main/tonewconnection.cpp` (the whole history is
  removed and written again each time the dialog closes).
- "Remember passwords" in the connection dialog is the preference
  `SavePassword`, off by default.
- Passwords also arrive through the import of connections from other tools
  (`main/toconnectionimport`, `migratetool/`: SQL Developer, TOra 2 and 3).
- There is no export of connections, and no administrator's policy of any
  kind in TOra today: see "Policy" below.

## Design

### One class in front of the keychain

`core/topasswordstore.{h,cpp}`: the only code that touches QtKeychain.

- `available()`: whether a keychain answers, and if not, why (in words for
  the user).
- `read(key)`, `write(key, password)`, `remove(key)`: asynchronous, each
  answered by a signal with the outcome and the keychain's own error text.
  QtKeychain's jobs are asynchronous already; nothing blocks the window
  while the keychain asks the user to unlock it.
- A second implementation that keeps the passwords in memory, for `ctest`
  and for the parts of the smoke test that must not touch a real keychain.
- `QKeychain::Job::setInsecureFallback` is never called: that switch makes
  QtKeychain write plain text into the settings.

### What an entry is called

Service `TOra`. The key names the login, not the position in the history
(the positions change whenever the list is written):

    <provider>:<user>@<host>:<port>/<database>

for example `oracle-tns:HR@:0/FREEPDB1` or
`postgresql:hr@db.example.com:5432/hr`. The provider is named by an id of
its own (`oracle`, `oracle-tns`, `mysql`, `postgresql`, `odbc`), not by the
label the connection dialog shows for it, so that rewording a label orphans
no entry. Entries a build before that named after the labels are renamed
once, at the first start (`toSavedPasswords::rename`). Two saved connections that differ
only in schema, color or options are the same login and share the entry.
The key holds no secret, so it can be shown in messages and in the log.

### Reading

Passwords are no longer read when the connection dialog opens: on some
systems each read can ask the user, and a list of twenty would ask twenty
times. The password of a saved connection is read when the user chooses
that row, and the field shows "(saved)" until it arrives. If the user
connects before it has arrived, the connect waits for the read.

A read that fails (entry gone, keychain locked and the user declined) leaves
the field empty and says so beside it; the user types the password as for a
connection that was never saved.

### Writing

When a connection is made with "Remember passwords" ticked, the password is
written after the login succeeded, not before: a mistyped password is not
kept. The dialog's Save button, which keeps a connection without logging
in, saves the password typed as it is, as it always did. When a saved connection is deleted from the list, its entry is
removed. When "Remember passwords" is unticked, the entries of the saved
connections are removed, after a question that names how many.

A password that is changed because Oracle says it has expired replaces the
one in the entry of that connection, whether or not "Remember passwords" is
ticked; no entry is made where there was none.

The settings no longer get a `password` key from any code path.

### Migration

At the first start of a version with the keychain, before the first window:

1. Every `connections/history/<n>/password` is found.
2. If a keychain is available, each is read with the old code, written to
   the keychain, **read back and compared**, and only then removed from the
   settings. One that fails stays in the settings and is tried again at the
   next start.
3. When all are moved, the user is told once: how many were moved and where
   they are now.
   A value that does not read as a password at all (damaged beyond the
   repair) is removed: it would never log in and would wait for ever.
   Until a password is moved it is not used, and it stays in the settings
   through every rewrite of the list of saved connections; no other
   password is ever written there.
4. The old reading code (`toUnobfuscate`, with the repair of passwords that
   alpha.5 and earlier saved damaged) stays for this and for the import from
   TOra 2 and 3. `toObfuscate` is no longer called by anything but the test
   of the repair.

If no keychain is available at that start: see the open question below.

Going back to an older version after the migration finds no saved
passwords: they have to be typed once. The release notes say so.

### No keychain

`available()` is false on a Linux machine without a session bus or without
any Secret Service provider and without KWallet (a server reached by ssh, a
container), and can be false on Windows in a logon without a credential
store (see "Tests").

- "Remember passwords" is shown unticked and disabled, with the reason
  under it, for example: "Passwords cannot be saved here: no keychain is
  running in this session (GNOME Keyring, KWallet or another Secret Service
  provider)."
- Connecting works as ever; nothing is saved.

### Policy

Asked for: a policy by which an administrator switches password saving off
for everyone on a machine, "next to the AI and update-check policies".
**TOra has neither of those today.** The assistant has per-user preferences
only, and the update check is switched off in the code
(`toUpdater::Enabled = false`); nothing reads a machine-wide setting. So
this plan brings the mechanism, and the first policy with it:

`core/topolicy.{h,cpp}`: read-only values an administrator sets and a user
cannot change, read from the place each system has for that:

| Platform | Where |
|---|---|
| Windows | `HKLM\Software\Policies\TOra` (the registry branch group policies write to; only administrators can write there) |
| Linux | `/etc/tora/policy.conf` (ini), writable by root |
| macOS | `/Library/Managed Preferences/io.github.tora-tool.tora.plist` (written by device management), else `/Library/Preferences/io.github.tora-tool.tora.plist` |

First key: `DisablePasswordSaving` (true/false). With it true:

- "Remember passwords" is unticked and disabled: "Saving passwords is
  switched off by your administrator."
- nothing is read from or written to the keychain;
- export leaves passwords out and import ignores them;
- passwords still in the settings from an older version are removed
  without being moved (question below).

The same class is where `DisableAssistant` and `DisableUpdateCheck` belong.
Whether to add those two now is a question below. The help gets a page
"For administrators" with the keys.

### Export and import of connections

As built: both are in the connection dialog, where the saved connections
are: "Export Connections..." beside "Import Connections...", and the
existing import from other tools has "TOra connections file" as one more
source. The File menu has "Import Connections..." and "Export
Connections..." too; they open the same windows.

- Format: one JSON file, `"format": "tora-connections", "version": 1`, a
  list of connections with provider, host, port, database, user, schema,
  color and options.
- **Without a primary password the file holds no passwords at all.** The
  export dialog says so.
- With a primary password the passwords are included, encrypted:
  key from the primary password by PBKDF2-HMAC-SHA-256 (600,000 rounds, a
  random 16-byte salt for each file), then AES-256-GCM with a random nonce,
  both through OpenSSL. The rest of the file stays readable, and is covered
  by the authentication tag, so a changed host is noticed. A second key
  from the same derivation signs a fixed text (`check`): that tells a wrong
  primary password from a changed file. A file that asks for fewer than
  100,000 rounds is refused.
- A connection that is saved already is left as it is and takes the
  password the file has for it. The file with passwords is written
  readable by its owner alone.
- OpenSSL is on every platform already: a system library on Linux, in the
  Windows packages with libpq and Connector/C, from Homebrew on the Mac.
  TOra would link `libcrypto` itself for the first time.
- Export reads each password from the keychain (the user may be asked by
  the system); import writes them there. A wrong primary password is told
  apart from a damaged file by the tag. The primary password is asked twice
  on export, is never stored, and a file written without one cannot be
  given one later.
- With the policy on, or without a keychain, export leaves the passwords
  out and import takes the connections without them, and says so.

## Build and packages

- `find_package(Qt6Keychain REQUIRED)`: required, since there is no other
  store. Minimum 0.14 (Ubuntu 24.04 has 0.14.2; Fedora 45 has 0.17; both
  have `isAvailable()`).
- Fedora: `qtkeychain-qt6-devel`. Ubuntu: `qtkeychain-qt6-dev`; the package
  then depends on `libqt6keychain1` by itself.
- macOS: Homebrew `qtkeychain`; `macdeployqt` takes the library into the
  app.
- Windows: built from QtKeychain's source against the installed Qt in
  `utils/windows`, as the MySQL driver is: vcpkg's port would bring a
  second Qt. Its license (BSD 3-clause) goes into `licenses` and
  `LICENSING-NOTES.md`.
- README: the build lines of each platform.

## Tests

- `ctest`: the key naming, the migration (moved, read back, removed; a
  failing write leaves the file as it was; twice is harmless), export and
  import with and without a primary password, a wrong primary password, a
  changed file, the policy: all against the in-memory store.
- Smoke test, on each platform, against the real keychain, with the service
  name `TOra smoke test` so that no entry of the user is touched, and every
  entry removed at the end:
  1. write, read, remove;
  2. a profile as alpha.6 left it (settings with two saved connections, one
     of them a password alpha.5 saved damaged) is migrated: both in the
     keychain, none in the file, a second start changes nothing;
  3. with no keychain (the store told to be unavailable, and on Linux truly
     so, without a session bus): nothing saved, the reason shown, the file
     without passwords;
  4. the policy on: the box disabled, nothing written;
  5. export with a primary password and import into an empty profile: the
     same connections and passwords.
- Where the real keychain needs a desktop:
  - Linux: the test runs inside `dbus-run-session` with its own
    `gnome-keyring-daemon`, unlocked with a throwaway password, also in
    the Ubuntu and Fedora containers of the release rule. The user's own
    keyring is not opened.
  - Windows: Credential Manager refuses a session logged on over the
    network, which is what ssh gives. The test runs as a task in the
    logged-on user's session, as the per-user installer test does.
  - macOS: the login keychain is locked in an ssh session. The test either
    runs from the desktop, or against a keychain of its own made for it and
    removed after; which, is a question below.
- Release rule: the smoke test from the installed packages includes the
  steps above.

## macOS: one thing to know

The keychain lets the program that wrote an entry read it without asking,
and knows the program by its signature. TOra's Mac app is signed ad hoc, so
each new build is a different program to the keychain: after every update
macOS asks "TOra wants to use your confidential information" once for each
saved password, with "Always Allow". A Developer ID signature ends that.
Until then the release notes say it.

## Order of work

1. `toPasswordStore` with both implementations, the build on Linux, `ctest`.
2. Connection dialog: read on choosing a row, write after a login, remove;
   no `password` key written any more.
3. Migration, with its smoke-test step.
4. No keychain: the dialog's wording, the smoke-test step.
5. `toPolicy` and `DisablePasswordSaving`; the help page.
6. Export and import with the primary password.
7. Windows and macOS: build, packages, licenses, the smoke test there.
8. README, release notes, `LICENSING-NOTES.md`.

Estimate: about 2,200 lines with tests, two weeks.

## Open questions

1. **Old passwords when no keychain is available at the first start.**
   Proposed: they are left in the file, unused, and moved at the first start
   that finds a keychain; the connection dialog says "N passwords saved by
   an earlier version wait to be moved to a keychain" with a button "Remove
   them now". The other reading of "never fall back to the file" is to
   delete them at once; then a user who starts TOra once over ssh loses them.
2. **Old passwords with the policy on.** Proposed: removed from the file at
   the first start, not moved, and the user told once.
3. **`DisableAssistant` and `DisableUpdateCheck`.** They do not exist yet.
   Proposed: `DisableAssistant` now (it hides the panel and refuses the MCP
   server; small), `DisableUpdateCheck` with the update check itself, which
   is not built.
4. **macOS smoke test over ssh.** A keychain of the test's own, made the
   default for the length of the test, changes a setting of the user's
   account for a moment. Proposed instead: that step runs from the desktop,
   started by hand, as part of the release rule.
5. **"Remember passwords" default.** Off today. With the keychain it could
   be on. Proposed: stays off, as it is.
