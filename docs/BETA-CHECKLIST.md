# 4.0 beta: checklist

Where each item of [PARITY.md](PARITY.md) and each release task stands
before the first beta, and what is proposed to move to 4.1. Written
2026-12-09 at version 4.0.0-alpha.7. The decisions are Mark's; the column
"Beta or 4.1" is a proposal.

Status words:

| Status | Meaning |
|---|---|
| done | Built, and exercised against a database: by the smoke test (`tora --smoke-test`, on Linux, Windows and macOS) or by hand. "Unseen" means nobody has used it in the running program yet. |
| partial | Part of it is there; what is missing is named. |
| missing | No code for it. |

Effort, as in PARITY.md: small (a day or two), medium (about a week),
large (several weeks).

## The Oracle advantage

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| PL/SQL compile errors in place | done | The PL/SQL Editor compiles and marks errors from `ALL_ERRORS` (fixed 2026-11-30: it compiled nothing); the assistant's compile loop used by Mark. The editor's own Compile button is unseen | small (a look) | beta |
| Invalid objects and recompile | partial | The tool opens on every Oracle smoke run; listing and recompiling never checked | small | beta |
| Dependencies | partial | Browser tab, one level; never checked against a database | small; a tree over levels: medium | beta (one level); tree 4.1 |
| Sessions | partial | Oracle Sessions tool opens; kill and the detail tabs unchecked. MySQL, MariaDB and PostgreSQL Sessions screens built and smoke-tested, unseen | small | beta |
| Locks and waits | partial | Locked objects, wait chains, Wait Events: open, unchecked | small | beta |
| Tablespaces and files | partial | Storage Manager: three smoke steps; the create/alter dialogs need DBA rights and were never run | small | beta |
| Undo | partial | Rollback tool written for rollback segments; knows little of automatic undo | medium | 4.1 |
| Users, roles, grants | done | Security Manager on all four databases, five smoke steps each; GRANT owner fixed in the audit. Unseen | small (a look) | beta |
| Plans | partial | Explain plan smoke-tested on MySQL and PostgreSQL (EXPLAIN FORMAT=JSON, EXPLAIN (FORMAT JSON)); Oracle explain and `DISPLAY_CURSOR` by SQL ID unchecked since the port | small | beta |
| Optimizer statistics | done | Statistics Manager, five smoke steps per database | none | beta |
| Schema compare and extract | partial | The tool exists, "to be proven"; report mode not built; must not use `DBMS_METADATA_DIFF` (Change Management Pack) | medium | 4.1; until then label it or leave it out of the menu |
| Data Pump | missing | | medium | 4.1 |
| SQL*Loader | missing | | medium | 4.1 |
| Multitenant (CDB/PDB) | missing | Container not shown; DBA screens use `DBA_` and `V$` | small for the container name in the status bar; medium for the screens | status bar beta; screens 4.1 |
| Types of 23ai and 26ai | partial | NUMBER, timestamp and 23ai type fixes in trotl (2026-11-30); smoke "edit types" steps; VECTOR gave ORA-24822 with the macOS client; BOOLEAN, JSON, domains, annotations in the browser and in DDL unchecked | medium | beta: every type at least shown in a grid without an error; the rest 4.1 |
| Connecting | partial | Direct and alias logins, SYSDBA and its like work; TNS_ADMIN search order; wallet password store and OS login missing (trotl always logs in with a password); proxy users unchecked | small for wallet and OS login | 4.1, unless a beta tester needs a wallet |

## Parity with the commercial Oracle tools

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| Formatter (SQL, PL/SQL, DDL) | done | Oracle, MySQL and PostgreSQL formatters checked on large corpora (none changed in meaning, none unstable). Unseen in daily use | small (a look) | beta |
| Code completion | done | Mark tested columns, aliases, members, parameters, joins (2026-11-28). PL/SQL scope, snippets and lookups off the UI thread are not built | medium for the rest | beta as is; the rest 4.1 |
| Keys as in Toad | done | F9, F5, F4, Ctrl+E, Ctrl+Enter; selectable. Unseen | small (a look) | beta |
| PL/SQL debugger | done, hidden | DBMS_DEBUG and JDWP engines, fallback, window, keys, Test Debugging; smoke steps on all three platforms. Off unless Preferences, Global, "Enable PL/SQL debugger (experimental)" (77bfd8bb); support table says "experimental, complete" | none for the beta | beta, switched off |
| Export | done | Text, CSV, HTML, SQL, Excel XML, real .xlsx on all three platforms (libxlsxwriter: vcpkg, Homebrew, the distribution): headings optional, long numbers as text, control characters left out and texts past 32,767 characters cut (both said), binary data as hexadecimal, LOBs as their text, hidden columns left out | - | - |
| Import (CSV, .xlsx) | done | Import Table Data and the assisted import (first stage) built; smoke steps on all four databases and three platforms. Corrected workbook, fix-it file and recipe replay are stage 2 | none | beta |
| Visual query builder | missing | QueryModel draws a query, does not edit one | large | 4.1 |
| Tuning advice | missing | Planned through the assistant, without the Tuning Pack | medium | 4.1 |
| Local index | done | Built against a schema of 9,275 objects (2.7 s); smoke step; completion and the assistant read it | none | beta |
| AI assistant | partial | Claude Code in the terminal (Mark's demo) and in the chat window; Codex, Copilot CLI, Gemini CLI, Antigravity, Grok untried (none installed here) | small per agent, if someone has one | beta, with the untried agents said to be untried |
| Menus beyond Toad's (table in PARITY.md) | partial | Each missing entry is a feature of its own | varies | 4.1 |

## MySQL, MariaDB, PostgreSQL

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| Steps 1-7 of the plan (basics, Data tab editing, completion, explain, assistant tools, grammar and formatter, DBA screens) | done | Smoke on all three databases on Linux, Windows and macOS, from installed packages at each release; tester rounds passed. The DBA screens (Sessions, Server Tuning, Statistics, Security) are unseen by Mark | small (a look) | beta |
| Known limits | partial | DATETIME(6) shown to the millisecond (Qt's driver); a MySQL CALL cannot report whether it committed | | named in the notes |

## Release tasks

| Item | Status | What is there, what is not | Effort left | Beta or 4.1 |
|---|---|---|---|---|
| Windows signing | partial | SignPath tested end to end with the test certificate; waits for the production certificate, then variable `SIGNPATH_SIGNING_POLICY_SLUG=release-signing` and the README line | small | beta |
| macOS signing and notarization | done | Developer ID, hardened runtime, notarized and stapled on the iMac (alpha.7) | none | beta |
| MSI upgrade in place | partial | Per-machine upgrade from the previous alpha tested at alpha.6 and alpha.7; per-user upgrade tested at alpha.6 as a standard account (no smoke run). Settings and saved passwords surviving an upgrade: not checked as such | small | beta: check both scopes from alpha.7 |
| Install tests from the packages (release rule) | done | Each release since alpha.6, on all platforms and databases | none | every release |
| Release candidate as a draft for Ivan | done | RELEASING.md step 7 | none | beta |
| No Oracle client: first-start dialog | missing | The MSIs and the Mac app start without a client and only fail on connecting; planned: one sentence, a link to Instant Client for the platform, a folder to choose | small | beta |
| Update check | done | Help, Check for Updates and a daily check at start, from GitHub Releases (alpha.7 and later). In-place updating (stage 2) is not planned for the beta | none | beta |
| Help manual for 4.x | partial | Rewrite on branch help-refresh (separate session) not run lately; page requests waiting (debugger, saved passwords, firewall, others) | medium | beta needs at least the changed pages |
| README support table and PARITY.md | done | PARITY.md brought up to 2026-12-10 (debugger, .xlsx export, import window, the other databases) | none | beta |
| Warning-clean build | done | Fedora CI at 98b6f0b5: no compiler warning; left: upstream's `#pragma message` TODO notes, one uic note, two ANTLR grammar notes | none | beta |
| Translations | missing | Not carried over from the old build | medium | 4.1 |
| Hand use by Mark, and a tester round on the installed alpha.7 | missing | "Unseen" above; the tester brief is ready | | before the beta tag |
| PR #171 | partial | The change is in tora4 (Oracle lexer on Oracle connections only, credited); the PR itself is still open: closing comment needs Mark's word | none | beta |
| Ivan's branch tora4-display-fixes | open | His to merge | | Ivan |
| jdwp ACEs on the development test databases | open | Remove when the JDWP work is over (DEBUGGER-PLAN.md, "Decided") | none | when the JDWP work ends |

## Proposed for 4.1

Undo for automatic undo management; schema compare and its report mode;
Data Pump and SQL*Loader front ends; multitenant DBA screens; 23ai/26ai
types beyond display (browser, DDL); wallet, OS and proxy logins (unless a
tester needs them); the rest of code completion; visual query builder;
tuning advice; the menu entries of Toad's that TOra lacks; translations;
the second stage of the assisted import.
