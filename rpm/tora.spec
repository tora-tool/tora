# TOra for Fedora. Built against an Oracle client's headers (OCI), which are
# not packaged: give their place when building, for example
#   rpmbuild -ba rpm/tora.spec --define "oracle_home /opt/oracle/instantclient_23_26"
# (an Instant Client with its SDK, or a database home). The program loads
# the Oracle client at run time and needs Oracle Instant Client 23 or later
# installed (Basic or Basic Light): it is not part of the package.

%global tora_version 4.0.0
%global tora_suffix  alpha.2
%{!?oracle_home: %global oracle_home %{getenv:ORACLE_HOME}}

# the Oracle client's libraries are the user's: not something a Fedora
# package can require
%global __requires_exclude ^lib(clntsh|clntshcore|nnz|occi)\\.so

Name:           tora
Version:        %{tora_version}~%{tora_suffix}
# tora_build: a build between releases, such as 20261201.2200.g3648730c
# (--define "tora_build ..."): the date first, so that each is newer and dnf
# installs it over the one before
Release:        1%{?tora_build:.%{tora_build}}%{?dist}
Summary:        Toolkit for Oracle: SQL editor, schema browser and DBA tools
# TOra's own code GPL-2.0-or-later (with the Oracle linking exception);
# KGraphViewer's files in libermodel GPL-2.0-only; trotl BSD-3-Clause; the
# PL/SQL grammar Apache-2.0. See LICENSING-NOTES.md.
License:        GPL-2.0-or-later AND GPL-2.0-only AND BSD-3-Clause AND Apache-2.0
URL:            https://github.com/mark97753/tora
Source0:        tora-%{tora_version}-%{tora_suffix}.tar.gz

BuildRequires:  gcc-c++
BuildRequires:  cmake >= 3.25
BuildRequires:  ninja-build
BuildRequires:  qt6-qtbase-devel
BuildRequires:  qt6-qttools-devel
BuildRequires:  qscintilla-qt6-devel
BuildRequires:  qtermwidget-devel
BuildRequires:  libxlsxwriter-devel
BuildRequires:  antlr4
BuildRequires:  antlr4-cpp-runtime-devel
BuildRequires:  sqlite-devel
BuildRequires:  desktop-file-utils

Requires:       qt6-qtsvg
Recommends:     graphviz

%description
TOra is a toolkit for Oracle databases: a SQL editor with code completion
and a formatter, a schema browser with Toad's layout, a PL/SQL editor,
DBA tools (sessions, storage, security, tuning) and an assistant that works
with the user's own AI agent.

It needs Oracle Instant Client 23 or later, which is not part of this
package: download Basic or Basic Light from Oracle and unpack it under
/opt/oracle or ~/oracle.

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
%license COPYING COPYING.GPL3 LICENSING-NOTES.md
%doc README.md NEWS
%{_bindir}/tora
%dir %{_libdir}/tora
%{_libdir}/tora/libporacle.so
%{_libdir}/tora/libtrotl.so
%{_datadir}/applications/tora.desktop
%{_datadir}/icons/hicolor/32x32/apps/tora.png

%changelog
* Mon Nov 30 2026 Mark Williams - 4.0.0~alpha.2-1
- The Qt 6 build of TOra 4.0, first alpha packages
