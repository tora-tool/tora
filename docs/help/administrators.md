# For administrators

This page is for the people who set TOra up for others: database
administrators who grant what the PL/SQL debugger needs, and system
administrators who install TOra on many computers.

## What the PL/SQL debugger needs from a DBA {#debugger}
<!-- index: DEBUG CONNECT SESSION; jdwp; DBMS_NETWORK_ACL_ADMIN; APPEND_HOST_ACE; DEBUG ANY PROCEDURE -->

The examples use the user HR; put the user who debugs in its place.

Every user who debugs needs one privilege:

```
GRANT DEBUG CONNECT SESSION TO hr;
```

That is all the DBMS_DEBUG engine needs. For the JDWP engine the database
connects back to the developer's computer, which the network access list
has to allow, with the privilege `jdwp`:

```
BEGIN
  DBMS_NETWORK_ACL_ADMIN.APPEND_HOST_ACE(
    host => '192.0.2.10',
    ace  => XS$ACE_TYPE(privilege_list => XS$NAME_LIST('jdwp'),
                        principal_name => 'HR',
                        principal_type => XS_ACL.PTYPE_DB));
END;
/
```

- `host` is the developer's computer as the database server reaches it.
  **Test Debugging** in the debugger shows the address TOra uses, and for a
  user without the entry it shows this statement with the address and the
  user filled in. `'*'` allows any address.
- The entry names no port. The ports TOra listens on are set in
  **Preferences > PL/SQL Debugger**; a firewall between the server and the
  developer has to let them through.
- To take the entry away, call `DBMS_NETWORK_ACL_ADMIN.REMOVE_HOST_ACE`
  with the same arguments.
- This form of the statement needs Oracle 12.1 or later.

A user's own code needs no further grant. For code of another schema,
grant unit by unit:

```
GRANT DEBUG ON oe.order_api TO hr;
```

`GRANT DEBUG ANY PROCEDURE` is the broad alternative. It lets the user read
and change the variables of any PL/SQL in the database while debugging it;
grant it only where that is meant.

Debugging needs the code compiled with debug information, which TOra does
for the developer after asking. Compiling a package resets its state in
the sessions that use it, so the debugger belongs on development
databases; see [Compiling for debugging](debugger.html#compile).

## Windows Firewall and the debugger {#firewall}
<!-- index: Windows Firewall; firewall rule; TORA_FIREWALL_RULE; msiexec -->

With the JDWP engine the database server opens a TCP connection to TOra.
Windows Firewall decides by the profile of the network it arrives on.

Without a rule, Windows blocks the first connection and asks afterwards:
"Do you want to allow public and private networks to access this app?",
with **Allow** and **Cancel**; the answer needs an administrator. The
first debug run or test fails meanwhile (ORA-30683, or ORA-30699 after a
wait), and with the engine on **JDWP, or DBMS_DEBUG where the database cannot
connect back** TOra goes on with DBMS_DEBUG.
After **Allow**, a test in **Test Debugging** passes and TOra uses JDWP
again.

After **Cancel**, Windows keeps rules that block that `tora.exe`. Change
them under **Windows Security > Firewall & network protection > Allow an
app through firewall**: a rule that blocks wins over one that allows.
Rules are for one path of `tora.exe`: a copy in another folder is asked
about separately.

What the installers do:

- The installer for all users (`TOra-<version>-windows-x64.msi`) has a page
  **PL/SQL debugger** with the box **Allow the PL/SQL debugger through
  Windows Firewall**, checked at first. With it, Setup adds one inbound
  rule, "TOra PL/SQL debugger": TCP, any port, for the installed
  `bin\tora.exe`, on Domain and Private networks. Public networks are left
  out: there Windows asks as described above.
- Uninstalling removes the rule. An upgrade keeps the earlier choice.
- Installing without the pages, the property `TORA_FIREWALL_RULE` decides:
  1 adds the rule (the default), 0 does not.

```
msiexec /i TOra-<version>-windows-x64.msi /qn
msiexec /i TOra-<version>-windows-x64.msi /qn TORA_FIREWALL_RULE=0
```

- The installer for the current user (`...-windows-x64-user.msi`) and the
  zip cannot add a rule, which takes an administrator.
- For a narrower rule (one port range, the database server's address
  only): set the ports in **Preferences > PL/SQL Debugger**, install with
  `TORA_FIREWALL_RULE=0`, and make the rule by hand or by group policy.

## Switching off saved passwords {#passwords}
<!-- index: DisablePasswordSaving; policy; passwords, switching off -->

TOra keeps saved passwords in the keychain of the system, never in a file;
see [Saved passwords](newconnection.html#passwords). An administrator can
switch the saving off for everyone on a computer. Users cannot override
it.

| System | Where | Value |
|---|---|---|
| Windows | `HKEY_LOCAL_MACHINE\Software\Policies\TOra` | `DisablePasswordSaving` = 1 (DWORD) |
| Linux | `/etc/tora/policy.conf` | `DisablePasswordSaving=true` |
| macOS | `/Library/Managed Preferences/io.github.tora-tool.tora.plist`, else `/Library/Preferences/io.github.tora-tool.tora.plist` | `DisablePasswordSaving` = true |

With the policy set:

- **Remember passwords** in the connection dialog is greyed, and its
  tooltip says that saving passwords is switched off by the administrator;
- nothing is read from or written to the keychain;
- **Export Connections** leaves passwords out, and **Import Connections**
  does not take them;
- passwords an earlier version of TOra left in its settings are removed at
  the next start.

## Keeping row data from the assistant {#rowdata}
<!-- index: DisableAssistantRowData; policy; assistant, row data -->

The policy `DisableAssistantRowData`, set in the same place and the same
way as `DisablePasswordSaving` above, switches off some of the ways the
assistant comes to see the values in rows, for everyone on a computer. It
does not switch off all of them. Read both lists before you rely on it.

**What the policy covers today**

- The tool that reads example rows of a table (`sample_rows`) is refused.
- In an [assisted import](importdata.html#assisted) TOra's tools show the
  assistant values of the user's files: examples, the most frequent values
  of a column, rows it asks for. With the policy set they give shapes and
  counts only (`AAA-9999`, 412 rows). That holds for what a step measured
  as well: its examples, the values it could not match and the pairs it
  changed come as shapes.
- The assistant's queries on the import's work copy (`import_query`) and
  its look at the rows a load put into the table (`import_loaded_rows`)
  are refused. The report of a load names the rows left out and the
  reason, without the value.

The user still sees everything in the window.

**What the policy does not cover**

These tools give the assistant values of rows whether the policy is set or
not:

- a query the assistant runs (`run_query`), and what a statement or a
  script it runs returns or writes with DBMS_OUTPUT (`execute_statement`,
  `run_script`);
- the grid on the screen (`read_results`), a file exported from it
  (`export_results`), and the Data tab row it types into
  (`edit_grid_row`);
- pictures and texts of TOra's windows (`screenshot`, `read_panel`,
  `read_dialog`), which show whatever the user has on the screen;
- the values of variables in the PL/SQL Debugger (`debugger_state`);
- the text of the editors (`read_editor`), and the texts of statements
  the database has run (`top_sql`, `running_statement`,
  `sessions_and_locks`), which can hold values written into them.

To keep row data from an assistant altogether, do not start the assistant
on that connection: the policy alone does not do it.

> Note: the policy governs TOra's tools. An agent that can read files itself can still open a file in its own project folder; that is the agent's setting, not TOra's.

