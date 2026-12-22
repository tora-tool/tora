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
| The program cannot be started | `start()` writes the system's message into the terminal and emits `finished()` from the event loop (not from inside `start()`). No thread is started, nothing is left. |
| The window is resized during output | The size goes to the pseudo console and to the screen at once on the UI thread; output that was on its way for the old size is drawn into the new one and the program redraws when it gets the size. |

`ClosePseudoConsole` waits for its host process on Windows versions before
11 24H2, and the host waits for the output pipe to be read. That is why it
is only called on the closing thread while the reader still drains.

## The screen

Read: printing with UTF-8 (wide and combining characters, by the width
tables of Qt), C0 controls, cursor movement and position, erase in line and
display, insert and delete of characters and lines, scroll region and
scrolling, tab stops, save and restore cursor, SGR (16, 256 and 24-bit
colors; bold, faint, italic, underline, inverse, hidden, strike),
alternate screen (47, 1047, 1049), cursor visible and its shape, auto wrap,
origin mode, insert mode, application cursor and keypad keys, bracketed
paste, focus reports, mouse reports (1000, 1002, 1003 with 1006),
synchronized output (2026), title (OSC 0, 2), hyperlinks (OSC 8: the text
is shown, the link is not followed), device attributes and status reports
(answered), soft and full reset. Unknown sequences are read to their end
and dropped.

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
  width they had.
- Input methods: composed text is taken when it is committed; the
  composition is not drawn in the terminal while it is typed.
- Windows before 10 1809: no terminal in the panel, Windows Terminal as
  before.

## Testing

- `terminalscreen` (ctest, every platform): sequences in, cells, cursor,
  answers and key bytes out.
- `terminaldump` (Windows, not installed): runs a program under the pseudo
  console without a window and prints the screen at the end; used over ssh
  for the cases of the table above, with the process list checked after
  each.
- The view in the panel with Claude Code: by eye, on the Surface.
