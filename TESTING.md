# Testing TOra on Windows

Thank you for trying this. TOra 4 is an **alpha**: please use it against a
test or development database, not production.

You need Windows 11 (64 bit), an Oracle, MySQL, MariaDB or PostgreSQL
database to connect to, and about ten minutes for the set-up.

## 1. Get TOra

From the project's **Releases** page on GitHub, open the newest
pre-release and download one of:

- `TOra-…-windows-x64-user.msi`: installs for your account only, no
  administrator rights needed;
- `TOra-…-windows-x64.msi`: installs for all users of the PC (asks for
  administrator rights);
- `TOra-…-windows-x64.zip`: nothing to install. Unpack it anywhere; the
  program is `tora\bin\tora.exe`.

An installer installs over an earlier 4.0 alpha and keeps your settings
and saved connections.

The installers are not signed yet, so Windows may stop them with "Windows
protected your PC". Click **More info**, then **Run anyway**.

MySQL, MariaDB and PostgreSQL work at once: their drivers come with TOra.

## 2. Install the Oracle Instant Client

TOra talks to an Oracle database through Oracle's client library, which
does not come with TOra. If this PC already has an Oracle client of 19c
or later (64 bit), skip this step.

1. From Oracle's download page for the **Instant Client for Microsoft
   Windows (x64)**, download the **Basic Package** (the "Basic Light" one
   works too). Use the current version.
2. Unpack it, for example to `C:\oracle`. The folder that comes out
   (`C:\oracle\instantclient_23_…`) must contain `oci.dll`.
3. The Instant Client needs the **Microsoft Visual C++ Redistributable**
   (x64). Most PCs have it. If TOra or the client complains about a missing
   `VCRUNTIME140.dll` or `MSVCP140.dll`, install it from Microsoft's page
   "Latest supported Visual C++ Redistributable downloads".

## 3. Point TOra at it

TOra finds an Instant Client unpacked under `C:\oracle` or `C:\` by
itself, and a full client installed by Oracle's installer. Elsewhere, tell
it where the client is, in either of two ways:

- in TOra, **Edit > Preferences > Global Settings**, **ORACLE_HOME**: the
  folder that contains `oci.dll`, then start TOra again; or
- the `ORACLE_HOME` environment variable, set to that folder.

If you connect with names from a `tnsnames.ora` file, set its folder in
the same place, **TNS_ADMIN**. Without that file you can connect by
typing host, port and service name in TOra's connection dialog.

**How to tell it worked:** the connection dialog offers "Oracle" as a
provider, and **View > Logging** names the client that was loaded. If
"Oracle" is missing, TOra did not find `oci.dll`: check the folder, and
that the client is the 64 bit one.

## 4. What to try

Whatever you normally do in a database tool. Things that are new and have
had little use so far:

- running statements and scripts in the SQL Editor: F9 runs the statement
  at the cursor, which ends at `;` or at a line holding only `/` (blank
  lines inside a statement are part of it), and F5 runs the whole text;
- the PL/SQL debugger: **Debug** (F11) in the SQL Editor on a block that
  calls your procedure, in the PL/SQL Editor, or on a routine in the
  Schema Browser;
- export (Excel, CSV and others) and Import Table Data from CSV or Excel;
- code completion: type an alias and a dot, a package name and a dot, or
  press Ctrl+Period;
- laying out SQL with Ctrl+Alt+\ (styles under Edit, Preferences, Editor,
  Layout);
- the Schema Browser, and the DBA screens if you have the privileges.

## 5. Report a problem

Open an issue on the repository's **Issues** page, one per problem, with:

- **What you did**, step by step, and the statement if one was involved
  (shortened to what is needed to show the problem).
- **What happened** and **what you expected**. A screenshot helps.
- **Versions:** TOra's, from **Help > About**; Windows; the Oracle client;
  the database.
- For a crash: what you were doing just before, and whether it happens
  again when you repeat it.

Please **never** put passwords, connect strings with passwords, or real
customer data into an issue. Blur or cut them out of screenshots.

Small things are welcome too: a wrong label, something that looks off, a
key that does not do what you expected.
