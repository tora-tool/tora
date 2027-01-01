# TOra for Fedora. Built against an Oracle client's headers (OCI), which are
# not packaged: give their place when building, for example
#   rpmbuild -ba rpm/tora.spec --define "oracle_home /path/to/instantclient"
# (an Instant Client with its SDK, or a database home). The program loads
# the Oracle client at run time and works with the one installed, 19c or
# later (Instant Client or a full client): it is not part of the package.

%global tora_version 4.0.0
%global tora_suffix  alpha.16
# the pre-release in Release, as 0.alpha16, so that it sorts before 4.0.0-1
%global tora_prerelease alpha16
%{!?oracle_home: %global oracle_home %{getenv:ORACLE_HOME}}

# the Oracle client's libraries are the user's: not something a Fedora
# package can require
%global __requires_exclude ^lib(clntsh|clntshcore|nnz|occi)\\.so

Name:           tora
Version:        %{tora_version}
# tora_build: a build between releases, such as 20261201.2200.g3648730c
# (--define "tora_build ..."): the date first, so that each is newer and dnf
# installs it over the one before
Release:        0.%{tora_prerelease}%{?tora_build:.%{tora_build}}%{?dist}
Summary:        Toolkit for Oracle: SQL editor, schema browser and DBA tools
# TOra GPL-3.0-only (with the Oracle linking exception), files written for
# 4.x GPL-2.0-or-later;
# KGraphViewer's files in libermodel GPL-2.0-only; trotl BSD-3-Clause; the
# PL/SQL grammar Apache-2.0. See LICENSING-NOTES.md.
License:        GPL-3.0-only AND GPL-2.0-or-later AND GPL-2.0-only AND BSD-3-Clause AND Apache-2.0
URL:            https://github.com/tora-tool/tora
Source0:        tora-%{tora_version}-%{tora_suffix}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  cmake >= 3.25
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qttools-devel
BuildRequires:  qscintilla-qt6-devel
BuildRequires:  qtkeychain-qt6-devel
BuildRequires:  openssl-devel
BuildRequires:  zlib-devel
BuildRequires:  sqlite-devel >= 3.37
BuildRequires:  qtermwidget-devel
BuildRequires:  libxlsxwriter-devel
BuildRequires:  libpq-devel
BuildRequires:  antlr4
BuildRequires:  antlr4-cpp-runtime-devel
BuildRequires:  sqlite-devel
BuildRequires:  desktop-file-utils

Requires:       qt6-qtsvg
Recommends:     graphviz
# Oracle's client needs libaio
Recommends:     libaio
# Qt's drivers for MySQL, MariaDB and PostgreSQL connections
Recommends:     qt6-qtbase-mysql
Recommends:     qt6-qtbase-postgresql

%description
TOra is a toolkit for Oracle databases: a SQL editor with code completion
and a formatter, a schema browser, a PL/SQL editor,
DBA tools (sessions, storage, security, tuning) and an assistant that works
with the user's own AI agent.

It needs an Oracle client, 19c or later, which is not part of this
package: a full client (ORACLE_HOME), Oracle's Instant Client rpm, or
Instant Client Basic or Basic Light unpacked under /opt/oracle or ~/oracle.

%prep
%autosetup -n tora-%{tora_version}-%{tora_suffix}

%build
%cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DOCI_ROOT=%{oracle_home}
%cmake_build

%install
%cmake_install
desktop-file-validate %{buildroot}%{_datadir}/applications/tora.desktop

%check
%ctest

%files
%license COPYING COPYING.GPL2 COPYING.ORACLE-EXCEPTION LICENSING-NOTES.md
%doc README.md
%{_bindir}/tora
%dir %{_libdir}/tora
%{_libdir}/tora/libporacle.so
%{_libdir}/tora/libtrotl.so
%{_datadir}/applications/tora.desktop
%{_datadir}/icons/hicolor/32x32/apps/tora.png
%{_datadir}/icons/hicolor/scalable/apps/tora.svg

%changelog
* Fri Jan 01 2027 Mark Williams - 4.0.0-0.alpha16
- Data tab, Import Table Data and the assistant: corrections against storing or changing what was not meant
- Data tab: a row is locked and compared with what the tab read before it is changed or deleted, on every database
- New: SQL Trace on Oracle, in the SQL Editor
- Known issues are listed in CHANGELOG.md

* Sat Dec 26 2026 Mark Williams - 4.0.0-0.alpha15
- Classic and Modern looks: the left column of the Flow workspace, and Dark that works
- Storage Manager and the Extents tab show sums; they no longer read every extent
- A theme chosen in Preferences shows after a restart, which TOra offers; "System" is named Classic

* Thu Dec 24 2026 Mark Williams - 4.0.0-0.alpha14
- The Flow workspace: connections and their objects as one tree, tools as tabs; a new profile starts with it
- Test tab for one procedure or function; Views page for MySQL and MariaDB
- Connections can be named, and Save changes the saved connection that was picked
- A row another session holds no longer freezes the window while Post waits

* Sat Dec 19 2026 Mark Williams - 4.0.0-0.alpha13
- A statement ends at ; or a line holding only /, as in psql and the mysql client
- PostgreSQL results are read to their end in the background; exports read the kept rows
- The PL/SQL debugger is on by default and starts from the SQL Editor
- Oracle Instant Client loads without a hand-made libaio link
* Thu Dec 17 2026 Mark Williams - 4.0.0-0.alpha12
- A release of fixes: data integrity of the Data tab, import and exports
- PostgreSQL definitions join the open transaction; MySQL statements read by sql_mode
- The statement at the cursor is cut as Run Script cuts a script
* Mon Dec 14 2026 Mark Williams - 4.0.0-0.alpha11
- Schema Browser, Data tab: a table without ORA_ROWSCN shows its rows
- Run Script (F5) writes what each statement gave to a Script Output tab
- Assistant: a running statement of the user's is left alone; a tool shows what it is doing

* Sat Dec 12 2026 Mark Williams - 4.0.0-0.alpha10
- Schema Browser: the DBA_ views for logins that can read them
- Session Manager: cursors by address, cluster databases (not tested on RAC)
- Oracle statements with text the bind scanner refused now reach the database

* Sat Dec 12 2026 Mark Williams - 4.0.0-0.alpha9
- Windows: OpenSSL is loaded from TOra's own folder only
- Session Manager, Stop All Queries, lists that stopped at 50 rows, MySQL
  scripts under DELIMITER: fixes

* Fri Dec 11 2026 Mark Williams - 4.0.0-0.alpha8
- Import Table Data from CSV and Excel files; assisted import, first stage
- Excel export on every platform; one Copy or Export window
- Oracle 19c servers tested beside 26ai; a column of an object type shows
  its type name instead of failing the query
- Display fixes by Ivan Brezina; editor colors and font easier to read
* Tue Dec 08 2026 Mark Williams - 4.0.0-0.alpha7
- PL/SQL debugger for Oracle (in progress): DBMS_DEBUG_JDWP, with DBMS_DEBUG
  where the database cannot connect back
- Saved passwords in the system's keychain; export and import of connections
- PostgreSQL: sslmode in the connection dialog
- The Logging panel can be docked at the bottom

* Sun Dec 06 2026 Mark Williams - 4.0.0-0.alpha6
- Fixes from a review of the inherited code: saved passwords, passwords in
  messages and the log, Export as SQL, text beyond Latin-1 on MySQL and
  MariaDB, a crash on closing a connection with a query open, a freeze on
  a failed statement
- PostgreSQL: column types with Qt 6.8 and later, a table's triggers
- Windows and macOS builds carry the MySQL, MariaDB and PostgreSQL drivers

* Sat Dec 05 2026 Mark Williams - 4.0.0-0.alpha5
- PostgreSQL: Data tab editing, completion, explain plan, formatter,
  Sessions, Server Tuning, Statistics and Security Manager
- MySQL and MariaDB: Stop cancels a running statement; Columns tab
- Run Script: its window can be sized, Cancel stops the running statement
- Keep idle sessions open (Preferences, Database; off by default)
- Help > Report a Bug

* Thu Dec 03 2026 Mark Williams - 4.0.0-0.alpha4
- First pre-release on tora-tool/tora
- MySQL: port field honored, Schema Browser DDL tab and table list
- Stopping a running query is reliable; no stray errors after a stop
- Scripts with a comment before a SQL*Plus command run correctly
- Grammar: ALTER SYSTEM, ALTER SESSION values, IF [NOT] EXISTS

* Tue Dec 01 2026 Mark Williams - 4.0.0~alpha.3-1
- Works with the Oracle client that is installed, 19c and later, a full
  client or an Instant Client, not only version 23
- No error messages about unknown SQL at start (link-time optimization)
- Assistant: a preference lets Claude Code run on a company's setup
  (Bedrock, a gateway); "Company" beside the badge says so

* Mon Nov 30 2026 Mark Williams - 4.0.0~alpha.2-1
- The Qt 6 build of TOra 4.0, first alpha packages
