# Testing TOra on Windows

Thank you for trying this. TOra 4 is an **alpha**: please use it against a
test or development database, not production.

You need Windows 10 or 11 (64 bit), an Oracle database to connect to, and
about ten minutes for the set-up.

## 1. Get TOra

1. Sign in to GitHub with the account that was given access to the
   repository.
2. Open the repository's **Actions** page and click the newest run of
   **Build** that has a green check mark.
3. At the bottom of that page, under **Artifacts**, download
   **tora-windows-x64**. Builds are kept for 14 days.
4. Unpack the zip file anywhere, for example to `C:\tora`. There is nothing
   to install. The program is `tora\bin\tora.exe`.

## 2. Install the Oracle Instant Client

TOra talks to the database through Oracle's client library, which is not in
the zip file. If this PC already has an Oracle client (64 bit) on its `PATH`,
skip this step.

1. From Oracle's download page for the **Instant Client for Microsoft
   Windows (x64)**, download the **Basic Package** (the "Basic Light" one
   works too). Use the current version.
2. Unpack it, for example to `C:\oracle\instantclient`. The folder must
   contain `oci.dll`.
3. The Instant Client needs the **Microsoft Visual C++ Redistributable**
   (x64). Most PCs have it. If TOra or the client complains about a missing
   `VCRUNTIME140.dll` or `MSVCP140.dll`, install it from Microsoft's page
   "Latest supported Visual C++ Redistributable downloads".

## 3. Point TOra at it

TOra finds the client through the `PATH`. Either

- add the Instant Client folder to your `PATH` (Windows Settings, search for
  "environment variables", edit `Path` for your account, add the folder,
  then sign out and in), or
- start TOra from a command prompt that sets it for that one start:

      set PATH=C:\oracle\instantclient;%PATH%
      C:\tora\tora\bin\tora.exe

If you connect with names from a `tnsnames.ora` file, tell the client where
it is:

      set TNS_ADMIN=C:\path\to\the\folder\with\tnsnames.ora

Without that file you can connect by typing host, port and service name in
TOra's connection dialog.

**How to tell it worked:** the connection dialog offers "Oracle" as a
provider. If it does not, TOra did not find `oci.dll`: check the `PATH`, and
that the client is the 64 bit one.

## 4. What to try

Whatever you normally do in an Oracle tool. Things that are new and have had
little use so far:

- running statements and scripts in the worksheet (F9 one statement, F5 all);
- code completion: type an alias and a dot, a package name and a dot, or
  press Ctrl+Period;
- laying out SQL with Ctrl+Alt+\ (styles under Edit, Preferences, Editor,
  Layout);
- the schema browser, and the DBA screens if you have the privileges.

## 5. Report a problem

Open an issue on the repository's **Issues** page, one per problem, with:

- **What you did**, step by step, and the statement if one was involved
  (shortened to what is needed to show the problem).
- **What happened** and **what you expected**. A screenshot helps.
- **Versions:** TOra's, from the window title; Windows; the Instant Client;
  the database.
- For a crash: what you were doing just before, and whether it happens
  again when you repeat it.

Please **never** put passwords, connect strings with passwords, or real
customer data into an issue. Blur or cut them out of screenshots.

Small things are welcome too: a wrong label, something that looks off, a
key that does not do what you expected.
