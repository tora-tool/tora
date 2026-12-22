# The Assistant panel's terminal on Windows

On Linux and macOS the terminal in the Assistant panel is QTermWidget. There
is no QTermWidget for Windows, so there the panel opened Windows Terminal in
a window of its own. This note describes the terminal TOra brings itself on
Windows. Linux and macOS keep QTermWidget.

## Parts

| Part | Files | Built where |
|---|---|---|
| Screen: bytes from the program become a grid of cells, a cursor, modes, lines scrolled off | `src/widgets/toterminalscreen.{h,cpp}` (Qt Core only) | everywhere (unit test `terminalscreen`) |
| Keys: a key press becomes the bytes a terminal sends | `src/widgets/toterminalkeys.{h,cpp}` (Qt Gui only) | everywhere (same test) |
| View: paints the screen, takes keys, mouse, selection, paste, scroll bar | `src/widgets/toterminalview.{h,cpp}` | everywhere (test tool), in `tora` on Windows |
| Process: the program under a pseudo console | `src/widgets/toterminalconpty.{h,cpp}` | Windows |
| `toTerminal` for Windows | `src/widgets/toterminal.cpp` | Windows |

The pseudo console is ConPTY (`CreatePseudoConsole`, Windows 10 1809 and
later), looked up in kernel32 at run time. Where it is missing
`toTerminal::available()` is false and the panel opens Windows Terminal as
before.

### Why an emulator of our own

libvterm was the candidate named earlier. vcpkg has no port of it at the
pinned commit (it has `winpty` and `ptyqt`, neither of which reads escape
sequences), nothing may be bundled into git, and building it from its
sources on Windows would add a Perl step for its tables and a build script
and CI cache of its own. What a program behind ConPTY sends is a well
defined subset of xterm's sequences; reading it is about a thousand lines
that a unit test can pin on every platform, with no new dependency and no
license to add to the packages. No code of another terminal is copied.

## Threads

The UI thread never reads or writes a pipe and never waits for a process.

- **Reader thread**, one per terminal: blocking `ReadFile` on the pseudo
  console's output pipe. What it reads goes into a buffer shared with the
  UI thread under a mutex, and one event is posted to the view when the
  buffer goes from empty to filled. The buffer holds 1 MiB at most: a
  program that writes faster than TOra draws waits in its own write, as
  with any terminal. The view takes the buffer in slices (64 KiB a turn of
  the event loop) so that a flood of output leaves the window usable.
- **Writer thread**, one per terminal: keys, pastes and answers to the
  program's questions are queued and written by it, since a write to a
  pipe blocks when the program does not read.
- **End of the program**: a `QWinEventNotifier` on the process handle, so
  the UI thread is told through its event loop.
- **Closing**: a short-lived thread, described below.

The view is told nothing by a thread directly. The shared state holds the
pointer to the view under its mutex; the view clears it in its destructor,
after which nothing is posted. Resizing (`ResizePseudoConsole`) is called
on the UI thread: it does not block.

## How the program ends, in every case

The program is started suspended, put into a job object of its own with
"kill on close", then resumed. Whatever it starts is in the job too. The
job handle is held by TOra only, so the system ends everything in the job
when the handle closes, which also happens when TOra itself is ended in
any way.

| Case | What happens |
|---|---|
| The program ends by itself | The notifier fires. The pseudo console is closed on the closing thread, which ends its host process and with it the output pipe; the reader drains what is left and reports the end; the view shows the last output and emits `finished()` once. Anything the program left running in the job is ended. |
| The tab or panel is closed while it runs | The view's destructor detaches from the shared state and hands the handles to the closing thread: close the pseudo console (the programs on it get the console's close event), wait up to two seconds for the program, end the job, close the handles, join reader and writer. The destructor returns at once. |
| TOra exits while it runs | As above; if TOra's process is gone before the closing thread is done, the job handle closes with the process and the system ends the job. The pseudo console's host ends when its pipes close. |
| TOra is ended by force or crashes | The job handle closes with the process: same result. |
| The program cannot be started | The system's message is written into the terminal, which stays so that it can be read; closing it is the user's. No thread was started, nothing is left. |
| The window is resized during output | The size goes to the pseudo console and to the screen at once on the UI thread; output that was on its way for the old size is drawn into the new one and the program redraws when it gets the size. |

`ClosePseudoConsole` waits for its host process on Windows versions before
11 24H2, and the host waits for the output pipe to be read. That is why it
is only called on the closing thread while the reader still drains.

## The screen

The screen class is scoped to what arrives through a pseudo console. The
console's host either draws the program's screen again in a narrow set of
sequences (Windows 10 and 11 before 24H2) or passes the program's own
sequences on (24H2 and later), so the list is the first set plus what
programs like Claude Code send themselves:

- printing in UTF-8, the C0 controls (BEL, BS, HT, LF, CR, SO, SI);
- cursor movement and position (CUU, CUD, CUF, CUB, CNL, CPL, CHA, CUP,
  HVP, VPA, HPA), tab stops (HTS, TBC, CHT, CBT), save and restore
  (DECSC, DECRC, and the SCO forms);
- erase in line and display (EL, ED, also ED 3 for the history, ECH),
  insert and delete of characters and lines (ICH, DCH, IL, DL), repeat
  (REP);
- scroll region and scrolling (DECSTBM, SU, SD, IND, RI, NEL);
- SGR: 16, 256 and 24-bit colors with semicolons or colons; bold, faint,
  italic, underline, inverse, hidden, strike;
- alternate screen (47, 1047, 1049), cursor visible (25) and its shape
  (DECSCUSR), auto wrap (7), origin mode (6), insert mode (4), new line
  mode (20), the line drawing set (ESC ( 0);
- modes passed through to the terminal: application cursor keys (1) and
  keypad, bracketed paste (2004), focus reports (1004), mouse reports
  (1000, 1002, 1003 with 1006), synchronized output (2026);
- title (OSC 0, 2); hyperlinks (OSC 8: the text is shown, the link is not
  followed);
- questions, answered: device attributes (DA1, DA2), status and cursor
  position (DSR 5, 6), a mode's state (DECRQM), the size in cells
  (CSI 18 t), the default colors (OSC 10, 11);
- soft and full reset (DECSTR, RIS).

Anything else is read to its end and dropped, never drawn as text. Each
kind is counted (`toTerminalScreen::unknown()`) and written once to the
log category `tora.terminal`; the test tools print the counts, so a
program that needs something not on the list shows up by name.

**Widths.** Columns only stay where the console's host put them if both
count a character's cells alike. The screen class uses its own table: two
cells for East Asian Width W and F of Unicode 16 (the ranges are in
`toterminalscreen.cpp`), none for nonspacing and enclosing marks, format
characters, variation selectors and the zero width joiner (they join the
character before them), one for everything else. A sequence joined by
ZWJ takes the cells of its parts, as the console's host counts it. The
unit test has a line with CJK, an emoji and a combining mark. The
recording `widths.rec` holds the column the host itself reported after
such texts (Windows 11 build 26300): CJK, Hangul, an emoji and the
drawing characters agree with the table. A combining mark does not: the
host counts a cell for it, the screen none, as the programs that lay out
their own text (Claude Code among them) do. A program that leaves the
layout to the host and writes combining marks can so be a column off
until its next full redraw.

Lines scrolled off the top of the main screen are kept, 10,000 of them, as
on Linux.

## Not supported

- Sixel and other pictures, double-size lines, blinking text (shown
  steady), DEC special graphics beyond the line drawing set, fonts other
  than the fixed font.
- Following a hyperlink, OSC 52 (the program writing the clipboard): left
  out on purpose.
- Reflow of long lines when the width changes: the pseudo console sends
  the screen again for the new size; lines already scrolled off keep the
  width they had. The host reflows its own copy, so the lines it sends
  again can begin a line or two later than where this screen stood: those
  lines are then missing from what can be scrolled back to (seen in
  `claude.rec`: one line of sixty).
- Input methods: composed text is taken when it is committed; the
  composition is not drawn in the terminal while it is typed.
- Windows before 10 1809: no terminal in the panel, Windows Terminal as
  before.

## Testing

- `terminalscreen` (ctest, every platform): sequences in; cells, cursor,
  answers and key bytes out. It also plays the recordings in
  `tests/terminal`: the bytes a pseudo console delivered for real programs
  (Claude Code, cmd), with the final screen's text and chosen cells
  compared.
- `terminalview` (ctest, every platform, off screen): the view without a
  program: keys, mouse, selection, paste, scrolling, painting on a grid.
- `terminaldump` (Windows, not installed): runs a program under the pseudo
  console without a window and prints the screen at the end; used over ssh
  for the cases of the table above, with the process list checked after
  each. It also makes the recordings.
- `terminalviewtool` (Linux, not installed): the view over a pseudo
  terminal of Unix, to look at it with real programs.
- `terminalprocess` (ctest, Windows): programs under the pseudo console:
  one that ends by itself, typed input, a program that is not found, a
  batch file, the terminal destroyed while a program and its child run,
  the owning process gone, much output with the size changing.
- The smoke test's steps "Assistant panel, terminal" (`TORA_SMOKE_ONLY=terminal`
  runs them alone): in TOra itself, the panel with a program set as the
  agent of the user's own: output drawn, the panel saying when it ended,
  keys typed, the program ended by a new start and by the panel's stop.
  With `TORA_TEST_TERMINAL_CLAUDE` Claude Code is started in it and
  pictures are saved; with `TORA_TEST_TERMINAL_KEEP` a program is left
  running when TOra exits, for a look at the process list afterwards. On
  Linux the same steps run against QTermWidget, without reading its text.
- How it looks and feels with Claude Code (fonts, colors, selection, paste,
  resizing by hand, an input method): by eye, on Windows.
