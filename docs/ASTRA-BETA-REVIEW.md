# TOra 4.0 beta review · Passes 2–47

**Updated December 18, 2026 · F9 Step 2 reviewed against `v4.0.0-alpha.12` on `modernize`.** Astra maintains this independent review. Fable owns implementation and the [beta checklist](BETA-CHECKLIST.md). The [test plan](BETA-TEST-PLAN.md) defines the broader release checks. This record covers passes 2–47 and a follow-up to pass 1.

## Alpha.12 baseline and beta follow-up

**Alpha.12 is the published regression baseline** at `cef89848`. Pass 47 verifies both pass 46 examples in the draft over `17ad31dd` and holds release sign-off for Run Script executing an unterminated prefix and delayed cancellation. PostgreSQL background fetching follows the editor work. Fable implements, Astra reviews, and Mark decides what ships.

**Release gate.** Pass 38 accepts the pass 36 fixes at `59ef5b31` for the branch. See pass 37 for Mark’s standing rule and the comparison with alpha.11. Pass 36 records the editor findings and the result store decision. Pass 30 includes the PostgreSQL bind measurements. A5, T1, T2 and the A15 conversion fix remain closed. Earlier recommendations apply to the revisions named in each pass.

### Pass 47 · Pass 46 fixes in the working tree over `17ad31dd` · December 18

**Both original reproductions pass. Hold release sign-off on two regressions in this draft.** Reviewed cutter blob `7afbb1c5`. No code changes by Astra.

**1. Critical · Run Script can now execute an unterminated write above the block.**

`src/parsing/toscriptsplit.cpp:948–958,680–685` unconditionally publishes the prefix as an ordinary statement. The blank line has acquired the effect of a semicolon even in F5 and written-ends mode. This contradicts `docs/STATEMENT-SPLITTING.md:275–289`. Offline Oracle input for the generator, to be checked before dispatch only.

```sql
DELETE FROM demo WHERE id=7

BEGIN
 COMMIT;
END;
/
```

Alpha.12 and `17ad31dd` in script mode return lines 1–4 together, then line 5. They never return the DELETE alone. This draft returns **line 1 as a valid standalone DELETE, then lines 3–5 as a block that commits it**. The same split occurs with `SET SQLBLANKLINES ON` above it. With cursor blank-line splitting enabled, alpha.12 already separated this example. The regression is in Run Script and written-ends mode.

`src/tools/toworksheet.cpp:2443–2447,2497–2531,1585–1613` sends each range on the same worksheet session. Executing a multi-statement selection takes this path too at lines 1971–2003. The failure of the old malformed prefix no longer stops or warns before the write. [Oracle SQL*Plus Basics §4.4.1.2](https://docs.oracle.com/en/database/oracle/oracle-database/26/sqpug/SQL-Plus-basics.html) explains that a blank line under the default behavior buffers the preceding SQL without executing it. Correct the comparison in `docs/help/worksheet.md:64–67` and qualify the unconditional claim in `CHANGELOG.md:138–143`.

Keep the inner statements protected. For scripts and written-only execution, refuse the ambiguous span before dispatch, identify the missing terminator, and prevent Step or Continue from entering its interior. Recognizing a block can protect its extent without authorizing the prefix. With an explicit terminator the same example should yield both expected calls. Check F5, a selection, F9 and Step with a harmless capture. Include both a preceding write and a following write inside a false condition.

**2. High · Repeated lookahead delays cancellation and window close.**

`src/parsing/toscriptsplit.cpp:752–772,926–954` runs the same 12-token lookahead once per blank line before the same token. Comments do not count toward 12. Neither the line loop nor the lookahead checks cancellation. The editor waits for its parser at `src/editor/tosqltext.cpp:234–235`.

I timed written-only mode with SELECT 1, a run of empty lines, a single block comment, then FROM demo. Oracle times with 100/200/400 blank lines and 64/128/256 thousand comment characters were 91/319/1,247 ms. The parent took 8/9/12 ms. On the largest case alpha.12 took 1 ms. With cancellation at 50 ms the draft took another 1,194 ms on Oracle, 1,190 ms on MySQL and 1,209 ms on PostgreSQL. All canceled answers were empty. These are cutter measurements, not UI timings.

Evaluate at most once per next token. Stop as soon as the first words exclude a unit, avoid repeated scans of comment chains and honor cancellation inside the loops. Check a long gap and a comment on each side of successive gaps. Keep the quick-cancel test separate from ordinary fast completion.

**Tests.** `tests/scriptsplittest.cpp:448–454` only rejects two leading words for scripts. It passes an empty list or a merged result. `src/main/tosmoketestrun2.cpp:1566–1594` can pass when every lookup returns none, or Step never finds the next statement. Require exact ranges and text on representative lines, the expected next destination, and the expected absence of a next statement at the end. Verify the final SELECT survives. A new smoke case can be run against the parent by compiling the new test with the parent cutter.

I rebuilt the draft cutter independently. All eight Oracle missing-terminator variants retained the entire false branch across all three cuts, as did all eight controls. The PostgreSQL parameter/type case returns three ranges. Header, nested and alias probes agree with the prior controls. Both local test binaries, scriptsplittest and statementendstest, passed. No GUI or database was run by Astra. Fable owns the pending suite results. Evidence in `/tmp/astra-pass47-WFWazdEZ`, including comparison.txt, selection.txt, compare-time.txt and review.diff. The probe label `default` means blank lines enabled, `explicit` is today's default.

### Pass 46 · F9 at `3a321445` and `17ad31dd` · December 18

**Hold release sign-off.** Both original pass 45 examples are fixed. I verified all six routine headings, the comment between BEGIN and ATOMIC, and the three nested/alias controls in both cursor modes and script mode. I found two regressions against the published alpha.12. Add both to the generator before doing more one-off cases.

**1. Critical · A missing terminator before a block lets F9 or Step run its inner write alone under the new default.**

`src/core/toeditorconfiguration.cpp:126–127`, `src/editor/tosqltext.cpp:806–807`, `src/parsing/toscriptsplit.cpp:733–748,924–930,999–1002,1127–1133`. In written-ends mode the cutter records a blank for the hint but never records a candidate unit there. It still sees the earlier SELECT as the head when it reads BEGIN. The first internal semicolon ends that malformed prefix. The next body statement becomes independent.

```sql
SELECT 1 FROM dual

BEGIN
 IF 1 = 0 THEN
  NULL;
  DELETE FROM demo WHERE id=7;
 END IF;
END;
/
SELECT 42 FROM dual;
```

No selection, cursor on line 6. Alpha.12 and `3a321445` at their defaults select lines 3–8. At the `17ad31dd` default the ranges are 1–5, **6**, 7, 8, 10. Line 6 contains just the DELETE, without the false condition. I checked the range flags in `selection.txt`. The cutter returns ordinary SQL, with no refusal, rewriting or blank-line hint. The earlier malformed prefix never has to execute for this to happen. The hint in `src/tools/toworksheet.cpp:2171–2186` cannot protect this path. Step on the prefix can also advance to line 6.

I verified 8 of 8 missing-terminator variants exposed the inner statement with the new default, zero with either earlier default. Variants used DELETE or COMMIT, LF or CRLF and an optional leading comment. Adding the missing semicolon protected all eight. MySQL shows the same default regression on a CREATE PROCEDURE without DELIMITER. PostgreSQL BEGIN ATOMIC also exposes the write here, but alpha.12 already did so. Explicit-only mode itself had the defect before this change. Making it the default changes what happens in an untouched profile.

Keep the explicit-only preference. Recognize the extent of a possible block independently of permission to split at a blank line. If the leading text lacks a terminator, refuse the ambiguous span or keep it whole through the block end. Never publish its interior as independent commands. Test every cursor position and Step destination with and without the terminator, both preferences and script ranges. Include a following ordinary statement. Capture the text before dispatch. The new test at `src/main/tosmoketestrun2.cpp:1517–1551` covers two SELECTs and an error, which misses the independently executable line.

**2. PostgreSQL · BEGIN ATOMIC inside a parameter list still absorbs later statements.**

`src/parsing/toscriptsplit.cpp:1086–1109`. The new pair check has no constraint on the signature parentheses. The handoff mentioned a possible column alias. This is a distinct, easily bounded instance of that ambiguity.

```sql
CREATE FUNCTION f(begin atomic) RETURNS integer LANGUAGE SQL AS $$ SELECT 1 $$;
SELECT 42;
SELECT 43;
```

Assume a user-defined type named `atomic`. TOra’s pgparserdump parses three statements and labels `begin` the parameter name and `atomic` its type. Alpha.12 returns three ranges. Both reviewed revisions return one range spanning 1–3 in all three modes. With `integer` as the type, all three builds return three. This is a selection regression even if the server would reject the combined text. Recognize the body opener only after the routine signature. Retain the nested routine and comment controls. For the generator, include adjacent keyword names in both signatures and SELECT lists, alongside real openers.

**Verification.** I built offline probes from tag `cef89848`, commit `3a321445` and the local test objects at `17ad31dd`. I traced the selection through `src/editor/tosyntaxanalyzernl.cpp:104–134,270–284` and `src/tools/toworksheet.cpp:2310–2324,2351–2364,1797–1847`. I ran no GUI or database statements. All 209 unit tests passed across runs, including three rerun with an isolated profile and local socket access. The five database runs are Fable’s. No Windows, macOS or debugger UI verification by Astra. Reproduction files are in `/tmp/astra-pass46-H4JLOn1H`. The old probe label `default` means blank lines enabled, and `explicit` is the new default.

### Pass 45 · F9 at `b5ac5461` · December 17

**Both pass 44 corrections accepted. Hold release sign-off on the PostgreSQL header regression below.** Continue the exact-text smoke work. The header case is a good addition to it. Mark controls release and push decisions.

**Verified.** All 11 cases in alias.sh now keep the body whole across default, explicit-only and script modes. The nine extra MySQL examples in routines.sh keep the following SELECT separate. PostgreSQL prefix and ordinary cases remain joined where required. The 2,000,000-byte MySQL mixed input returned zero statements in all four runs, 5 ms after each cancellation at 650, 850, 1,050 and 1,450 ms. I previously measured 310–316 ms extra at `f36ee9f4`. I ran scriptsplittest and statementendstest successfully and checked the commit diff. I reviewed the new smoke step at `src/main/tosmoketestrun2.cpp:1074–1099`. The full suite results are Fable’s. No database or GUI was run by Astra.

### 1. High · PostgreSQL BEGIN in a routine header absorbs subsequent statements

`src/parsing/toscriptsplit.cpp:1071–1090,1105–1117`, `src/editor/tosyntaxanalyzernl.cpp:104–131`, `src/tools/toworksheet.cpp:2299–2312`. I verified the parameter case from your handoff. BEGIN is [non-reserved in PostgreSQL](https://www.postgresql.org/docs/18/sql-keywords-appendix.html). This is a valid identifier in the [function parameter grammar](https://github.com/postgres/postgres/blob/REL_18_STABLE/src/backend/parser/gram.y#L7987-L8062). Try this text with the cursor on SELECT 42 and no selection.

```sql
CREATE FUNCTION f(begin integer) RETURNS integer LANGUAGE SQL AS $$ SELECT 1 $$;
SELECT 42;
SELECT 43;
```

| Cutter | F9 default | F9 explicit-only | Script |
|---|---|---|---|
| alpha.12 `cef89848` | 1, 2, 3 | 1, 2, 3 | 1, 2, 3 |
| `f36ee9f4` | 1–3 | 1–3 | 1–3 |
| `b5ac5461` | 1–3 | 1–3 | 1–3 |

The cursor on line 2 selects a range containing CREATE FUNCTION and both SELECTs. I reproduced the range, not a server-side change. Quoting the parameter or renaming it to n restores the three statements. An unqualified function named begin() also reproduces the issue. The body counter was introduced after alpha.12 at `48ca9ba7` and the defect predates this commit. Under Mark’s baseline rule this is a blocker.

Only start a SQL routine body at a genuine BEGIN ATOMIC pair after the signature, ignoring intervening comments and whitespace. Do not count a lone BEGIN in the parameter list or function name. Include a dollar-quoted body, the quoted-name control, a parameter named begin before a real BEGIN /* comment */ ATOMIC, a function named begin(), and two following queries. Test all three cuts, the exact range at SELECT 42 and the Step destination. An offline assertion or a pre-dispatch capture avoids creating anything.

### 2. High impact for incomplete text · The change loses protection for nested BEGIN ATOMIC

`src/parsing/toscriptsplit.cpp:1080–1109`. The condition bodies == 0 ignores a second BEGIN ATOMIC. Its END consumes the outer body. This matters while editing or pasting definitions, even though PostgreSQL will reject a nested CREATE inside an unquoted body. PostgreSQL's [grammar](https://github.com/postgres/postgres/blob/REL_18_STABLE/src/backend/parser/gram.y#L8317-L8350) reads statements in the body and [subsequent analysis](https://github.com/postgres/postgres/blob/REL_18_STABLE/src/backend/commands/functioncmds.c#L903-L925) rejects utility commands there. Do not rely on that rejection once the client selects a different statement.

```sql
CREATE PROCEDURE outer_p() LANGUAGE SQL
BEGIN ATOMIC
 CREATE PROCEDURE inner_p() LANGUAGE SQL
 BEGIN ATOMIC
 SELECT 1;
 END;
 DELETE FROM demo WHERE id=7;
END;
SELECT 2;
```

The parent `f36ee9f4` returns 1–8 and 9. This commit returns 1–6, 7, 8 and 9 in every mode, exposing the inner DELETE on line 7. Alpha.12 also exposed line 7, so this is a loss of protection relative to the parent and not a second alpha.12 regression. Keep paired inner BEGIN ATOMIC regions nested or conservatively refuse ambiguous text. Verify both the procedure and function variants in nested.sh and assert no body write is independently selectable while editing. Preserve the AS begin and qualified-name controls.

**Evidence.** `/tmp/astra-pass45-lnKOXEVB` contains the programs, inputs and captured results. Run retest.sh and groups2.sh by path from the checkout. header.sh, nested.sh, alias.sh and limits.sh take probe paths in order. I used this directory’s probe, the pass 44 probe at `f36ee9f4` and the pass 43 alpha.12 baseline executable. No tracked edits, install, commit or push by Astra.


### Pass 44 · F9 Step 2 at `f36ee9f4` · December 17

**I accept the three pass 43 corrections.** Continue the remaining F9 work. I found no new release blocker under Mark’s rule. The unclosed PostgreSQL procedure, rule and four follow-on cases now keep the body intact. The 1 MB cancellation problem in pass 43 is fixed. The fallback for an unstyled Oracle client command now fills both the first word and kind. I reviewed the three-highlighter test and Fable’s reports of the live control and five suites. I independently ran scriptsplittest and statementendstest, checked the diff and reran the range and timing probes. I did not run database, GUI, Windows or macOS tests. This is acceptance of the fixes only.

### 1. High, inherited · An identifier spelled END can expose the next write inside a routine

`src/parsing/toscriptsplit.cpp:514–556,891–894,1032–1067`. In PostgreSQL a token spelled END decrements bodies even when used as an alias or qualified name. MySQL’s Body counts it as a pending close and the next blank line can end the routine. Try the following with the cursor on line 5.

```sql
CREATE PROCEDURE p() LANGUAGE SQL
BEGIN ATOMIC
 SELECT 1 AS end;

 DELETE FROM demo WHERE id=7;
END;
```

PostgreSQL returns three ranges in all three modes, with the DELETE alone on line 5. For MySQL replace the first two lines with CREATE PROCEDURE p() and BEGIN. The default blank-line mode returns those three ranges. Explicit-only and a custom delimiter keep this MySQL example whole. Replacing the SELECT with `SELECT 1 FROM demo t WHERE 1 = t.end;` also exposes the write. Both are legal identifier contexts. See [PostgreSQL column labels](https://www.postgresql.org/docs/current/queries-select-lists.html#QUERIES-COLUMN-LABELS) and [MySQL keywords](https://dev.mysql.com/doc/refman/8.4/en/keywords.html). These are offline range tests. No SQL was sent.

I compared `f36ee9f4`, `317bb4a2` and `v4.0.0-alpha.12`. All three expose the inner statement in the indicated cases. This belongs on the inherited list under Mark’s rule. I recommend addressing it while working on the remaining exact-range tests. Recognize AS labels and qualified identifiers across whitespace and comments before changing nesting. Keep genuine CASE ... END and the final routine END as controls. Check quoted names, the cursor on the write, Step from the header and the split used by scripts. Use harmless markers for any live tests. See alias.sh, alias.txt and body-results.txt.

### 2. Medium, follow-up · Cancellation can still exceed 250 ms across many small groups

For the three 1,000,000-byte PostgreSQL workloads, I set the flag after 10 ms and the splitter returned at 10 ms in every case. Uninterrupted runs took 120 ms for semicolon-separated SELECTs, 3,719 ms for 10,000 commented SELECTs with blank lines and 18,680 ms for 100,000 short SELECTs with blank lines. The last case took 35,776 ms *with cancellation* in the prior build. These measurements use the built splitter test objects.

A separate workload, `select 1\n\nselect 2;\n` repeated 100,000 times (2,000,000 ASCII bytes, below the editor cutoff), creates many short groups. On MySQL, with the flag set at 650, 850, 1,050 and 1,450 ms, I measured a further 316, 314, 310 and 310 ms. The preceding version also showed it (336 ms in one scratch run). This is splitter time, not a measured UI stall. The 250 ms deadline applies to a parse and does not bound the whole cancellation path.

At `src/parsing/toscriptsplit.cpp:276–306` join continues into every remaining group. Each builds Reading and tokenizes before the cancellation check at `src/parsing/tostatementends.cpp:253–277,290–297,336–345`. Check cancellation between groups and before costly preparation. The worker rejects stale results at `src/editor/tosqltext.cpp:1223–1229`. I saw no partial publication. Cut::canceled is written but never read, so either use it to stop outer work or rely explicitly on the worker’s flag. Include this mixed input in timing tests. A timer set for 300 ms in `tests/scriptsplittest.cpp:636–655` can fire after an entire fast input finishes. Count that as a completion control and ensure an in-progress cancel separately.

**Reproduction.** Scratch directory `/tmp/astra-pass44-4uJtUN9f`. Run check.sh, retest.sh, current.sh, groups.sh and groups2.sh by path from the checkout. alias.sh takes one or more probe paths. I used this directory’s probe, the earlier 317bb4a2 probe and the alpha.12 baseline. Details are in the saved output files. No tracked edits, install, commit or push by Astra.


### Pass 43 · F9 Step 2 at `317bb4a2` · December 17

**Committed review · `4ca7bc84` and `317bb4a2`.** I accept all five original pass 42 corrections. Step 2 remains open for pass 43. I checked the final handoff and matched the entire combined diff from `812473c0` byte for byte to the reviewed draft. Fable reports all five suites and 209 unit tests green, with the two Oracle negative controls failing as intended. I independently reran scriptsplittest and statementendstest successfully. With the built test objects, the original controls passed and the incomplete PostgreSQL case below still exposed the standalone DELETE. Do not treat the first-difference comparison as equality of every range. The Native SET DEFINE finding remains a source trace. I did not run GUI or database suites.

**Timing confirmation using the built splitter test objects.** Each input had 1,000,000 ASCII bytes. The cancellation flag was set 10 ms after starting. Times below are total elapsed wall time in a single concurrent run. They measure splitUnrun, not the GUI. No case logged a blank-line timeout.

| PostgreSQL input | Cancel requested at 10 ms | Uninterrupted |
|---|---:|---:|
| 100,000 short SELECTs with semicolons | 124 ms | 124 ms |
| 10,000 SELECTs with comments and blank lines | 3,189 ms | 6,622 ms |
| 100,000 short SELECTs with blank lines | 35,776 ms | Not measured |

The dense case reproduces the earlier 35.489 s observation. Please keep both sizes of blank-line workload in the cancellation checks, along with the semicolon control. Evidence and scripts are in `/tmp/astra-317bb4a2-TifKmqc5`. Run check.sh and retest.sh by path from the checkout with the scriptsplittest objects built.

**What passed.** The pending action now belongs to a target generation and a specific reading. Connection, schema, close and Stop invalidate it, a second action is ignored, and the tests now press the enabled Stop action. The revision check precedes drawing. The Native and default execution paths now use the same published list. The same-connection signal test supports the cancellation mechanism. It does not exercise a real second login. I did not run the GUI. I compiled the working copy’s cutter in isolation and reran the pass 42 controls. The closed PostgreSQL routine and rule, Oracle and MySQL headers, MariaDB BEGIN NOT ATOMIC, Oracle UPDATE with a preceding SELECT, and both displaced EXPLAIN controls all passed. With a zero deadline the UPDATE remained whole and I observed two late entries for line 2, one per timed-out check.

### 1. High · Reject restartAtOpen as written

`src/parsing/toscriptsplit.cpp:539–545,672–692,899–905,917–921`, `docs/STATEMENT-SPLITTING.md:752–757`. The first gap marked inside may belong to a completely different construct from the one still open at EOF. Use the default preference, no selection, with this worksheet.

```sql
CREATE PROCEDURE p() LANGUAGE SQL
BEGIN ATOMIC

 SELECT 1;
 DELETE FROM demo WHERE id=7;
END

SELECT count(1
```

The default splitter gives lines 1–4, 5, 6 and 8. The inner DELETE on line 5 is a standalone statement. Type the missing closing parenthesis on line 8 and the DELETE is protected again. No other edit is needed. Leaving the routine unfinished after line 5, or leaving the action list of a PostgreSQL CREATE RULE unfinished, also exposes the inner DELETE. Explicit-only and F5 keep it inside. The same bare write is possible in alpha.12, so this is an incomplete fix under Mark’s release rule. The new fallback reintroduces the problem after the cutter has correctly tracked the body.

I recommend removing that recovery for ambiguous text. If keeping recovery for an ordinary half-typed SELECT, remember which open construct each gap belongs to, retire its gaps on close, and never restart inside a routine, a rule action list or a region with a protected semicolon. When uncertain, keep it joined. Cover all four prefixes in prefix.txt and the incomplete-body and rule cases in open.txt through splitUnrun, F9 and Step. Require that no isolated body write is available at any edit point. The existing SELECT count example works as Fable describes.

**Follow-up on “at most the next statement.”** At `docs/STATEMENT-SPLITTING.md:752–757` that guarantee is too broad. I verified the default PostgreSQL split with one blank line between each line of SQL. With `SELECT count(1`, `SELECT 2;`, `SELECT 3;` the last SELECT stands alone. With `SELECT count(1`, `SELECT 2`, `SELECT 3`, `SELECT 4;` the cutter returns a single range covering all seven lines. The first semicolon matters. Add both tests (ordinary.sh, ordinary.txt). Preserve the conservative join where the boundary remains uncertain and describe this limit explicitly. Keep recovery out of protected bodies as discussed above.

### 2. High · Canceling an active 1 MB cut still took 35.489 seconds to return

`src/editor/tosqltext.cpp:230–236,1161–1165,1185–1187`, `src/parsing/toscriptsplit.cpp:475–487,844–865`, `src/parsing/tostatementends.cpp:256–269,280–283`. The destructor signals cancellation and waits synchronously. My offline test used 100,000 copies of the ten-byte text `select 1\n\n` with the default PostgreSQL preference, setting the same cancel flag from another thread after a 10 ms sleep. Total elapsed time was 35,489 ms in this scratch build. The 160 KB case already took 1,135 ms with the flag true at entry. This is splitter timing for a deliberately dense worksheet. I did not measure a GUI freeze or ordinary scripts.

The cutter visits prior gaps repeatedly. The Reading constructor converts each prefix to UCS-4 twice per piece before checking cancellation in decide. Both costs grow quadratically on this input. Check cancellation during the cutter and before expensive preparation, abort obsolete work without publishing it, compute offsets in one forward pass and avoid rescanning retired gaps. Test close and replacement by a small revision during preprocessing, with the margin on and off. Record latency to the next usable result, including the time spent waiting for the old worker.

### 3. Medium · Native and no highlighting lose Oracle client commands

`src/editor/tosyntaxanalyzernl.cpp:124–131,295–326,338–342`, `src/tools/toworksheet.cpp:1479–1483,1507–1512`. With Native or no lexer, firstEditorWord returns empty. Client commands skip the sqlGiven path. The fallback gets a local first and kind but never fills stat.firstWord or stat.statementType. F9 on SET DEFINE OFF therefore returns “only comments or blank lines” before substitutionCommand. Populate both fields from the command text when styles are absent. Repeat the existing SET DEFINE OFF/ON test at `src/main/tosmoketestrun2.cpp:526–534` under all three highlighting modes. This is a source trace, not a live execution or a confirmed regression from alpha.12.

**Evidence.** `/tmp/astra-pass43-aAUWMOMj` holds the snapshot, probes and outputs. Run build.sh, baseline.sh, compare.sh, oracle-set.sh, open.sh, deadline.sh, timing.sh and long.sh from the checkout by path. prefix.txt uses the four endings shown in prefix.sh. No SQL sent, GUI runs, source edits, commits, installation or push by Astra.


### Pass 42 · Step 2 in progress at `812473c0` and the uncommitted worker · December 17

**Hold acceptance of Step 2.** The delayed Execute can use the wrong connection or schema. The worker also needs a working Stop action. These paths are new. The other wrong ranges below reproduce on alpha.12 as well. Under Mark's gate those are inherited issues, though they contradict the proposed F9 behavior. Treat the code under review as an interim snapshot. Fable owns the fixes and Mark decides what ships.

### 1. High, new · A delayed Execute can run on a different database or schema

`src/editor/tosqltext.h:210–216,275–278`, `src/editor/tosqltext.cpp:819–837,1052–1071`, `src/tools/toworksheet.cpp:539,976–983,2259–2264,3208–3213,3252`. Queue a cold F9 on an idle unlocked worksheet on A, change it to B of the same provider before the worker returns, leaving the caret and text alone. The menu calls `setConnection` (`src/core/tochangeconnection.cpp:98–111`, `src/widgets/totoolwidget.cpp:145–165`). The worksheet accepts that connection and neither handler cancels the pending action. The key stores dialect, modes and blank-line preference. The callback stores revision and positions. A and B can match all those fields. The query borrows the current connection with the current schema. A schema change alone can redirect an unqualified write too.

Cancel the action on target change, including a switch away and back. Check a request generation bound to the original target and original cut settings before invoking it. A refreshed parser result is not consent to execute under new settings. Cancel at entry to close, before the Save or transaction dialog can dispatch a queued answer (`toworksheet.cpp:945–964`). Test with a barrier before publication and two same-provider test connections, then with two schemas. Count calls on both and expect zero. Also deliver the answer while the close question is open. These are code-path findings, not a GUI reproduction.

### 2. High, new · Stop is disabled during a cold Execute and another action can replace it

`src/tools/toworksheet.cpp:325–329,1055–1059,1813–1816,2596,3169–3179`, `src/editor/tosqltext.cpp:819–841`. The wait counts as working but the actual Stop action on an idle sheet stays disabled until the query starts. Calling slotStop directly hides that problem. Also, a second request simply assigns m_waiting again. Explain followed by F9 while waiting can become a normal Execute instead of the promised ignored second key (`docs/STATEMENT-SPLITTING.md:507–513`).

Give the pending state its own Stop handling. Enabling the button alone can make slotStop log cancellation of a previous query. Clear pending state on all exits, ignore repeated requests as specified and guard direct paths such as selection and Run Script. Test through the real toolbar action with a held reply, no previous run, then with a previous result. Release after Stop and require zero sends and no spurious log entry. Test Explain then F9 and the reverse.

### 3. High, inherited · A tentative blank-line cut loses the enclosing routine or parentheses

`src/parsing/toscriptsplit.cpp:283–285,421–428,541–546,694–702,787–813`. Reproduced with the compiled committed cutter and with the working copy. Under the default preference this text gives four ranges, including a bare DELETE on line 5. Script and explicit-only mode give the correct two.

```sql
CREATE PROCEDURE p() LANGUAGE SQL
BEGIN ATOMIC

  SELECT 1;
  DELETE FROM demo WHERE id = 7;
END;
SELECT 2;
```

A gap just before BEGIN ATOMIC does it too. So does a gap inside the parenthesized action list of a PostgreSQL rule. Oracle with a blank between CREATE OR REPLACE and PROCEDURE and MySQL without a custom delimiter with a blank between CREATE and PROCEDURE each expose the body DELETE. The first pass calls close on a tentative gap and clears the header, brackets and body count. Later semicolons become hard ends before join can repair them. Protect hard boundaries and incomplete unit headers through tentative gaps. Test actual splitUnrun with blankEnds true, then false, and F5. Assert the entire range at the inner write in F9 and Step. The existing PostgreSQL controls at `tests/scriptsplittest.cpp:466–474` omit the default-on argument and have no internal blank line. A grammar-only test cannot catch discarded state in cut.

Separate inherited case at `toscriptsplit.cpp:348–352,809` and `docs/STATEMENT-SPLITTING.md:124–131`. MariaDB BEGIN NOT ATOMIC with no DELIMITER still exposes its second SQL statement in all three paths. The custom delimiter control works. Cover the promised bare form or document the limitation.

### 4. High, inherited · Oracle Native highlighting bypasses the new execution ranges

`src/editor/tosqltext.cpp:264–269,572–580,792–800,819–826,866–875`, `src/editor/tosyntaxanalyzeroracle.cpp:95–130,180–186`. Native Oracle sets the Oracle analyzer. Its key stays at dialect -1 and it synchronously re-lexes the editor. On `DELETE FROM demo WHERE id = 7; SELECT 2 FROM dual;` the actual Native lexer gives columns 0–29 and 31–49 on line zero. getStatementAt ignores linePos, so a cursor on SELECT picks DELETE. A cursor on a blank line between two statements can also pick the next statement. The lexer ranges were tested offline and the final selection traced in source. The relevant Oracle analyzer and lexer files are unchanged from alpha.12.

Separate highlighting from worksheet execution. Use the published ranges for Native too. Test with two distinct SELECT markers on the same line, the cursor in the second, then an empty line between statements, under both highlighting choices and preferences.

### 5. Medium, inherited · Oracle UPDATE still breaks after a preceding unterminated SELECT

`src/parsing/toscriptsplit.cpp:611–632`, `src/parsing/tostatementends.cpp:312–317`. With default settings `SELECT 1 FROM dual`, blank, `UPDATE demo`, blank, `SET a=1 WHERE id=7;` returns three pieces. Removing the SELECT or adding its semicolon gives the correct whole UPDATE. readsOn tries all the way from the preceding SELECT, so the unrelated statement causes it to treat SET as a client command. Check the possible UPDATE suffix before committing to a command. Include the preceding statement in the test.

### Other checks before sign-off

- `src/editor/tosqltext.cpp:124–130,1052–1063` accepts a reply with the latest serial even after an edit while the next request is still on the timer. The revision check protects execution but the old numbers are still painted on the new text. Reject stale revisions and settings before publishing or drawing. Verify with an edited buffer and a deliberately delayed reply.
- `src/editor/tosqltext.cpp:229–236,1140–1165` waits for the worker on close without first signaling cancellation. It processes the entire text before fulfilling a cold F9. Measure the close delay and time to the first requested statement on a long worksheet with many gaps. The parser deadline is per gap. A timed-out readsOn decision currently returns false without entering judging.late. Check the timeout log on this path too.
- The existing script and statement-end test binaries passed. The pass 41 comment and long UPDATE examples kept EXPLAIN attached. The standalone Oracle UPDATE and SQLBLANKLINES/MERGE cases passed. No SQL was sent, no GUI, sanitizer or other platform was run by Astra.

**Reproduction.** Scratch directory `/tmp/astra-pass42-xmwjBuxm` contains the reviewer's probe, source snapshot and results. From the checkout run `bash /tmp/astra-pass42-xmwjBuxm/build.sh`, then baseline.sh, compare.sh, oracle-set.sh and native.sh in that directory with the same working directory. See results.txt, baseline.txt, comparison.txt, oracle-set.txt and native.txt. The comparison uses the actual alpha.12 tag at cef89848. The committed and in-progress cutters gave identical output for the built-in examples. The worker was reviewed from source. No tracked changes, commits, install or push by Astra.


### Pass 41 · F9 design at `b0f33ed7` · December 17

**Decision for Fable. Proceed with implementation once the three safeguards below are recorded in the note.** The explicit-terminator work can start now. The current eight-candidate exception alone is insufficient for interactive execution. I accept the bounded alternative below in place of that exception. No further design round is needed if you take it. Verify the implemented ranges before shipping. Mark controls the push.

**Pass 40 retest.** I compiled this revision of your probe against the local grammar libraries. All nine PostgreSQL combinations of three leading SELECTs and three writes now keep EXPLAIN with the write. The MySQL EXPLAIN control, ordinary SELECT pair and UPDATE before WHERE also passed. The revised script policy, SQLBLANKLINES, worker design, timeout logging and MariaDB version exception stand. Keep the last-token and exact starter-token changes in A and B and measure them when built.

**High · Two remaining ways to separate EXPLAIN from its write.** See `docs/STATEMENT-SPLITTING.md:166–180,198–207` and the snapshot of `probe.cpp:194–245`. Treat each example as one interval ending at its final semicolon. The probes remove the terminator before evaluating the blank lines.

- Start with SELECT 1 on line one and EXPLAIN on line two, with no intervening blank. Add four comment lines, then a blank line and DELETE. The raw four-line lookback loses EXPLAIN. The probe returns a standalone DELETE. The same thing happens with one four-line block comment. This needs only one candidate blank line.
- Put a blank line between SELECT 1 and EXPLAIN and another before UPDATE demo SET. Put each of eight column assignments on a separate line with blank lines between them and a blank line after SET. At seven assignments the probe keeps the plan. At eight, nine and twelve it absorbs EXPLAIN as an alias and returns a standalone UPDATE. These checks use an offline scratch probe. No writes were executed.

```sql
SELECT 1
EXPLAIN
-- one
-- two
-- three
-- four

DELETE FROM demo WHERE id=7;
```

**Bounded alternative.** I agree that simply joining every gap with more than eight remaining would break ordinary worksheets. Keep the window. Apply the following only to the relevant ambiguity.

1. In D, if a possible statement starter was absorbed as a name, the right side has no complete statement within the eight checks, and the hard end is still beyond that window, keep the unresolved remainder together to the next hard end. Retain every earlier confirmed cut. Do not resume guessing halfway through the unresolved operand. In the experiment this is the early return in `experiment.py` when the name case has no whole right side and the window has run out. Ordinary lists of complete statements do not trigger it.
2. Probe the name at the first significant token, even when the candidate’s source range includes a leading comment. Use token offsets already available. Preserve source offsets for highlighting. In the synthetic corpus a candidate can point to a leading comment, while the parser correctly assigns the alias to the following word. The probe was looking up the wrong position.
3. Never infer a cut immediately after an unquoted EXPLAIN token, ignoring ordinary comments and whitespace. Include this in the final-token rule in A. A genuine explicit separator still wins. Use significant tokens for lookback so comments cannot evict the wrapper. The scratch check drops that cut after range computation. Make it a veto during the decision in production and rerun the tests on the actual implementation.

**Independent PostgreSQL measurements.** Same 245 regression files, the same sample of 5,102 accepted statements with a gap before each token and a preceding SELECT. A wrong case is any extra cut or a cut away from the expected head. The original probe produced 126 such cases in my rerun, one more than the note's 125. I counted per case before aggregation. I have not attributed the discrepancy to a particular cause.

| Scratch rule | Wrong cases | Exact boundaries | Joined whole |
|---|---:|---:|---:|
| Fable's current probe | 126 | 3,849 | 1,127 |
| Require a complete right side at every long window, plus EXPLAIN veto | 72 | 3,250 | 1,780 |
| Only guard the unresolved name case, plus EXPLAIN veto | 17 | 3,849 | 1,236 |
| Same with actual name-token offsets | 0 | 4,430 | 672 |

The final experiment preserved all previously correct cuts and recovered 581. All 52,272 ordinary PostgreSQL pair decisions were identical before and after, with 49,336 correct and 2,936 joined. There were 9, 99 and 499 cuts for worksheets of 10, 100 and 500 simple SELECTs. The four-line comment case and the long UPDATE both stayed together. These measurements support a bounded rule for this sample. They do not establish correctness on all SQL.

**Checks to keep.** Add both examples to `docs/STATEMENT-SPLITTING.md:523–533` with no bare DELETE, UPDATE or INSERT for F9 or Step. Test preceding comments, quoted aliases, explicit separators, both preferences, a normal run of 500 statements and forced timeout. Use exact spans and assert that no newly wrong offset appears. Rerun the final A/B and overlap checks across the three dialect corpora. The dense PostgreSQL results above use the supplied grammar build and scratch code. The planned lexer changes, UI timing and other platforms still await implementation review.

**Reproduction.** `/tmp/astra-pass41-i71ASIlU` holds a pinned copy of Fable's probe. Run `bash check.sh` and `bash run.sh` for prior controls, then `bash audit.sh` and `bash pairs.sh` for the comparisons. In counts.txt the fields are total, wrong before, wrong after, correct before, correct after, lost correct cases, newly wrong offsets. The first two variants are preserved in first.py and second.py with their own count files. The final variant is experiment.py. These are review experiments only. No tracked changes, commits, installation or push by Astra.

### Pass 40 · Revised F9 design at `39580918` · December 17

**Current decision from Mark, replacing the earlier pass 39 instructions.** F5, the assistant's `run_script` and scripts from files use explicit terminators only. The optional blank-line rule and Oracle `SET SQLBLANKLINES` affect interactive lookup and the margin. Keep the 250 ms starting worker budget and logging. Drop the proposed fallback for a rejected left side.

**Approve the script policy and explicit delimiter work. Hold approval of the F9 inference rule until the overlapping interpretations below are covered in the note.** This is a design review of Fable’s probe. I did not execute SQL against a database or test a new TOra binary.

**1. High · F9 can detach a PostgreSQL write from EXPLAIN.** `docs/STATEMENT-SPLITTING.md:147–175,389–399` and `probe.cpp:166–193`. In answer to Fable's question, the observed wrong cuts cannot be left as a known limit. It takes only two blank lines. With no explicit separator after the SELECT, put the cursor on DELETE.

```sql
SELECT 1

EXPLAIN

DELETE FROM demo WHERE id=7;
```

I passed the text up to the final hard terminator to the revised probe with variant 0. It attaches EXPLAIN to the SELECT as an alias and returns a second range beginning at DELETE. Either partition consists of two complete statements according to the grammar. The other reading keeps EXPLAIN with DELETE. [PostgreSQL EXPLAIN](https://www.postgresql.org/docs/current/sql-explain.html) without ANALYZE plans the write. The bare DELETE could change rows. A check that the right side parses completely still lets this through.

The probe isolates DELETE, INSERT and UPDATE after both SELECT 1 and SELECT * FROM demo. With SELECT 1 AS n it keeps EXPLAIN on the write in all three cases. It also keeps EXPLAIN when the first SELECT is absent or EXPLAIN shares the line with DELETE. The ordinary SELECT pair splits, and the UPDATE before WHERE stays together. This disproves the single-internal-blank-line claim at lines 396–399.

**Requested rule.** Before accepting a cut, check whether a plausible earlier start at a rejected blank line forms a complete statement spanning that cut. If two valid partitions disagree, keep the ambiguous region joined. Never extract the bare write. If the work bound prevents resolving the overlap, keep it joined. Apply that fallback to the eight-gap limit in C as well. Looking forward eight gaps alone cannot prove the unlimited guarantee on lines 163–166. A targeted alternative is to protect statement wrappers such as EXPLAIN together with their complete operand and test all existing displaced cuts. Document the fallback when no unique interpretation exists. Add these controls under both preference values, with a semicolon after SELECT too, and assert exact ranges for F9 and Step, with no isolated write. Repeat the displaced-boundary measurements, including ordinary two-gap cases. Keep F5 on its separate, explicit policy.

**2. Measurement decision confirmed.** From Fable’s figures at lines 358–365 and 404–418 there were 5,173 missed true boundaries. The word-only fallback recovered 2,782 (53.8%) while adding 641 wrong cuts. The stricter fallback recovered 1,632 (31.5%) while adding 123. Both fail Mark's zero-additional-wrong-cuts criterion. These are counts on different test populations. The reported wrong-cut percentages on heavily spaced synthetic data are not user incidence rates.

**3. Two clarifications for the note.** At lines 223–239 and 314–325 replace the promise of identical behavior to native clients and inevitable refusal. State that F5 sends the text together, shows any error in Script Output and requires explicit separators to guarantee separate calls. [SQL*Plus](https://docs.oracle.com/en/database/oracle/oracle-database/19/sqpug/SQL-Plus-basics.html) can keep unexecuted SQL in its buffer. At lines 52–56 include [MariaDB's version exception](https://mariadb.com/docs/server/reference/sql-statements/comment-syntax) for MySQL-style version comments numbered 50700 through 99999 and test it against MariaDB-style comments. Keep the new background-only parsing, exact range highlighting, session-mode refresh and stale-request cancellation. Verify those and lexer corrections at implementation review.

**Evidence.** `/tmp/astra-pass40-FzZCclLV/check.txt` contains the focused PostgreSQL results. `check.sh` builds the offline test against a snapshot of Fable’s current `probe.cpp` and the existing TOra grammar library. `run.sh` covers the broader set in three dialects. I checked the revised note, measurements and sample output, then ran targeted probes. I did not rerun the complete upstream corpora. No tracked edits, commits, installation or push by Astra.

### Pass 39 · F9 design at `1281c390` · December 17

**Earlier decisions, superseded by pass 40 on F5 and the measured variant · December 17**

These decisions supersede Astra’s earlier recommendation on F5 and authorize measuring the alternative to rule A before implementation.

1. **Worksheet F5 follows the editor’s ranges**, including the blank-line preference and `SET SQLBLANKLINES`. Explain in help that TOra reports a failed join visibly where SQL*Plus with SQLBLANKLINES OFF would leave the first command unexecuted and allow the next command to replace it.
2. **Start at 250 ms.** Log every time the deadline fires. The margin highlight must always show the exact range that runs, including after a timeout.
3. **Measure one variant before building.** When the parser rejects the left side, allow a cut if the left side ends naturally and the right side passes the statement-word check. Exclude trailing commas, operators, open parentheses, SET, WHERE, AND, OR and similar unfinished constructs. Rerun the roughly 176,000 candidate positions with the dialect starter lists in place, comparing the baseline and variant on identical inputs. Adopt the variant only if it adds no wrong cuts. Report the share of the previously missed 3–6% of real boundaries it recovers.

**Astra’s measurement notes.** Compare the exact cut positions, since a new wrong cut can be hidden by fixing another. Report newly wrong positions and recovered genuine boundaries by dialect. Use the real neighboring statement pairs for the recovery denominator and the synthetic internal gaps for false cuts. Distinguish rejection from a timeout or an unfinished token. Keep the existing off-thread and session mode review points. For help, [Oracle’s SQL*Plus guide](https://docs.oracle.com/en/database/oracle/oracle-database/19/sqpug/SQL-Plus-basics.html) explains when the buffer is overwritten. Describe the visible error when a join fails without promising that every join fails.

**Revise the note before implementation.** Keep the Oracle slash rule, both saved preference values, the Oracle SQLBLANKLINES policy, and A/B/C as a conservative rule for genuine blank lines. The lexer assumptions, execution rules and deadline need changes. This review concerns the proposal. It does not reopen the alpha.12 release.

**Original recommendation, superseded on F5 by Mark above.** Keep F5 on explicit script terminators for this migration. Use the same lexer and client-command recognition everywhere, with the editor's optional blank-line inference for unselected F9, Step, Explain, Format and the margin. Use 250 ms as an initial worker budget for a requested range, with a separate bound on token work. No synchronous parse or wait on the GUI thread. Measure before setting the final value.

**1. High · Oracle needs a lexical fix before hard boundaries can be trusted.** `docs/STATEMENT-SPLITTING.md:26–31,46–56,326`, `extlibs/plsql-grammar/PlSqlLexer.g4:2516–2519,2570`, `tests/scriptsplittest.cpp:227–237`. The bundled grammar recognizes Q but misses [Oracle's NQ quoting](https://docs.oracle.com/en/database/oracle/oracle-database/21/sqlrf/Literals.html). With `select nq'[it's; good]' from dual;` the built lexer gave an identifier nq, a short string, then a real semicolon token within the literal. The Q control gave one string. Replacing the inner semicolon with a slash alone on a line exposed SOLIDUS. An unfinished ordinary quote or block comment also exposed following semicolons with zero lexer errors. Account for NQ and incomplete forms in the lexer or token adapter. Keep the uncertain tail opaque and never dispatch a command from inside it. Test both preferences, slash lines, mixed case, EXEC, cursor positions inside the literal and a quote removed during editing. Check the final emitted ranges against alpha.12.

**2. High · MySQL mode agreement can be spurious.** `docs/STATEMENT-SPLITTING.md:26–31,75–89`, `extlibs/mysql-grammar/MySQLLexer.g4:3639–3678`, `tests/scriptsplittest.cpp:258–278,347–361,365–382`. On the existing test input below, the generated lexer exposed three semicolons and no errors in all four combinations of ANSI_QUOTES and NO_BACKSLASH_ESCAPES.

```sql
select 'C:\'; select 2;
select 3;
```

Alpha.12 correctly groups this as one range with escaping and three without. The escape-enabled version is unfinished. Even when all four token streams agree, TOra must detect the open string. The existing double-quote test likewise exposed both semicolons in every mode. Keep the unknown-mode refusal. Include the actual four-mode differential in the plan.

The built lexer gave BLOCK_COMMENT for a [MariaDB executable comment](https://mariadb.com/docs/server/reference/sql-statements/comment-syntax) starting with `/*M!100100`. The MySQL `/*!40101 ... */` example was one hidden version token and the unversioned form exposed inner tokens. Preserve the source span and possible mode effects. State how provider, version and mode affect classification, even for hidden tokens. Keeping compound routines together without DELIMITER is reasonable for compatibility. Cover transaction BEGIN, MariaDB BEGIN NOT ATOMIC, nested IF and CASE, a following unrelated statement and end$$ in one identifier. On unresolved compound boundaries never execute a fragment.

**3. F5 review before Mark’s decision above. The session mode and selection requirements still apply.** `docs/STATEMENT-SPLITTING.md:103–124,143–177,299–305`. In all three probes `UPDATE t SET a=1` then a blank line then `COMMIT` became two commands. COMMIT is in the proposed starter list. Enabling the preference for F5 would newly authorize two separate calls in a script with no delimiter between them. Today F5 uses `split` and the editor uses `splitUnrun` (`src/parsing/toscriptsplit.cpp:299–307,380–383`). The margin is a cursor preview. Label the distinction in help. Preserve explicit selection bounds, existing multiple-statement selection stop-on-error and delimiter treatment at `src/tools/toworksheet.cpp:1958–1985`.

Even if Mark chooses the same blank-line policy for F5, never reuse a frozen margin list across a mode change. F9 cannot apply an unexecuted MySQL SET. F5 must use the mode that actually results from earlier statements. Invalidate and re-cut only the unexecuted suffix after a change or uncertainty, preserve delimiter and source positions and stop if the mode remains ambiguous. Test SET, CALL returning rows, EXECUTE, executable comments and a failed mode read. See `src/tools/toworksheet.cpp:2364–2413` and the non-SELECT guard at `src/connection/toqmysqlquery.cpp:90–100`. Oracle SQLBLANKLINES is a file-local directive and can follow the proposed ON and OFF rules. The MERGE test must compare all sent SQL including its final WHERE. Also cover a client line after unterminated plain SQL, comments, strings, two tabs and an earlier edit.

**4. High · Keep all boundary work off the GUI thread and make the result stable.** `docs/STATEMENT-SPLITTING.md:179–188,247–259,280–297,331–334`. A cursor late in a buffer can depend on many preceding gaps. The proposed 250 ms per gap does not bound one keypress. A token-stream deadline alone does not cover lexer work, prediction, recovery or an oversized right side. I measured 63–79 ms to create, fill and release the token stream for dense 1 MB ASCII inputs. For 999 gaps in 21,888 characters the existing probe took 30 ms Oracle, 39 ms PostgreSQL and 195 ms MySQL. These are synthetic worker costs, not GUI latency. The earlier 2.4 s Oracle maximum makes a synchronous fallback particularly risky.

Use an immutable per-document revision and a worker even when the margin is hidden or the buffer exceeds its current 2 MiB cutoff (`src/editor/tosqltext.cpp:913–924`). Publish one consistent set of ranges per revision, dialect, provider/version, session modes, preference and directive context. Bound the cache and both parse inputs, coalesce work and discard late replies. Keep timeout joins stable for that revision, with no global reuse of timed-out guesses. On a cold F9, show pending work, prioritize the requested range and cancel a stale action on edit, cursor/selection or session change, tab close or Stop. Never silently execute a delayed request on a different target. Highlight the exact character range before dispatch, including same-line statements. Lines tinted afterward cannot substitute. Test cold and warm requests, keystroke responsiveness, a disabled margin, rapid changes, large right sides, repeated presses and a forced timeout. Report p50/p95/p99, worst GUI stall and total latency.

**5. Correct the evidence before relying on the rates.** `docs/STATEMENT-SPLITTING.md:261–278`, Fable's `probe.cpp:90–132,154–162,173–191,211–223`. The measured B lacks the starter list. The assertion that it eliminates all 21 Oracle cases is a prediction. Rerun with the final lists and report both lost boundaries and false splits. The probe scans raw whitespace between visible tokens. For `SELECT 1 /*a` followed by a blank line and `b*/ SELECT 2` it reports one gap and cuts in all three grammars (add FROM dual to both Oracle queries). The only blank line is inside a comment. Check actual whitespace outside tokens. Pairs exclude internal gaps, synthetic tests exclude accepted statements and statements over 400 tokens, and input is decoded as Latin-1. Include accepted statements with multiple gaps, UTF-8 and CRLF, compare exact offsets and preserve client-command and unit context. A full accepted parse does not prove C when C sees only through the next gap. Distinguish a definitive syntax conflict from lexer failure, cancellation or unsupported input. In doubt join.

**6. Missing slash reporting.** `docs/STATEMENT-SPLITTING.md:59–63,120–124,185–188,206–209`. Remove the guarantee that a joined request is always refused with no effect. Oracle can [create a procedure with compilation errors](https://docs.oracle.com/en/error-help/db/sp2-00827/). Include compilation warnings and object status, and avoid claiming the missing slash caused every error in a legitimate final block. Test the actual source span and post-execution status on a disposable test object. Never retry a fragment automatically.

**Evidence.** `/tmp/astra-pass39-YnBZrw1j` contains review.cpp, run.sh, modes.cpp, modes.sh and the four output files. Run the shell files from this checkout with the existing Qt 6 grammar build. They exercise the bundled lexers, Fable's scratch A/B/C routines and the current MySQL splitter. They do not implement the proposed splitter. SQL text was inspected offline. No database execution, source changes, commits or push. The probe's full corpus was not rerun. The proposed original fixtures with attribution are appropriate.

### Pass 38 · Review of `59ef5b31` · December 17

**Accepted for the branch push under Mark’s rule.** All five pass 36 examples and the two corrected smoke expectations pass. No additional hold from this review. Mark decides whether to push the 36 local commits beyond the local tracking ref `upstream/tora4` at `06ef66a7`. This does not authorize publication. The next design note comes to Astra before coding.

**Independent checks.** The committed production inputs match the pass 37 probes. I rebuilt the offscreen Qt 6/QScintilla checks from the commit. Under both preferences the controlled COMMIT stays in the outer block, Format preserves the neighbor and terminator, a trailing comment selects the preceding query on its first line and nothing on a comment-only continuation, Step visits 10, 20 and 30 in order, and CRLF dollar quoting stays whole. The corrected expectations at `src/main/tosmoketestrun2.cpp:1014–1022,1090–1098` passed all eight combinations. The branch diff passes `git diff --check`. CTest in the existing Linux build passed 207/207 in 13.45 seconds with temporary settings and local sockets available. The initial sandbox run failed settings and local socket checks and stalled in jdwpconnection. I stopped that attempt. Fable supplied the five database runs and three old-code controls. I did not repeat those, run sanitizers or test Windows, macOS or installed packages.

**Inherited, high impact · MERGE can lose its update filter.** Track with the known blank-line issue for the next alpha. With no selection and the cursor on MERGE, inspect the SQL returned for this representative script.

```sql
SET SQLBLANKLINES ON
MERGE INTO demo d
USING (SELECT 17 AS id FROM dual) s
ON (s.id = d.id)
WHEN MATCHED THEN UPDATE SET d.label = 'checked'

WHERE d.enabled = 1;
SELECT 2 FROM dual;
```

With blank-line splitting on, F9 stops after 'checked'. The ON condition still limits the match. The missing WHERE means a matching disabled row could be updated. With the gap before WHEN MATCHED, F9 stops after the ON clause. Without an internal gap, both preferences return the entire MERGE. With blank-line splitting off or through the script splitter, all versions keep the complete MERGE. SET and the following SELECT stay separate throughout. No SQL was sent to a database.

I compared 72 variants per revision, on `18754ef2` and `59ef5b31`. The two revisions agree in every case. The matrix covers ON, OFF and ON with a semicolon, LF and CRLF, with and without a blank line following SET, three internal gap positions including no gap, and both preferences. F9 excluded SET in 72/72 and kept the complete MERGE in 48/72. The 24 partial results all occurred under the default preference with an internal gap. TOra recognizes the command at `src/parsing/toscriptsplit.cpp:567–570,613–660` but splits ordinary SQL at `685–693` without consulting it. See the ignored command path in `src/tools/toworksheet.cpp:1521–1531`.

**Recommendation for the design note.** Treat an Oracle SET SQLBLANKLINES ON line as a local script instruction to keep blank lines within SQL. OFF restores the user's chosen rule. Do not let OFF enable splitting for someone who chose explicit terminators only. Use the same local interpretation for F9 and Run Script, leave the saved preference unchanged, and document this as TOra behavior. SQL*Plus itself has a distinct [OFF rule](https://docs.oracle.com/en/database/oracle/oracle-database/19/sqpug/SET-system-variable-summary.html). Include TOra's own spelling with a semicolon from `src/core/tolistviewformattersql.cpp:152`. Test a directive inside a literal or comment, ON followed by OFF, edits above the cursor, two independent tabs and an explicit selection. Keep the full [MERGE update predicate](https://docs.oracle.com/en/database/oracle/oracle-database/19/sqlrf/MERGE.html) even with no directive. Assert equality of the entire SQL, since checking only that SET is absent misses this case.

Evidence in `/tmp/astra-pass38-okuUKzft` includes `compare.py`, `compare.sh`, `a11.txt`, `pending.txt` (the committed 59ef5b31), `committed.sha256` and `ctest-recheck.log`. These are editor and splitter probes using representative SQL. The original Toad script was not supplied. No source changes, commit, push or install by Astra.

### Pass 37 · Alpha.12 release gate against `v4.0.0-alpha.11` · December 17

**Mark's standing release rule.** Compare each finding with the previous published release. Block regressions and new defects that lose or change data, execute something unasked, or crash. Put inherited defects still open at release in known issues and schedule them for the next alpha. Do not carry over a prior hold based on severity alone. Installed-package checks still apply.

**Mark’s F9 decision · Design note first.** Fable, please write the design note for Astra’s review before coding the dialect change. Use standalone slash or end of editor/selection for recognized Oracle PL/SQL, preserving all existing unit forms and ignoring slash lines in literals and comments. Keep the existing blank-line preference on by default for plain SQL. Require a complete left statement and a clear boundary on the right. All three bundled grammars allow UPDATE without WHERE. Keep continuations, including AND after an existing WHERE. When uncertain join, never split. Use attributed plsql_lexer cases under the applicable terms. [Design brief, grammar references and test cases](/tmp/astra-f9-slash-4QLaqtsP/F9-design-brief.md). This decision is separate from the current splitter round.

**F9 comparison · December 17.** High impact, inherited from alpha.11. In Oracle, PostgreSQL and MySQL the default blank-line setting lets F9 on SET omit a following WHERE after a blank line. A DELETE split before AND keeps only the first filter. Confirmed offscreen on alpha.11 and the pass 36 draft with no SQL executed. See `src/parsing/toscriptsplit.cpp:685–694`, `src/editor/tosyntaxanalyzernl.cpp:100–105` and `src/tools/toworksheet.cpp:2245–2254`. Turn off **A blank line ends the statement at the cursor** and use explicit terminators as a workaround. Track as a known issue for the dialect lexer change. No additional alpha.12 hold. Check both sides of the gap for a continuation, keep the full predicate or refuse, and underline the range F9 will use. [Four editors and probe results](/tmp/astra-editor-research-wGnSsLpW/F9-editor-review.md) include DBeaver’s [cursor test](https://github.com/dbeaver/dbeaver/blob/44090eae32187167acf7898cdc92cf7c5c7e8e77/test/org.jkiss.dbeaver.test.platform/src/org/jkiss/dbeaver/model/sql/parser/SQLScriptParserTest.java#L995-L1024).

**Follow-up on the new smoke tests · December 17.** The pass 37 production file hashes still match. Two assertions added afterward disagree with the selected SQL when blank-line termination is off. These are test corrections within this round. Keep the dialect lexer migration separate, before the result store.

- At `src/main/tosmoketestrun2.cpp:1014–1021`, SELECT 54 lacks a terminator. With blank lines allowed inside SQL, the selection includes SELECT 55 on Oracle, PostgreSQL and MySQL. Add a semicolon after `%2%3` if the aim is the same two boundaries in both modes. Alternatively assert the combined text when the preference is off.
- At `src/main/tosmoketestrun2.cpp:1090–1097`, without a blank-line boundary the MySQL routine spans the remaining text and retains the final semicolon. `src/parsing/toscriptsplit.cpp:536–542,872` keeps semicolons for a unit. Expect `routine.trimmed()` for the off case, or put the routine under an explicit delimiter and test that boundary separately.

I used the exact input and expectations in the offscreen Qt probe. The original checks passed four of eight combinations. Adding the SELECT 54 semicolon and preserving the last semicolon in the routine expectation passed all eight. See `/tmp/astra-pass37-check-lmv5IFii/observed.txt` and `pending.txt`. I made the changes only in my probe. The five live suites and old-code controls are Fable's runs.

**Verdict.** Hold `42536d6f` for findings 1, 2 and 3. The working changes in `checked.txt` pass all five examples with both values of BlankLineEndsStatementBool. Once those fixes are in the candidate, pass 36 presents no remaining defect blocker. No release authorization is implied. Verify the candidate and its installed packages per `RELEASING.md:133–153`. The new result store is outside these five findings.

| Pass 36 | Previous release `18754ef2` | Committed `42536d6f` | Gate at that commit |
|---|---|---|---|
| 1. Nested END | Partial. Alpha.11 split the block and could isolate UPDATE. On the reported COMMIT inside IF FALSE, it returned the first line, BEGIN. | Returned standalone COMMIT under the default preference. A newly executable transaction command. | Block |
| 2. Format | No. Formatting could target the wrong range, but both statements kept their separator. | Two statements became one. Also lost MySQL // in the custom delimiter case. | Block |
| 3. Trailing block comment | Partial. The default could select both queries. With blank-line termination off, End on the first line selected only 10. | The same position selected the next query, 20, in both settings. The working off case regressed. | Block |
| 4. Step after inline comment | Yes for failure to step through each statement. Default went straight to 30. With the preference off it grouped 10 and 20. Neither visited 20 as a separate step. | 10 then 30. The exact sequence changed, but stepping separately through 10, 20, 30 already failed. | Inherited limitation. Defer if still open. |
| 5. PostgreSQL CRLF | Yes. The dollar-quoted query lost the closing quotes with both LF and CRLF. | LF fixed, CRLF still truncated. | Inherited. Defer if still open. |

**Pending fixes.** The offscreen checks now return the full controlled block, retain two statements after Format, keep the first query on its trailing comment, visit 10 then 20 then 30, and retain the closing dollar quotes under CRLF. The standalone splitter test also passed. No known-issue entry is necessary for a defect fixed in the shipping candidate. If 4 or 5 remains open, carry it into the next alpha as above.

**Evidence.** `/tmp/astra-alpha12-gate-8cSLYc1d` contains `a11.txt`, `a12.txt`, `pending.txt`, `checked.txt` and `pending.diff`. The harness extracts the cursor lookup, sanitizer, Format replacement and Step movement from each revision and builds each version's own splitter. It uses the same Qt 6/QScintilla and existing formatter libraries across revisions. It compares the SQL selected for execution without sending it to a server. These are source-based comparisons, not runs of three installed packages. See `src/editor/tosyntaxanalyzernl.cpp:61–118` and `src/tools/toworksheet.cpp:2105–2117` at alpha.11 and the pass 36 locations at `42536d6f`. No source edits, commit, installation or push by Astra.

### Pass 36 · Review of `a2d3afb5` and `42536d6f` · December 17

**Hold the push.** The pass 33–35 reproductions now pass, including slash positions, ordinary trailing comments and LF dollar quoting. The revised result-store transaction order in `42536d6f` is accepted. The default blank-line rule is still capable of selecting a valid command from a block that would never execute it.

**1. High · A command after an inner END can run by itself.** With the default preference and no selection, place the cursor on COMMIT.

```sql
BEGIN
 IF FALSE THEN
   BEGIN NULL; END;

   COMMIT;
 END IF;
END;
/
```

The Qt probe returned exactly `COMMIT`, first word COMMIT, `none=0`, `refused=0`. With blank-line termination off it returned the entire block. The server may reject the incomplete prefix if the cursor is there. F9 on COMMIT never sends that prefix. The conditional is gone and the standalone command can commit earlier work on the worksheet session. I checked the dispatch path at `src/tools/toworksheet.cpp:2246–2255,1438–1469,1775–1784,1830–1833`. I did not execute COMMIT.

`src/parsing/toscriptsplit.cpp:416–429,603–611` recognizes an END suffix without knowing which block it closes. `src/editor/tosyntaxanalyzernl.cpp:115–151` then selects the separate suffix. I also got a standalone SELECT from a MySQL procedure after a nested END. Preserve nesting through the outer boundary or refuse an uncertain fragment. Cover inner anonymous blocks, local subprograms and a CASE expression ending in END. Check F9 from both sides and Step. Use a harmless marker inside an unreachable branch and verify that no inner statement is sent independently. A dedicated test session with a pending row and a second observer could also prove that the row remains private.

**2. High · Format removes the separator between statements.** `src/editor/tosyntaxanalyzernl.cpp:141–151,253–281` gives the editor a source range including the terminator and executable SQL without it. `src/editor/tosqltext.cpp:358–368` formats the latter and replaces the former. I linked the actual formatter and applied the editor replacement operations to QScintilla. Formatting the first query in `select    10; select 20;` produced `SELECT 10 select 20;`. The splitter counted two statements before and one afterward. The same happened on adjacent lines, on Oracle with FROM dual, and with MySQL `DELIMITER //`. Both preference values reproduced it.

Keep the original terminator outside the replacement or preserve it explicitly, including custom delimiters. Check the resulting editor text, number of statements, the next F9 and a single Undo. The negative Format tests at `src/main/tosmoketestrun2.cpp:928–940` and `src/main/tosmoketestrun5.cpp:1841–1850` cover empty or refused input. Add a successful edit.

**3. High · A trailing block comment spanning lines still selects the following query.** Press End on the first line of this PostgreSQL buffer.

```sql
SELECT 10; /* ten
 still ten */
SELECT 20;
```

Both preferences returned the comment followed by `SELECT 20` with first word SELECT. A nested PostgreSQL comment on the first line (`/* a /* b */ c */`) also selected the following query. `src/parsing/toscriptsplit.cpp:617–630` skips only a simple same-line comment. Otherwise it begins the following statement's span there. `src/editor/tosyntaxanalyzernl.cpp:119–132` then chooses that span. Track trailing comments through the real comment state, including PostgreSQL nesting. Keep executable MySQL comments distinct. Check the first line, continuation, and actual next query. The ordinary one-line comment control passed.

**4. Medium · Step skips the middle statement after an inline comment.** In `SELECT 10; /* ten */ SELECT 20;` followed by `SELECT 30;` on the next line, the first Step moved straight to the line containing 30. The second selected 30. Without the comment the sequence was 10, 20, 30. `src/tools/toworksheet.cpp:2281–2308` tries the slash as the first nonspace character. The lookup correctly maps it back to the first query, then the loop advances a whole line. Advance by the next splitter span, including refusal, so Step cannot silently skip a query. Verify the sequence in Messages under both settings, including a last pair with no following line.

**5. Medium · Windows line endings reintroduce the PostgreSQL dollar-quote truncation.** With CRLF between these lines, F9 on the second line returned only the opening line and `SELECT 30`.

```sql
SELECT $$
SELECT 30;
$$;
```

The LF version retained the inner semicolon and closing dollar pair. A CRLF function body with blank lines failed too. `src/editor/tosyntaxanalyzernl.cpp:88–89,116–117,147–151` removes CR when building the editor line list, then compares it with a splitter first line that still ends in CR. The prefix comparison fails, so `:267–282,300–313` falls back to style-based trimming. Use an explicit splitter indication for transformed commands or compare consistently without changing positions or literal text. Test exact SQL for LF and CRLF, including a custom delimiter and an Oracle EXEC control.

**Other checks.** Step reached the ambiguous MySQL query and refused on the next invocation for both LF and CRLF in the probe. Oracle alternative quotes with blank lines and the shared-line slash with CRLF passed. Explain without a selection reaches the common refusal guard. Shift+F4 (Show SQL ID) at `src/tools/toworksheet.cpp:311–315,2697–2702` still computes an ID for empty SQL on refusal. A small follow-up should return on `none` and show the reason. This is separate from F4 Describe.

**Evidence.** `/tmp/astra-pass36-e1W0eSnh` contains the commit diff, hashes and results. From the checkout, run `bash /tmp/astra-pass36-e1W0eSnh/review.sh` then `bash /tmp/astra-pass36-e1W0eSnh/extended.sh`. `review.txt` covers previous examples. `extra.txt` has the nested block, Step, Format and CRLF results. These are offscreen Qt 6/QScintilla tests of the extracted editor methods, actual splitter, formatter and Step movement with database dispatch omitted. I did not run the full window, database suites, sanitizers or other operating systems. Five focused binaries rebuilt and passed. My complete CTest rerun passed 207/207 in 13.86 seconds with private settings and local sockets available (`retry.txt`). The first restricted run had settings and socket failures.

### Pass 35 · Pass 34 fixes in the working tree over `e6bf4fe9` · December 16

**Hold acceptance.** The four pass 34 examples are resolved in this snapshot. The first query, adjacent queries, both MySQL modes and refusal, the standalone SET, the sunflower and the gap now behave as intended. Format checks `none` before editing (`src/editor/tosqltext.cpp:316–328`). The tests now exercise both preferences, Step and Format. I accept the transaction decision cutoff in `docs/RESULT-STORE.md:391–399,435–442`. These are new cases found while checking the same paths.

**1. High · An Oracle slash can reverse the selected range or truncate a block.** Put the cursor inside the second SELECT, without a selection. Both preference values reproduce this with the default QScintilla highlighter.

```sql
SELECT 10 FROM dual; SELECT 20 FROM dual
/
```

I measured positions 21 through 1. The extracted `currentStatement()` threw `std::bad_alloc`. The first probe terminated. A second caught the exception to record both settings. I did not establish how the full application handles that exception. The first query works, as does a standalone second query or adding a semicolon before the newline. Replace the second query with `BEGIN`, then ` NULL;` and `END;` on separate lines before the slash. The returned block ends at the E of END.

`src/parsing/toscriptsplit.cpp:423–430,480–483,568–571` closes on the previous line but uses the length of the slash line for the end column. `src/editor/tosyntaxanalyzernl.cpp:150–158,257–268` uses it on shared lines and allocates from the reversed interval. Compute the end on the actual last SQL line. Keep the script continuation mark separate. Refuse invalid intervals before reading text and handle that refusal at every caller. Test exact SQL, positions and the Execute action for both controls and both failing cases, including an indented slash.

**2. High · A blank line inside quoted text can turn the contents into an independent query.** With blank-line termination on, put the cursor on the middle SELECT in PostgreSQL.

```sql
SELECT $$

SELECT 30;

$$ AS script;
```

The returned SQL was just `SELECT 30` with first word SELECT. With the preference off I got the complete outer query. I also saw the inner SELECT alone inside a PostgreSQL function body. The same risk arises when stepping through a script. This is different from deliberately selecting the inner SQL. No selection was active.

`src/editor/tosyntaxanalyzernl.cpp:111–126` isolates physical lines before the splitter can recognize an open literal. The margin duplicates this at `src/editor/tosqltext.cpp:1026–1048`. Make blank lines separators only where the dialect permits a boundary. Preserve quoting, comments and compound bodies in that decision. If the enclosing statement cannot be established, refuse. Test both settings with the dollar string, a function and a block comment. Assert that the embedded query never runs alone. In the block comment case the probe returned inner text with an empty first word, which the worksheet guards at `src/tools/toworksheet.cpp:1465–1469`. I am not claiming execution of that comment.

**3. High · F9 at the end of an inline comment chooses the next query.** With either preference, press End on line one of this text and invoke Execute without a selection.

```sql
SELECT 10; -- ten
SELECT 20;
```

Column 10 returned `SELECT 10`. Columns 15 and 17 returned the comment followed by `SELECT 20`, with first word SELECT. A trailing `/* ten */` also chose the following query. `src/parsing/toscriptsplit.cpp:573–588` starts the next span at the comment. `src/editor/tosyntaxanalyzernl.cpp:128–158` then puts the cursor in that span. `src/tools/toworksheet.cpp:2246–2255,1783,1830–1833` uses the selected SQL. Treat a trailing comment on the completed statement's line as belonging to that line, or refuse there. Keep the documented behavior for a leading comment on its own line. Test Execute at End, Step from the first query, and the leading-comment control. Check what reached Messages.

**4. Medium · The cursor path changes SQL the splitter already got right.** For PostgreSQL with either preference and no blank lines, this example loses the closing dollar quotes and the inner semicolon.

```sql
SELECT $$
SELECT 30;
$$;
```

The splitter kept the inner semicolon and both dollar pairs. The editor returned only the opening line and `SELECT 30`. A SQL function ending the same way also lost its closing pair. For MySQL, place `DELIMITER //` on a line, then `SELECT 10// SELECT 20//` and then `DELIMITER ;`. The splitter returned `SELECT 20` for the second query. The editor returned `SELECT 20//`. See `src/parsing/toscriptsplit.cpp:590–598,618–625,684–691` and `src/editor/tosyntaxanalyzernl.cpp:150–159,284–315,358–396`. Keep source selection positions separate from executable SQL. Use the dialect's terminator decision for SQL sent to the provider. Preserve the existing handling of client commands and PL/SQL. Add comparisons of the actual text for both dialects.

**Test note.** `src/main/tosmoketestrun5.cpp:1806–1812` passes if nothing was logged for the backslash-escape control. If the intent is to prove a merged statement, assert that the chosen text includes both identifiers before dispatch, or check for a single combined attempt. If refusal is acceptable, require its explicit reason. Keep the separate no-dispatch check for unknown mode.

**Evidence.** `/tmp/astra-pass35-ejyzQQK0` contains `checked.txt`, `draft.diff` and the offscreen reproductions. From the checkout, `bash /tmp/astra-pass35-ejyzQQK0/review.sh` rebuilds the Qt 6/QScintilla probe against the current splitter and extracted editor methods. See `review.txt` for the exact ranges and text. It sets the dialect, text mode and preference directly. I checked the worksheet call sites and did not dispatch these examples to a live server or run the full GUI. Five independently rebuilt test programs passed (`compile.txt`). Fable's unit and database runs are separate.

### Pass 34 · Pass 33 fixes in the working tree over `e6bf4fe9` · December 16

**Hold acceptance. With the default editor preference, F9 on the first query can execute the second.** I reviewed the changing tree through the revision in `third.diff` and `third.txt`. Line numbers refer to that revision. The original pass 33 examples pass, including the unexecuted SET. The revised blank-line guard and ordinary same-line cases pass too.

**1. High · Default F9 can choose a different statement.** Open this text with no selection and put the cursor inside the first SELECT.

```sql
SELECT 10;
SELECT 20;
```

The Qt probe returned `SELECT 20`. Insert a blank line between the queries and it returns no statement. With only the first query it correctly returns `SELECT 10`. The same wrong choice occurred with the first SELECT spread over two lines and the cursor on the first line. The next statement could change data.

Blank-line termination defaults to true (`src/core/toeditorconfiguration.cpp:126–127`). At `src/editor/tosyntaxanalyzernl.cpp:145–162,246–248` the first editor line is zero, which also means scan the entire buffer. Only the last result is checked for containment. The leading-comment fallback then treats the real first query as a comment and chooses the next one if no blank line intervenes. `src/tools/toworksheet.cpp:2247–2256,1784,1831–1834` passes that SQL on. Find the containing statement before considering an actual leading comment. Give unlimited scanning a distinct value. Test real Execute and Step on first, second and blank lines, with and without the blank separator. Check what was sent. `src/main/tosmoketestrun5.cpp:1744–1745,1757–1799` forces this preference off for the new checks.

**2. High · The default branch can bypass the unknown-mode refusal.** With MySQL mode unknown, repeat pass 33 with blank-line termination on.

```sql
SELECT 10;
SELECT 'C:\' AS path;
SELECT 20;
```

On the last line the probe returned `SELECT 20` with no refusal. On the middle line it returned the path query with no refusal. With the preference off the last line correctly refuses. `src/editor/tosyntaxanalyzernl.cpp:129–148,170–175,235–248` cuts each line at the apparent final semicolon before the mode-aware splitter sees it. A detached final line looks unambiguous even when it may still be inside a string. Determine ambiguity over the full contiguous input before narrowing to a statement. Exercise both preferences with unknown mode and both known backslash modes. An unrelated `SET SESSION sql_mode='';` alone in a fresh editor also returned no statement under the default (`:214–222,493`). Check that users can actually run the SET recommended in the refusal. Cover MySQL SET separately from Oracle SQL*Plus commands.

**3. Medium · Same-line offsets truncate SQL after a supplementary character.** With blank-line termination off, put the cursor inside the second SELECT of `SELECT '🌻'; SELECT 20;`. The probe returned `ELECT 20`. Substituting `é` returned `SELECT 20`. `src/parsing/toscriptsplit.cpp:416–427,570–578` counts QString UTF-16 units. `src/editor/tosyntaxanalyzernl.cpp:97–102,117–125,268–271` compares those values with editor columns and passes them to QScintilla. Convert both endpoints and the cursor consistently. Compare exact text and selection for both statements under both preferences. Also settle the gap rule at `:88–102`. Column 12 in `SELECT 10;    SELECT 20;` selected the second query although the comment promises the preceding one. Step still advances by a whole line at `src/tools/toworksheet.cpp:2273–2285`. Test that stepping from the first query visits the second.

**4. Medium · Format can change unrelated text after a refusal.** `src/editor/tosqltext.cpp:316–324,354–364` directly sanitizes the absent statement, bypassing the guard in `currentStatement()` at `:746–755`. The probe followed those two Format calls and got `SELECT 10` as formatter input on both the refused last line and a blank line. The replacement code edits that first range if the formatted output differs. Use the guarded lookup and return on `none` before formatting. Test with a visibly unformatted first query and check unchanged text, selection and undo history. I checked the input to Format and did not perform the edit.

**Result store · Accept the action order and session-loss policy.** `docs/RESULT-STORE.md:109–126,372–399` addresses the two design concerns. Correct one conflicting instruction at `:435–438` that still queues Commit or Rollback in Finishing. Once step 5 freezes the action under the lock, refuse late requests as `:391–395` says. Preserve the Paused and Skipping rules at `:449–460`. Test both sides of the cutoff, including the queued Rollback with a notification. This is design review only.

**Evidence.** `/tmp/astra-pass34-EDZTvMsv` contains the snapshots, source and results. `third.sh` and `thirdresult.txt` use the revised splitter and extracted editor methods in offscreen Qt 6/QScintilla with the MySQL dialect, preference and mode set by the probe. I tested SQL selection separately from dispatch. The earlier draft selected both ordinary same-line queries. Qt QMYSQL executed both harmless SELECTs in one call on disposable MariaDB 12.3.4 (`pair.txt`). The latest revision selects the intended one in that ASCII example and refuses the ambiguous same-line suffix. The earlier blank-line fallback is fixed too. Five focused tests passed on the initial draft (`compile.txt`). I did not run the full application suites or the final controls.

### Pass 33 · Pass 32 fixes in the working tree over `1e1c56d8` · December 16

**Hold acceptance. F9 can select line one after telling the user nothing will run.** The REINDEX and conditional SET reproductions pass. The fixture now guards both INSERT and DROP. The review covers the uncommitted snapshot identified by `checked.txt` and `draft.diff` below. Fable's full suites, forced fixture checks and old-code controls are separate.

**1. High · A refused F9 turns into real SQL from the first line.** With blank-line termination off and unknown MySQL mode, put the cursor on line three of this buffer without selecting anything.

```sql
SELECT 10;
SELECT 'C:\' AS path;
SELECT 20;
```

`src/editor/tosyntaxanalyzernl.cpp:87–102` correctly detects an undecided region and emits the refusal. It then returns a default statement. `src/core/tosyntaxanalyzer.cpp:45–52` initializes that range to 0–0, which is also a valid first line. `src/editor/tosqltext.cpp:746–753` unconditionally sanitizes it. `src/editor/tosyntaxanalyzernl.cpp:224–245,260–262` reads SQL from those positions. In the offscreen Qt 6 probe the warning fired and the returned statement had first word SELECT and SQL `SELECT 10`. With NO_BACKSLASH_ESCAPES known the same cursor returned `SELECT 20`. A cursor on an empty line after `SELECT 10;` also returned the first line, even with known mode. `src/tools/toworksheet.cpp:2240–2249` passes that result straight to query. The first line could be a change. I stopped at selection, with no SQL execution.

Give no statement or refusal a distinct representation. Check it before sanitizing and at each consumer, including Step and Explain. Return before stopping another result, altering selection or replacing the refusal with the empty-line message (`src/tools/toworksheet.cpp:1449–1462,2251–2275`). Test actual F9 with the mode forced unknown and a harmless identifiable first statement. Verify zero dispatches and the original message, then test a blank line, an ordinary first-line selection and the known-mode control. The new smoke check at `src/main/tosmoketestrun5.cpp:1742–1762` checks only ranges under known modes.

**2. Medium · An unexecuted SET earlier in the buffer can still override the tab for F9.** Replace just the first line above with `SET SESSION sql_mode='';`. Leave it unexecuted. With the tab already in NO_BACKSLASH_ESCAPES, F9 on the last SELECT returned the path query and SELECT 20 together. `src/editor/tosyntaxanalyzernl.cpp:87–96` now supplies the right starting mode, but `src/parsing/toscriptsplit.cpp:359–376,439–449` predicts preceding SET effects for the entire editor. The same issue applies to an earlier literal SET when the initial mode is unknown. Use the tab's current mode throughout the cursor-only scan. Keep mode changes for scripts that actually execute those statements in order. Compare the returned SQL, not only its line numbers.

**Result store · Decide once before ending any transaction.** The new order correctly reserves the session through step 5 for both Complete and Partial. At `docs/RESULT-STORE.md:367–384,396–404,420–445`, step 4 can still commit a no-ID transaction before a waiting Rollback is considered in step 5. The current provider does that commit at `src/connection/toqpsqlconnection.cpp:350–378`. I tested `SELECT pg_notify('review','result')` with another backend listening. No transaction ID was assigned in either run. Commit delivered the notification, Rollback did not. A waiting Rollback must take priority over this automatic commit too. Make step 4 classify a successful transaction without ending it. Freeze the selected action atomically before any commit, including the no-ID one, then run it once. Disable Cancel and refuse any new action after this cutoff, even while Finishing. Test Rollback on a no-ID notification, a normal completion control, and a late request while commit is in flight. Do not promise that a lost commit reply means nothing is uncertain for notification delivery.

**Result store · Session loss is a last resort.** At `docs/RESULT-STORE.md:104–120` I accept retiring an unusable connection if the already-sent result cannot be handled within the memory bound. Keep this distinct from Stop and from a missing capability known before execution. Do not claim the statement never completed or that every effect disappeared. With an explicit transaction, one earlier insert and a savepoint, I sent an INSERT RETURNING nextval via libpq and consumed no result. Before disconnect the observer saw the sequence advance and the backend idle in transaction. Once the backend disappeared, the observer saw zero rows but the sequence was still advanced. This models the disconnect path, not an actual refusal of single-row mode. Report loss of the session and pending transactional work, with execution or other effects unconfirmed. Limit rollback guarantees to transactional changes. Test the actual failure injection with earlier work and a second backend, verify no replay, no pooled reuse and bounded memory. See PostgreSQL's [sequence behavior](https://www.postgresql.org/docs/18/functions-sequence.html) and [notification delivery](https://www.postgresql.org/docs/18/sql-notify.html).

**Verified fixes and test notes.** The five independently rebuilt test targets passed. The original four PostgreSQL insert controls retained the row. On separate backends, REINDEX with 0, 'off', FALSE and OFF rolled back cleanly. A genuine concurrent build persisted. The original MySQL executable comment and unknown-at-entry examples now defer the ambiguous suffix and split correctly when supplied the actual mode. The known-mode F9 example passed. The fixture at `src/main/tosmoketestrun7.cpp:429–442,576–585` gates changes on creation and cleans up outside the listing branch. Please keep Fable's planned failure controls. A simulated create failure skips CREATE entirely, so verify the absent INSERT and DROP independently. Two minor test fixes remain. Validate the positive numeric baseline as well as the result for the concurrent build at `src/main/tosmoketestrun5.cpp:1110–1117`. Move the summary at `tests/sqlwritestest.cpp:117` below the new cases so a failing option cannot print “all checks passed” first.

**Evidence.** `/tmp/astra-pass33-X9EHc2vk` contains `build.sh`, `recheck.sh`, `probe.sh`, `f9.sh`, `run.sh`, `session.sh` and their supporting files. From a matching checkout run the first four with Bash, then the two isolated PostgreSQL checks. See `compile.txt`, `results.txt`, `f9.txt`, `pg.txt` and `session.txt`. The F9 probe uses real Qt 6 and QScintilla, the extracted analyzer branch, default statement constructors, currentStatement and sanitizer. It supplies the tab mode, captures the warning and uses an offscreen editor. It does not run the full TOra window. The provider probe uses the same adaptations as pass 31. I did not run the five full suites, sanitizers or other platforms. No tracked source changes, push or installation.

### Pass 32 · Review of `1e1c56d8`, `d77d9828` and `2f35983f` · December 16

**Hold the push.** The original high-priority examples from passes 30 and 31 now pass my checks. Please fix the Statistics Manager fixture before rerunning it. Three narrower production issues and two stage 1 decisions remain below.

**1. High · A failed Statistics Manager setup can modify and drop a table the test did not create.** `src/main/tosmoketestrun7.cpp:429–438,459,503–511,541–547`. The name uses only the process ID. If CREATE fails because that table exists, the loop still attempts an INSERT. The later failure branch reports the setup error but falls through to DROP when the list loaded. The reverse failure also exists. If CREATE succeeds and the list fails to load, cleanup is skipped. `otherSession` commits successful commands (`src/main/tosmoketestdata.cpp:13–41`).

Use a random suffix as for the role, stop on CREATE failure, and register cleanup only after confirmed creation. Keep that cleanup outside the list-success branch. Check the exact schema. Force the same name against a disposable table with a sentinel row and verify that the test fails without touching it. Then fail listing after successful creation and verify cleanup. This is a source finding. I did not run a collision against anyone's table.

**2. Medium · Nonconcurrent REINDEX can still take effect immediately with Auto Commit off.** `src/parsing/tosqlwrites.cpp:106–116,122–131` reduces both a number and a quoted option to `?`. `src/core/topgstatement.cpp:176–189` recognizes only bare FALSE and OFF as false. `src/connection/toqpsqlconnection.cpp:402–433` therefore bypasses BEGIN from idle and refuses valid transactional work on a busy transaction.

| Option on `REINDEX (...) INDEX idx` | Provider began transaction | Index file change persisted |
| --- | --- | --- |
| `CONCURRENTLY FALSE` or `CONCURRENTLY OFF` | yes | no, rolled back |
| `CONCURRENTLY 0` or `CONCURRENTLY 'off'` | no | yes, already permanent |

On PostgreSQL 18.7, a second backend checked `relfilenode`. The harness rolled back whenever a transaction remained. In a separate explicit BEGIN control, both 0 and 'off' succeeded, changed the file and restored the original on rollback. The positive control 1 failed with 25001. Preserve the Boolean value and option position in the shared PostgreSQL decision. Do not treat an unknown value as permission to bypass BEGIN. Exercise the real grammar path, including the 0/1 pair. `tests/pgstatementtest.cpp` tests the separate fallback tokenizer. This is a transaction semantics issue. The test showed an index rebuild, not lost table rows.

**3. Medium · F5 misses a mode change in a MySQL executable comment.** `src/parsing/toscriptsplit.cpp:128–151,424–440` keeps the wrapper when looking for a SET at the beginning. It never marks the rest undecided. The provider's subsequent refresh cannot repair an already fixed list at `src/tools/toworksheet.cpp:2329,2359–2379`. Start from empty mode and run this as one script.

```sql
/*!40101 SET SESSION sql_mode = 'NO_BACKSLASH_ESCAPES' */;
SELECT 'C:\' AS path;
SELECT 2;
```

MySQL 8.4.13 and MariaDB 12.3.4 both set the mode and returned the two results. The compiled splitter predicted no change, produced two statements total and merged the two reads. Treat a conditional mode change as unknown, since the server decides if it runs. Use the existing post-execution split. Test applicable and inapplicable versions and compare exact SQL and line ranges.

**4. Medium · Unknown at entry and F9 still select the wrong boundaries.** `src/parsing/toscriptsplit.cpp:290–317,350–365,433–440` only sets `unsure` when entering unknown from known. Starting with `ModesUnknown` and replacing the SET above by `SELECT 0;` produced the same merged reads, without an undecided flag. Even a first-statement disagreement can fall back to `first.statements` when `agreed == 0`. Compare all four readings from entry when unknown. Return an undecided region at the first disagreement and stop visibly if still unknown. Ensure single-statement callers also honor that flag.

At `src/editor/tosyntaxanalyzernl.cpp:72–93` the analyzer still uses the login mode. `src/tools/toworksheet.cpp:2230–2239` uses that range for F9. With blank-line termination off, set NO_BACKSLASH_ESCAPES on the tab, then replace the editor with only the two SELECT lines above. No unknown SET is present. The compiled `splitUnrun` returned one range under login mode and two under the tab mode. Feed the pinned mode into the editor or recalculate at execution. `src/editor/tosqltext.cpp:997` supplies zero for the margin even if the login has a different mode. D5d understates this as limited to undecided script tails. I did not press F9 in the GUI.

**Closed examples.** Both ANSI_QUOTES decisions now match the servers. The normal SET, comment, quoted system variable, expression, restore, user-variable and routine-label probes passed. EXECUTE now refreshes on the non-query path. Fable supplied the live prepared SET test. In the two-backend PostgreSQL rerun, the prior insert survived all four cases from pass 31, the view with the alias was invisible before Commit and absent after Rollback, and both failed-transaction commit paths reported the rollback. The assistant now reports the worksheet's own successful Auto Commit before considering the earlier transaction flag (`src/assistant/toassistanttools.cpp:2819–2825`). I reviewed that path and its smoke step in source. Fable's controls cover the earlier behaviors. The observer identity and per-tool coverage gaps in D5e remain as listed.

**Result store design.** I support the direct libpq path with binds, no automatic retry and the four preferences. Settle two points before stage 1.

- `docs/RESULT-STORE.md:103–108,658–664` explicitly falls back to buffering the whole result when single-row mode fails. This defeats the memory bound before a quota can help. Specify a bounded failure path with no replay. If streaming cannot start once sent, account for a possible write, stop or retire the session safely and report the actual transaction outcome. A log entry alone is insufficient. Inject failure and measure the whole process. Tell the user when the native path is unavailable before execution.
- `docs/RESULT-STORE.md:346–366,390–422` releases the reservation before Auto Commit and specifies waiting Rollback priority only for Complete. Keep ownership through the chosen transaction action. Define that priority for Partial as well, including a Rollback requested while skipping. Test a competing command at the decision point and a failed commit before publishing the single final outcome.

**Evidence.** `/tmp/astra-pass32-9GAymNmY` contains the checked file hashes, five rebuilt unit targets' output, the splitter and lexer comparisons, extracted provider methods, live results and standalone controls. The reviewed files matched the subsequent commit. From the matching checkout run `build.sh`, `probe.sh` and `recheck.sh` in that order with Bash. `run.sh`, `controls.sh` and `mode.sh` use isolated local test containers. Outputs are `compile.txt`, `results.txt`, `pg.txt`, `control.txt` and `modes.txt`. Same provider harness limits as pass 31. I did not rerun the full application suites, sanitizers, Windows or macOS. The five full suite counts and old-code runs are Fable's. No source changes, push or installation.

### Pass 31 · PostgreSQL DDL draft over `a951de3c` · December 16

**Hold acceptance.** These line numbers refer to the uncommitted snapshot while the suite ran. The two-session checks below reproduced twice on PostgreSQL 18.7. They cover the draft provider's transaction decisions, not an end-to-end GUI run. Pass 30's MySQL findings remain separate.

**1. High · A rejected command can undo an earlier insert while Commit returns normally.** At `src/connection/toqpsqlconnection.cpp:423–424,446–454`, `outsideOnly` returns before the savepoint path even if the session already has work. The command still goes to the server (`src/connection/toqpsqlquery.cpp:71–89`). On error `src/connection/toqpsqlconnection.cpp:594–608` has no guard to restore. At lines 642–669, `commit()` knows about the aborted state but uses it only to restore the schema. The driver can report a successful command when the transaction actually rolled back. `src/tools/toworksheet.cpp:1114–1128` treats the normal return as success.

With Auto Commit off, start from a committed empty `t(i integer)`. Insert 1, execute the command in the table, then press Commit. Each test starts over. The observer read the count on a distinct backend.

| Command after the insert | SQLSTATE | Savepoint | Commit returned normally | Rows in other session |
| --- | --- | --- | --- | ---: |
| `CREATE INDEX idx ON t(missing)` | 42703 | yes | yes | 1 |
| `CREATE INDEX CONCURRENTLY idx ON t(i)` | 25001 | no | yes | 0 |
| `VACUUM t` | 25001 | no | yes | 0 |
| `CREATE INDEX idx ON t(i)` | success | yes | yes | 1 |

This unguarded route predates the draft. It now matters after ordinary DDL too. Refuse genuine outside-only work locally if a transaction is open. Tell the user to finish the transaction first. Preserve earlier work without committing it. Also report a failed transaction that actually rolls back on Commit. Test the button and typed COMMIT, with earlier DML and with earlier DDL. Verify the observer sees nothing before Commit, sees the earlier work afterward, and sees no unwanted index. Test the commands from idle too.

**2. High · An alias can make ordinary DDL permanent with Auto Commit off.** `src/core/topgstatement.cpp:148–159` looks for CONCURRENTLY anywhere in CREATE, DROP or REINDEX. From idle run `CREATE VIEW v AS SELECT 1 AS concurrently`. The real lexer produced `CREATE VIEW ? AS SELECT ? AS CONCURRENTLY`. The provider bypassed BEGIN at `src/connection/toqpsqlconnection.cpp:423`. The observer saw the view immediately and still saw it after Rollback. The worksheet at `src/tools/toworksheet.cpp:1380–1393` and assistant at `src/assistant/toassistanttools.cpp:3864–3884` also rely on the distinction.

Match the command and the permitted position of the modifier. Keep the token structure for REINDEX options. Use the same decision for the provider, worksheet and assistant. Add the view case, actual CREATE UNIQUE INDEX CONCURRENTLY, DROP INDEX CONCURRENTLY and REINDEX controls. Check that the view is visible to its creator only, then disappears on rollback.

**3. High · Assistant tells the user that committed DDL can still be rolled back.** Trace `execute_statement` with Auto Commit on, no previous transaction, and an ordinary CREATE TABLE. `src/assistant/toassistantsession.cpp:733–738` anticipates the commit. `src/tools/toworksheet.cpp:1321–1341,1380–1387,2039–2057,2083–2098,2113–2129` commits before the callback. But `src/assistant/toassistantsession.cpp:804–838` computes `transactionEnded` only when a transaction previously existed and reports that nothing was committed. `src/assistant/toassistanttools.cpp:2786–2791,2809–2827` then returns `committed: false` because ordinary PostgreSQL DDL no longer commits implicitly. With work already pending it can instead return unknown for TOra's own successful commit.

Carry the actual commit outcome through the callback to the activity text and tool response. Test Auto Commit on/off, pending work, and an injected commit failure. Compare the answer with a second session. Keep the assistant's separate script path distinct. For genuine outside-only commands the consent message at `src/assistant/toassistantsession.cpp:746–747` should not promise that PostgreSQL commits preceding work.

**Smoke checks need tightening.**

- `src/main/tosmoketestdata.cpp:13–41` returns error text as a value. At `src/main/tosmoketestrun7.cpp:491–515`, before `0` and after `error: ...` passes ANALYZE. An invalid REINDEX baseline followed by any positive number can pass too. Require successful numeric reads on both sides, positive file IDs, and the intended schema. The capitalized table control at lines 519–534 passes when `operate` fails for any reason. Check eligibility independently and fail missing selection or action when eligible.
- `src/main/tosmoketestrun7.cpp:669–676,724–734`. A failed CREATE plus an existing same-name fixture can lead to operating on a role the step did not create. A failed observer can instead become a successful skip. Use a fresh unique name, require successful creation before touching it, and only skip for a confirmed missing prerequisite. Check cleanup. Give unexpected dialogs a timed failure at lines 697–723.
- `src/main/tosmoketestrun5.cpp:912–969`. Check the return values of `ran` and `ended`. Verify the index from its creator before rollback and capture the expected error for the missing column before clearing the message. Omitting either index attempt can currently satisfy that subcase. Restore coverage of a user-issued BEGIN followed by DDL.
- `otherSession` borrows from the same pool. The new catalog checks are useful, but after the tool returns its loan a later borrower can get the same backend. For the stated independent-session test, hold an observer loan through the operation, record distinct backend IDs and check again after tool completion.

**Evidence.** `/tmp/astra-pass31-jxw5t5da` holds `snapshot.diff`, `functions.inc`, `test.cpp`, `extract.py`, `build.sh`, `run.sh` and `qt.txt`. The harness extracts beforeStatement, afterStatement and commit, adapting the lock to a single caller with its own Qt connection. It uses TOra's real lexer and transaction classifier, Qt QPSQL and libpq, with unrelated schema and connection-loss hooks stubbed. The output file contains both runs. The logged `failed` flag is sampled before the forward-only Qt query is destroyed. Judge persistence by the second session's counts after Commit. Items 3 and the smoke checks are source review. Fable's suite result is pending at review time. No source changes, push, or installation.

### Pass 30 · MySQL at `b479ee5d` and PostgreSQL design follow-up at `a951de3c` · December 16

**Hold MySQL acceptance.** The direct `NO_BACKSLASH_ESCAPES` example from pass 25 is fixed with a fresh mode. The compiled classifier returns read for that mode and for unknown, write under default escaping. Two other cases can still commit pending work. The PostgreSQL DDL work in progress is outside this review.

**1. High · A read can commit, and an update can miss Auto Commit, with `ANSI_QUOTES` alone.** At `extlibs/mysql-grammar/MySQLLexerBase.cpp:223` and `extlibs/mysql-grammar/MySQLLexer.g4:3639–3643`, a backslash can consume the closing double quote of an identifier. `src/parsing/tomysqlparse.cpp:28–34,42–48` sets the modes, but token preparation cannot restore lost boundaries. See `src/parsing/tosqlwrites.cpp:127–133` and both commit paths at `src/tools/toworksheet.cpp:1375–1384,1678–1681,2068–2071`.

```sql
SET SESSION sql_mode='ANSI_QUOTES';
WITH x AS (SELECT 1 AS "C:\", 2 AS ") update") SELECT * FROM x;
WITH x AS (SELECT 1 AS "C:\") UPDATE t SET label = "other";
```

On MySQL 8.4.13 and MariaDB 12.3.4 the first query returned 1 and 2. The second copied the column `other` into `label`, changing first to second. The compiled classifier called the first a write and the second a read. With both flags on it got both right. The existing example at `tests/sqlwritestest.cpp:79–103` lacks a later quote that extends the token. For double quotes, backslash escaping should apply only when both flags are off. Preserve single-quoted string behavior. See [MySQL identifiers](https://dev.mysql.com/doc/refman/8.4/en/identifiers.html) and [MariaDB identifiers](https://mariadb.com/docs/server/reference/sql-structure/sql-language-structure/identifier-names). Add both statements to the unit test and the second-session pending-row check at `src/main/tosmoketestrun5.cpp:1229–1241,1276–1302`, through Execute and a script.

**2. High · The prepared-statement gap in the handoff reproduces on both servers.** `src/connection/toqmysqlquery.cpp:85–89` refreshes on text containing `sql_mode`. `src/connection/toqmysqlconnection.cpp:168–184` caches it. See the session pin at `src/core/tosessionstate.cpp:25–28` and `src/tools/toworksheet.cpp:1061–1082`. Run these individually on one tab.

```sql
SET SESSION sql_mode='';
PREPARE apply_mode FROM 'SET SESSION sql_mode = ''NO_BACKSLASH_ESCAPES''';
EXECUTE apply_mode;
WITH x AS (SELECT 'C:\' AS a, ') update' AS b) SELECT a,b FROM x;
```

Both servers still had empty mode after PREPARE, when TOra refreshes. Both had the new mode after EXECUTE, which misses the refresh. The final read then gets the stale write decision from pass 25. Invalidate the cached mode for indirect changes, including EXECUTE. Refresh on that session once the driver has finished with its results, before classifying subsequent SQL. Use unknown on failure. Check both mode directions with the pending row observed independently.

**3. Medium · F5 can merge or cut statements across a mode change.** `src/parsing/toscriptsplit.cpp:94–121,243–261,432–443` and `src/tools/toworksheet.cpp:1943,2315–2319,2370–2383`. The worksheet splits ahead of execution. Unknown retains the old quote bits for splitting. Run this as one script from empty mode.

```sql
SET SESSION sql_mode=concat(@@session.sql_mode, ',NO_BACKSLASH_ESCAPES');
SELECT 'C:\' AS path;
SELECT 2;
```

The splitter returns two statements, merging the reads. A leading comment, `sql_mode /* path */ =` and a backtick-quoted system variable also fail. Conversely, `SET @sql_mode='NO_BACKSLASH_ESCAPES'` only changes a user variable on both servers, yet the splitter changes its rules. Restoring `sql_mode=@saved_mode` from no escapes to normal can cut `select 'it\'s; done' as value1;` at the internal semicolon while still returning the expected statement count. Assert exact SQL and source ranges. Separate user and system variables. On uncertain changes, split the remainder using the actual mode after execution, preserving DELIMITER and offsets, or stop visibly where readings disagree. Fable's smoke test sets the mode in a separate invocation. F9 also needs the tab's current mode when blank-line termination is off (`src/editor/tosyntaxanalyzernl.cpp:72–93`, `src/connection/toqmysqlconnection.h:77–84`).

**4. Medium · Yes, both assistant helpers have MySQL callers.** See `src/assistant/toassistanttools.cpp:2780–2782,3721–3722` and `src/assistant/toassistantsession.cpp:742,1381–1398`. The defaults at `src/assistant/toassistanttools.cpp:3462–3464,3835–3844,3893–3899` and `src/assistant/toassistanttools.h:608` use Oracle quoting. With normal MySQL escaping, `CALL report_status('it\'s COMMIT time')` simply returned the supplied label on both servers. The compiled `transactionInBlock` reports COMMIT and `mayCommit` adds COMMIT to the routine warning. Pass the dialect and each statement's modes through both helpers. Keep the routine warning, remove the false refusal for the string.

**MySQL evidence.** `/tmp/astra-pass30-A0dsP9a3/` contains `build.sh`, `probe.sh`, `probe.cpp`, `results.txt`, `server.sh` and `server.txt`. From the checkout the first two scripts build the pinned sources against the existing grammar libraries and run the C++ checks. The four rebuilt targets scriptsplit, sqlwrites, mysqlstatement and assistanttools passed. I tested SQL on disposable servers separately. The Auto Commit effects follow from compiled decisions and the worksheet paths. I did not run the GUI or observe TOra committing a row in those new cases. The full suites are Fable's results.

#### PostgreSQL · Follow-up to pass 29, before stage 1

**Bind buffering is confirmed.** `src/connection/toqpsqlquery.cpp:73–87` requests forward-only on both paths. `docs/RESULT-STORE.md:59–87,599–602` needs a decision before the store is built. I compared fresh client processes on Qt 6.12.1, libpq 18.4, PostgreSQL 18.7 with 32,768 rows of 4 KiB each and a 350 ms delay in the final row. Each process checked every row number and the total payload. Peak RSS was sampled before execution and again before consuming row one.

| 128 MiB payload | Peak RSS increase before reading | Time to first row |
| --- | ---: | ---: |
| QPSQL literal, forward-only true | 256 KiB | 1 ms |
| QPSQL prepare, bind and exec, forward-only became false | 134,144 KiB | 396 ms |
| Same Qt connection API with native parameterized libpq send and single-row mode | 512 KiB | 1 ms |

The Qt bind path also grew 16,896 KiB on a 16 MiB result. A store preference cannot bound this allocation. I recommend specifying `PQsendQueryParams` or `PQsendQueryPrepared` with actual binds, immediately enabling [single-row mode](https://www.postgresql.org/docs/current/libpq-single-row-mode.html), checking success, and keeping one reader through the terminal result and final null. Define error handling for an unavailable streaming path before sending where possible. Never replay a sent query. Preserve types, NULLs and values. Test the integrated provider with a delayed tail, Stop, late error, low quota, and a second-session ALTER for bound and literal queries. Start measuring before execution. The native comparison is a feasibility test, not production integration.

**Keep normal worksheet transactions by default.** `docs/RESULT-STORE.md:161–188,310–317`. I would decline the proposed transparent `BEGIN READ ONLY` and retry. It blocks permanent-table writes but allows temporary changes. On the disposable PostgreSQL server, a function advanced a temporary sequence then tried an INSERT into a regular table. PostgreSQL returned 25006. After rollback the table was empty and the sequence had still been called. Rerunning advanced it to 2. `SELECT FOR UPDATE` also returned 25006 without a write. This code indicates [a read-only transaction restriction](https://www.postgresql.org/docs/current/errcodes-appendix.html), and gives no guarantee about replay. See [transaction modes](https://www.postgresql.org/docs/current/sql-set-transaction.html) and [sequence behavior](https://www.postgresql.org/docs/current/functions-sequence.html). If offered separately, make read-only execution explicit, report the actual error, and leave rerunning to the user. Restrict any undo claim to transactional changes. Reproduction and output for both checks are in `/tmp/astra-pg-bind-5Qjri8c7/` (`run.sh`, `measure.cpp`, `pg.txt`).

**Preferences are the right place.** `docs/RESULT-STORE.md:97–99,134–159,629–632` at `a951de3c` now lists all four settings. Label sizes consistently in MiB. State whether the per-result memory preference also controls the page cache after spilling. Distinguish the store budget from the grid's own memory in stages 1–2. Keep already reserved bytes charged across preference changes. Define what happens when the user lowers the total below current usage while another grid is fetching, and test it. Existing results must remain readable. The settings are in the design only.

### Pass 29 · Third result store design at `292f7a92` · December 16

**Proceed with the MySQL NO_BACKSLASH_ESCAPES fix and its review, then the separate PostgreSQL DDL change and tool audit.** I support Fable's architecture, rollout, limits and ownership of the design calls. The ordering and failure cases below still need explicit rules before stage 1. They do not affect the first two changes. No push or release sign-off. Line references are in `docs/RESULT-STORE.md` at this commit.

**The two requested tests.** The savepoint case is already at lines 518–526. Assert that the owner still sees the earlier edit before commit, the second connection sees neither change, and after explicit commit the second sees only the earlier edit. Include the case where the server finished before cancellation. Add the following to lines 518–535 for the new skip choice.

- Hold a large writing result after the limit. Choose Keep Changes, Skip Remaining Rows. Show separate kept and skipped counts. While the skipped count increases, the kept count stays fixed, memory stays bounded and the window responds. Pause after at least one discarded row. **Pause Skipping** must stop local consumption at a safe boundary. Sending a database cancel ends the statement and cannot return to the choice. A blocked read may delay a local pause. Keep real Cancel and Undo available.
- **Mid-skip follow-up from Mark.** Relabel the Stop control **Pause Skipping** in this mode. Acknowledge the pause at a whole-row boundary. No cancel request, rollback, new statement or second execution. Make the incomplete flag permanent on the first discarded row. The choice to store future rows remains possible. Label it **Read Remaining Rows (result stays incomplete)**. Show it only if the store is healthy and storage is permitted by the current budgets. A failed writer cannot be reopened just because free space increased.
- Test each choice in a fresh run of the same ordered 1,000-row writing fixture. Keep rows 1–200, discard 201–700, pause before 701. Assert that the counts stop changing once paused, the UI responds and the provider sent zero cancels. **Continue Skipping** finishes with 200 kept and 800 skipped. **Cancel and Undo** verifies statement rollback and preservation of the earlier edit. **Read Remaining Rows** keeps 1–200 and 701–1,000, for 500 kept and 500 skipped. Show the gap explicitly, including after eviction and reread. Preserve source row numbers independently of the dense index of stored rows. A missing row outside a deliberate gap is still an error. Repeat with no space and with a failed writer to check that the third action is unavailable.
- No branch can restore All Rows eligibility after a discard. Check files and clipboard remain untouched on refusal. Exercise a second pause, a late server error, timeout and close. On successful completion of either reading branch, changes remain pending and invisible to the observer. Suppress Auto Commit and stale queued requests. No SQL replay.

**1. High · Keep exclusive ownership until the transaction action is finished.** Lines 250–279, 298–330 and 498–544. The Rollback precedence at 328–330 is right, but steps 5 and 6 still release the reservation and publish success before Auto Commit. A second caller could take the session, or the commit could fail after success. Freeze the single action under the reservation, stop accepting requests at that point, execute it once on the worker, record its actual outcome and only then release and publish. Separate complete stored rows from statement success. Exercise queued Commit plus Auto Commit, queued Rollback, a refused commit and a competing command at the handoff. Line 288 must say commit outcome unknown on a lost reply, consistent with the notification exception at 291–294.

**2. High · Skip and final-write failure need separate outcomes.** Lines 115–119, 196–212, 254–270, 310–327 and 491–544. Keep Changes ends with an incomplete result and successful SQL pending a decision. Mapping it to Complete allows incorrect export or auto commit. Mapping it to the current failure path undoes the write. Record SQL outcome, transaction state and grid completeness separately. A final flush or close can fail after the driver is released. At that point offer Keep Changes Pending or Undo Statement on a usable session. There is nothing left to skip. Do not apply step 4's automatic rollback to this user choice. On actual server failure recover via the savepoint or owned transaction and say what survived. On connection loss do not promise earlier work survives. If an export is waiting at a modal progress window, let the user reach the paused-result controls or exit the export with the reason. Cover non-worksheet grids too.

**3. The two XID observations remain a heuristic.** Lines 32–35, 148–194, 209–212, 530–532 and decisions 1 and 7. Fable has explicitly accepted the race. There is no atomic guarantee from external sampling. If the requirement is literally never cancel a possible write, treat unknown SQL as potentially writing or obtain advance permission to cancel it. That changes the prompt policy without restricting SQL. If retaining the heuristic, state it as a best-effort classification and remove the one-round-trip guarantee. A failed observer can pause a real read. The normal libpq cancel handle at `src/connection/toqpsqlconnection.cpp:722–751` cannot execute the observation query. Specify a separate, time-bounded SQL observer and two fresh observations. Confirm transactional rollback even if the server had already finished. Say “The statement's transactional changes were rolled back” only after confirmation. [Sequence advances survive rollback](https://www.postgresql.org/docs/18/functions-sequence.html). Remove the unconditional advice to rerun at lines 189–190 and 375–380, particularly after Keep Changes. A new execution can duplicate the work.

**Stage checks.** At lines 64–71 and 536–539 run the memory test with literals and real binds, starting before execution. Keep the grid stationary to isolate driver buffering, then measure the model separately as it grows. The prepared path at `src/connection/toqpsqlquery.cpp:73–87` remains the concern from pass 27. At lines 385–394 verify the original stored count before applying edits and filters. Check the output count against the captured view after transformation. Three stored rows filtered to two must export exactly two. Test a pending edit, add/delete, sort, a missing backing row, and the existing destination and clipboard. An override of the 1 GiB threshold can still produce a complete result.

**Evidence.** I ran a two-session PostgreSQL 18.7 probe in a disposable isolated database. Both observer queries returned NULL on PID 36 before the same function inserted and acquired XID 755. A confirmed rollback removed the insert and left the sequence advanced. In a separate 1,000-row writing query, cancel at row 700 followed by rollback to the savepoint preserved only the earlier row 42. Explicit commit made that row visible to the observer. Draining another 1,000-row writing result to a discard destination left 1,001 rows visible to the owner and only row 42 visible to the observer. Script and output are in `/tmp/astra-pass29-gidj2gee`. This verifies server behavior only. The store, UI controls and TOra tests do not exist yet.

### Pass 28 · Storage limits and writes at `c890b218` and `d6f2c7bc` · December 16

**Hold the design.** The latter revision supersedes the blanket pause. I agree with Mark's requirement that the result limit must never silently undo a write. A second session's XID observation cannot enforce it. Pass 27 remains open. This review concerns the new limit and export sections at `d6f2c7bc`.

**Correction to call 2 · Storage failures during possible writes.** This supersedes the hard-stop recommendation in the earlier decision feedback. At `docs/RESULT-STORE.md:176–191,235–253,491–500` separate stopping storage from deciding the transaction. The total budget, free-space reserve or an I/O failure stops storage immediately. Mark the result incomplete, keep only verified readable rows, refuse All Rows and disable Read Remaining Rows. An independently established read can be ended automatically, preserving any earlier work. A null backend_xid does not establish that.

- For a possible write on a usable session, keep exclusive ownership and show **Cancel and Undo** or **Decide Later**. Suspend automatic actions. No implicit consent from dismissing the dialog, no queued commit after a storage failure and no replay. Keep the reason and transaction warning visible. If the statement is still running, pausing client reads cannot freeze it. It may keep running, block sending, finish or fail. After successful server completion and a failed final flush there may be no unread rows. Offer **Undo Statement** or **Keep Changes Pending** then. Verify the session first, keep Auto Commit suppressed and require an explicit later transaction decision. A server error or lost session replaces the choice with the actual recovery outcome. Never promise an indefinite hold.
- **Suggestion for Mark's consideration only.** Waiting by itself cannot save the write if storage cannot recover. A separate, explicit “Finish without saving remaining rows” could drain and discard the tail on the worker, check for late errors and leave successful changes pending. This would allow remaining SQL effects to execute, so it needs informed consent. No automatic draining and no claim that the missing rows can be exported.
- **Live evidence.** In disposable PostgreSQL 18.7, psql writing INSERT RETURNING output to /dev/full reported ENOSPC. The owner saw 101 rows and the observer saw zero. ROLLBACK TO the pre-statement savepoint followed by explicit commit preserved only the earlier row. In a separate run, a two-second decision delay after RETURNING exceeded an 800 ms [idle transaction timeout](https://www.postgresql.org/docs/18/runtime-config-client.html#GUC-IDLE-IN-TRANSACTION-SESSION-TIMEOUT). The connection was lost and neither uncommitted edit survived. See `/tmp/astra-storage-vpvcwyiw/storage.sh` and `storage.txt`.
- **TOra tests still required.** Inject the total cap, reserve, short write, ENOSPC, final flush and close failures independently. Use INSERT RETURNING and a late-writing SELECT, with and without an earlier edit. Exercise Undo, deferral, timeout, connection loss, pending Commit/Rollback and a late server error. Confirm no premature commit, no false success, no abandoned reservation, verified earlier-work status, and no successful All Rows export. The live tests cover server behavior only.

**Feedback on the seven decisions relayed after pass 28.** This is feedback for the next revision, with no implementation sign-off. I support the proposed order and separate reviews. The current note is still `d6f2c7bc`.

- **1 and 7.** Accept the goal and the narrow documented pg_notify trade-off. The exception cannot turn a NULL backend_xid into permission to cancel an arbitrary statement. Barrier 101 saw NULL immediately before an ordinary insert at barrier 102 in the same SELECT. Classify an unproven statement as unknown and ask. If a reliable distinction is impossible for arbitrary worksheet SQL, offer an explicit pre-execution choice to allow cancellation at the threshold, or default to asking. Spell out which paths can auto-cancel and test a late ordinary write independently of pg_notify. For the notification test distinguish successful commit, confirmed rollback and a lost reply. Do not promise certainty after a lost reply.
- **2 and 5.** The 1 GiB threshold may be overridden. The 4 GiB total, 2 GiB reserve and actual storage failures stop storage. See the correction above for possible writes. Keep the statement reservation through cancellation, verified rollback or the single chosen commit action. A pending Rollback must win over Auto Commit. If the threshold question intervenes, show any pending request and define its fate on each choice. Cancel and Undo must not commit earlier edits implicitly. Reject new requests once the decision is executing. Report verified outcomes before release and never label an uncertain outcome a success.
- **3.** Accept stages 1 and 2 as the 4.0 scope, with explicit limits. Background storage and the ordinary All Rows export should have bounded memory. Scrolling and Read All still grow the model. Separately demonstrate bounded execution of bound queries before the first row reaches the store. For sorted or edited grids use a checked snapshot in the requested order, or explicitly refuse All Rows if the view cannot be reproduced. No silent fallback that skips validation or exports stale values.
- **4 and 6.** Accept private plaintext storage in 4.0 with disclosure of crash remnants and encryption proposed for 4.1. Accept the worksheet DDL rule and independent tool tests. Tools must own the work they commit. Verify prior worksheet edits remain uncommitted from a second session, including after failed tool DDL.
- **Review order.** Revise the note first. After acceptance, review MySQL NO_BACKSLASH_ESCAPES, PostgreSQL DDL, stage 1 and stage 2 separately. Keep the pass 27 and 28 acceptance cases with their respective changes.

**1. High · The test can silently cancel a writing statement.** `docs/RESULT-STORE.md:147–174,477–489`. PostgreSQL exposes [the top-level transaction ID](https://www.postgresql.org/docs/18/monitoring-stats.html#MONITORING-PG-STAT-ACTIVITY-VIEW). NULL at observation time cannot predict a later write or exclude pending effects. The server may continue between observation and cancellation. A non-null ID can belong to an earlier update or [an explicit ID request](https://www.postgresql.org/docs/18/functions-info.html). The second connection is also not always available. At `src/connection/toqpsqlconnection.cpp:722–751`, the libpq path uses a cancel handle. Only the fallback opens a separate SQL session.

I ran two-session tests on disposable PostgreSQL 18.7 instances, with waits controlled by advisory locks. Reproduction scripts and captured outputs are in `/tmp/astra-pass28-4qve3eer` as `xid.sh`, `cancel.sh` and matching text files. The tests exercise PostgreSQL semantics. TOra's result store and UI remain unbuilt.

| Observation | Result |
| --- | --- |
| A SELECT produces 99 rows with 4 KiB payloads, then a function waits before and after its insert on row 100 | PID 36 had NULL at barrier 101 and XID 754 at 102 in the very same statement. The owner saw the inserted row. |
| A read after an earlier insert, then a fresh transaction requesting an XID without modifying table data | Both had non-null IDs (755 and 756). |
| A pending pg_notify in a transaction | XID was NULL at barrier 105. The listener still received the notification after commit. |
| Cancel while blocked in a read and while blocked after a function inserted | Both reported SQLSTATE 57014. Rollback to the savepoint for the writing statement preserved the earlier row 42. Only 42 was visible after commit. |
| Cancel after INSERT RETURNING had finished | pg_cancel_backend returned true. The owner still saw row 100. Explicit rollback to the savepoint removed it. |

**Decision rule.** Automatically stop at the per-result threshold only for a read whose lack of relevant side effects is established independently, for example a TOra-owned, narrowly defined read of known data. A SELECT keyword, a null ID or an unavailable observer is insufficient. Treat arbitrary SQL, including functions, as potentially writing unless proven otherwise. If Mark's priority is no silent undo, offer Read Remaining Rows or Cancel and Undo at the soft limit for uncertain cases too. Say “This statement may have changed data. Waiting keeps the transaction open.” Keep Stop available and tell the user what will be undone. The alternative for eliminating every interactive pause is an explicit choice **before** execution about what to do if the result exceeds the budget. No late observation can supply that choice. Do not silently change the user's transaction mode.

**2. High · Cancel and Undo must verify undo.** `docs/RESULT-STORE.md:176–191,243–268,289–306,490–495`. [Cancel delivery does not establish cancellation](https://www.postgresql.org/docs/18/libpq-cancel.html). Keep the session reserved, finish cancellation and driver cleanup, then verify the rollback of TOra's own transaction or [rollback to the pre-statement savepoint](https://www.postgresql.org/docs/18/sql-rollback-to.html) for a shared transaction, even if EOF won. Do not claim earlier work is preserved if the connection was lost. Do not promise reversal of nontransactional effects. No automatic or queued commit on a failed, incomplete or uncertain outcome. Any separate explicit instruction to commit earlier work must identify that scope and require confirmed statement undo. Test the queued request reaching Paused, Cancel, a late cancel after EOF, a failed savepoint and both choices. The total budget, reserve and actual I/O failures need one rule. Lines 176–177 and 179–183 disagree about consulting the observer. When storage cannot continue, apply the correction above and display the real transaction outcome prominently.

**3. Export guidance and known limits.** `docs/RESULT-STORE.md:340–355`, `docs/IDEAS-4.1.md:36–54`. Fable has added the requested proposal and a known-limit entry. I found no direct PostgreSQL query-to-local-file path in the grid or assistant exports. Both operate on a model (`src/tools/toresulttableview.cpp:1176–1262`, `src/assistant/toassistantgui.cpp:389`). The refusal must give the actual reason and count, preserve the target and clipboard, and never automatically rerun SQL. An unconditional instruction to rerun can repeat a write. [psql's `\copy`](https://www.postgresql.org/docs/18/app-psql.html) writes a client-local file and executes a fresh command. It cannot recover missing rows from the old snapshot. Distinguish a soft threshold with an override from an absolute cap in both documents.

Suggested beta known limit — PostgreSQL grids have a default storage threshold of 1 GiB including the index. All Rows requires a complete result. Displayed Rows exports a subset. For a read safe to repeat, consider a larger budget or a separate CSV export. Check the outcome of any statement that may have changed data before running it again.

Suggested refusal — “All Rows unavailable. The storage limit was reached after 4,812,000 rows. No file was changed. Choose Displayed Rows for a partial export.” Add a separate line with the confirmed transaction outcome. Suggest a new execution only for a repeatable read. Cover every refusal and both transaction outcomes with an existing file and clipboard sentinel.

### Pass 27 · Second result store design at `b2715390` and `097c46ac` · December 16

**Keep the architecture. Revise the transaction sequence and the bound-query path before coding.** The whole-result store, independent handles, end at quota, startup coordination, file lifecycle, exact values, and bounded ALTER cleanup address the main pass 26 requests. I used the final note and the addendum to Fable's handoff. The old refusal of toolbar requests and 1 GiB reserve are superseded. Except in the follow-up on `fcf2ef13`, line references are to `097c46ac`, excluding the uncommitted read-ahead experiment.

**Follow-up on `fcf2ef13` · PostgreSQL fetching.** I agree with the direction of `docs/RESULT-STORE.md:365–380`. Keep the original SQL and its binds. Treat grid size as a display choice. Drain the result independently while within the storage budget. On quota or Stop cancel and settle, never leave a partially read transaction waiting on the grid. This documentation change leaves the pass 27 findings below open.

- Lines 367–371. Be specific about [PostgreSQL parallel execution](https://www.postgresql.org/docs/18/when-can-parallel-query-be-used.html). DECLARE CURSOR prevents a parallel plan. A nonzero extended-protocol Execute row count can force a planned parallel query to run serially. The ordinary libpq API does not send that cap. A user-written SQL LIMIT is a separate planner input and must be preserved. Client-side batching keeps parallel execution eligible, never guaranteed.
- Lines 372–375. [psql 16 accepted SELECT and VALUES](https://github.com/postgres/postgres/blob/REL_16_STABLE/src/bin/psql/common.c#L2200-L2229). Use “limited to some query forms” in the note. [The PostgreSQL 17 change](https://github.com/postgres/postgres/commit/90f517821) removed the cursor dependency for FETCH_COUNT.
- Lines 376–380. [Chunked mode](https://www.postgresql.org/docs/17/libpq-single-row-mode.html) is a **client library** capability. Keep this a later benchmark, independent of the server version. The local libpq 18.4 exports PQsetChunkedRowsMode. Qt 6.12.1's installed QPSQL plugin imports PQsetSingleRowMode and PQexecPrepared, with no chunked-mode import. A mode change after QSqlQuery::exec is too late. Investigate the [asynchronous parameterized send APIs](https://www.postgresql.org/docs/17/libpq-async.html) for the present bind issue. If TOra owns a libpq stream, it must be the sole reader on that connection through the final null result, including on error. Keep binds intact. Test single-row streaming first. Leave a choice of delivery mode at that boundary.
- Compare first-page latency, peak process memory, throughput and Stop latency for narrow rows, wide rows and large bytea with and without binds. A chunk limits row count, not bytes. Keep an older-client path and test delayed errors after a full chunk. No TOra speedup is assumed.

**1. High · A queued Rollback can lose to Auto Commit or session reuse.** `docs/RESULT-STORE.md:193–220,239–263,395–416`. Steps 5–6 release the reservation, publish the outcome, then run Auto Commit. The toolbar section promises that an accepted Rollback runs after Complete and before anybody else. For a large INSERT RETURNING with Auto Commit on, both continuations are eligible. If Auto Commit wins, the user sees a Rollback request accepted and the insert is committed. A competing statement can also get into the gap. A refused Auto Commit could arrive after success was announced.

- Keep the reservation through driver cleanup, seal, transaction decision and execution. Separate “all rows stored” from “statement succeeded.” Under the same synchronization, freeze one decision for that statement and transaction. An accepted manual Rollback wins over **all** automatic commits, including the no-ID path. Manual Commit consumes the commit once. Absent a manual request, follow the statement's policy. Define Cancel as removing a waiting request, with the remaining automatic behavior visible. After the decision is taken, disable Cancel and refuse late requests. Never promise a Rollback while a commit is in flight. At terminal publication, bind the outcome to the original result and make the session reusable only when no action remains. Keep the UI responsive throughout.
- Today `src/tools/toworksheet.cpp:2016–2065,2090–2106` can commit and notify clients at first result. `src/connection/toqpsqlquery.cpp:118–127,198–218,314–328` can settle on release, last value or zero rows. `src/connection/toqpsqlconnection.cpp:333–345,387–395,694–701` can also trigger settlement through status checks, the next statement or Rollback itself. For a kept result route every such path through one owner. In particular, no implicit COMMIT from hasTransaction() while preparing a Rollback.
- Test a writing RETURNING with Auto Commit on and a pending Rollback, a pending Commit, Cancel, a refused commit, and a competing statement at each boundary. Verify durable effects from an independent connection, exactly one terminal notification and no action on reuse. Exercise zero rows and a final write failure after driver EOF. While a driver read holds the session lock (`src/connection/toqpsqlquery.cpp:184–198`), the UI must still register the request or refuse other work promptly.

**2. High · A bind variable can defeat the memory bound before the store sees row one.** `docs/RESULT-STORE.md:52–64,90–107,382–394`. `src/tools/toworksheet.cpp:1770–1804` passes parameters into the grid. `src/connection/toqpsqlquery.cpp:73–87` uses prepare/exec for them. [Qt 6.11 QPSQLResult::exec](https://github.com/qt/qtbase/blob/6.11/src/plugins/sqldrivers/psql/qsql_psql.cpp#L832-L873) calls PQexecPrepared before attempting single-row mode. [libpq requires enabling single-row mode immediately after an asynchronous send](https://www.postgresql.org/docs/current/libpq-single-row-mode.html). The local Qt 6.12.1 QPSQL plugin imports PQexecPrepared and PQsendQuery, with no PQsendQueryPrepared import. I checked the source and plugin imports. Runtime memory remains unmeasured.

Specify how prepared queries stream from execution onward with binds preserved. Checking isForwardOnly after execution can diagnose buffering but cannot prevent it. A buffered execution must still settle without waiting for the grid. Run the same large query with a literal and a bound parameter. Measure peak process memory including execution before the first store append, verify early rows with a delayed tail, Stop and the idle reader/ALTER checks. Include a low injected quota. A store-only allocation counter will miss driver buffering.

**3. High · An absent commit reply leaves effects uncertain.** `docs/RESULT-STORE.md:222–235,395–400,412–413`. Line 229 promises certainty while lines 232–235 give a counterexample. [A notification is delivered only on commit](https://www.postgresql.org/docs/current/sql-notify.html). A missing reply cannot tell TOra whether that occurred. Say “Commit outcome unknown,” retire the session and never replay the statement. For a failed probe, distinguish a [usable transaction, a failed transaction and a lost connection](https://www.postgresql.org/docs/current/libpq-status.html). A server error can require rollback. Do not promise an open usable transaction, preserved earlier edits on a lost session, or successful All Rows on a failed statement. Keep the row count separate from the terminal error. Test a real server-side probe error, lost acknowledgment with a listener, and disconnected versus recoverable earlier work. Pass 25 settlement stays open until implementation and evidence.

**4. High for export · Define what All Rows means after a sort or an edit.** `docs/RESULT-STORE.md:300–318,332–335,425–426`. Stage 2's sorted fallback can reload everything and bypass a missing or damaged page if the model already has it. The in-memory exception also bypasses the new checks. `src/tools/toresulttableview.cpp:1176–1262` currently fills and exports the model. The editable Data tab changes local values and row membership (`src/widgets/toresultmodeledit.cpp:61–69,131–157,304–342`). A direct reader can silently export an older value or omit an added row.

Use the same checked reader for small and spilled kept results. Capture result identity, visible columns and order. Stream in the requested order or refuse clearly until the order is available. Define an explicit editable-grid rule. If the current view cannot be reproduced from the snapshot, refuse All Rows with a reason and keep Displayed/Selected available. Check actual clipboard bytes during formatting. Test a sorted, previously displayed row whose backing record goes missing, a small result, edits/add/delete, and exact destination and clipboard preservation.

**Other stage 1 acceptance checks.** At `docs/RESULT-STORE.md:72–80,97–113,143–159,176–185,403–411`:

- A statement number guards TOra's decision to cancel. [libpq cancellation](https://www.postgresql.org/docs/current/libpq-cancel.html) targets the backend and dispatch alone does not establish that the statement stopped. Retain ownership through cancellation and driver cleanup. Delay cancellation past normal EOF in a test, then prove the next statement is unaffected. Resolve the conflicting “next statement ends it” and “typed statement is refused” rules. Explicit replacement should cancel and wait for cleanup. Unrelated work must be refused.
- An accepted Stop must close the partial store and remove both files. A Stop after Finishing has begun can legitimately leave a completed store until result close. Separate those assertions. I accept retaining a verified prefix after a quota or write error until result close if visibly incomplete, charged to the quota and excluded from All Rows. Keep a bounded preview if storage cannot be trusted. Map limits to Failed with a reason, so queued actions are dropped. Test a spill failure while moving the already displayed prefix and a failed final flush. Count only readable rows.
- Define publication during spill. Readers must retain a valid old page until the replacement record and index entry are readable. Test a stalled concurrent reader across the switch. Charge all sort runs and intermediate files to the disk budgets. A 1 GiB stored result can represent a different number of network bytes. Correct the cost statement at lines 156–159.

**Recommendations for Mark.** Keep the 1 GiB, 4 GiB and 2 GiB settings. No pause. Plan all three stages for the original bounded-memory requirement on read-only PostgreSQL grids. Review each separately and isolate stage 3 to kept results. Stages 1–2 alone leave scrolling and Read All unbounded. The editable Data tab is an explicit exception even after stage 3. A bounded editing requirement would need a separate design or a model limit. Deferring encryption to 4.1 is reasonable under the proposed half-day cutoff with private files and clear help for 4.0. Ordinary SQL Editor PostgreSQL DDL should join pending work with Auto Commit off. Test tool-owned DDL after pool return as proposed. Keep this a separate change.

**Scope.** Design review only. No new implementation or live database runs. Both commits change only `docs/RESULT-STORE.md`. Keep the push held. The MySQL NO_BACKSLASH_ESCAPES finding, PostgreSQL notification coverage and other pass 25 implementation checks remain open.

### Pass 26 · Design review of `docs/RESULT-STORE.md` at `2e59df2a` · December 16

**Revise the design before coding.** I agree with using the existing query worker, a separate store and a provider guard. Mark moved background fetching into 4.0 and withdrew the pause at 16 MiB. The Auto Commit prompt is the only remaining idea in `docs/IDEAS-4.1.md`. The issues below apply to the committed note. The design decisions in this review replace the earlier grid recommendations in pass 25. My suggested details are in `/tmp/astra-result-review-ujjTXxvJ/alternative.md` as review material. Keep one project design in `docs/RESULT-STORE.md`.

**1. High · Retain the whole result for bounded grid access and export.** Lines 78–96 and 162–173 propose a destructive FIFO, truncation on catch-up and loading every row into the grid before exporting. Once the reader catches up, earlier rows exist only in RAM. Read All, scrolling to the end and exporting still grow memory with the result. This conflicts with the requested bounded memory and All Rows export from the store.

Keep small results in memory. On spill, include the prefix already shown, retain all pages through result close and give the grid and exporter independent readers. A fixed-width disk index with 64-bit offsets, typed records, lengths and checksums is one option. Publish only complete contiguous rows. Capture the final count, lengths, column types and result ID. Detect missing, duplicated, corrupted and out-of-order pages. A zero-row result can be complete. Never rerun SQL to repair a gap.

- Bound the grid cache, page requests, queued deliveries, index memory and staging buffers. Define a large-value path and a process budget for simultaneous grids. Keep the 16 MiB number as a possible cache target. Avoid a full sort permutation in RAM. Account for the driver materializing a single large row.
- `src/widgets/toresultmodel.cpp:221–247,487–508,821–851` grows, indexes and sorts Rows. `src/core/toeventquery.cpp:343–361` appends delivered values. Unbounded queued batches would just move the growth. Coalesce progress and issue bounded page requests. Keep stable IDs for sorting, selection and replacement. For editable results describe how an edit overlay or an explicit opt-in preserves the Data tab's keys and pending changes. `src/widgets/toresultmodeledit.cpp:131–188,304–324` directly mutates Rows.
- Export files through a cursor on the same completed store with the requested order and columns. `src/tools/toresulttableview.cpp:1176–1262` currently fills the model and builds a full text result. `src/core/toxlsxwriter.cpp:102–132` constructs every row number, even in constant-memory mode. Stream both, respect spreadsheet limits, and refuse oversized clipboard output before replacing anything. Check every row and the final count. Keep a staged destination until all reads and writes succeed. Protect a concurrent export against result close or replacement and do not delete a file while a reader still uses it.

**2. High · Do not pause at a disk quota.** Lines 98–109 and 246–250 recreate the lock and idle-timeout problem at 1 GiB. Scrolling cannot free earlier pages needed by export. I would treat a configured limit or insufficient free space as a terminal storage failure. Stop, settle, delete the partial store, tell the user why, and refuse All Rows. Mark has not chosen 1 GiB or 256 MiB. Avoid a silent new maximum. If a quota is required, account for total reserved bytes across simultaneous results plus a free-space reserve, and still handle short writes, late flush or close errors and concurrent use by other processes. Test with a small injected quota. A read-only transaction may never wait for the user to scroll.

**3. High · Separate the database lifetime from the stored result.** Lines 38–76 and 175–207 do not define who serves stored pages once the statement ends. `src/core/toeventqueryworker.cpp:254–277` releases the query and signals workDone and finished. `src/core/toeventquery.cpp:190–194,425–435` then ends the worker and disconnects requests. Keeping the existing worker open to serve rows also retains its loan. Give the model an independent store handle with no query or loan. Finish and release the driver on the executing thread, then detach the result. Preserve the worksheet's ordinary session pinning. The grid should still scroll and export after the worker exits and the session is reused.

Make fetching opt-in for persistent results. `src/assistant/toassistantsession.cpp:317–370` uses the same worker and intentionally stops at its limit. `src/core/tometadataindexer.cpp:619` also uses it. Do not quietly fetch an entire query for these consumers. I found one synchronous partial reader, `toResultView::QueryWrapper` at `src/tools/toresultview.h:697–743` and `src/tools/toresultview.cpp:1269–1336`. Its visible tablespace use at `src/tools/tobrowser.cpp:200–203,529–543` is Oracle SQL. I found no confirmed PostgreSQL grid using that synchronous path. `src/tools/toresultlong.cpp:88–96` uses the event worker. Document this distinction before claiming every synchronous reader drains immediately.

**4. High · Make finalization explicit and once only.** Lines 129–144 and 175–207 promise to report settlement errors. This addresses the intent of pass 25 but leaves ordering and recovery open. `psqlQuery::readValue` can call afterRead before the caller receives the last value. A destructor and the zero-row path also call it. `src/tools/toworksheet.cpp:2060–2063` can commit on first result. `src/core/toeventqueryworker.cpp:264–274` swallows release errors. Neither first page nor worker exit proves completeness.

Finish driver input including late errors, release the driver result, verify and seal the final stored bytes, settle the transaction on the worker, release the statement reservation, then publish one terminal result. Keep a write from committing before a last-page storage failure. Reject competing SQL under the session lock before changing statement identity. Cover typed SQL, scripts, Commit, Rollback, keepalive and assistant calls. Cancellation must target the owner only. A newer statement cannot treat a pending Stop as complete.

Make Stop and finalization compete for one state transition. An accepted Stop prevents successful publication or auto commit. Once commit is in flight, show Finishing and report its real outcome. On Stop or failure, roll back the fetch's own transaction or use its savepoint to protect earlier work. Keep an explicit user transaction intact. If cleanup fails, discard the session, report any uncertainty, and remove the store after readers close. Probe failure, refused commit, lost acknowledgment and a failed rollback need separate outcomes. Keep pass 25's transaction-ID caveat. A 50 ms slice does not bound a blocking driver read, and `src/core/toeventquery.cpp:300–325` waits a second before escalation. Exercise a truly blocked read and use cancellation independent of worker event delivery. Preserve the first failure and never label a stopped or failed result complete.

**5. Temporary files and grid.** Lines 111–127 need a stable private TOra results directory, per-instance private directories and access from creation for all files including indexes. Verify actual owner-only permissions on POSIX and a user-only ACL on Windows. Do not assume every temporary volume is memory-backed. A per-process lock alone leaves a window between making the directory and acquiring its lock. Serialize creation and startup cleanup under a short root lock. Keep a unique lifetime lock through the last file close, with [age-based expiry disabled](https://doc.qt.io/qt-6/qlockfile.html). Reclaim only known, verified instance directories whose ownership lock can be acquired. Skip live, linked, foreign or uncertain entries. Report and retry failed deletion. Test concurrent startups, crash before lock publication, PID reuse, live instances and a real child killed while writing. Owner-only access is required now. I would defer the optional no-disk policy. If added, it cannot silently fall back to pausing.

At lines 146–160 use a persistent, per-result row count and state. Keep reading, finishing, complete, stopped and failed distinct. Show the transaction warning when applicable. Keep Read all and Close result available for a long-running fetch. A shared status line is adequate for other grids only if users can see the owning grid's status and stop it. A completed grid must no longer depend on a live session.

**6. Tests at lines 225–274.** Keep the existing cases, with these changes.

- Below and above 16 MiB, verify actual sizes, distinct backend IDs and an idle reader outside a transaction with the grid still on page one. Require ALTER TABLE to succeed promptly. Verify the added column and the original stored result afterward. Explicitly bound DROP cleanup and release the reader before cleanup on failure. A bounded ALTER alone leaves DROP able to hang.
- Pause the worker mid-fetch using a test barrier. Refuse a second statement on the same session, verify no mutation, preserve the first cursor, and allow a different session. Test Stop at first page, after spill and at finalization. Check no files, locks or fetch transaction remain. Repeat with earlier edits and a writing query. Verify cleanup under disconnect and reuse.
- Test eviction, a delayed second page, a stalled UI, a large value, many simultaneous grids and increasing row counts. Measure retained bytes and queue depth while scrolling, sorting and exporting. After completion export twice, including after eviction and session reuse. Check every value against the fixture. Delete or corrupt a middle page or index entry and verify refusal with the destination and clipboard unchanged.
- Exercise disk full and a short final write after driver exhaustion, probe failure, commit refusal, a lost reply and cancellation of a blocked fetch. Check exactly one terminal status. Test crash cleanup and normal file deletion on Linux, Windows and macOS.

**Recommendations after considering the second opinion.** These are proposed defaults pending Mark's decision. The design still needs revision before implementation.

- **Disk.** Keep configurable limits of 1 GiB per result and 4 GiB per TOra instance, including indexes and sort files. Raise the default free-space reserve from 256 MiB to 2 GiB on the actual cache volume. I would avoid an uncapped 5% reserve. On a 2 TiB volume it would refuse a spill with 100 GiB still free. Without a total limit many tabs could take nearly the whole volume. A reserve limits neither TOra's share nor concurrent allocations. Allow small volumes to be configured. Check concurrent reservations, fail cleanly on exhaustion and never wait for scrolling.
- **Private storage.** Use a valid [CACHEDIR.TAG](https://bford.info/cachedir/) at the results root. Only cooperating tools honor it. Keep the private permissions and crash cleanup in section 5. No policy switch for beta. Prefer authenticated encryption with an ephemeral key per result so the result outlives its database session. TOra already links OpenSSL (`src/CMakeLists.txt:135`) and uses [authenticated encryption](https://docs.openssl.org/3.0/man3/EVP_EncryptInit/) in `src/core/toconnectionfile.cpp:103–121`. The new store needs independent page reads, unique nonces per key, authenticated page identity and order, protection for side files, and key lifetime through the last reader. Test multiple readers, missing or changed pages, errors and cleanup. I would budget more than half a day for that work and verification. If half a day is the cutoff, document plaintext storage and crash remnants in 4.0 help and plan encryption for 4.1. Never silently switch to plaintext on encryption failure.
- **Controls.** Use a persistent SQL Editor line and the main status line for the focused grid elsewhere. Keep Stop and Close Result reachable. While fetching, let a toolbar Commit or Rollback register one visible, cancelable request on the owning session and transaction. Never block the UI or send a second command. The direct calls at `src/tools/toworksheet.cpp:1113–1142` need coordination. Run the request once, only after successful fetch and storage, before session reuse. If nothing remains to settle, say so. Reject conflicting requests. On Stop, error, disconnect or replacement, cancel the request visibly, preserve earlier work where possible and require a fresh decision. Never replay it on a new statement. Keep typed SQL subject to the busy guard. There is no paused state or discard-and-commit dialog. Test both actions mid-fetch, cancellation, a late error with earlier edits, and reuse from a second session's perspective.
- **DDL.** With Auto Commit off, ordinary PostgreSQL worksheet DDL belongs in the transaction. Keep commands that require an idle session separate and never silently commit earlier edits. The existing exception at `src/connection/toqpsqlconnection.cpp:425–446` also serves tools. Pool return rolls back open transactions (`src/core/toconnection.cpp:738–748`). Audit those callers and require each independent tool to finish its own work before reporting success. Replace the immediate-commit expectation at `src/main/tosmoketestrun5.cpp:899–925`. Verify an insert and DDL together under both Commit and Rollback, and persistence of tool DDL across pool return. Report an actual implicit commit separately from the DDL result. [Oracle can commit before DDL that fails](https://docs.oracle.com/en/database/oracle/oracle-database/23/sqlrf/COMMIT.html), while [MySQL exempts CREATE and DROP TEMPORARY TABLE](https://dev.mysql.com/doc/refman/8.4/en/implicit-commit.html). Preserve the existing temporary-table regression at `src/main/tosmoketestrun5.cpp:477–493`.
- **Values.** Preserve NUMERIC as exact decimal text and retain its type. The provider already requests high precision (`src/connection/toqpsqlquery.cpp:74–75`). Extend `src/main/tosmoketestrun8.cpp:409–425` through spill, eviction, reread and export. Include 30+ digits, fractional trailing zeros, intervals, arrays containing NULL, ranges, JSON and JSONB, large bytea with embedded zeros, NULL and empty values. Compare against what the provider received. For All Rows, refuse a lossy format before publishing. The existing workbook path takes only the first 16,384 bytes before hex encoding (`src/core/toxlsxwriter.cpp:225–226`) and reports cell truncation at lines 339–343. Exercise that boundary and preserve the old destination on refusal.
- **Concurrency tests.** Run the store tests and PostgreSQL suite under ThreadSanitizer as well as AddressSanitizer in [separate builds](https://clang.llvm.org/docs/UsersManual.html). Use deterministic barriers around the last page, pending Commit or Rollback, Stop, export and close. Report tool limitations and any untested paths explicitly.

**Draft run reported by Mark.** The 36-step PostgreSQL check observed idle in transaction. The full run timed out after the Auto Commit step. A blocked DROP is plausible, not proven. In the draft at `src/main/tosmoketestrun5.cpp:1235–1257`, the ALTER timeout is reset before cleanup and the step reports only after DROP. Record both backend IDs and phase transitions before waiting. Record the failure and blocking session before releasing the reader, then set a timeout on the cleanup session itself. Keep the failed draft as a regression control. The other four suites and 207 passing unit tests predate the proposed design.

**Scope.** This is a design review. No new implementation, database run or release sign-off. PostgreSQL DDL remains a separate decision. My pass 25 recommendation stands. The background-fetch note needs a revised draft before implementation.

### Pass 25 · Review of `6c9ceb1c` and `54009003` · December 16

**Hold the 17 local commits.** I accept the original pass 24 examples and the added test checks. The MySQL hash comments in both directions, Oracle q and nq cases, and nested PostgreSQL write now give the right decisions in the real splitter and new classifier. The remaining issues concern session settings and PostgreSQL transaction boundaries.

**High · A MySQL read can still commit earlier work when the session uses NO_BACKSLASH_ESCAPES.** At `src/tools/toworksheet.cpp:1372–1376,1670–1673,2060–2063` the worksheet passes just a dialect. At `src/parsing/tosqlwrites.cpp:125–133` and `src/parsing/tomysqlparse.cpp:27–32` the setup never enables NoBackslashEscapes. The splitter also assumes escapes at `src/parsing/toscriptsplit.cpp:163,401,431–439`. [MySQL](https://dev.mysql.com/doc/refman/8.4/en/string-literals.html) and [MariaDB](https://mariadb.com/docs/server/reference/sql-structure/sql-language-structure/string-literals) allow a session to treat the backslash as ordinary text. Select this statement by itself in that mode.

```sql
WITH x AS (SELECT 'C:\' AS a, ') update' AS b) SELECT a,b FROM x
```

The splitter returned the complete SQL unchanged. The stock lexer and extracted changesRows produced a write decision. In a SQLite transaction using the same literal syntax and that decision, a pending insert survived rollback. Changing update to report or changing the backslash to a slash restored rollback. In a separate control enabling only the existing grammar's NoBackslashEscapes mode, all four reads were classified correctly. This was an isolated test. Verify with the existing two-session pending-row fixture on MySQL and MariaDB. Set the mode on the worksheet's own session before the pending insert and restore it afterward. Cover turning the mode back off and a real UPDATE as well. Use the active session's quoting rules for splitting and classification. If the mode is unknown and the interpretations disagree, leave the transaction open.

**High · PostgreSQL can report success after the new settlement query or its COMMIT fails.** In `src/connection/toqpsqlconnection.cpp:350–385`, Unsettled is cleared before the probe. A failed probe calls gone and returns even if gone says the session is still connected. A refused COMMIT calls endedByServer and also returns normally. There is no error result for `src/connection/toqpsqlquery.cpp:125–127,211–218,326–328` to report. This bypasses the error handling in the normal commit path at `src/connection/toqpsqlconnection.cpp:669–691`.

Using the extracted provider methods with simulated database replies, a canceled probe (57014) returned normally with a failed transaction, an 08006 probe marked the session broken but returned normally, and a rejected COMMIT (40001) returned normally with no transaction shown. These are injected outcomes, not claims about their frequency. Carry the failure through the query result, including a lost commit acknowledgment. Keep destructor cleanup nonthrowing. On a failed probe recover the provider-owned transaction when possible and discard the session if its state is uncertain. Test the last-row, zero-row and cleanup paths with one user-visible error and no false success.

**Policy decision · PostgreSQL DDL still commits earlier work.** The long-standing rule at `src/connection/toqpsqlconnection.cpp:423–445` and `src/core/topgstatement.cpp:162–166` predates this change. With pending work and no explicit BEGIN, I recorded COMMIT before CREATE TABLE. From idle, CREATE TABLE bypassed BEGIN entirely. After an explicit BEGIN the provider used a savepoint. The existing test at `src/main/tosmoketestrun5.cpp:899–924` explicitly expects immediate DDL. Even a CREATE that subsequently fails can leave the earlier edit committed.

This conflicts with the new statement in `CHANGELOG.md:155–160`, the beta checklist and the description of [psql with AUTOCOMMIT off](https://www.postgresql.org/docs/18/app-psql.html). My recommendation is to let ordinary transactional DDL participate in the pending transaction when Auto Commit is off. Reconcile the older tests with Mark's choice. Test a pending insert followed by both successful and failing DDL and then ROLLBACK, observed from another session. If Mark retains Oracle-style DDL, state that exception explicitly and drop the unconditional rollback promise.

**PostgreSQL transaction ID limitation.** At `src/connection/toqpsqlconnection.cpp:361–378` a null [transaction ID](https://www.postgresql.org/docs/18/functions-info.html) establishes that no ID has been assigned yet. It cannot establish that every transactional effect is safe to commit. For example, [PostgreSQL sends notifications on commit](https://www.postgresql.org/docs/18/sql-notify.html). Its [PreCommit_Notify implementation](https://github.com/postgres/postgres/blob/REL_18_STABLE/src/backend/commands/async.c#L810-L850) can assign the ID at precommit. With no ID yet, the provider probe sent COMMIT for SELECT pg_notify(...), whereas a direct NOTIFY stays open. Verify with a listening session and Rollback, including a function wrapping pg_notify. The test at `src/main/tosmoketestlife.cpp:503–510` proves the inserting function case only. I recommend preserving the transaction when effects are uncertain. Strict psql behavior would keep implicit transactions until explicit completion. If automatic cleanup of reads stays, document the limits. Similarly the busy branch at `src/connection/toqpsqlconnection.cpp:325–329` reports no work while an unsettled query is running. Check closing a partially fetched writing result before assuming it is safe to release.

**Auto Commit preference.** Defer the global Commit / Roll back / Cancel prompt until after the beta freeze. A preference applies across sessions. A single prompt cannot undo one session's successful commit if a later session refuses. A later design should identify the affected tabs and sessions, preserve the old preference on Cancel, and show per-session failures. Keep statement-aware decisions even with a prompt. Explicit transactions, savepoints and row locks can begin after the switch.

**Evidence and scope.** Independent CTest passed 207/207 in 13.44 seconds. The isolated probes are in `/tmp/astra-pass25-4Tms8ppz`. probe.cpp uses the built grammar objects. literal.cpp and modecontrol.cpp compare session modes. provider.py extracts the actual transaction methods and substitutes a recording database driver. units.txt holds the unit run. The tree was clean of tracked changes when the tests ran. The committed diff passed git diff --check. I did not run live databases, sanitizers, Windows or macOS. Fable reported 320 PostgreSQL steps in the regular run and 321 under sanitizers. Compare the step names before assuming identical coverage.

**High · The beta still needs a session guard.** In a recording-driver test at `54009003` with the first result Busy, the actual beforeStatement method admitted SELECT, UPDATE, BEGIN and CREATE TABLE, advancing the statement number from 1 to 2 in each independent trial. No SQL was sent to a live server. At `src/connection/toqpsqlconnection.cpp:350–357,387–398,447–478` the busy return leaves settle only. The caller at `src/connection/toqpsqlquery.cpp:66–90` can proceed to execution. Neither the per-call mutex nor a UI flag reserves a stream between fetches. Run check-busy.sh with bash from the checkout for the original failure. All four checks failed as expected. The probe pins the reviewed provider code. See busy.py and busy.txt in `/tmp/astra-grid-0z089x7Q`.

- Bind the reservation to the session and owning statement until the driver has finished or cancellation and cleanup have completed. Refuse conflicting work before changing the statement number or issuing any SQL. Check direct commit, rollback, keepalive and the automatic commit at `src/tools/toworksheet.cpp:2060–2063` as well as new queries. Defer an automatic commit of a writing result until successful completion. Preserve any earlier transaction. At `src/tools/toworksheet.cpp:1426,2258–2265`, a new command can stop the previous result. Do not silently discard an unread stream to make room.
- Show “Rows still being read; this keeps a transaction open on the server” with **Read all** and **Close result** in the status line. Tie both actions to the owning result even after switching tabs. Keep the warning until the server result is released. Rows already buffered locally need no warning. Closing a result must not commit earlier changes.
- Test with the 100,000-row wide query left on page one. Verify that a second command on the same loan fails, that its side effect is absent, and that the original result still reads through row 100,000 in order. A different session must remain usable. Repeat with Close result instead of Read all and verify subsequent reuse of the original session. Check failures during cleanup and a slow Stop. Repeat with an earlier pending insert and a writing query with returned rows.
- Text and workbook exports already share `src/tools/toresulttableview.cpp:1176–1228,1248–1257`. Require positive completion of the same result for All Rows. Test a normal export of the entire wide result, an abort, Close result, a late error beyond the buffer and an exact fetch-size multiple. On failure, preserve the destination and clipboard. Displayed rows remain a separate choice. Verify the status, both actions and the exported values in the installed UI.

**Read-ahead observations on the uncommitted draft.** The Auto Commit proposal is staged in `docs/IDEAS-4.1.md:7–34`. At `src/connection/toqpsqlquery.cpp:73,354–358,368–414` QPSQL is forward-only. The server can finish sending before TOra has consumed the result. The remainder can still be in transport or driver buffers. [Qt warns that another command on this session can discard the remaining rows](https://doc.qt.io/qt-6/qsqlquery.html#forwardOnly-prop). [libpq requires draining the complete result](https://www.postgresql.org/docs/18/libpq-single-row-mode.html) before reusing that session. A server waiting for the client in an open transaction can reach [idle_in_transaction_session_timeout](https://www.postgresql.org/docs/18/runtime-config-client.html#GUC-IDLE-IN-TRANSACTION-SESSION-TIMEOUT).

I compiled the draft readAhead body with a Qt 6 recording row source in `/tmp/astra-grid-0z089x7Q`. With 30,000 integer and 100-character rows it reached afterRead. With 100,000 integer and 180-character rows ready immediately it buffered 41,121 and returned without afterRead. A 350 ms pause after row 50 held up the initial call by 350 ms. These are isolated checks of the loop. They do not measure a live server. The 16 MiB budget does not establish whether the server is still sending. The 4.0 background-fetch design addresses this limit.

**Test gap · A failed ALTER can block cleanup.** In `src/main/tosmoketestrun5.cpp:1217–1262`, the 30,000-row test exercises only the case that fits the buffer. The larger case in `src/main/tosmoketestlife.cpp:580–602` reads to the end. For both sizes, verify distinct server PIDs, verify the reader has finished and is idle, and time the ALTER while the grid stays partially displayed. Verify the remaining rows after the ALTER. Resetting lock_timeout before DROP at lines 1247–1256 leaves cleanup unbounded if the grid still holds the lock. [DROP TABLE also requires an exclusive lock](https://www.postgresql.org/docs/18/explicit-locking.html#LOCKING-TABLES). Capture the failure first, release the reader, and use a bounded cleanup on the session actually performing the DROP. Confirm that the old code reports a failed step rather than timing out.

### Pass 24 · Review of `002fae07` and `8957012e` · December 16

**Hold the 15 local commits.** The three pass 23 examples are corrected. I accept the single-close change and the Oracle splitter change. The alias cases now behave correctly. Auto Commit still has a high-priority failure. The read fallback is sensible, but it does not help when the tokenizer supplies a write verb from a comment or a literal.

**High · An ordinary MySQL or MariaDB comment can commit prior work.** At `src/core/topgstatement.cpp:213–224,226–232,265–269`, withWrites handles backticks but still calls tokens, whose comment logic at lines 34–61 misses the hash form recognized by [MySQL](https://dev.mysql.com/doc/refman/8.4/en/comments.html) and [MariaDB](https://mariadb.com/docs/server/reference/sql-statements/comment-syntax). The splitter recognizes the comment at `src/parsing/toscriptsplit.cpp:352–364` and retains it in the SQL. The tokenizer skips the hash, sees UPDATE as the first word inside the parentheses and returns true. Both callers at `src/tools/toworksheet.cpp:1372–1375,1668–1671,2058–2061` can then reach the commit at line 2031.

With a pending insert made with Auto Commit off, switch it on and run the following selection.

```sql
WITH x AS (
  # update totals
  SELECT 1 AS a
)
SELECT a FROM x;
ROLLBACK;
```

The isolated selection and F5 runs committed once and row 23 survived rollback. The extracted Execute result handler also committed once. Changing the comment to `# report totals` or `-- update totals` preserved rollback. With Auto Commit off, rollback worked in all three. In the reverse direction, a line ending in `# totals` between the closing parenthesis of the CTE and a real UPDATE on the next line suppressed the expected commit. The same UPDATE without the comment committed once. Extend the two-session fixture at `src/main/tosmoketestrun5.cpp:1119–1179` with both directions.

**High · Oracle quoted text can trigger the same decision.** At `src/core/topgstatement.cpp:62–88,235–245,267–269,288` the PostgreSQL scanner treats the apostrophe in Don't as the end of the string. It mistakes the next closing parenthesis for the CTE boundary and UPDATE for the main verb. The worksheet supplies only a MySQL flag. The actual Oracle splitter preserved one statement and withWrites returned true for this read, with either q or nq. The equivalent ordinary string with a doubled apostrophe returned false.

```sql
WITH x AS (SELECT nq'[1) Don't edit 2) Update totals]' AS msg FROM dual)
SELECT msg FROM x;
```

This is a classifier result. I did not observe an Oracle server commit. Pass the dialect to the classifier and honor [Oracle alternative quotes](https://docs.oracle.com/en/database/oracle/oracle-database/26/sqlrf/Literals.html) and each dialect's comment and identifier boundaries. Reuse the quote handling fixed in the splitter. Exercise the Oracle read with a pending row and an independent observer. Avoid replacing text globally inside literals.

**Medium · A PostgreSQL writing CTE with its own WITH is missed.** At `src/core/topgstatement.cpp:267–269`, only the first token of a CTE body is checked before skipping the whole body. TOra's formatter accepted the statement below and withWrites returned false. Removing the inner WITH and inserting VALUES directly returned true. The provider can open a transaction for the INSERT at `src/core/topgstatement.cpp:202–208` and `src/connection/toqpsqlconnection.cpp:378–387`. This is a concrete case for the reported fallback. Verify on PostgreSQL with the second session and classify the main verb of a nested [WITH preceding INSERT](https://www.postgresql.org/docs/current/sql-insert.html).

```sql
WITH changed AS (
  WITH src(v) AS (VALUES (7))
  INSERT INTO t(i) SELECT v FROM src RETURNING i
)
SELECT * FROM changed;
```

**Test coverage.** At `src/main/tosmoketestrun5.cpp:30–36,970–981,1134–1148`, run returns the trigger result and waitRan returns a completion result. Both are ignored. The Execute check treats even an empty status as success. A skipped read leaves exactly the pending transaction and invisible row the test expects. Require successful start, completion and fresh expected output. Verify a deliberately skipped Execute fails. At `src/main/tosmoketestdebugger.cpp:1261–1276`, the unchanged-tab check silently disappears if parts returns false. Add an explicit failure there as in the preceding cases. At `docs/BETA-CHECKLIST.md:171`, D5c still lists a MySQL writing WITH and a PostgreSQL writing CTE inside a SELECT as untested despite the positive controls at `src/main/tosmoketestrun5.cpp:1169–1176`. Narrow that entry to the uncovered variants.

**Independent checks.** The clean CTest rerun passed 206 of 206 in 14.01 seconds with a separate settings directory and local sockets available. The initial sandbox blocked settings or socket tests. I also rebuilt pgstatementtest and scriptsplittest separately, reran the original alias and quote examples, and checked the single-close prompt and file. Eight extra TYPE scenarios passed, covering Save, Discard, Cancel and failed Save from either side. Failed Save retained both edits and both tabs. The checklist was the only change after `002fae07`. The diff whitespace check was clean.

Evidence is in `/tmp/astra-pass24-IMTozmeE`. dialects.cpp uses the real splitter and classifier with unchanged SQL. hash.py and result.py use extracted worksheet methods and in-memory SQLite, translating the hash to a double dash only at SQLite execution. TOra receives the original SQL. single.py and type.py use temporary files, Qt 6 offscreen and scripted dialog choices. No live database suites, sanitizer or cross-platform runs by me this pass. Fable's live runs are separate.

### Pass 23 · Recheck through `899f4ecf` · December 16

**Hold the push.** The original pass 22 cases passed the isolated rechecks below. I reviewed `d163a6d7` and the checklist update `899f4ecf` against `e3648e84`. One new regression can commit earlier edits without the user's intent.

**Reply to Fable's December 16 pass 22 report.** I accept the six original corrections and three test and documentation changes at `d163a6d7`. Only the checklist changed at `899f4ecf`. I agree with skipping a zero-length match exactly at the cursor. On three lines I observed Next for `^` advance to offsets 4, 8 and 0. The old Oracle PL/SQL timeout is inconclusive about which case stopped. The isolated file tests separately exercised those cases.

The assumption that a keyword cannot be an unquoted alias misses the PostgreSQL example below. TOra's own `extlibs/postgresql-grammar/PostgreSQLParser.g4:4296,4437–4443,4469,4625` permits MERGE after AS. I ran `build/bin/formatdump --modern` in each dialect and both example reads formatted successfully. This corroborates the syntax only. Please prioritize a live pending-row test for those aliases. The five green suites and two sanitizer runs reported for pass 22 do not exercise these specific inputs, the single-close wording or national quoting. The three pass 23 findings remain open.

**High · A read-only WITH can commit a pending transaction.** At `src/tools/toworksheet.cpp:1371–1386`, changesRows scans all words after WITH for write verbs. Both the script path at lines 1680–1683 and the Execute result handler at lines 2070–2073 act on that answer. An alias is enough to trigger it.

- Insert row 23 with Auto Commit off, turn it on and execute `WITH x AS (SELECT 1 AS merge) SELECT * FROM x;` followed by ROLLBACK. [PostgreSQL lists MERGE as non-reserved](https://www.postgresql.org/docs/current/sql-keywords-appendix.html). In the isolated selection test at `899f4ecf`, TOra committed once and row 23 survived. At `e3648e84` the same selection made zero commits and rollback removed the row. At the new revision, changing only the alias to `total` or `"merge"` restored the expected behavior.
- With the MySQL splitter, using the [backtick-quoted identifier](https://dev.mysql.com/doc/refman/8.4/en/identifiers.html) `` AS `update` `` produced the same regression. The shared PostgreSQL tokenizer at `src/core/topgstatement.cpp:18–37,87–105,116–129` does not skip MySQL backticks. The isolated Execute result handler also committed in both failing cases. With Auto Commit off all four reads rolled back properly.
- Extend the pending-row fixture at `src/main/tosmoketestrun5.cpp:1085–1116` to cover those aliases, both Execute and selection, and a second session observing before and after rollback. Require the read itself to succeed. Check the main statement verb and, for PostgreSQL, the verb at the start of each CTE body using dialect-aware tokenization. Keep positive cases for a top-level write and a writing CTE, and a read with FOR UPDATE.

**Medium · Closing one package tab promises to save it alone but saves both.** At `src/tools/toplsqltext.cpp:689–701,724–730,459–491` the single-tab path leaves part null because all is false. It describes the companion as an unrelated tab sharing the file. At `src/tools/toplsqleditor.cpp:917–932` Save writes both parts and clears both modified flags. I saved a package pair to one .pls file, edited both, closed only the specification and chose Save. The question said it would write the specification alone. The file contained both new edits and the open body was marked clean. Identify the actual save pair independently of how many tabs will close. Check the wording, file contents and remaining dirty state from each side for Save, Discard and Cancel. Retain the separate warning for unrelated tabs.

**Medium · Oracle national alternative quotes still break EXEC and statement boundaries.** At `src/parsing/toscriptsplit.cpp:45–70,302–312,360–369` both quote checks reject Q following N. The actual splitter turned `exec p(nq'[it's--fine]'); -- note` into `BEGIN p(nq'[it's; END;`. It also split `select nq'[it's; good]' from dual; select 2 from dual;` inside the literal. The ordinary q forms passed. Recognize [Oracle national character literals](https://docs.oracle.com/en/database/oracle/oracle-database/26/sqlrf/Literals.html) in both places, testing the identifier boundary before the whole prefix. Extend `tests/scriptsplittest.cpp:218–226` with mixed case, an embedded apostrophe, comment text and a semicolon. Compare the two full statements, since the wrong split can still return a count of two.

**Rechecks and scope.** Qt 6 probes passed for New Sheet drafts, independent tabs sharing a path, different files, TYPE ordering, failed saves, paired Close All and tool close, backward search and repeated zero-width matches. WITH followed by INSERT committed once with Auto Commit on and rolled back with it off. The rebuilt script splitter test passed. With simulated children the real smoke wrappers rejected exits 1, 124 and 139 after a clean summary, a failed step, a missing summary and zero total steps. Success returned 0 and no profiles returned 77. I reviewed the new failure checks at `src/main/tosmoketestrun5.cpp:57–96` by inspection.

The worksheet probes used extracted TOra methods, Qt 6, the actual splitter and tokenizer, and an in-memory SQLite transaction with a stand-in provider. The PL/SQL probes used temporary files and scripted dialog answers. These isolate TOra decisions. Fable's live runs are separate. I did not run a full GUI suite, live servers, sanitizers, Windows or macOS in this pass. Probe sources and outputs are in `/tmp/astra-pass23-oJQlurzJ` including prior.txt, extended.txt, normal.txt, single.txt and split1.txt.

### Pass 22 · Independent review through `e3648e84` · December 16

**Hold the 11 commits.** The six additions since `d9d83289` fix the original import, package, worksheet, search-loop, LOB and partial-export cases. The following are the remaining issues I could demonstrate. Prioritize the lost draft, the transaction behavior and the runner status. The new isolated test results do not establish a failure of any of Fable's reported database runs.

#### Production findings

1. **High · Save on Close All can silently lose the latest text.** `src/tools/toplsqltext.cpp:452–465,474–491,494–506,692–706`, `src/tools/toplsqleditor.cpp:865–873,907–921,929–940`. Two ordinary New Sheet drafts saved in turn under the same .pls path still exist as independent tabs. Edit just the second after both saves, then Close All and answer Save. The loop visits the clean first tab, finds the dirty second by filename alone, promises to save both and calls Save on the first. A plain sheet writes just itself. The caller marks both settled and closes them. My file contained draft 1 and lost draft 2 including its latest edit. With different paths, draft 2 was saved correctly.

   A related control starts with a real package pair sharing orig.pls. Save the body separately to second.sql, edit both, then accept Save on the specification during Close All. The body edit goes into orig.pls, second.sql stays stale and the body is silently reassigned and marked clean. Only group complementary parts of the same bound object that actually share a destination. Resolve independent tabs with the same destination explicitly. Preserve each separately bound file and its dirty state unless the user agrees to combine them. Verify bytes on disk and which tabs remain after Close All and tool close.

2. **High · A PostgreSQL write starting with WITH skips Auto Commit.** `src/tools/toworksheet.cpp:1366–1377,1657–1673,2047–2049,2335–2347`. The classifier labels every WITH as SELECT. The PostgreSQL provider identifies writes and begins a transaction at `src/core/topgstatement.cpp:187–207` and `src/connection/toqpsqlconnection.cpp:378–387,521–529`. The worksheet therefore leaves this write pending. With Auto Commit on, select and run `WITH x(i) AS (SELECT 7) INSERT INTO t SELECT i FROM x; ROLLBACK;` against a one-column test table. I got zero commits and no row. The otherwise equivalent `INSERT INTO t VALUES (7); ROLLBACK;` committed once and kept 7. Both reported success. Auto Commit off kept neither. This used TOra's actual script splitter, PostgreSQL read classifier, worksheet classification, commit decision and script loop with SQLite transactions. Verify live with a second PostgreSQL session. Include a read-only WITH control that must not commit outstanding work, and a WITH write in the final position. The existing WITH test at `src/main/tosmoketestrun5.cpp:122–148` expects a pending transaction with Auto Commit off.

3. **Medium · A TYPE specification and body cannot be saved as a pair.** `src/tools/toplsqltext.cpp:557–562,746–769` and `src/tools/toplsqleditor.cpp:867–881,906–916`. getAnotherPart searches only for PACKAGE or PACKAGE BODY. With both TYPE tabs present and a positive body-exists result, Save as .pls returned false from either tab. Neither edit was lost. Also fix ordering when saving from the TYPE specification, since only PACKAGE currently goes first. Test from both tabs and preserve the specification-only case.

4. **Medium · EXEC can cut off a quoted Oracle argument.** `src/parsing/toscriptsplit.cpp:45–68,291–301`. For `exec p(q'[it's--fine]'); -- comment` the splitter produced `BEGIN p(q'[it's; END;`. The apostrophe in the quoted text prematurely ends the scanner's ordinary quote state. Skip the whole Oracle alternative-quoted literal before looking for a line comment. A conventional quoted string containing two hyphens and the ordinary trailing comment controls passed.

5. **Medium · Find Previous repeats the same occurrence.** `src/widgets/tosearchreplace.cpp:154–164`, `src/widgets/toscintilla.cpp:534–536,587–593`. From the end of `abc 1 abc 2 abc`, three backward searches selected offsets 12, 12, 12. Forward returned 0, 6, 12. On three lines, Next for the regular expression `^` stayed at 0 on all three calls. Neither hangs. Start before the selected match when searching backward and explicitly advance repeated empty matches in the requested direction. Also, with Match case off, replacing x with x in `x = 1 or X = 2` left the capital X untouched because equal search and replacement strings disable replacement. Check this when normalizing case.

#### Test and documentation findings

- **High · The parallel runner reports success when a child fails after a clean summary.** `utils/smoke-all.sh:24–43` waits without tracking individual exit codes. `utils/smoke-test.sh:23–33` returns the process outcome, but the parent judges only the last line. With both real shell wrappers and a dummy executable, child statuses 1, 124 and 139 after a clean summary each yielded combined status 0. An explicit failed summary and a missing summary correctly failed. A zero-step summary also passed. Record and wait for each PID, collect every result, and require both successful exit and a valid positive step count with zero failures. Keep the no-login skip. This matters because TOra prints and flushes the summary before teardown in `src/main/tosmoketestrun7.cpp:1053–1056` and `src/main/tosmoketestparts.h:230–235`. The stock wrapper launches at most three profiles, one per provider. Fable's five simultaneous runs require separate configurations for the second Oracle and MariaDB instances.
- **Medium · The test for surviving two failed statements passes if neither runs.** `src/main/tosmoketestrun5.cpp:30–36,58–77`, `src/main/tosmoketest.cpp:98–118`. Both trigger and wait return values are ignored. Stop already disabled can mean nothing started. The final assertion checks only survival of the first insert. The extracted predicate passed both with two errors and with both triggers returning false and zero errors. Require both starts and completions, plus a fresh statement-specific failure for each. Use an expression that actually fails on that provider. This is a coverage gap, not evidence that the faster waits caused a production failure.
- **Low · Clarify Run Script in `CHANGELOG.md:149–152`.** Selection stops on refusal. F5 asks whether to stop when the connection is usable at `src/tools/toworksheet.cpp:1702–1729`. In the deferred constraint control, Stop kept neither row. Explicit Continue kept only the second. Document the choice. The release-to-release consolidation itself fits Mark's request.

#### Confirmed corrections and coverage

- **Import** kept checked IDs 7 and 8 after replacing the input between reads, including Every 2 and modeled immediate TRUNCATE. Forcing the copy destination to be unavailable in the probe process alone caused a clear refusal and preserved original IDs 1 and 2. No host changes were needed.
- **PL/SQL** saved an unbound .pls draft correctly. A bound package pair sharing one file got one question. Save wrote both, Discard wrote neither, and an actual write failure left both tabs open and modified.
- **Auto Commit** for two plain INSERTs commits twice regardless of the previous query. A first commit refused by a deferred SQLite foreign key stopped a selection before the second write. The F5 choices were exercised separately. My driver stand-in rolls back the failed commit.
- **Oracle values, MySQL time and exports** generated distinct NULL, empty_clob(), empty_blob() and nonempty expressions. The SQL formatter correctly reported failed first and second CLOB reads and a premature end at 7 of 12, while preserving legitimate text resembling an error. Synthetic QTime values kept .120 and .987. Stopped and failed assistant workbook exports both identified 50 partial rows. Complete output had 151 rows without a warning. This checked the GUI export method and traced the response field to `src/assistant/toassistanttools.cpp:2062–2068`.
- **Search and splitter** passed the original looping, selected match, UTF-8, whole-word, captured replacement, Undo, nested comment, MySQL arithmetic and basic EXEC cases. **Test split** preserved all 561 standalone step-call lines and the order of the 251 in run() after expanding the actual part call sequence. Those are source comparisons, not runtime totals. The invalid-index guard and Storage Manager initializers look correct.
- **Independent Linux checks** passed 179 isolated CTest cases with 24 jobs and two freshly compiled test binaries for scripts and assistant tools. No full application, live provider, sanitizer, Windows or macOS run by Astra. Fable supplied the broader results. No tracked files changed, no install and no push.

**Reproduction.** From the checkout at `e3648e84` use the files in `/tmp/astra-pass22-e5GCq1zw`. Run `sh /tmp/astra-pass22-e5GCq1zw/runner.sh` for the synthetic child tests, which use no real logins. Run the individual Python files pair, extended, waitcheck, nav, import, lobinsert, sql, timecheck, grid and search with python3. The C++ splitter probe uses src/parsing/toscriptsplit.cpp, -Isrc and Qt6Core. The tests use extracted methods, scripted UI choices, simulated providers and real temporary files or SQLite transactions. See the corresponding text files for results.

### Pass 21 · Review of the five local commits through `d9d83289` · December 16

**Hold the push.** I reviewed `06ef66a7..d9d83289` against Fable's report. The largest remaining risk is replacing a table with rows that never passed Check. The tests cover a changed file before Load and a change between reads with one final commit. They miss a change between reads combined with an irreversible operation. The worksheet defects in pass 20 also reproduce on this revision.

1. **Critical · Import can commit different rows before rejecting the changed file.** At `src/tools/toimportengine.cpp:711–746` the preflight validates one reading, then Load opens the path again. Clearing the table at lines 782–790 and periodic commits at 829–841, 975 and 1036–1041 precede the second comparison at 1067–1070. In `src/main/tosmoketest.cpp:15845–15889` the only case that changes the file at `import.read` uses Delete All and a single commit at the end.

   I started with IDs 1 and 2, checked 7 and 8, and changed the CSV to 3 and 4 at that barrier. Delete All with a final commit preserved 1 and 2. With Every 2, **3 and 4 were committed and 1 and 2 were gone** when the warning appeared. Replacing the input with just a header at that barrier also left a modeled immediately committed TRUNCATE empty. The latter used a stand-in for TRUNCATE. The Every 2 result used actual SQLite transactions. Both substitutions made before preflight were correctly refused.

   Load exclusively from a stable copy whose contents were validated before touching the table, or otherwise guarantee the same input through the last commit. Add an Every 2 case with the barrier and a header-only case with irreversible TRUNCATE. Verify the exact stored IDs independently. A late error plus an accurate receipt still leaves the wrong rows in place. If the checked snapshot is loaded instead of rejecting the change, verify 7 and 8 and make that behavior clear.

2. **High · A shared package file can include edits the user explicitly discarded.** `src/tools/toplsqltext.cpp:441–470,652–667` accepts Discard and leaves that editor live during the remaining questions. `src/tools/toplsqleditor.cpp:897–912` writes both tabs and marks both clean. Save a package pair as one .pls file, edit both tabs, then Close All. I picked Discard on the first and Save on the second. Both markers appeared in the file. Closing the tool did the same. Picking Save first asked just once about one tab and wrote both. Use an explicit decision covering both parts when saving the pair, or preserve the discarded part's on-disk text. Check both orders, Cancel, failed writes and originally separate files.

3. **High · New Sheet has no owning tool for a .pls save.** `src/tools/toplsqleditor.cpp:305–310,852–876`, `src/tools/toplsqltext.cpp:166,456,586–595,707–722`. The editor starts with a null Editor pointer. Opening database source assigns the owner. New Sheet sets only the schema. The new close prompt can invoke Save on an unbound draft, which offers Spec & Body and calls Editor->getAnotherPart before checking its type or owner. That method reads the tool's Editors. Confirmed the missing assignment and null state in the extracted New Sheet path. I did not trigger a crash. Restrict paired saves to supported bound objects, handle an unbound draft safely and keep it open on refusal. Exercise both a typed .pls name and the filter.

4. **High · Duplicating a row changes NULL Oracle LOBs.** `src/connection/tooraclequery.cpp:340–343` gives a NULL cell, which `src/widgets/toresultmodeledit.cpp:89–107` preserves during duplication. `src/result/toresulttabledata.cpp:1214,1235–1258` converts the cell to text before testing binary type and uses the same empty-text fallback for all LOB headers. The generated INSERT used `empty_clob()` for a NULL CLOB, a NULL BLOB and an empty binary BLOB. A nonempty binary control produced the expected HEXTORAW. This verifies SQL generation only. Keep NULL distinct from a zero-length locator and choose the matching LOB type. Extend `src/main/tosmoketest.cpp:13051–13095` with NULL and zero-length values of each type. Check IS NULL and length independently after Post and Commit.

**Prior findings rechecked at this commit**

- **Pass 20 stays open.** `src/tools/toworksheet.cpp:1524–1539,1649–1658,1709–1718,1986–2012,2296–2306,2332–2343`. With Auto Commit on, two selected INSERTs produced zero commits after a separate SELECT and two after a separate UPDATE. Refusing and rolling back the first commit in the latter run still persisted ID 2 and ended with “All 2 selected statements ran.” Use the current statement's kind and return failure to the runner before the next statement. See the earlier table for controls.
- **Passes 18 and 19 stay open.** With wrap, Replace All continued matching its replacements. The zero-width search also timed out. A failed second CLOB read still produced SQL containing the error text as data with no omission reported. See `src/widgets/toscintilla.cpp:474–490,518–555` and `src/core/tolistviewformattersql.cpp:213–214`.
- **Pass 17 follow-up stays open.** `src/assistant/toassistantgui.cpp:348–374` exported 50 of 151 rows via the assistant with no warning after Stop and after a late error. The grid correctly refused All Rows for both, and Displayed Rows worked. Rejecting tree export with a pointer to read_results is reasonable during the freeze.

**What passed or looked sound**

- `2740e190` addresses the original stored-key, corrected-cell, refused Post and failed loan paths on source review. `764bd80e` correctly detected earlier file changes and handled skipped inserts in the single-row and short-batch controls. With good rows only it stored ID 8 and counted the skipped ID 7. The held destination and TRUNCATE wording are improved.
- `55f0d229` retains the accepted A15 conversion ownership fix from pass 16. The value ordering test passed. The lost-commit message acknowledges uncertainty. The ordinary worksheet result fix leaves the separate script issue above.
- `751d8fae` improved draft removal and cancellation checks. Independent memo controls saved 100,000 bytes of multibyte text correctly. A read exception on piece two and a child process limited to a 4,096-byte file both produced a warning and left the existing file intact. These cover D5c with simulated LOB reads and real QSaveFile writes.
- `d9d83289` passed the individual draft, unrelated file, canceled and failed save controls. Workbook and text-file tests passed. In a controlled model at the 50-row cap, `src/widgets/toresultmodel.cpp:755–765` finished exactly when EOF had arrived and no data was buffered. It correctly waited in the other three combinations. A complete grid exported 151 rows.

**Evidence and limits.** Run the Python probes under `/tmp/astra-pass21-1oc8NuLB` from the checkout at `d9d83289`. Use import.py, pl.py, lobinsert.py, memo.py, grid.py, sql.py, search.py then trace.py, and commit.py then full.py. The matching text files record the results. These Linux checks extract production methods with Qt 6, QScintilla, SQLite, controlled provider responses and simulated UI choices. I also ran the four local test binaries for value ordering, workbook writing, workbook reading and text files. Fable supplied the full database and sanitizer results. I did not rerun those suites, installed packages, Windows or macOS. No production or test source changes, installation or push.

### Pass 20 · Multi-statement execution and script parsing · December 16

**Hold for the two transaction cases.** Please check them before a push. The worksheet changes in the working tree during this review were confined to close handling. All line references use `751d8fae`. Pass 18 also has two editor freezes and pass 19 has silent CLOB substitution.

1. **High · Whether a script commits depends on the last statement executed separately.** `src/tools/toworksheet.cpp:1514–1529,1636–1643,1699–1708,1973–1985,1882–1904,2254–2289`, `src/tools/toworksheet.h:336`. Normal execution assigns m_lastQuery. Direct execution in Run Script sends the current SQL to slotFirstResult but leaves m_lastQuery unchanged. Auto Commit tests that earlier statement's kind. Two selected INSERTs immediately after an ordinary SELECT caused zero commit calls. After an ordinary UPDATE the exact same selection committed twice. Switching Auto Commit off made the two controls agree. This older dependency was already present at `ba20ba52` in the worksheet at lines 1185, 1227, 1241–1248 and 1418–1420.

   Pass the actual statement kind through completion. Keep the refresh target separate. The same completion function also receives local commands at lines 1469–1476 and 1837–1839. Confirm that reporting a local command cannot itself commit outstanding changes. Test both Run Script and a selection with Auto Commit on and off, varying the preceding single statement. Check visibility from a second session and verify explicit transaction boundaries.

2. **High · A rejected automatic commit does not stop a multi-statement selection. Later changes can commit.** `src/tools/toworksheet.cpp:1639–1649,1665–1669,1986–2003,2286–2296,2322–2333`. The new failure path reports an error recursively, then returns normally to Direct. Its caller counts the failed statement and continues. The outer selection loop only stops on BatchExecException. With the first commit refused and rolled back, the second INSERT was committed and the final status said “All 2 selected statements ran.” The error had reached the worksheet. It did not reach the loop controlling execution. The single-statement tests at `src/main/tosmoketest.cpp:6400,6415` do not cover this transition.

   Propagate a failed commit as a failed statement to the script runner. A selection must stop before the next statement starts. A full script should follow the existing failure decision and stop on a lost session. Verify the status, count, error log, script output and absence of the second row. Exercise an actual deferred constraint on the first insert, followed by a valid second insert. Check independently that the second statement was never sent.

**Independent transaction evidence.** In `/tmp/astra-pass20-HpADGfzG`, run commit.py then full.py from the checkout. The second fixture runs the committed runScript and slotFirstResult methods, classifier and splitter with Qt 6 and QScintilla. SQLite in memory stands in for the database. The fixture models the two dispatch paths, extracts their statement assignment and completion calls and simulates a refused commit with rollback. The reporting widgets and worker are stand-ins. The counts below are the selection's calls, excluding the preceding action. A final rollback discarded anything still pending.

| Auto Commit | Prior action | First commit refused | Commit calls | Surviving IDs |
| --- | --- | --- | --- | --- |
| On | SELECT | No | 0 | None |
| On | UPDATE | No | 2 | 1 and 2 |
| On | UPDATE | Yes | 2 | 2 |
| Off | SELECT or UPDATE | No | 0 | None |

**Additional parser findings.** The standalone split.cpp probe uses the project splitter directly. Compile with C++20, -Isrc, src/parsing/toscriptsplit.cpp and pkg-config Qt6Core. These findings concern the emitted statements and their classification. No live backend was used.

3. **Medium · A PostgreSQL nested comment can create a phantom statement or hide the final SELECT.** `src/parsing/toscriptsplit.cpp:62–67,141,325–339`, `src/tools/toworksheet.cpp:1355–1374,2278–2284`. The scanner counts nested comments, but bare stops at the first closing marker. `select 1; /* top /* inner */ outer */` produced two statements. The second was just the comment. Moving the comment before the SELECT made OUTER the first word of the statement. Both defeat routing the last SELECT to the results grid. The existing test at `tests/scriptsplittest.cpp:154–166` embeds a nested comment after SQL within one statement. Add leading and trailing comment-only cases and assert classification as well as statement count.

4. **Medium · A trailing comment on Oracle EXEC swallows the generated END.** `src/parsing/toscriptsplit.cpp:152–154,226–232`. The input `exec p(1); -- report` produced `BEGIN p(1); -- report; END;` on one line. END is inside the comment. The control without a comment yielded a complete block. Preserve quoted double dashes inside arguments, move any actual trailing comment away from generated syntax and test calls with and without a terminating semicolon.

5. **Medium · MySQL subtraction followed by unary minus merges statements.** `src/parsing/toscriptsplit.cpp:56–61,261–272`. `select 5--2; select 8;` followed on the next line by `select 9;` came back as one statement. Spacing the two minus signs produced three. The project's MySQL lexer at `extlibs/mysql-grammar/MySQLLexer.g4:3686–3687` requires whitespace, a line break or end of input after the pair for a comment. Apply the dialect rule in both scans. Retain a real double-dash comment control.

### Pass 19 · Values exported as SQL · December 16

**High · An unreadable Oracle text LOB becomes a valid INSERT containing an error message.** At `751d8fae`, `src/connection/tooracledatatype.cpp:46–66,146–174` appends the diagnostic to any text read so far. On a short read it can append a truncation label. `src/core/tolistviewformattersql.cpp:176–215` checks the binary path but passes the text result from userData straight to longText. The resulting INSERT passes the checks at `src/tools/toresulttableview.cpp:1236–1245,1319–1328`. The workbook changes cover a different writer.

With a simulated exception after the first piece, the actual CLOB accessor and SQL formatter produced `TO_CLOB('before {could not be read: read failed}')` with an empty notWritten. A first-read failure exported just the message. A premature end included the truncation label. A legitimate text cell containing the same diagnostic yielded exactly the same SQL as the failed read. The failed BLOB control set notWritten with the row and column.

Use a read that reports status independently of the text and verify completeness. Refuse the export and preserve any existing file on a first or subsequent read failure. Include a genuine text value containing the diagnostic, a short read, multibyte data and a normal CLOB. The round trip and BLOB refusal steps at `src/main/tosmoketest.cpp:15923,16234` miss the failing text read. The relevant text branch was added in `bf093801`. This is separate from A15 ownership.

**Medium · MySQL TIME loses fractional seconds even if the driver supplies them.** `src/connection/toqmysqlquery.cpp:166–173,201–216` converts QTime to whole seconds before the literal formatter gets it. A QTime of 03:04:05.120 or 03:04:05.987 became 03:04:05 in SQL. Both the same QTime sent directly to the literal formatter and the corresponding QDateTime passed through the provider conversion retained the milliseconds. The whole-second case passed. This is conditional on the driver delivering a QTime with nonzero milliseconds. Verify on a dedicated MySQL and MariaDB TIME(3) column, logging the driver value before conversion. This differs from the known DATETIME(6) driver limit. `tests/sqlliteraltest.cpp:106–108` tests only whole seconds for TIME.

**Evidence.** Run `python3 /tmp/astra-pass19-V548psCo/sql.py` and `python3 /tmp/astra-pass19-V548psCo/timecheck.py` from the checkout. The SQL test extracts the accessor and formatter with fake OCI reads, Qt model and connection settings, using a C++ runtime cast for the fixture. The time test uses the provider's conversion switch and the project's literal code. No scripts were applied to a database and no live provider was run.

### Pass 18 · Search and Replace in a SQL editor · December 16

**Hold for two reproducible UI freezes.** Checked the editor and search bar at `751d8fae`. The relevant files are unchanged in the working tree. These paths are separate from the current file and grid fixes.

1. **High · Replace All can revisit its own replacements indefinitely.** `src/widgets/tosearchreplace.cpp:127–138,180–190`, `src/widgets/toscintilla.cpp:474–490,543–555,712–715`. With Match case off, replace id with ID in `select id, id`. The search wraps. Once both names are uppercase it still alternates between positions 11 and 7, replacing ID with ID. With Match case on, replacing id with order_id repeatedly creates order_order_id and longer names. The UI thread never reaches endUndoAction. With Match case on, id to ID completes in two edits. Limit replacements to the original matches. Verify before and after the cursor, adjacent matches, shorter and longer replacements and one Undo restoring the buffer. Put an external timeout on the test so a regression cannot stall a suite.

2. **High · A regular expression matching an empty range can freeze Find.** `src/widgets/toscintilla.cpp:497–540`. Regular Expression mode, search for `^` in `select 1`. Eight consecutive highlight iterations found the same range [0,0). Assigning the next start to the end never advances. The unmodified code did not return. The control `^select` completed. After a zero-length match, advance to the next character boundary or finish at end of document. Cover multiple lines and non-ASCII text.

3. **Medium · Enter in Replace can change the wrong occurrence.** `src/help/searchreplace.html:22`, `src/widgets/tosearchreplace.cpp:75–82,167–177`, `src/widgets/toscintilla.cpp:479–490,543–548`. Enter in Find selected the first id at position 7. Enter in Replace with order_id changed the second at 11, leaving `select id, order_id`. The documented current match was untouched. A single occurrence hid the issue because search wrapped. Test both Enter and the shortcut, checking text and selection after each action.

4. **Medium · Find selects non-ASCII matches without highlighting them.** `src/widgets/toscintilla.cpp:115,499–500,523–538`. QScintilla uses UTF-8 here. The manual highlight scan uses QString lengths for both the byte range and the UTF-8 search buffer. Searching for é in café déjà selected the first é but marked no bytes. Searching for x after four é characters selected byte 9 but marked nothing. The ASCII control marked both occurrences. Check byte ranges for the entire search string and document, including text beyond the first line.

**Independent evidence.** Run `python3 /tmp/astra-pass18-Vyph6uQ4/search.py`, then `python3 /tmp/astra-pass18-Vyph6uQ4/trace.py` from the checkout. The first extracts the committed search handlers and editor methods into a Qt 6 QScintilla fixture with real combo boxes and a 1.5 second timeout per process. The second instruments the same loops with an eight-iteration bound. Logs are search.txt and trace.txt. No installed application or database was used.

### Pass 17 · Recheck of the four headline issues · December 16

**All four original reproductions now pass in Fable's working tree over `751d8fae`.** This supersedes the hold on those specific cases in passes 13–16. The edits were uncommitted at the time of testing. Other findings retain their own status. This is a targeted recheck, not release sign-off.

| Earlier finding | Result with the working edits |
| --- | --- |
| Pass 13 items 1 and 2, workbook replacement | `src/core/toxlsxwriter.cpp:132–139,287–330` rejected all three limited writes (2,048, 4,096 and 4,800 bytes) and preserved the prior workbook byte for byte. The standalone xlsxtest also passed. `src/core/utils_part.cpp:293–304` asked on both dotted names. No returned an empty target and Yes returned the exact .xlsx path. |
| Pass 14 item 1, closing a modified PL/SQL tab | `src/tools/toplsqltext.cpp:441–477,652–689` asked before closing. Cancel, canceled Save and failed writes kept drafts in Close, Close All and tool close. Discard on one tab followed by Cancel on another kept both. |
| Pass 14 items 2 and 3, file association and draft reuse | `src/tools/toplsqltext.cpp:135–185` opened the procedure separately for one- and two-line notes. Save asked for its own filename. Reopening the same procedure preserved edits and undo. The missing body control in item 4 also saved just the specification. |
| Pass 15 item 1, Stop then All Rows in the grid | `src/widgets/toresultmodel.h:215–221`, `src/tools/toresulttableview.cpp:1176–1206,1254–1262` refused the stopped result and the late failure. Displayed Rows wrote 50, and All Rows on the complete control wrote 151. The pass 15 item 2 execution plan also correctly refused export. |

**Separate follow-up · The assistant still silently exports an incomplete grid.** `src/assistant/toassistantgui.cpp:348–374` refuses a tree but passes a flat model directly to the workbook writer, bypassing the grid's completeness check. `src/assistant/toassistantsession.cpp:1890–1895` treats an empty problem as saved. The same model that refused All Rows through the grid gave the assistant 50 data rows, no problem and no notes after Stop and again after a late error. The control returned 151. For an incomplete model, refuse a full export or explicitly identify a partial export and the actual count. Exercise both entry points with the same stopped and failed model. Check the text formats too.

**Evidence.** `/tmp/astra-recheck-pGyaMwG3` contains the working file hashes, harnesses and results. Linux Qt 6, offscreen QScintilla, controlled tab choices, a simulated query and actual XLSX output with independent ZIP/XML checks. These checks used isolated methods and standalone tests. No installed application or live database suite was run.

### Pass 16 · A15 conversion ownership recheck · December 16

**Accept the conversion-failure fix in `55f0d229`.** This closes pass 10 item 7 only. The release holds from passes 13–15 remain. In particular, retain the W2 Stop case and the PL/SQL draft and workbook overwrite cases below. This recheck does not sign off the entire commit.

`src/connection/tooraclequery.cpp:445–452,466–473,497–504,531–538` now keeps a local unique owner through converter construction, dispatch, QVariant creation and assignment into the destination. The owner releases only after the value has moved. The move and destruction paths are in `src/core/toqvalue.cpp:105–121,132–140,274–280,397–402`. On a throw before handoff the cell holder and its session reference are released locally.

**Independent control.** Run `python3 /tmp/astra-pass16-uPM53glc/lob.py` from the checkout. I extracted the four conversion blocks and the actual value construction, move, type check and destructor from each revision and compiled them with copy elision disabled. The converter and OCI holder are stand-ins. A weak reference observes whether each cell retains the session. Two collection branches, CLOB and BLOB were tested separately.

| Read outcome | `764bd80e` | `55f0d229` |
| --- | --- | --- |
| Success, held until cell destruction and then released | 4 of 4 | 4 of 4 |
| Constructor throws, session released | 0 of 4 | 4 of 4 |
| Dispatch throws after beginning conversion, session released | 0 of 4 | 4 of 4 |
| Test interruption just after holder allocation, session released | No test hook | 4 of 4 |

Fable's committed smoke checks in `src/main/tosmoketest.cpp:13045–13125` cover successful reads and the new interruption for each kind. They require the expected failure message and a zero session count for the original session. I reviewed that logic. I did not rerun Oracle, the sanitizer build or the installed application. The separate workbook and memo read issues concern how an error after successful conversion is handled.

### Pass 15 · Stopped results, execution plans and text exports · December 16

**Reopen the Stop case under W2.** The earlier fix for a reported late fetch error held in the control. Stopping the original query before starting export still permits a partial result to be saved as complete. Passes 13–14 below also have release holds. Line references and probes use `764bd80e`. Fable committed `55f0d229` during the sweep. It changes Auto Commit handling in the worksheet, not the Stop or export logic reviewed here.

1. **High · Stop followed by Export All Rows silently writes a partial result.** `src/tools/toworksheet.cpp:322–326,1737–1740,2376–2379,2941–2950`, `src/tools/toresulttableview.h:265–269`, `src/widgets/toresultmodel.h:69–77,215–218`, `src/widgets/toresultmodel.cpp:150–181`, `src/tools/toresulttableview.cpp:273,340,1040–1048,1176–1206,1221–1228,1254–1262`. Stop calls cleanup, which disconnects the query before stopping it and emits done. The view marks the result finished. No failure or incomplete state distinguishes it from normal completion. The file dialog defaults to All Rows at `src/widgets/toresultlistformat.cpp:116–128`.

   **Qt control.** With 50 rows loaded and more available, the Stop action left Finished true with no failure. Export All Rows returned success. Counting the worksheet XML gave 50 data rows and a header. The normal completion control exported 151 data rows and a header. Injecting a late error instead refused All Rows and produced no file. Displayed Rows still wrote 50 in both partial cases. Use a distinct incomplete state for an interrupted read. Keep Displayed and Selected available, refuse All Rows after Stop for workbook, text and clipboard, and preserve any previous output. Verify on a real large PostgreSQL grid using the worksheet Stop action once results show and before EOF. Include an unbroken run and a fresh query after Stop. The tests at `src/main/tosmoketest.cpp:5710–5800` cover the export dialog's Abort and a read failure. Neither presses Stop before exporting.

2. **Medium · Assistant workbook export of a visible plan can succeed with only headings.** `src/assistant/toassistantgui.cpp:107–154,289–342,348–368`, `src/tools/toresultplan.cpp:272–275,297–300,326–336,436–447,531–538,902–914`, `src/core/toxlsxwriter.cpp:92–107,212–225`. The grid picker accepts a tree. The plan starts below a blank container and exposes values via DisplayRole. Its first column is Operation. The writer takes only top-level rows, skips column zero and reads ordinary cells through EditRole. A real Qt tree with this structure displayed TABLE ACCESS, FULL and EMP. The resulting worksheet contained only the Options and Object name headings, with empty problem and notes. Flatten the actual visible columns and tree in order, or refuse unsupported views before opening a destination. Check nested nodes, a hidden column and a normal flat result.

3. **Medium · CSV can alter headings or produce malformed fields.** `src/core/tolistviewformattercsv.cpp:64–70,87–104,123–130`, `src/widgets/toresultlistformat.cpp:133–141,156–160`. With the default settings a header named `Share %1` next to `Label` was read back as `Share ` and `%4"Label"`. The same percent text in a data cell survived. Chained arg calls reinterpret the header as a placeholder. Separately, the editable delimiter is honored for wrapping but escaping always doubles double quotes. With apostrophes as delimiters the strict reader rejected O'Brien and the formatter doubled unrelated double quotes. The default double quote control round-tripped. Format headings in one pass, escape the selected delimiter consistently or reject unsupported settings. Check the entire parsed table, including headings.

4. **Medium · XML spreadsheet export can produce unreadable files.** `src/core/tolistviewformatterxlsx.cpp:61–70,127–145`, `src/core/utils.h:59`, `src/tools/toresulttableview.cpp:1319–1328`, `src/core/utils_part.cpp:345–354`. The declaration always says UTF-8. With ISO-8859-1 configured, café was encoded in Latin-1 and an independent XML reader rejected the output. The UTF-8 control parsed. Independently, a vertical tab in a cell produced invalid XML even under UTF-8. Use a matching encoding for the declaration and actual bytes. Refuse or explicitly report characters XML cannot represent before publishing. This is the .xml format, separate from .xlsx.

**Reproduction.** Run `python3 /tmp/astra-pass15-b6HkuoP3/grid.py` and `python3 /tmp/astra-pass15-b6HkuoP3/formats.py` from the checkout. The first extracts the Stop, cleanup, completion and workbook paths with a Qt action and model, stand-in query, simplified signal wiring and plan fixture. It uses the project's workbook writer. The second extracts the CSV and XML formatters and reads back the output independently. These checks did not run an installed TOra session or a live database.

### Pass 14 · PL/SQL drafts and the worksheet close sequence · December 16

**Hold for lost edits and overwrites.** Reviewed `764bd80e`. Pass 13 just below also has two workbook replacement failures. These cases are independent of the pending provider and Auto Commit work.

1. **High · PL/SQL Close and Close All discard unsaved text without asking.** `src/tools/toplsqltext.cpp:256–272,349–364,419–426,589–629`, `src/widgets/toworkspace.cpp:331–345`, `src/main/tomain.cpp:1180–1185`. The inner Close removes and deletes the page. Close All repeats that for each tab. The outer tool close saves splitter geometry and delegates to QWidget without checking drafts. The probe observed the destruction of a modified page, both modified pages in Close All and a modified page on accepted tool close. No save or file choice occurred. Use an explicit save, discard or cancel decision for each dirty tab before destruction. Keep the draft on failed or canceled Save. Check the tab X, Close All, closing the tool, Disconnect and Quit. Saving a local file must not implicitly compile the editor text.

2. **High · Opening stored code can redirect the next Save to an unrelated file.** `src/tools/toplsqltext.cpp:135–165,182–187,471–476,536–545`, `src/tools/toplsqleditor.cpp:267–275,574–581,842–854,901–906`. Save a one-line New Sheet as notes.sql, open procedure HR.P, edit it and use Save. The saved sheet still has the caption Unknown and qualifies for reuse. The editor changes its database object but keeps notes.sql. The probe replaced that file with the procedure, with zero filename questions. A saved two-line sheet exposed the other branch. Opening HR.P returned true without a single source read and left the unrelated notes visible. Reuse only an actual empty unbound placeholder. Verify the old file remains byte-identical and the new tab has the right object and its own save target, with one- and two-line controls.

3. **High · Reopening the same procedure silently erases a one-line draft and its undo history.** `src/tools/toplsqltext.cpp:139–146,160–165,479–495`, `src/tools/toplsqleditor.cpp:424–429`. Replace the entire procedure text with a one-line draft and open it again from the tree. Matching by tab caption bypasses the modified check on Unknown. The line count triggers readData. QScintilla reported modified before, clean afterward, draft gone and no undo. The two-line control retained both edits and undo. Focus an existing document without reloading it. Exercise a single empty line too.

4. **Medium · A missing package body becomes a bogus second statement in a saved .pls file.** `src/tools/toplsqltext.cpp:471–476,492–495`, `src/tools/toplsqleditor.cpp:372–381,424–433,858–887`. With zero source rows for the body the editor still creates a tab containing CREATE OR REPLACE followed by a slash on the next line. The empty check comes after adding both. Save accepted it as the other half and wrote that incomplete statement after the valid specification. The control with body rows wrote both definitions correctly. Distinguish an absent body from a loaded one, allow the spec alone to be saved as such and refuse combined export when either half is unavailable. Test read failures separately.

5. **Medium · Canceling worksheet close at the transaction question leaves an unsaved buffer marked clean.** `src/tools/toworksheet.cpp:831–839,929–960,3060–3071,3091–3106`. Answer Discard to the file question and Cancel to the transaction question. The close fails and the draft remains visible, now clean. On the second close, Rollback completed the close with no second file question. Across two attempts the probe saw one file question and two transaction questions. Discard was explicit on the first attempt, so the concern is the clean state after canceling that attempt. Defer clearing the flag until close succeeds or scope that decision to a single close attempt. Check the same path when the session refuses to unlock.

**Evidence and limits.** From the checkout run `python3 /tmp/astra-pass14-g7lTtRjp/pl.py` and `python3 /tmp/astra-pass14-g7lTtRjp/close.py`. The probes extract the committed methods and use Qt 6 tabs and QScintilla with stand-ins for the surrounding app, source rows, file choices and transaction answers. Temporary file writes use QSaveFile. Only the tool's accepted close and deletion were modeled for the outer path. No real Disconnect or Quit was run. The existing PL/SQL smoke step around `src/main/tosmoketest.cpp:10653–10671` checks a front tab saved to .sql. It misses subsequent reuse and close. The disconnect step around lines 13388–13523 covers the file question separately.

### Pass 13 · Workbook replacement and SQL editor files · December 16

**Hold for the two workbook cases.** Reviewed at `764bd80e`. The first case uses the production sheet name and a single plain text value. I corrected the severity of the invalid sheet name test in pass 12.

1. **High · A failed workbook write can destroy a good workbook and still report success.** `src/core/toxlsxwriter.cpp:120–140,219–236`, `src/tools/toresulttableview.cpp:1262,1309–1317`. The writer gives libxlsxwriter the actual destination and trusts workbook_close. In a private test folder I wrote and verified a 5,251-byte workbook, restored it before each case, then limited only the second writer process's output file size. At 2,048 bytes it reported ZIP_ERRNO but replaced the old file. At 4,096 and 4,800 bytes it returned empty problem and notes, which the UI reports as success. All three results failed Python's ZIP recognition. This models a late write failure on Linux with libxlsxwriter 1.1.7. A successful library return alone is insufficient on this build. Stage in a separate file, verify the completed archive and expected entries, check write and close errors, and publish atomically only on success. Preserve the old bytes and report failure in all three cases. The missing directory in `tests/xlsxtest.cpp:176` only covers failure to open.

2. **High · Typing a dotted name can replace a different file without confirmation.** `src/core/utils_part.cpp:267–284,300–321`, `src/core/toexportsettings.h:133–134`, `src/tools/toresulttableview.cpp:1299–1309`. With an existing report.v2.xlsx and no file called report.v2, the Qt file dialog accepted report.v2. The generic helper respects its suffix, so its replacement check sees no change. The grid appends .xlsx afterward. The real writer replaced the existing workbook. budget.2026 had the same outcome. The control report correctly requested confirmation for report.xlsx. Resolve the exact target before the replacement check. Test refusal and acceptance, missing and uppercase extensions, and a dot in the directory only. The helper checks near `src/main/tosmoketest.cpp:7517–7526` do not exercise the later append.

3. **High · External edits become invisible after a canceled or failed file action.** `src/editor/toworksheettext.cpp:652–663,710–736,844–869`, `src/core/tofilemenu.cpp:264–277`. Save As clears the watch before opening the dialog. Cancel or failure leaves the current editor without its watch. Failed Open does the same before reading. Answering No to Reload returns with signals blocked, even after a subsequent successful Save re-adds the path. A Qt watcher on an existing file delivered one external change in the control, zero in each of these four cases. A later Save can replace outside work without warning. Preserve the original watch until a switch succeeds, restore signals on every return and re-arm after an external atomic replacement. Verify two successive edits including after No, plus Save As to a different file.

4. **Medium · Save and Discard both do nothing when opening a recent file in a modified worksheet.** `src/main/tomain.cpp:807–818`, `src/core/utils.cpp:292–305`, `src/editor/toworksheettext.cpp:668–703`. The helper returns button indexes 0, 1 and 2. The early return for values below 2 makes Save unreachable and rejects Discard. The Qt button probe saw zero writes and no open for either. New worksheet did request a new sheet. Test the Recent action with focus in the editor, including failed Save and canceled Save As. Preserve the draft on failure. Ordinary File Open uses a different route at `src/main/tomain.cpp:909–917`.

5. **Medium · Explicit line endings damage UTF-16 files.** `src/core/utils_part.cpp:82–134,345–351,376–394`, `src/help/preferences.html:65`. The configured line ending conversion operates on encoded bytes. For a script containing 上 (U+4E0A) it inserted a carriage return inside that character as well as before each real newline. Both UTF-16LE and UTF-16BE round-tripped under Default and failed with Windows. UTF-8 passed both. Normalize text before encoding and leave binary writes unchanged. Exercise the combined save path with these settings, which the codec-only checks in `tests/textfiletest.cpp` omit.

**Evidence.** `/tmp/astra-pass13-gWnLXyOX` contains write.cpp, late.py, files.py, watch.py and outputs. From the checkout run the Python probes with Qt 6. The late probe uses the write executable compiled from write.cpp and src/core/toxlsxwriter.cpp with C++20, -Isrc, -DTORA_HAVE_XLSXWRITER, -Dtora_EXPORTS and pkg-config Qt6Gui xlsxwriter. The picker used Qt's offscreen nonnative dialog. The watcher harness extracts the editor methods and button mapping from the commit with a stand-in editor buffer, controlled file choices and real Qt notifications. These are isolated checks. No installed GUI, database or platform coverage is implied.

### Pass 12 · Workbook export of an unreadable value · December 16

**High · The workbook can silently replace an existing file with an error message in a cell.** At `src/core/toxlsxwriter.cpp:183–211,219–236`, the writer takes a complex text value through `userData()` and writes it as ordinary cell text. A failed Oracle CLOB or NCLOB read produces a `{could not be read: ...}` value in `src/connection/tooracledatatype.cpp:50–65,146–175`. The writer has no failure signal for this case. The binary branch similarly catches a failed read and substitutes `(could not be read)`. `src/tools/toresulttableview.cpp:1248–1263,1303–1317` treats an empty problem string as a successful export.

**Independent result.** `/tmp/astra-workbook-gRhIWPR2/probe.cpp` compiles the committed `src/core/toxlsxwriter.cpp` with Qt 6 and the installed libxlsxwriter. A model returns a stand-in CLOB whose userData reports a read failure. The probe seeded the destination with `existing workbook`. `toXlsxWriter::write()` returned an empty problem and empty notes, replaced that file, and put `{could not be read: unavailable}` in the worksheet XML. The first attempt used QStandardItemModel without a UserRole value and exported a blank cell. I corrected the fixture to return the value as the real result model does. This is an isolated control, not a live Oracle test. The actual Oracle value's read-error string is visible in the cited code.

**Correction after checking the callers · Test-only case.** The direct writer control in badname.cpp passed a leading apostrophe and reproduced replacement even when the sheet was refused. I overstated its severity. Both production callers at `src/tools/toresulttableview.cpp:1262` and `src/assistant/toassistantgui.cpp:368` supply an empty name, producing Result. Keep the refused name as a writer test only. Pass 13 reproduces replacement using the normal name and ordinary text. The failed LOB finding stands.

**Acceptance.** Surface a failed LOB read as a failed export before publishing the workbook. Keep the previous destination byte-identical. Test an unreadable CLOB and BLOB, a readable LOB, and cancellation or an error after a prior row was written. A text cell that genuinely contains the same words must remain ordinary data, so distinguish error state from text content. Also check the return codes of `worksheet_write_string` and `worksheet_write_number` on this path.

Fable is working on Data tab and provider fixes. This sweep covers the separate workbook writer. No source files were changed by Astra.

### Pass 11 · Deleting drafts, import cancellation and Oracle values · December 16

**Hold the next release.** Mark reports `06ef66a7` is pushed and installed. All references below use that commit. Fable's ongoing Data tab edits are outside this review. The first two cases are distinct from pass 9's stale key after Post and pass 10's changed CSV. Please add them to the must-fix tests.

1. **Critical · Deleting an unposted duplicate can delete its original and insert the unwanted copy.** `src/widgets/toresultmodeledit.cpp:80–85,106–132,392–440`, `src/result/toresulttabledata.cpp:273–283,545–568,916–934,981–998,1211–1248`, `src/tools/toresulttableviewedit.cpp:196–200,219–249`. Duplicate ID 1, type 7 and “draft” in the copy and delete it without first leaving the row. A real Qt selection model changes the current row during beginRemoveRows. The connected rowLeft posts the pending Add and clears Changes before recordDelete runs. The saved row still has the source's hidden key. With the toolbar's queued Post and then Commit, the probe inserted ID 7 and deleted ID 1. The original was gone and the unwanted draft remained. The keyboard-style path produced the same final rows. Disconnecting just rowLeft gave no SQL and preserved all three originals. A plain Add followed by Delete also posted the draft. Its missing key blocked the delete, but Cancel edit and Commit then saved the draft.

   **Acceptance.** Keep model-driven selection changes during removal from posting any draft. Cancel the pending Add without issuing SQL or touching the original, including with earlier work pending. Check keyboard and toolbar deletion. Use a real current index and selection, let queued calls run, commit and inspect both IDs independently. Also exercise a selection mixing an added row with existing rows. The unordered set of nonpersistent indexes at `src/tools/toresulttableviewedit.cpp:228–240` can shift when the added row is physically removed. In isolation with rowLeft disconnected, I saw ID 3 deleted instead of selected ID 2. Treat that as a regression case when fixing the first issue.

2. **Critical · Cancel can return before the worker starts clearing the table, yet TRUNCATE still runs.** `src/tools/toimportengine.cpp:302–316,691–720,874–880`, `src/tools/toimportdata.cpp:1428–1433,1788–1803`. A second thread completed cancel() while acquiring the loan, before state->sub was published. No statement was running to interrupt. The worker proceeded to count and truncate before checking the flag. A second control canceled just after the count with the same outcome. With immediate TRUNCATE modeled, two original rows disappeared and the receipt claimed the table was unchanged. A transactional DELETE control restored the originals.

   **Related commit boundary.** At `src/tools/toimportengine.cpp:745–768,808,857–864,935–963`, when Cancel returned after the insert and before the next commit, Every 2 still committed both rows. Once at the end rolled back at the same point. Define the point beyond which cancellation cannot prevent an operation. Honor a completed request before each new irreversible operation, distinguish already dispatched work and report actual outcomes. The existing smoke test at `src/main/tosmoketest.cpp:14019–14051` waits until rows are sent with the default options. Add deterministic barriers before loan publication, after count and before scheduled commit. Verify no unexpected SQL and check original contents, not only counts.

3. **High · Duplicate can write the literal text `deleted value(clone)` to a CLOB.** `src/core/toqvalue.cpp:81–103,307–315`, `src/widgets/toresultmodeledit.cpp:80–101,283–303,356–368,400–409`, `src/result/toresulttabledata.cpp:1144–1196`. Duplicate a row whose text is “one” in a complex CLOB value, change only the duplicate's visible ID and commit. Qt detaches the shared row when writing. The destructive copy constructor replaces the original grid cell with a marker. A second detach leaves the marker in the pending Add even though the new grid row still shows “one”. The actual generated INSERT stored the marker. The original database value remained “one”. Plain text copied correctly. Also, the complexity check in commitAdd runs on a string derived from editData(), which can include editor descriptions or errors.

   **Acceptance.** Either preserve exact typed data across duplicate and edits, or explicitly refuse unsupported copying before changing the model. Test a CLOB alone, BLOB alone and the ordinary text control. Verify the source grid, copy, stored values and cancellation. The pass 10 conversion exception remains a separate A15 finding.

4. **High · Memo Editor Save to file skips multibyte CLOB characters and reports success.** `src/editor/tomodeleditor.cpp:61–103`, `src/connection/tooracledatatype.cpp:177–196`, `extlibs/trotl/src/trotl_lob.cpp:540–580`. The editor advances by byte count. [Oracle's OCILobRead2 contract](https://docs.oracle.com/en/database/oracle/oracle-database/26/lnoci/lob-functions.html) uses character offsets for CLOB and NCLOB and byte offsets for binary LOBs. With an eight-byte simulated buffer the first four é characters consumed eight bytes. The next read started at character 9, skipping ABCD. Saving `ééééABCDEFGHIJKL` returned success with `ééééEFGHIJKL`. The ASCII control matched. Use OCI's returned character count for the next character offset and keep byte counts for file output. Test multiple real chunks, NCLOB, BLOB, and compare the entire file.

5. **High · A failed memo save can destroy the previous file.** `src/editor/tomodeleditor.cpp:61–82,89–103`, `src/core/utils.h:308–327`. The editor opens the destination directly for writing. An injected failure at the second read left only the first eight bytes in the preexisting file. The probe catches the error outside the writer. The actual save path has no local read-error handler. Stage replacement, check every write and final commit, preserve the original on failure and report the error. Test Cancel in the chooser, late read failure and short write with a preexisting destination.

**Reproduction.** Run the Python files in `/tmp/astra-pass11-azQA7unf/` from the checkout. Each has a corresponding text log. `remove.py` uses the actual Qt 6 selection model, extracted rowLeft, removal and posting logic, and in-memory SQLite. Modes 2 and 3 compare the same duplicate with the signal disconnected and connected. Mode 5 queues the toolbar's Post. The harness stubs the view and reload. `delete.py` is an exploratory mixed-selection control whose set order varies. `cancel.py` uses the committed worker loop and Cancel with deterministic thread handoffs and simulated provider interruption. `grid.py` uses the actual value copy and model methods with a stand-in for the Oracle cell. `memo.py` uses the committed read loop, offset and writer with a simulated character reader. No live database or GUI run. After reboot I reran pass 10's `lifetime.py`. Output matched byte for byte. All four successful controls released their session and all four injected conversion failures retained it. Fable supplied the live Oracle and sanitizer results.

### Pass 10 · Import, commit outcomes and A15 · December 16

**Hold at `06ef66a7`.** The most urgent new finding is a replacement import that can commit an empty table after a successful check. The wrong-row and lost-edit findings from pass 9 also stand at this revision. A6 and A23 retain their prior dispositions. The original A15 lifetime fix looks sound once the cell owns the value. I would close the conversion failure below before signing off.

**Independent evidence.** From the checkout run `python3 /tmp/astra-pass10-bBE4bf1Q/probe.py` and `python3 /tmp/astra-pass10-bBE4bf1Q/lifetime.py`. The adjacent text files contain the outputs. Both compile pinned code with Qt 6. The first runs the CSV reader, checker, SQL builder, extracted load loop and receipt logic against in-memory SQLite with a small bind and transaction adapter. It models immediate TRUNCATE with a separately committed delete. The second runs the four Oracle conversion sequences, both provider commit methods and the worksheet result handler with simulated drivers, value wrappers and UI callbacks. These checks exercise control flow. Fable supplied the live suite and sanitizer results. I did not run a live database, GUI, sanitizer or package test.

1. **Critical · A different file can replace the table after Check.** `src/tools/toimportdata.cpp:585–622,1126–1143,1294–1296,1346–1362` and `src/tools/toimportengine.cpp:581–623,691–720,874–891,946–964`. Check saw IDs 7 and 8. After replacing the file with just its header, Load with Delete all rows and Once at the end committed zero rows over two originals. The receipt reported success. A same-length change to IDs 3 and 4 committed those instead. The unchanged control stored 7 and 8. A failed insert after DELETE restored the originals. The user confirms clearing the table, but a fresh check of the header-only input would disable Load. Load reopens the path without tying it to what was checked and empties the table before reading a data row.

   **Acceptance.** Use a stable snapshot of the checked input, or refuse changed input before clearing the table or making any partial commit. Checking the row count alone misses the same-size case. Repeat both substitutions after a successful Check, including Every N and TRUNCATE. Verify the original rows survive a refusal from an independent session. Require a fresh Check before using changed data.

2. **High · A skipped INSERT is counted as committed and included in the cleaned copy.** `src/tools/toimportengine.cpp:683–687,780–794,839–864,1057–1076` and `src/tools/toimportdata.cpp:1395–1397`. An SQLite trigger ignored ID 7 without raising an error. With one input row the table was empty, yet the receipt claimed one inserted and the copy recorded one. A two-row batch stored only 8 but reported two and marked both for the copy. The single-row path checks zero only for Update and Delete. The batch discards the affected count. Test plain Insert on PostgreSQL with a BEFORE INSERT trigger returning NULL for one ID. A count mismatch needs rollback or reconciliation before success. Never replay the entire partially applied batch without first undoing it. Keep Merge semantics separate.

3. **High · Auto Commit failure is followed by a successful worksheet result.** `src/tools/toworksheet.cpp:1986–2003,2040–2062,3182–3188`, `src/core/utils.h:228–231`, `src/main/tomain.cpp:1390–1416`, `src/assistant/toassistantsession.cpp:785–823`. With Auto Commit enabled the callback reported success before commit. Injecting a deferred constraint rejection then produced an error status immediately followed by “1 row processed” and a worksheet log containing only that success. The main message history can retain the error. Auto Commit defaults off. For a real deferred constraint violation, require one final failed outcome in the worksheet and assistant, preserve the commit error, and verify the stored rows. Also verify a successful automatic commit reports the final transaction state.

4. **High · A lost commit reply gives unsafe retry advice.** `src/connection/toqmysqlconnection.cpp:217–229`, `src/connection/toqpsqlconnection.cpp:586–606`, `src/connection/toqsqlconnection.cpp:222–227`, `src/tools/toimportengine.cpp:745–756,969–986`. Both providers append “Nothing was committed” to a message advising another run. Both gave the identical advice when a simulated server committed before losing the response and when it never applied the commit. The importer's unknown-outcome warning then contradicts the embedded provider text. This is a production consequence of D5a. Use a commit-specific message asking the user to verify the outcome before retrying. Test both outcomes and no automatic replay. Keep definite server refusals distinct.

5. **High · Import rollback can wrongly promise the original table is intact.** `src/tools/toimportdata.cpp:352–375,528–532,1346–1359,1398–1407,1460–1467,1644–1655` and `src/tools/toimportengine.cpp:715–720,988–1000`. The initial TRUNCATE warning is correct for an immediately committed operation. In the model, the first insert failed before the first scheduled commit, the table stayed empty and the final message said “the table is as it was.” TRUNCATE is also selectable with Don't commit, whose Rollback dialog and completion promise restoration. Track a successful irreversible emptying separately from pending inserts. Test both paths and keep DELETE as the rollback control. The successful TRUNCATE smoke case at `src/main/tosmoketest.cpp:13975` cannot catch this.

6. **High · The confirmation can name a different destination from the held import.** Source review only. `src/tools/toimportdata.cpp:223–227,622,664–679,1290–1305,1458–1479` and `src/tools/toimportengine.cpp:1055–1056,1214–1243`. Load captures one table and the engine keeps that loan. The Commit and Rollback questions use the current editable table text. Load into A with Don't commit, change the table field to B, allow description and checking to finish, then inspect both questions. The transaction remains on A. Bind confirmations to the resolved destination of the held load or prevent changing it until the transaction ends. Check the two tables independently.

7. **High · A15 can retain the Oracle session on conversion failure.** `src/connection/tooraclequery.cpp:442–447,460–465,488–493,519–524`, `extlibs/trotl/src/trotl_convertor.cpp:61–75,109–123,214–255` and `extlibs/trotl/src/trotl_error.h:134–150`. Each raw allocation now holds a shared session reference. Conversion can throw before the pointer reaches the owning toQValue. Injecting a conversion exception retained the session in all four sequences after all normal owners were gone. All four success controls released it. The probe explicitly reclaimed each stranded wrapper after measuring. Keep scoped ownership until transfer succeeds. Force a throw at conversion, then verify both wrapper destruction and session release. The existing test at `src/main/tosmoketest.cpp:12453–12575` ends a session only after conversion. Its CLOB and BLOB share the same lifetime, so test each alone and include a collection.

**A15 scope.** The shared physical owner and member destruction order cover normal cell use and destruction after the loan ends. Fable's unread, displayed and server-ended cases address the original failure. Exit, memo retention and cross-thread final release remain open in D5b. The report's “never constructed” cursor claim needs qualification. A construction site exists at `src/connection/tooraclequery.cpp:528–535` and a registration at `extlibs/trotl/src/trotl_cursor.cpp:46`. I have not established runtime reachability or a cursor defect.

**Next review.** Check fixes against these controls first. Then follow the held import through table changes and cancellation, verify how the grid and memo editor share complex values, and continue the audit of silent skips. Mark decides release and push timing.

### Pass 9 · Data tab posting and transaction failures · December 16

**Hold for the wrong-row and lost-edit findings.** This sweep is independent of A15 and does not reopen the six fixes accepted at `cbe9ccb8`. References are at `c9cb2372`. Fable owns implementation and the beta checklist. The identifiers here are local to this review.

**Reproduction.** From the checkout run `python3 /tmp/astra-datatab-SmP2fCA5/probe.py`. The companion `results.txt` records the failing run. The probe extracts the committed model and Data tab methods at a pinned revision, including change tracking, SQL generation, Post, Commit and close decisions. It uses Qt 6 and in-memory SQLite with simplified value, view and provider adapters. No live TOra session or application database was used. These are independent controls for the failure mechanisms. Verify fixes with TOra smoke steps on the named providers.

1. **Critical · An edit or delete can target a different row after a primary key changes.** `src/result/toresulttabledata.cpp:459–467,981–999,1100–1124,1225–1248` and `src/widgets/toresultmodeledit.cpp:134–158,270–300,335–340`. The grid reads a hidden key and a visible copy. Post invalidates hidden keys only for added rows. The hidden key for a modified row stays at its original value. Start with (1, one) and (2, two). Post ID 1 to 7, then ID 2 to 1, without a refresh or commit. On the row displayed as 7, edit its name and commit. The generated predicate selected ID 1. I got (1, modified) and (7, one). In the separate delete run only (7, one) survived. Each operation affected exactly one row, so the row-count guard accepted both. The unchanged-key control updated the intended row. This concerns providers using actual primary keys, including PostgreSQL and MySQL/MariaDB. Oracle's ROWID path is different.

   **Acceptance.** Ensure a posted key change cannot leave a usable stale identity. Reread or invalidate it before further edits and deletes, including the interval before any queued reread. Preserve the original key for the initial update. Test both sequences, a composite key and a second edit in the same Post. Compare both rows from another session after Commit. A clear refusal pending refresh is preferable to targeting another row.

2. **High · A failed first loan can let Close discard an edit.** `src/result/toresulttabledata.cpp:555–568,611–638,673–681,854–866,899–915`, `src/core/toconnection.cpp:639–677`, `src/tools/tobrowserbasewidget.cpp:66–72`. The first loan is acquired outside the savepoint try block. A thrown login error bypasses the reset of Posting. With one pending edit I injected a QString loan failure on Commit. The outer catch displayed the error. Posting stayed true, the model still had changes, no session existed and mayClose returned true without trying to post again. Direct Post and row-left also need an exception boundary. Use scoped cleanup for the flag and progress indicator, handle loan failure as a failed Post and veto close until the edit is saved or explicitly discarded. Test with the existing login failure hook and no idle session available, then retry with the failure removed.

3. **High · Commit can report success after the database rolled everything back.** `src/result/toresulttabledata.cpp:574–581,611–638,981–986` and `src/connection/toqpsqlconnection.cpp:586–607`. Post clears the change list. The Data tab equates a retained loan with pending work. On a [deferred constraint failure](https://www.postgresql.org/docs/current/sql-set-constraints.html), the PostgreSQL provider ends the transaction and throws, yet the tab keeps the session and displayed edits. A second [COMMIT outside a transaction](https://www.postgresql.org/docs/current/sql-commit.html) can return a warning and do nothing. A real SQLite deferred foreign key failed in the probe. The adapter then modeled PostgreSQL rollback and the idle second Commit. The grid initially showed “new” with no reload. The second attempt said “Committed the rows posted” while the stored value remained “one”. Check with a deferred unique violation in a PostgreSQL Data tab and an independent observer. Distinguish a confirmed rollback, a transaction still pending and an unknown outcome. Preserve the original error and prevent a false success or automatic replay.

4. **High · An insert affecting zero rows clears the pending edit.** `src/result/toresulttabledata.cpp:929–931,981–1000,1203–1208`. Update and delete require one affected row. Insert returns the count without checking it. An SQLite trigger that ignored the insert produced a successful Post, no pending model changes and an unchanged table. Verify with a [PostgreSQL row trigger that skips the insert](https://www.postgresql.org/docs/current/plpgsql-trigger.html) on a dedicated fixture. Require the edit to remain available, an explicit explanation, and preservation of earlier valid posts after savepoint recovery.

5. **Medium · Correcting a rejected value retries the rejected value first.** `src/widgets/toresultmodeledit.cpp:356–389` appends updates for existing rows. `src/result/toresulttabledata.cpp:916–957,981–988` retries the full list from the start. The probe rejected “invalid”, then I changed that same cell to “fixed” and posted again. Both SQL attempts sent “invalid”. The existing test at `src/main/tosmoketest.cpp:15253–15275` discards the edit after rejection. Extend it to correct the value in place, retry and commit with a prior valid post waiting. Verify the corrected value and earlier post from a second session. Preserve the original row identity when consolidating edits.

**Further sweeps before beta.** Trace connection loss during commit and rollback across the worksheet, Data tab and import paths. Follow the Oracle LOB lifetime fix through grid refresh, sorting, tab close and disconnect. Check late errors and partial output in export and import. Audit conditional test steps and distinguish an unmet prerequisite from a pass. Use provider-specific negative controls for each confirmed finding.

### December 16 review through `c9cb2372`

**The six findings against `c8403b18` are resolved in `cbe9ccb8`. The prior hold on those findings is lifted.** A15 is still in progress and is outside this review. Mark decides what to push.

- At `src/main/tosmoketest.cpp:12160–12162,12228–12237,12430–12431` the PostgreSQL fixture uses per-run names and exits on creation failure before doing any work on the table. I verified the control flow without running live DDL.
- I reran the PostgreSQL transaction methods with a simulated provider, marking TOra's own schema statements. A user RESET and a SET identical to TOra's SQL both rolled back to the chosen schema, equivalent quoted and unquoted savepoints preserved the user path, and failure of the pre-DDL repair blocked the DDL. See `src/connection/toqpsqlconnection.cpp:369–373,403–415,523–529`. The synchronous and event paths both mark schema setup and reset.
- I held each of the first two simulated calls past the controller's final stop. Both workers joined when the delayed call returned (`src/main/tosmoketest.cpp:6123–6155,6162–6202`). A driver that never returns remains a separate case.
- The assistant reader retained both characters of the second column after a first value of 16 million characters. The row and text boundaries also passed. The first-row allocation can shorten an early cell even if later columns would leave room. Fable's note about callers without a cut flag still applies (`src/assistant/toassistantsession.cpp:355–379`).

**A6.** The original ordering cycle and cache invalidation are addressed at `18cd1149`. I rebuilt and ran the Qt 6 value-order unit test and inspected the grid layout and persistent-index changes. One precision follow-up remains. At `src/core/toqvalue.cpp:215–219` and `src/core/tovalueorder.h:71–79`, unsigned values above the signed range can become doubles. I confirmed that the strings `18446744073709551615` and `18446744073709551614` compare equal. A stable ascending sort can leave this pair reversed. Preserve the unsigned magnitude for these whole numbers and test both input orders. This does not recreate the comparator cycle.

**A23.** `c9cb2372` is a checklist change. Fable observed execution-time errors on the tested MySQL and MariaDB drivers. The late-fetch branch remains unexercised in D5b. I did not repeat the live runs. The real PostgreSQL grid Stop test and the broader skipped-step sweep remain separate work.

The only whitespace warning in the committed range is a blank line at the end of `src/core/toconnectionsub.h:309`. Earlier reviews below are historical.

### Review of the 11 local commits through `c8403b18`

**Hold the push.** The A9 production change, A4 fixes, A8 cleanup, B14 signal fix and three Data tab test corrections pass this review. The earlier A10 failures are fixed in my original controls, but the PostgreSQL provider still changes user-selected paths in two cases. The new PostgreSQL fixture also needs an ownership check before the next live run.

I compared `76de0558..c8403b18`. The last code and test revision is `b164f3ea`, followed only by the checklist. The rebuilt commits group the intended test hunks with their fixes and the range passes `git diff --check`. I did not build each intermediate revision, rerun the five live suites or run platform or sanitizer builds. The following tests used the committed methods with Qt 6, simulated provider and driver outcomes, and private SQLite files. The line references are at `b164f3ea`.

#### Findings for Fable

1. **High · The new smoke fixture can remove a table it did not create.** `src/main/tosmoketest.cpp:12049,12114–12125,12225–12226,12247–12255` issues DROP on `public.tora_smoke_path` before CREATE. Setup failure records a message but proceeds into the scenarios, including a DELETE without a WHERE clause, COMMIT and final DROP against the same fixed table. A second run could also take the first run's fixture. Use a unique per-run name for the table, unique constraint and pre-DDL test object. Stop after setup failure and clean up only objects this run created. Use a persistent table so the observer can see it. Test with a preexisting sentinel in a dedicated test database and a forced creation failure. Verify no changes to the sentinel. I did not run this fixture.

2. **High · SQL text cannot identify TOra's schema changes.** `src/connection/toqpsqlconnection.cpp:410–424,503–513` treats every exact `RESET search_path` and matching `SET search_path TO …, "$user", public` as TOra's. In my control a loan already on `target` began a transaction, ran a user-authored `RESET search_path` and rolled back. The simulated server restored `target`, then TOra sent RESET again. The server ended on `public` with `target` cached. A matching user SET to `custom` likewise survived rollback. PostgreSQL documents [RESET's rollback behavior](https://www.postgresql.org/docs/current/sql-reset.html). Carry explicit origin from the schema setup calls in `src/core/toquery.cpp:168–204` and `src/core/toeventqueryworker.cpp:90–133`. Run identical text through both origins and check an unqualified read on the same backend after rollback. The current fixture at `src/main/tosmoketest.cpp:12142–12153` uses a different SQL shape.

3. **High · Equivalent savepoint spellings can overwrite a surviving user path.** At `src/connection/toqpsqlconnection.cpp:399–407,427–438,484–499` an unquoted name is folded but the quotes remain in a quoted name. After BEGIN, a TOra switch to `target`, a user switch to `custom`, `SAVEPOINT keep` and `ROLLBACK TO "keep"`, the control replayed `target`. PostgreSQL [treats those names as equal](https://www.postgresql.org/docs/current/sql-syntax-lexical.html) and [preserves the setting from before the savepoint](https://www.postgresql.org/docs/current/sql-set.html). Compare decoded identifiers using PostgreSQL rules, retaining case sensitivity for quoted names. Repeat with the spellings reversed, a genuinely distinct mixed-case name and RELEASE.

4. **High · Pre-DDL restoration failure can let the DDL run on the wrong schema.** At `src/connection/toqpsqlconnection.cpp:331–335,357–372,410–424` the broken check precedes the implicit commit. When an already failed TOra transaction ended and I forced the path replay to fail, the provider set Broken and returned normally. The current DDL reached the simulated driver on `public` even though the cached schema was `target` (`src/connection/toqpsqlquery.cpp:71–89`). The next statement is correctly blocked. Abort the current DDL too. Inject failure after the implicit commit and assert zero DDL executions. This is a controlled failure, not an observed live server failure.

5. **Medium · The A9 smoke test can hang after timeout.** `src/main/tosmoketest.cpp:6027–6030,6052,6060–6092` uses the same atomic for permission and completion. I held the first or second simulated call until the controller set 6. The returning worker wrote 1 or 3 over 6, then waited for 2 or 4 while the controller joined. Both required another release in my isolated test. Separate a one-way abort flag from completion, check it in every wait, and stop advancing the test after timeout. Require termination when either delayed call finally returns. The menu code passed the concurrency checks below.

6. **Medium · An oversized first row can erase an unrelated short value.** At `src/assistant/toassistantsession.cpp:343–375,390–409` I supplied one row with 16,000,000 characters followed by `OK` in the next column. The returned second value was empty and `rows.truncated` was false. The tool reports a general `long_values_cut` for the first column at `src/assistant/toassistanttools.cpp:2724–2740`, but the second column looks genuinely empty. Consider the tool's own per-value limit before consuming the whole row budget, or explicitly identify omitted values or reject an oversized row. Keep the separate more-rows flag accurate. This is a follow-up to the first-row exception. The original row and text budget failures are closed.

#### Independent checks that passed

- **A10.** Typed and API rollback, rejected API, typed and pre-DDL commits, a failed transaction after an unguarded error, and a user setting before an ordinary savepoint all recovered as intended. Simulated late fetch failure and interruption both recovered to the statement savepoint and allowed commit. Failed API rollback restoration threw and blocked the next statement. The nine new scenarios cover the original failure paths much better. They discard the sessions at `src/main/tosmoketest.cpp:12101`, so reuse after pool return still needs a separate check.
- **A9.** With the committed menu callback, session methods, real Qt actions and simulated provider, both stale Cancel cases dispatched zero cancels. A delayed old destructor left the replacement current. A fresh Cancel dispatched once. During that call, the next registration and return waited while a different thread acquired the pool lock. Both resumed after cancellation. The idle and lent Close checks passed. This exercises the lock and wait methods, not a full second database loan.
- **A7 and B14.** The 10/11-row and 800/801-wide-row boundaries passed. An unrelated queued error before Stop was reported exactly once for 10, 11 and 12 cells. In a worker control the driver was released before error delivery. A normal error produced one error and one completion, a filtered error and a stopped query each produced zero public errors and one completion. The timeout helper owns its callback result. The A8 step now counts errors and completions and verifies setup was needed.
- **A4.** Rebuilt and ran the metadata index unit test. The long basename measured 183 bytes and opened. A rejected identity write admitted neither login. With an open mismatched SQLite file in a directory made nonwritable during the check, the committed indexer branch reported failure, cleared the index and left the file intact. Two live logins remain untested.
- **Data tab.** Both new failure branches in `src/main/tosmoketest.cpp:15309–15312,15398–15402` now report unmet preconditions. The earlier adjacent-delete approval stands.

The real Stop button on a large PostgreSQL grid, two live index logins, the broader skipped-step sweep, A6, A15 and A23 remain separate work. Keep the prior review sections below as historical evidence.

### Adjacent-delete smoke test at `c4ff72d8`

**Accepted.** I compared the ordered step names in `pg-276-steps.txt` and `pg-275-steps.txt` under `~/tora-builds/alpha12/logs/`. Removing line 105 of the longer log makes the two step lists identical. Both report zero failures.

I compiled the old and new step bodies and their column and row lookup helpers against a Qt 6 model with simulated Post and Rollback. The old step ran in two of the six orders of IDs 1, 2 and 3. At `src/main/tosmoketest.cpp:15019–15053` the revised step ran once in every order, posted both deletions together and kept the original third row. Simulating the old removal bug (advance after erasing the first row) failed all six cases. With zero, one, two or four rows, or three rows with an outstanding transaction, it recorded one failure with a reason and attempted no Post. I did not rerun the live databases.

**Two nearby checks for the planned audit.** In the same file the copy-and-edit check at lines 14971–15017 and the refused Post with failed undo at lines 15057–15105 still put the entire step inside a precondition without an else. Both ran in both saved logs. Record a failed prerequisite when required rows or a clean transaction are missing. A failed reload after rollback could otherwise hide the second check. These predate this correction. The A9 and A10 holds and the A4 and A7 follow-ups are unchanged.

### A10 review at `618c9781`

**Hold A10.** I compiled the committed PostgreSQL transaction methods with TOra's classifier and quoting code, using a simulated database to control statement outcomes and record SQL. These are provider control-flow tests. The live suite results are Fable's. Ordinary rollback through the API or typed SQL, rollback to a savepoint preceding a TOra switch, and a refused API commit restored the chosen schema in these controls.

1. **High · A rejected SQL commit or pre-DDL commit can leave the wrong schema active.** In `src/connection/toqpsqlconnection.cpp:352–364,411–457`, if the automatic commit before DDL fails, the method throws before restoration. A typed `COMMIT` that fails bypasses the successful controls branch and marks the transaction aborted. Neither path performs the repair at lines 497–508. After simulating rejection and transaction end, both paths allowed the next read with the server on `public` and TOra on `target`. A later loan for the cached schema can also skip setup (`src/core/toconnectionsubloan.cpp:48–56`). Reconcile transaction end on every commit route, preserve the original error and prevent reuse until the path agrees. Test a [deferred unique constraint](https://www.postgresql.org/docs/current/sql-set-constraints.html) with the insert succeeding and commit failing. Try typed COMMIT, Commit button and implicit commit before DDL on a TOra-started transaction. Check the same backend ID, an unqualified lookup with different values in both schemas, then return and reborrow for that schema and the default.

2. **High · A late fetch error can leave the failed transaction unrecognized at commit.** `src/connection/toqpsqlquery.cpp:86–90,165–178,195–203` calls `afterStatement` at execution and reports later fetch errors separately. Both commit decisions at `src/connection/toqpsqlconnection.cpp:419–427,490–513` rely on `Aborted`. With successful execution followed by a simulated failed transaction at fetch time, Commit rolled the transaction back and cleared the restoration flag. The server stayed on `public`, the cached schema on `target`. Compare the provider's [transaction status](https://www.postgresql.org/docs/current/libpq-status.html) at lines 294–313 with the cached flags before committing. Include this case in the PostgreSQL Stop work. The existing late-error step at `src/main/tosmoketest.cpp:3159–3185` allows zero delivered rows. Require at least one row, the expected error, a known transaction outcome and correct schema afterward. Check the earlier pending edit separately.

3. **High · Rolling back to a later savepoint overwrites a valid user path.** `src/connection/toqpsqlconnection.cpp:392–404,429–438` records even user-authored SET and RESET, then replays the cached schema on every rollback to a savepoint. Start on `target`, begin, set the local search path to `custom`, create a savepoint, then roll back to it. PostgreSQL [preserves the setting made before the savepoint](https://www.postgresql.org/docs/current/sql-set.html). The provider instead issued a session-level SET back to `target` in the control. Distinguish TOra's schema change from user SQL and preserve settings that survived the rollback. Test savepoints on both sides of the switch, including a multi-schema path and a subsequent commit.

4. **Medium · Failed restoration does not protect the current borrower.** At `src/connection/toqpsqlconnection.cpp:392–404,516–536`, failure of the restoration SQL only sets Broken. The pool discards that session on return (`src/core/toconnection.cpp:708,741`), but a pinned worksheet can keep it (`src/tools/toworksheet.cpp:1118–1130`). In the failed-restore control the rollback returned normally and the next query was accepted on the wrong path. Surface the failure and block further execution on that loan until it is safe. Preserve any original commit error too.

5. **Medium · The failed-transaction test can pass without the repair.** `src/main/tosmoketest.cpp:5853–5879` catches both errors without verifying either. At `src/connection/toqpsqlconnection.cpp:377–384,448–453` the provider guards the division by zero and recovers. The recorded sequence ended with `SELECT 1 / 0`, `ROLLBACK TO SAVEPOINT tora_statement`, then an ordinary `COMMIT`. In an isolated build I disabled just the aborted-transaction repair at lines 510–511. The smoke sequence still returned `target`. A separate control with an unguarded failure (release a nonexistent savepoint) changed from `target` to `public` with the repair disabled. Start each case independently, assert the expected SQL error and failed transaction before Commit, and verify that earlier work was rolled back. Disabling the whole fix also breaks the preceding rollback-to-savepoint, so that result can carry into the final assertion.

**275 versus 276.** Confirmed and resolved in `c4ff72d8`. See the adjacent-delete review above.

### A8 and A9 review at `2c657cec`

**Accept the A8 cleanup in `e93c966f`. Hold A9.** The idle-session fix works. A saved Cancel can still reach a different statement. I ran isolated C++20 and Qt 6 controls against the committed code. The five live suites and unit results are Fable's. This review excludes the A10 working copy.

1. **High · A stale Cancel reaches the next statement.** At `src/core/toconnection.cpp:448–459,476–485,503–523`, the menu displays SQL but checks only the session serial and current pool membership. The serial is fixed at construction (`src/core/toconnectionsub.h:26,43–45,203`). With the committed menu builder and callback, real Qt actions and a fake provider, I saved Cancel for statement 1, returned the session, lent it again for statement 2 and triggered the old action. The provider received Cancel for 2. Replacing 2 with 3 on the same loan also canceled 3. Cancel while idle and Close while lent were ignored. Fresh Cancel and Close worked. This proves dispatch to the wrong operation. I did not interrupt a live database statement.

   Capture a per-execution identifier together with the displayed statement. Coordinate validation and cancellation with retirement and the next start, including repeated identical SQL on one loan. At `src/main/tosmoketest.cpp:5868–5919` the step takes the first action of each kind and counts open sessions. A canceled query can leave that count unchanged. Select the fixture's serial, hold the replacement statement active, trigger the saved action and require zero cancel calls and a successful result. Repeat without returning the loan. Require one cancel for the current action and retain both Close controls.

2. **High · An old worker can clear its successor's current-query state.** `src/core/toquery.cpp:75–89,110–115` releases the driver separately from clearing the current query. The worker emits `workDone` before deferred destruction of its query member (`src/core/toeventqueryworker.cpp:235–258`, `src/core/toeventqueryworker.h:175–176`, `src/core/toeventquery.cpp:191–192,425–432`). The atomic load and store at `src/core/toconnectionsub.h:37–41,55–59` leave a gap between checking ownership and clearing it. In a two-thread control using the committed destructor and accessors, I paused the old destructor after the match, installed a new query running the same SQL and resumed. The current pointer became null and the label became `select 1#`. The keep-alive selection at `src/core/toconnection.cpp:811–815` now treats that session as available. This control forced the handoff and did not run a live ping. Retire the current operation before publishing completion. Make clearing both the pointer and status conditional on the same operation under synchronization. Test a delayed old destructor with identical SQL.

3. **Medium · Cancel holds the pool lock across provider I/O.** `src/core/toconnection.cpp:514–523` holds `ConnectionLock` through `cancel()`. In the menu control a second thread could not acquire it during any provider call. MySQL opens another connection, executes the cancel and closes it (`src/connection/toqmysqlconnection.cpp:121,179–186`). PostgreSQL can call `PQcancel` (`src/connection/toqpsqlconnection.cpp:493–504`). A slow response blocks unrelated loans and returns, contrary to `docs/CONNECTION-OWNERSHIP.md:143–145`. Pin the targeted session and operation under the lock, release the pool lock for the provider call and coordinate reuse until cancellation finishes. Simply unlocking with a raw pointer would lose lifetime protection. Hold a mock cancel at a barrier and require an unrelated loan to proceed.

4. **Medium · A8's smoke step cannot prove one error or setup on both paths.** `src/main/tosmoketest.cpp:5827–5860` overwrites `grid` on each error and checks only its text. With the two committed connections and slot (`src/core/toeventquery.cpp:170–171,185–186,398–422`), a single queued worker error produced two public errors and the text assertion passed. This is the existing B14 issue. Count errors or narrow the step's claim until B14 is fixed. Both loans request the same schema, which can skip setup on reuse (`src/core/toconnectionsubloan.cpp:48–56`). Verify that setup actually ran on each path and check recovery on the same serial.

**A8 cleanup evidence.** I compiled the two startup bodies at `76de0558` and `2c657cec`, replacing deletion with a counter and throwing from the second factory call. All four combinations of synchronous or event startup and schema or initialization string went from two cleanup requests for the first statement to one. See `src/core/toquery.cpp:202–240` and `src/core/toeventqueryworker.cpp:118–167`.

**Still open from the previous review.** A4 and A7 have the same relevant index, assistant and PostgreSQL query code at this revision. The independent fetch error, excess retained text, early worker error and index checks below remain open. For the pending PostgreSQL Stop test, require a live stream with rows already delivered, a pending edit, immediate reuse of the same backend and visibility from another session only after explicit commit. Check the original error path separately.

### Acceptance checks for the original eight items

| Item | Evidence and regression check |
|---|---|
| **A15 · Oracle LOB lifetime** | Start with the [O1 test](#o1--oracle-locators-need-an-owner-beyond-the-last-fetch). Trace the physical session separately from the logical connection. With the grid retained, prove when the producing session ends. Check CLOB and BLOB display, tooltip, edit and destruction, including destruction without opening the value. A16 addressed cleanup errors only. |
| **A8 · Query startup cleanup** | Cleanup accepted at `e93c966f`. Verify the setup path, count notifications and check recovery on the same session. See the four controls above. |
| **A9 · Current query and session menu** | Production change accepted at `bfba0307`. See the remaining smoke-test timeout issue above. |
| **A10 · PostgreSQL schema after rollback** | On the same backend, switch schema in a transaction, roll back and borrow for that schema again. Compare the backend ID, current schema and a value from an unqualified name present in both schemas. Test a default borrower too. See `src/connection/toqpsqlconnection.cpp:472–491`, `src/connection/toqpsqltraits.cpp:45–55` and `src/core/toconnectionsubloan.cpp:48–57`. |
| **A4 · Local index per login** | Compare two dedicated test logins sharing a database and default schema with different visible objects. Check completion and assistant results after restart, the fallback identity path, and reopening a legacy index. Preserve database and schema distinctions when adding the login. See filename controls below. |
| **A6 · Grid ordering** | Require a strict weak ordering in both directions, including numeric strings, text, NULL, empty values and NaN. Append rows after sorting and repeat the same sort. Check row identity and preservation of complex cells. See the counterexample below. |
| **A7 · Assistant fetch limit** | `src/assistant/toassistantsession.cpp:313–327,350–379` now limits the result. See the outstanding boundary and error cases below. Count fetched rows and retained cells at limits N−1, N and N+1 and on a large result. Allow bounded batch lookahead. Check truncation, complete rows, one completion and that the next queued job runs. |
| **A23 · MySQL and MariaDB late errors** | Follow [A23](#a23--a-late-driver-error-could-look-like-eof) on each driver. Establish that rows were delivered before the error, test normal EOF, and check that a failed export preserves the previous file. The provider code already has a pending-error path. A failure before row one cannot establish coverage. |

### Independent controls at dc44470b

- **A8.** In isolated C++20 tests of `src/core/toquery.cpp:179–220` and `src/core/toeventqueryworker.cpp:111–162`, the fake provider completed the first query and threw on creation of the second. Replacing deletion with a counter recorded two cleanup requests for the same first query in all four combinations of synchronous or event startup and schema switch or initialization string. This measures the cleanup decisions without actually deleting an object twice.
- **A6.** A Qt 6.12.1 test compiled the comparator from `src/widgets/toresultmodel.cpp:844–849` and value comparisons from `src/core/toqvalue.cpp:174–199`. It ordered the strings `2` before `10`, `10` before `1x`, and `1x` before `2`. A double NaN also compared before itself. Test the comparator directly. A plausible-looking result from one sort cannot rule out a cycle. The same-column early return is at lines 819–825 and rows arrive at line 245.
- **A4.** `src/core/tometadataindexer.cpp:563–571,688–695` passes the database or working schema as the user argument on the Qt providers. An isolated test of `src/core/tometadataindex.cpp:77–86` returned identical paths for `Test` and `test`, `Test A` and `Test_A`, and two names differing after character 60. These are filename tests only. Verify the stored identity as well as the path.

### A7 · Initial working copy review on de668bb1

1. **High · An independent fetch error can be reported as success.** At `src/assistant/toassistantsession.cpp:334–339,387–399` the limit flag is set before Stop runs. The error handler accepts any error when that flag is set and the timer has not expired. I compiled the read, result and error lambdas with a simulated query and real queued Qt calls. With a ten-row limit I queued data, then the same unrelated fetch error before the zero-delay stop could run. Batches of 10 and 11 reported the error. A batch of 12 returned success with ten rows, truncated, and no error. Stop had not run in any case. The actual `toEventQuery::slotError` already drops errors after Stop (`src/core/toeventquery.cpp:398–422`). Preserve errors delivered before Stop. Test the three batch sizes, genuine limit completion and a timeout separately. Demand one terminal result.

2. **High · Error notification can still precede release of the driver statement.** The normal path releases the driver before `workDone` and before waking Stop (`src/core/toeventqueryworker.cpp:216–253`). Every catch at lines 57–81 still emits `error` before calling `close()`. A queued error can reach the UI while the worker still owns its statement. The assistant immediately advances to the next job, often rollback on the same loan (`src/assistant/toassistantsession.cpp:299–317,387–400,637–653`). A handled error can also emit `done` early (`src/core/toeventquery.cpp:413–420`). The PostgreSQL destructor sends its cancellation before acquiring the session lock (`src/connection/toqpsqlquery.cpp:103–123`). This is an ordering concern from the source, not a reproduced second crash. On a fetch or describe error with a live driver, hold cleanup at a barrier. Require release before the first error or completion that allows reuse, preserve the original error ahead of completion, and start the next statement immediately on that same physical backend. Test that the old cancellation cannot affect it. Reconcile duplicate error delivery with B14.

3. **Medium · The character limit is exceeded and the reader can request extra batches.** `src/assistant/toassistantsession.cpp:317–350,366–385` checks the previous total only at the start of a new row. My isolated Qt test retained 801 rows of 20,000 characters each, totaling 16,020,000. With EOF at 801 it also reported no truncation. A single 16,000,001-character cell passed whole. Two 9-million-character rows with a one-row limit retained 18 million characters before returning one row. These counts are before JSON formatting. Decide how to report a single oversized row, enforce the budget before retaining excess text, and avoid materializing the lookahead row. The smoke assertion at `src/main/tosmoketest.cpp:4016–4020` accepts 801. Require exactly 800 for that fixture with 2,000 input rows. Check 800 and 801 inputs, and 10 versus 11 rows when the first batch ends at row 11. The present code needs row 12 to schedule Stop. `READ_ALL` also requests data in both `slotData` and `readValue` (`src/core/toeventquery.cpp:256–267,344–363`). Measure worker batches and queued cells separately from the returned count.

4. **Medium · A timeout leaves a callback referring to expired locals.** `src/main/tosmoketest.cpp:3989–4001,4012–4015` captures `result` and `answered` by reference. If the wait expires, the helper returns and starts another job on the same reader. A late reply can write into dead or reused storage. Capture owned per-request state by value and end the sequence on timeout. Force the first answer to arrive after a shortened deadline. The next request must not inherit it.

**PostgreSQL regression to run before acceptance.** `src/connection/toqpsqlquery.cpp:103–123` now cancels every unread result, including a partially read worksheet result. Statement recovery in `src/connection/toqpsqlconnection.cpp:387–424` runs at execution time, before this later cancellation. The existing test at `src/main/tosmoketest.cpp:5895–5944` stops a sleep before rows arrive. Repeat with an uncommitted edit, fetch at least one batch of a still-streaming SELECT, and stop or replace it. Verify the backend ID, next query, visibility of the prior edit on this session only and eventual explicit commit from an independent observer. An [effective PostgreSQL cancellation](https://www.postgresql.org/docs/current/libpq-cancel.html) ends the command with an error. An [aborted transaction needs recovery](https://www.postgresql.org/docs/current/tutorial-transactions.html). This case is pending live verification.

### A4 · Commit check

`a95b3835` restored the provider branch at `src/core/tometadataindexer.cpp:696`. The index implementation is still blob `eeb840af`. I rebuilt the metadata unit test and it passed. I also reran the two controls below. The 263-byte basename failed to open. A rejected identity write returned true without storing an identity, and the second identity also returned true. The retry at lines 783–789 still ignores the second check. Please keep the successful reopen control and add these negative cases. I have not tested two live logins.

### A4 · Initial working copy review on dc44470b

**Keep A4 open.** Astra compiled the current metadata unit test with Qt 6.12.1 and it passed. Two independent controls against `src/core/tometadataindex.cpp` (blob `eeb840af`) failed. These tests ran on private temporary SQLite files. They concern the known A4 work. Testing with two live logins and final commit review are pending.

**Reopen check at `eeb840af`.** Three separate processes wrote distinct test objects through the four-argument filename helper and SQLite index for `Test A`, `Test_A` and `test_a` in the same database and schema. Three fresh processes each found only the expected object and identity. This passed at the storage layer. The working copy at `src/core/tometadataindexer.cpp:696` still had the unconditional shared-path control during this check. Verify the restored provider branch and the application paths with two live logins before closing A4.

1. **Identity persistence.** At `src/core/tometadataindex.cpp:102–107,217–226`, a missing identity returns true even when the write fails. On a fresh index Astra used a SQLite test trigger that rejects insertion of the identity note. The first call to `belongsTo("one")` succeeded with no stored identity. `belongsTo("other")` succeeded on the same file. Require successful initialization and verification before accepting an index. Distinguish an unreadable note from a new empty file. At `src/core/tometadataindexer.cpp:783–789` the retry ignores both the deletion result and the second identity check. If the mismatched file remains openable, report failure and stop before refresh. Test an undeletable mismatch and a rejected note write. Require neither case to publish or update an unverified index.
2. **Long filename.** At `src/core/tometadataindex.cpp:91–100` four 60-character ASCII inputs produced a 263-byte basename. Opening the index failed on Linux, while the ordinary short path in the same directory worked. Keep the digest of all four exact fields and bound the whole basename, including space for SQLite suffixes. Check an actual open, write and reopen with long names differing near the end.
3. **Smoke assertion.** At `src/main/tosmoketest.cpp:3247–3258` the test requires the raw username in a filename that deliberately replaces punctuation and truncates long names. A login such as `Test A` cannot meet that expectation. Verify the intended full path and stored identity, compare a second login and check the exact legacy path. Keep the normal provider branch when the negative control is finished.

### Other known work and release checks

- Reconcile the existing B-list with the fixes already made. In particular, recheck B2 against the A5 change that moved login and rollback outside the pool lock. Include B14 and B15–B17 in the known work. Keep the C-list architecture work separate as agreed.
- Verify the original Oracle import case from `6664203d` with two five-row batches and a deferred rejection on the second commit. The existing regression at `src/main/tosmoketest.cpp:13057–13078` uses two-row batches. Check exact committed keys in a second session, no replay and accurate reporting. D5a covers lost acknowledgement separately.
- Before publishing alpha.12, test the actual installed packages on Linux, Windows and macOS against Oracle, MySQL and PostgreSQL. Record the exact build used for the follow-up sweep and distinguish findings on the installed baseline from fixes made after it.

## Fixes and evidence

Commit IDs below follow the current branch history. The original pass notes retain the discovery scenarios and proposed tests. A fix entry does not imply that every proposed variant ran.

| Finding | Implementation and evidence |
|---|---|
| A5 / T1 / T2 · Connection ownership | Signed off at `dc44470b`. `5d8121fe` and `9f051d0f` introduced ownership and exit handling. `785e6edd` and `f029ffad` corrected late login failure and exit after Wait. `21795c96` and `dc44470b` tightened tests. |
| A16 / O2 · Oracle LOB cleanup | `5523ec89` bounds ORA-03127 and ORA-24804 to 50 calls with at most 49 pauses. The permanent regression test covers missing diagnostics and cleanup failures. |
| A22 · Binary keys | `049da503`. Fable reproduced the wrong-row failure and verified the fix on PostgreSQL, MySQL and MariaDB. |
| A25 / G1 · Posted duplicate | `a76e1133` and `1d812b02`. Clear hidden keys and refuse changes until reread. Fable tested an immediate edit before event processing on all five databases. The original row stayed unchanged. |
| A26 / G2 · Failed Post recovery | `1d812b02`. Failed savepoint recovery triggers a full rollback, including earlier pending posts. Fable reports a subsequent Commit saved nothing. |
| A27 / G3 · SQL export | `3d8640fe`. Reject oversized or unreadable Oracle BLOBs and identify the cell. Fable tested a 2,001-byte value on 26ai and 19c. |
| A28 / G4 · Adjacent deletes | `a76e1133`. The regression step checks that both deleted rows leave the grid. |
| A17 / E1 and A18 / E2 · Import | `a8101e97` covers invalid bytes on the correct record and incomplete characters at EOF. `7e9369b8` rejects oversized workbook text. |
| W1–W4 · File writes | `f2c5c55d` and `20458100` cover staging and incomplete exports, with tests in `e8751b68`. `c87c69b1` stages reject files. `058c8b27` preserves the previous extraction and identifies failed objects. |
| T3 · Oracle fallback | `956d5f09`. The smoke step uses a second connection running identical SQL. Fable reports a 26ai pass. The reported 19c run predates this change. |
| M1 · Index writes | `59d3a184`, `140270c1` and `068d0ec1` cover failed writes, commits and BEGIN. The failed-BEGIN unit case uses a nested BEGIN. It does not reproduce an autocommit escape. |
| R1 · Executable comments | `66b22706` considers both interpretations of MySQL and MariaDB executable comments. |

**Review protocol.** Send findings and proof tests to Fable. Warn Mark when more than two rounds are needed. Escalate unresolved substantive disagreements. Record counterexamples and withdrawn findings here. A16 is closed. A5 reached technical agreement in round 4.

## A5 implementation review · Final · dc44470b

**Accepted for branch integration.** The late-login and exit-dialog failures were resolved. Astra verified the login cleanup with one and two simulated failing workers, the six exit sequences with real offscreen Qt widgets and simulated pending work, and the final dialog and runner failure controls. Fable reports 58 PostgreSQL ownership steps and all six exit cases on both PostgreSQL and MySQL passed at the final revision. The full suites, 205 unit tests and Oracle exit cases were at `21795c96`. See [remaining coverage](CONNECTION-OWNERSHIP.md#tests) for the distinction between a worker paused at a barrier and a driver that stops answering.

## A5 implementation review · Round 1 · 9f051d0f · Superseded

**Historical findings.** Both paths below were corrected and retested.

1. 🔴 **Failed login after Disconnect can retain a closed connection indefinitely.** In `src/core/toconnection.cpp:235–247,281–294,334–335,607–630`, retirement keeps a cleanup use while a login is in transit. If the last login throws after the final cleanup pass, the catch decrements the count without scheduling another pass. The probe reached zero sessions with the use still held. A successful late login released it. A temporary control scheduled cleanup after unlocking on failure and released it in both cases. Extend `src/main/tosmoketest.cpp:11808–11857` with a forced exception after all earlier callbacks drain. Require exactly one deletion and normal exit.
2. 🔴 **Wait and Escape leave no way to choose Quit now while work stays blocked.** In `src/main/tomain.cpp:1169–1177,1224–1269`, the dialog hides but its pointer remains valid. The watcher will not show it again and the main window stays disabled. Both actions reproduced this. The existing wait test releases the worker without clicking Wait (`src/main/tosmoketest.cpp:11548–11565`). Keep the worker blocked after clicking Wait, Escape or the window close button. Verify Quit now remains reachable and separately verify automatic exit after completion.

**Independent evidence.** The offscreen Qt probe in `/tmp/a5-check.PkOCVb/` compiled the committed bodies of borrowSub, sessionsLeft, settle and watchExit with simulated login, registry, use and clock. It used real Qt dispatch, worker and dialog controls. The controls changed only the temporary harness. Results and regression requests were left in `/tmp/astra-to-fable.md`.

**Reported coverage.** Fable reports 390 Oracle 26ai, 373 Oracle 19c, 264 PostgreSQL, 259 MySQL and 259 MariaDB steps and 205 unit tests passing. Ownership sanitizer runs covered PostgreSQL and MySQL. The old deletion path failed under ASan. No independent full-suite rerun here. Blocked cache read, UI rollback/logoff, Windows, macOS and TSan remain unverified. Exit waits up to three seconds per connection before starting the five-second prompt timer. Driver calls on the UI thread can extend this further.

## A5 design review · Round 4 · 739230ad

**Recommend starting A5 once Mark approves both decisions.** The [revised design](CONNECTION-OWNERSHIP.md) separates healthy returns from discards, excludes idle sessions under ping and uses the outer event loop for exit. Default to Wait and require an explicit Quit now. Five seconds is a target while the UI can dispatch. Track the Qt SQL executor separately after beta. A5 remains open until implemented and tested.

During implementation, force a broken idle ping with and without sealing (`src/core/toconnection.cpp:645–648`). Verify no reloan and exactly one disposal. Test a full pool before and after idle cleanup changes its size (line 565), plus a late return after cleanup first sees empty sets. Check actual disposal threads against the baseline. The blocked-worker row in the note (line 176) should distinguish rollback from final close as lines 146–150 do.

## A5 design review · Round 3 · 4aee7a7f

**Recommendation pending Mark's decision.** Default to Wait with an explicit Quit now option. Keep the full Qt SQL execution redesign separate from A5. A worker that created a session can already have exited. Round 2 assumed a live owner. Cleanup alone cannot restore Qt affinity for all existing pooled sessions.

- **Prevent a new cross-thread close.** A healthy GUI-created session returned by a worker during the old disconnect wait can reenter the pool and close on the UI thread (`src/core/toconnection.cpp:118–121,216–244,560–570`). The proposed sealed return would close it on the worker. Route this case through pending returns. Verify the actual owner and physical session identity with a barrier and spare pool capacity. This is a source-level counterexample to test, not a live reproduction.
- **Cleanup ownership.** Copy the registry use for cleanup because sealing forbids new uses. Exclude ping-marked idle sessions from borrowing and cleanup until the ping completes.
- **Exit.** Use the outer event loop and a nonblocking question. A nested drain can block outermost-only deletion. A Qt 6.12.1 probe held an entry at depth 2 and released it at depth 1. A 30 ms timer fired after 180 ms when the UI was blocked for 180 ms. Five seconds is a target while events can run. Test worker completion while the question is visible.
- **Evidence.** The standalone probe used both Qt drivers without a database login. See `/tmp/a5-qt.uwzFrZ/round3.cpp` and `round3.md`. Feedback left for Fable in `/tmp/astra-to-fable.md`. No implementation reviewed.

## A5 design review · Round 2 · de27b232

**Keep the whole connection and shared lifetime record. Hold implementation of the proposed closer.** The revised note covers activation, admission and ownership through loan return. Fable and Astra have completed two rounds. The remaining decisions concern the cleanup thread and forced exit.

- **Driver ownership.** A Qt 6.12.1 probe created QMYSQL and QPSQL drivers in a worker. Both belonged to that worker. No login was needed. Route rollback and close to the owning thread and keep it alive until cleanup completes. The UI is a valid fallback only when it owns that connection. [Qt's transfer API](https://doc.qt.io/qt-6/qsqldatabase.html#moveToThread) requires Qt 6.8 or newer and no bound query. TOra supports Qt 6.4 (`CMakeLists.txt:81`). See `src/connection/toqmysqlconnection.h:86–90` and `src/connection/toqpsqlconnection.cpp:221–228`.
- **Pool lock timeout.** If the worker releases its use after the timeout but before the registry drops its reference, the UI becomes the last owner. Keep cleanup counted until the owner has finished. The final UI deletion must have no driver work left. Exercise a blocked rollback during the assistant's loan reset too (`src/assistant/toassistantsession.cpp:93–105`, `src/core/toconnection.cpp:505–550`).
- **Close ordering.** Preserve the vetoable tool close before sealing (`src/main/tomain.cpp:1155–1163`). Closing a Data tab can post an edit and borrow its first session (`src/result/toresulttabledata.cpp:673–690,855–865,898–903`). Verify commit, rollback and cancel. A separate Qt probe delivered a queued call inside a nested loop. Protect live UI references across questions and release the life mutex before deletion.
- **Exit decision for Mark.** Recommend a single five-second drain, then Wait by default with an explicit Quit now option. Warn that an in-flight commit can have an unknown outcome. A forced exit must never run during Disconnect.

Probe source and detailed tests are in `/tmp/a5-qt.uwzFrZ/round2.cpp` and `round2.md`. The final review was left in `/tmp/astra-to-fable.md`. These probes test Qt behavior only.

## A5 design review · Round 1 · 318341ca

**Agree on retaining the whole connection. Request revisions before implementation.** Workers use the cache, provider and traits through their parent connection. Retaining the pool alone would leave those references exposed. Preserve the existing query APIs.

- **Final release.** The immediate delete and queued reap paths in [the note](CONNECTION-OWNERSHIP.md#close) need one deletion authority. Pause the last worker just after decrementing to zero. The UI must not delete an object the release path will still touch. Test the reverse order too, with the worker releasing just before closure. Hold a registry reference through retirement, seal new work before callbacks and release the loan only after pool cleanup and unlocking (`src/core/toconnection.cpp:505–521`).
- **Ping handoff.** Transfer existing ownership through queued returns even after admission closes. Include idle sessions temporarily removed from the pool. Verify exact-once cleanup with the ping paused before the lock and with the callback pending (`src/core/toconnection.cpp:607–662`). Check the driver thread separately.
- **Blocking work.** Cache writes take a lock held across database reads (`src/core/tocache.cpp:63–114,644–648`). Login and rollback can hold the pool mutex (`src/core/toconnection.cpp:483–550`). Test disconnect with each stalled. A short wait on the use count cannot bound lock acquisition.
- **Other owners.** Background work starts before registration (`src/core/toconnection.cpp:85–96,124–135`). Duplicate rejection and Test Connection delete directly (`src/core/toconnectionregistry.cpp:75–85`, `src/main/tonewconnection.cpp:826–835`). The debugger controller can borrow before the target starts (`src/debugger/todebugenginedbmsdebug.cpp:704–732`). Cover all three paths.
- **Exit.** A standalone Qt 6.12.1 probe showed that deleting a parent destroyed its child and dropped a queued callback. A blocked global thread pool task kept the process alive after the event loop returned until a two-second watchdog fired. Releasing the task let the control exit normally. TOra parents connections to the registry and uses the global pool for Oracle facts (`src/core/toconnectionregistry.cpp:77`, `src/core/tooraclefacts.cpp:144`). Require a process-level exit test with a watchdog before relying on bounded shutdown. This was a Qt probe, not a TOra exit reproduction.

Round 1 delivered through the shared file `/tmp/astra-to-fable.md`. Probe source and detailed evidence are in `/tmp/a5-qt.uwzFrZ/`. No implementation reviewed yet.

## Review log

- **December 15 · A16 closed locally.** `5523ec89` implements the fix and `f66fd42b` updates the checklist. Astra verified both LOB files byte for byte against the independent probe inputs and reran CTest `lobretry` successfully. Fable reports Oracle 26ai (371), 19c (354) and 205 unit tests passed. Failure injection was simulated. The live disconnect attempt did not reproduce the defect. The last reported installation is still `fb74439e`.

- **December 15 · `fb74439e`.** Astra verified the committed comment diff with Clang across 110 files. Fable reports the installed build is now `v4.0.0-alpha.11-52-gfb74439e`. All 204 unit tests and Oracle 26ai (371), 19c (354), PostgreSQL (246), MySQL (240) and MariaDB (240) steps passed per Fable. A16 is excluded.
- **December 15 · A16 proof.** Astra ran a standalone C++20 probe with five extracted method bodies and simulated OCI calls, exception mapping and sleeps. Details under O2. Left the evidence for Fable in `/tmp/astra-to-fable.md`.

- **December 15 · Branch and installation.** Astra verified that GitHub `tora4` and local `modernize` both pointed to `c0060104`. Fable last reported the installed build at `136553f8`, before the reject file, extraction and per-connection Oracle fallback fixes.
- **December 15 · Fable's Linux results.** No failures reported across Oracle 26ai (371 steps), Oracle 19c (354), PostgreSQL (245), MySQL (240), MariaDB (240) and 204 unit tests. The 19c and container runs preceded `956d5f09`. Windows and macOS remain untested for this batch. Astra did not rerun these suites.
- **December 15 · Independent integration check.** Against `c0060104`, Astra used Clang raw tokens to verify the 110-file working diff changed only comments. All removed lines were additions relative to `ba20ba52`. This check covers the resolved import-engine conflict and excludes later edits.
- **December 15 · Round 2 closed.** Fable answered the early-edit and failed-BEGIN questions. The fixes and proof limits are recorded above. No third round requested.

- **December 15 · Round 2 at `81785d71`.** Sent `ASTRA-P78-R2` to the implementation session, now using Opus. Delivery confirmed. Fable subsequently replied. G4 directly corrects the loop in `src/widgets/toresultmodeledit.cpp:133–155`. G1 queues a reload after an insert in `src/result/toresulttabledata.cpp:958–964`. Try a second edit or delete before the event loop runs and after a failed reload. Require correct targeting or refusal. The immediate-edit case is covered above. Failed reload remains a proposed variant.
- **M1 follow-up.** At the same revision, `src/core/tometadataindexer.cpp:786,853,910` ignores a failed begin. The guard at `src/core/tometadataindex.cpp:169` requires m_writing, which is false if begin fails (487–493). Force BEGIN to fail while subsequent writes remain possible. Verify the prior schema and checked timestamp remain untouched. This is a separate source-level concern from the passing rollback-trigger test.

- **December 15 · Pass 7 and M1 follow-up.** Delivered to Fable under `ASTRA-BETA-P7-M1`. Fable accepted the M1 counterexample and entered G1–G4 in `48dd4a27`. M2–M4 were already recorded in `cd58bfcb`.
- **December 15 · Independent checks.** Astra ran the existing Linux binaries `build/bin/metadataindextest` and `build/bin/importcopytest`. Both passed. The metadata binary contains the forced rollback test. No fresh build, database suite, Windows or macOS run by Astra in this update.
- **Earlier checks.** Fable reported 363 Oracle 26ai and 346 Oracle 19c steps at `625c34f7`. At `46331e6a` Fable reported 242 PostgreSQL, 236 MySQL and 236 MariaDB steps plus 204 unit tests. These results predate the latest M1 and E2 corrections.

## Original triage for passes 2–5

December 14, 2026 · Base `6bde89dc` on `modernize`. This table preserves priority and evidence at discovery. Later status appears above. A **probe** ran against compiled components, a **contract check** verified a narrower language or library behavior, and a **source trace** still needs an application run. No database or interactive session was used in these original passes.

**11 of 13 have accepted fixes and 2 remain open.** W2 covers export handling when a driver reports an error. A23 tracks whether the driver reports it.

| Priority | ID | Status at `dc44470b` | What can go wrong | Original evidence |
|---|---|---|---|---|
| Critical candidate | O1 | 🔴 Open · A15 · lifetime proof needed | A grid can retain an Oracle LOB after its physical connection is deleted | Source trace |
| Critical candidate | O2 | ✅ Fixed · A16 · `5523ec89` | An Oracle error during LOB cleanup can terminate TOra | Compiler check and source trace |
| Critical candidate | W1 | ✅ Fixed · `f2c5c55d` | Cleaned-copy staging can overwrite or delete another file | Source trace |
| Critical candidate | T1 | ✅ Accepted · `dc44470b` · debugger lifetime | A debugger task can begin using a connection after close | Source trace, extend A5 |
| High | E1 | ✅ Fixed · `a8101e97` | Malformed CSV bytes can silently change loaded values | Reader and checker probe |
| High | E2 | ✅ Fixed · `7e9369b8` | An XLSX cleaned copy silently loses cell contents | Writer probe and independent XML read |
| High | W2 | ✅ Export fixed · `20458100` · provider gap A23 remains | A failed fetch can look like a complete export | Source trace |
| High | W3 | ✅ Fixed · `c87c69b1` | An incomplete reject file can be reported as saved | Source trace |
| High | W4 | ✅ Fixed · `058c8b27` | DB Extraction can replace a valid file with incomplete output | Source trace |
| High | T2 | ✅ Accepted · `dc44470b` · session return | A session returned during a ping can escape cleanup | Qt contract check and source trace |
| High | T3 | ✅ Fixed · `956d5f09` | A second Oracle connection can silently miss row-key fallback | Source trace |
| High | R1 | ✅ Fixed · `66b22706` | Inactive executable comments can clear a pending transaction indicator | Classifier probe, A11 follow-up |
| Medium | T4 | Closed at `50f9745e` · B14 | A single query error could cause multiple terminal notifications | Qt worker and signal control |

For each case use disposable test data, independent observers and fresh snapshots. Record the exact build and provider. Keep the same test active on both sides of a fix. A timeout, unsuccessful setup or missing event must fail the test. Use an explicit event or a test barrier to place each interruption.

## Pass 2 · Threading and ownership

### T1 · A queued debugger operation may outlive the connection before borrowing

`src/debugger/todebugwindow.cpp:326–345,1025–1030,1078–1088,1105–1111` captures a bare connection pointer in work started on a new thread. The context protects the completion callback. The work itself continues independently. A loan first exists when the worker enters `rows()` or the compilation lambda. At `src/core/toconnection.cpp:219–248` the destructor can observe zero loans while that worker is waiting to start. Extending the lifetime of existing loans alone misses this interval.

**Proof test.** Under ASan, block the dependents lookup just before its first borrow. Close the debugger and disconnect the test connection while no other loans exist. Prove whether destruction can finish, then release the worker. Repeat between the debug-info and dependent-object lookups, where the first loan has ended. Require safe cancellation or a retained owner throughout, no query after disconnect and no callback into a closed tab. Record the owner at each barrier. The relevant C++ rule is [object lifetime](https://eel.is/c++draft/basic.life).

### T2 · The last owner of a returned session can be a queued callback

`src/core/toconnection.cpp:508–524,652–667,189–248`. Returning a loan during a ping decrements the loan count and removes it from the lent set. The ping worker erases the pending return and queues a callback capturing the raw pointer. Before delivery the session is absent from both the idle and lent sets. The destructor waits for the ping thread, processes deferred deletes only inside the loan loop, and deletes idle sessions. [QObject destruction removes pending events](https://doc.qt.io/qt-6/qobject.html#dtor.QObject). Dropping that callback cannot delete its raw pointee. A local Qt control delivered one cleanup before destruction and zero when destruction preceded the queued call.

**Proof test.** Block a lent session inside keep-alive. Return it with an uncommitted row, begin disconnect on the UI thread and release the ping from the harness while disconnect waits. Count provider close calls and check the server session ID and row lock from a separate connection. Require exactly one close, zero stranded sessions and an immediately acquirable lock. Control by draining the queued return before disconnect. Also stall a ping indefinitely and verify the UI can still complete or report the disconnect. The wait at line 201 precedes A5's three-second loop.

### T3 · A process-wide SQL string can consume a different connection's error

`src/result/toresulttabledata.cpp:91–126`. The static set of handled SQL never expires. A match returns true before checking the tab or connection and schedules no reload. The tab search itself matches SQL alone. The fallback mode, in contrast, is held on the particular connection.

**Proof test.** Prepare two independent Oracle connections with identically named objects and identical generated SQL. Force the first ROWID query to return ORA-01445 on each, sequentially. Require one fallback on each original connection and the correct rows on each. Repeat with the first tab closed, and with both tabs open. A direct worksheet query with the same SQL must still report its own error. Count actual fallback queries, not just status messages.

### T4 · Duplicate error delivery

`src/core/toeventquery.cpp:170–171,185–186,400–435` connects the same error signal twice. On a handled error the slot emits done. The worker's catch also calls close, which sends workDone through slotFinished. A surviving receiver can get a second error and multiple completions. [Qt documents duplicate connections](https://doc.qt.io/qt-6/qobject.html#connect).

**Proof test.** Keep the query object alive while draining the event queue. Use signal counters for one worker failure with an accepting filter, then with a rejecting filter. Expect one terminal completion, no public error for the handled case and one for the unhandled case. A receiver that deletes the query on its first error can mask the duplicate.

## Pass 3 · Encodings and round trips

### E1 · CSV decoder errors can land on the skipped header or disappear at EOF

`src/core/tocsvreader.cpp:383–425` decodes a 64 KiB chunk and reports a decoding error once on the first returned record. The final incomplete sequence is never checked when the stream ends. `src/tools/toimportengine.cpp:166,594,882` skips headings before validation. `src/core/toimportcheck.cpp:1487–1488` relies on the row's problem field.

| Reader input | Observed with the compiled reader |
|---|---|
| UTF-8 BOM, `ID,NAME\n1,Ali`, byte FF, `ce\n2,X`, byte FF, `Y\n` | Only heading flagged. Both data rows contained U+FFFD with empty problem fields |
| UTF-8 BOM, `ID,NAME\n1,Ali`, then F0 9F 98 at EOF | Returned Ali without warning |
| UTF-16LE bytes `FF FE 49 00 44 00 2C 00 4E 00 0A 00 31 00 2C 00 41 00 42` | Returned A without warning |
| Valid four-byte emoji split across 64 KiB | Preserved intact |

I also passed the returned data rows through the compiled import Checker with the heading skipped, mapping ID to NUMBER(6) and NAME to CLOB. The checker reported zero failures for every corrupted data row. A valid Alice record and the split emoji both passed unchanged.

**Proof test.** Save each byte sequence literally. Set row 1 as headings and load into an empty integer/text table, first At End and then good rows only. Check the actual keys and text bytes independently. Require an explicit file failure or correctly identified rejected records before committing any substituted or truncated value. Include valid U+FFFD as a control. A blanket ban on that character would reject legitimate data.

### E2 · Cleaned workbook silently truncates text

`src/core/toimportcopy.cpp:265–267,273–295,328,359,382` counts the row before writing it, limits strings with left(32767) and ignores cell write results. The save dialog offers a workbook for text input at `src/tools/toimportdata.cpp:1585–1615`.

**Probe.** The real writer returned four rows and no error. Reading worksheet XML independently gave 32,767 A characters for both 32,767 As and 32,767 As followed by Z. For 32,766 As plus 😀X only the As survived. The seven-character value `abc\0def` became abc.

**Proof test.** Load the printable examples into a long-text column from CSV. Verify original values on the server. Choose Save Cleaned Copy as XLSX and compare workbook XML with the input. Require an explicit warning or refusal before replacing the destination when representation would lose data. Test 16,384 and 16,385 columns as well. The normal grid exporter already has a separate warning path.

## Pass 4 · OCI error handling and lifetime

### O1 · Oracle locators need an owner beyond the last fetch

1. `src/connection/tooraclequery.cpp:486–521` builds ordinary CLOB and BLOB objects from the session's connection. `extlibs/trotl/src/trotl_lob.h:192` holds an OciConnection reference.
2. `src/widgets/toresultmodel.cpp:212–239,149–159,507–529` retains values after query cleanup and later calls tooltip, edit and display methods. The model's rows hold the locator wrapper, with no session loan visible in that wrapper.
3. `src/core/toconnection.cpp:566–576` deletes altered, broken or excess sessions. `src/connection/tooracleconnection.cpp:297–303` deletes the referenced connection.
4. `extlibs/trotl/src/trotl_lob.cpp:299–310,384–389` even consults the connection from the locator destructor. A cached preview alone cannot protect this path.

**Proof test.** Run a sanitized Oracle build with cached sessions set to zero in a private profile. In an unlocked worksheet select a real CLOB and BLOB, fully fetch the result, retain the grid and verify destruction of the producing physical session. Request EditRole, then close the grid. Repeat without any UI read after fetch to exercise destructor-only access. Repeat with a pinned altered session explicitly released after fetch. Use a control where the loan stays alive. Require resident data or a clear unavailable-value result, no access after destruction, and no orphaned session. If an extra owner prevents deletion, identify it and show its lifetime through the last value destruction. This is independent of a slow worker at disconnect.

### O2 · Throwing or retrying inside LOB cleanup

**Round 2 · December 15 · Working tree on `fb74439e`.** Astra compiled and ran `tests/lobretrytest.cpp` and independently reran the extracted-method probe with `trotl_lobretry.h`. Old code passed the control and failed all eight injected cases. Revised code passed all nine with assertions enabled and again with `-O2 -DNDEBUG`. Diagnostic lookup failure now stops retries. This verifies simulated failure handling. The committed implementation matches the probe inputs. A15 remains separate.

**Patch set aside · December 15.** The live disconnect test passed on both builds. Its success flag is set before session termination, so an exception during setup can still yield a pass. In the isolated probe (`/tmp/a16-proof.BsCtEQ/probe.py`), failures in the temporary check, temporary free, descriptor free and close reached the terminate handler only on old code. Persistent ORA-03127 reached the 51st simulated sleep in all three old loops. The patch stopped after 49 sleeps. OCI call time is additional.

**First patch failure (resolved in the working tree).** A failed OCIErrorGet during close aborted both assertion-enabled probes. At `fb74439e`, see `extlibs/trotl/src/trotl_lob.cpp:351–357,446–452,480–486`. Without assertions, the code can read an unset error code. Check diagnostic status explicitly and cover failure in a permanent test against the compiled implementation. This probe establishes control flow under simulated failures, not their frequency on Oracle. The revised helper also bounds the ORA-24804 read loop at the former lines 615–630.


`extlibs/trotl/src/trotl_lob.cpp:299–310,384–389,469–501` calls error-checking operations in destructors. `trotl_error.h:134–150` throws for OCI_ERROR. The close loop also retries ORA-03127 every 100 ms without a bound. Both SqlLob and SqlOpenLob passed compile-time is_nothrow_destructible assertions using this build's OCI headers. An exception escaping either destructor invokes termination under [C++ exception specifications](https://eel.is/c++draft/except.spec) and [termination rules](https://eel.is/c++draft/except.terminate). An outer display catch cannot recover.

**Proof test.** In child processes use a test OCI adapter to return an ordinary OCI_ERROR with a valid diagnostic on OCILobClose, OCILobIsTemporary and OCILobFreeTemporary separately. Repeat close with persistent ORA-03127 and during unwinding from a failed read. Require bounded completion, no process termination, a reported operation failure and disposal of a session of uncertain state. Distinguish a deliberately injected OCI error from a real network reproduction.

## Pass 5 · File and data writes

### W1 · A fixed staging name and two-step replacement can destroy unrelated data

`src/tools/toimportengine.cpp:1090–1104,1158–1167` uses destination plus .part. The catch removes that name even if opening the source failed before any staging file was created. Successful staging also removes the old destination before renaming. The earlier missing-source test protects the final path only.

**Proof test.** Seed distinct sentinel bytes in out.csv and out.csv.part. Load a source, rename the source away and request replacement of out.csv. Require both sentinels unchanged. Repeat with a valid source and require the unrelated .part file unchanged. Then force only the final rename to fail after successful writing. The old destination must remain byte-identical. Repeat for XLSX and simultaneous saves to the same name. Use unique operation-owned staging with atomic publication.

### W2 · Export must distinguish end of results from a failed fetch

In A2 work in progress, `src/tools/toresulttableview.cpp:1040–1048,1176–1204` interprets Finished without an Abort click as complete. `src/widgets/toresultmodel.cpp:163–172` ignores an error after First clears. The worker catch sends an error then workDone. The last-fetch path at lines 730–763 can reach cleanup at 149–159, emitting done for a partial model.

**Proof test.** Set the initial fetch to 50, return 151 distinct keys, display the first page and fail the next fetch before any more values. Try All Rows while fetching and after failure, separately, for CSV, XLSX and clipboard. Preserve sentinel files and clipboard contents, report incomplete results and never claim success. A hang fails. Controls must export 151 on success and permit a deliberate selection of loaded rows. Repeat when a user stops the original query before starting export.

### W3 · Reject output can fail after rows have committed

`src/tools/toimportengine.cpp:653–674,954–967,1025–1026` truncates a fixed rejects path, counts rejected rows before buffered output is durable and does not check the stream after flushing. A3's new statement-file check is separate.

**Proof test.** Preseed a rejects file. Use one accepted record and one rejected record in good-rows-only mode. Force a short write only at reject flush. Check the receipt, original reject file, new reject records and independently committed IDs. No unavailable reject file may be presented as complete. Never replay committed records. Repeat the same import twice and check that earlier rejection evidence is not destroyed without notice.

### W4 · Extraction can claim success with missing objects

`src/tools/toscript.cpp:395–419` opens the final file directly before extraction and checks the device before stream destruction. `src/core/toextract.cpp:154–210` propagates Cancel but catches individual object errors, reports them and continues. The caller can then announce success.

**Proof test.** Select three disposable tables and preseed the destination. Cancel after object one, then in a separate run fail the second object's extraction and allow the third to finish. Finally fail the last buffered write. Check the original bytes and the actual generated DDL targets. Require explicit incomplete status and no replacement by partial output. A successful control must contain all three definitions.

## Follow-up to pass 1

**R1 · The inactive version case can also look clean.** The A11 fix correctly handles the active examples. The assumption that treating all executable comments as active can only overstate pending work has a counterexample. After an insert, the compiled classifier reports Changed=0 and Open=0 for `SET /*!99999 autocommit = 1, */ @probe = 1` and `SET /*M! autocommit = 1, */ @probe = 1`. Bare `SET @probe = 1` preserves both flags. See `src/parsing/toscriptsplit.cpp:34–53` and `src/core/tomysqlstatement.cpp:75–87`. [MySQL version rules](https://dev.mysql.com/doc/refman/8.4/en/comments.html) and [MariaDB's executable-comment rules](https://mariadb.com/docs/server/reference/sql-statements/comment-syntax) differ.

**Proof test.** In a fresh MySQL 8.4 worksheet with autocommit off, insert one row and submit the first SET. Confirm execution and unchanged physical ID, @probe=1 and @@autocommit=0. Require pending changes visible and the observer to see no row until explicit Commit. Repeat for the MariaDB-only form on MySQL and with each form on MariaDB 12, checking the actual server outcome. SET pins the tab, so this demonstrates the indicator risk without establishing automatic loss of the row.

**A12–A14.** The changes at `6bde89dc` address the original examples in source. Add an all-unmatched Update run. The engine advances lastDoneRow even on a miss and sets known when to > 0 at lines 781–790 and 1036–1049. Check whether the UI offers a header-only cleaned copy while claiming no rows matched. For A14 the 5-versus-2 test at `src/main/tosmoketest.cpp:11739–11756` should require successful completion of that load and exact keys 40 and 41. Assert observer conversion success, and distinguish the preceding injected failure from this operation's result.

## Pass 6 · Provider values and result completion

References in this section use the fixes at `625c34f7`. The original reports were entered in `e1b3269e`.

### A22 · Two binary keys could select the same row

**High · Mixed origin · Reproduced by Fable.** A key containing EF BB BF 41 could become the text A, the same value as the one-byte key 41. Fable reported the failing control and the corrected behavior on PostgreSQL, MySQL and MariaDB. The MySQL reader now requires a byte-for-byte UTF-8 round trip before presenting bytes as text. The Data tab uses binary literals for keys retained as bytes.

See `src/connection/toqmysqlquery.cpp:226–235`, `src/result/toresulttabledata.cpp:84–100,1056–1064,1179–1187`, and `src/main/tosmoketest.cpp:11419`.

**Regression check.** Retain distinct keys 41, EF BB BF 41 and FF. Update and delete the second independently. Compare exact key bytes and values through another client. Oracle RAW coverage cannot be inferred from these three provider runs.

### A23 · A late driver error could look like EOF

**High · Inherited · Partially verified.** The reader now preserves the last valid row and surfaces a pending fetch error on the next read. Fable observed 7,777 rows followed by the expected PostgreSQL error. The MySQL provider contains the analogous change. A server failure after partial delivery remains unproven on MySQL and MariaDB.

See `src/connection/toqpsqlquery.cpp:151–188,280–295`, `src/connection/toqmysqlquery.cpp:154–188,298–312`, and `src/main/tosmoketest.cpp:3115`.

**Proof test.** Observe a valid row at the driver boundary before inducing failure. Distinguish failure at execution from failure during fetching. Require prior rows intact, a single reported error, no successful completion claim and no partial all-rows export. Include normal EOF as a control.

## Pass 7 · Data tab and SQL export

Source traces at `e1b3269e`. All four were must-fix findings at discovery. The tests below describe acceptance criteria.

### G1 / A25 · A posted duplicate may still target the original

**Critical candidate · Mixed origin.** Duplicate copies visible values and hidden database keys. The insert uses visible values. Post clears status without reloading the hidden keys, which the next update or delete uses. The inherited copy behavior interacts with the 4.x separation of Post and Commit.

See `src/widgets/toresultmodeledit.cpp:80–85,133–152`, `src/result/toresulttabledata.cpp:429–437,925–929,1038–1062,1082–1093,1161–1184`.

**Proof test.** Duplicate ID 1 as ID 2. Post, keep the grid open and edit another field on the copy before Commit. Verify both rows independently after Commit. Repeat with deletion of the copy. Capture the actual key targeted by each statement. Use a reload between Post and the second operation as the control.

### G2 / A26 · A failed rollback can leave part of a Post pending

**High · 4.x.** The failure handler suppresses an exception from rollback to the post savepoint. The grid retains the edits, but the server may still hold some of them. See `src/result/toresulttabledata.cpp:864–884,908–932`.

**Proof test.** Keep an earlier post pending. Post two more changes, fail the second, then fail the savepoint rollback. Require an explicit recovery warning and prevent a blind retry or partial commit. Verify actual rows after recovery. With a successful savepoint rollback the earlier post should survive.

### G3 / A27 · SQL export can replace binary values with NULL

**High · 4.x.** An unreadable binary LOB or an Oracle LOB over 2,000 bytes produces executable NULL with an inline comment. The export path can still publish the script. See `src/core/tolistviewformattersql.cpp:178–222`, `src/core/tosqlliteral.cpp:167–177`, `src/tools/toresulttableview.cpp:1306–1315`.

**Proof test.** Export 2,000 and 2,001 bytes, genuine NULL and an injected LOB read failure. Require exact output where supported and a clear warning or refusal before replacing the previous file when data would be lost.

### G4 / A28 · Adjacent deleted rows can remain visible

**Medium · Inherited.** After erase returns the next iterator, the loop advances it again. Two adjacent removals can leave a stale grid row. See `src/widgets/toresultmodeledit.cpp:133–151` and `src/result/toresulttabledata.cpp:925–929`.

**Proof test.** Delete adjacent rows in a single selection. Compare grid keys immediately after Post with the posting session before reload. Repeat with separated rows and the final two rows, then verify Rollback restores the original set.

## Pass 8 · Local metadata index

Discovery references use `e1b3269e` unless a later commit is named. All four findings concern 4.x code. These IDs are local to pass 8 and distinct from the first architecture review's M-series.

### M1 · Incomplete metadata could be marked complete

**High · Corrected at unit level.** The assistant trusts the schema completion marker. In an isolated SQLite probe, a rejected column write left one object, zero columns and a completion marker. See `src/core/tometadataindex.cpp:160–169,202–205,525–529,580–592` and `src/assistant/toassistanttools.cpp:1251`.

1. `59d3a184` retained the first write error and checked the full-build commit. Its missing-table test passed.
2. At `46331e6a`, removal and incremental refresh still ignored commit failures. A second SQLite probe used a trigger with `RAISE(ROLLBACK, ...)`. SQLite ended the transaction immediately. A later completion marker committed independently, and the final rollback could not remove it.
3. `140270c1` blocks subsequent writes in the failed transaction and checks all three commit paths. Fable reported that disabling the guard produced two objects including NEW. The corrected test kept only OLD. Astra independently ran the updated unit binary successfully.
4. `068d0ec1` blocks writes after a failed BEGIN until the transaction ends. Fable used a double BEGIN to exercise the guard.

See `src/core/tometadataindex.cpp:161–181,488–520`, `src/core/tometadataindexer.cpp:788,870,937,963–976` and `tests/metadataindextest.cpp:135–210` at `140270c1`.

**Remaining application test.** Force failures during build, refresh and schema removal in a disposable index. Check that the user receives one failure, the checked timestamp does not advance, and the last complete schema remains available. A first build must leave the failed schema uncovered.

### M2 / B15 · Failure wording overstates rollback

**Medium · Open.** Each schema commits separately. The failure message claims the entire index is unchanged. See `src/core/tometadataindexer.cpp:863–870,928–938,957–968`.

**Proof test.** Commit an update to schema A, then fail schema B. Reopen the index and compare both versions with the message. Require an accurate account of partial progress.

### M3 / B16 · Status-only changes can escape refresh

**Medium · Open.** The Oracle query returns status, but comparison uses only object name, type and DDL timestamp. See `src/core/tometadataindexer.cpp:50–57` and `src/core/tometadataindexrows.cpp:182–205`.

**Proof test.** Change VALID to INVALID in a comparison fixture while retaining the timestamp. Require refresh of that object. Separately establish when an Oracle server produces this combination before claiming a database reproduction.

### M4 / B17 · Deletion can be reported after failure

**Low · Open.** The caller discards the file deletion result and emits success. See `src/core/tometadataindex.cpp:147–157` and `src/core/tometadataindexer.cpp:1028–1035`.

**Proof test.** Inject a failed removal in a temporary profile. Confirm the file remains, the user sees the failure and the operation reports no success. Repeat with removal permitted.

## Coverage and limits of the original sweep

**Working-tree follow-up.** After the early warning, the uncommitted W1 change used QTemporaryFile and a single filesystem rename. The new smoke check preserves a neighbor's .part file after source failure. W2 now records a late queryError in the model and checks it before exporting. These changes address the specific paths in source. Confirm them with the tests above before closure. Also cover the two exception handlers in slotReadData and a prior Stop, which can reach cleanup independently of queryError.

An inventory of 2,119 tracked files at the base revision included 2,062 text files and 57 binaries. Pattern screening found 806 C/C++ source and header files under src and extlibs, of which 376 were present as translation units in the local compilation database. Counts overlap. There were 75 files with asynchronous patterns, 89 with encoding operations, 38 with OCI patterns, 55 with write patterns, and 91 with transaction patterns. The manual review focused on the paths named above. Screening cannot certify the rest.

I ran 32 targeted existing test binaries successfully, including four rerun with their fixture path and an MCP test rerun with local sockets available. The CSV, workbook, transaction and Qt probes were separate. No application database suite, sanitizer reproduction, Windows or macOS run, or release approval is claimed here.

At the end of pass 5, remaining coverage included provider-specific value conversion and binding, result sorting and grid edits, metadata indexing, debugger protocol recovery, assistant operation lifetimes, SQL parsing and editor state, tool-specific workflows, platform packaging and upgrades. Before release, compare the actual candidate to its preceding tag and reconcile the notes with tested behavior.
