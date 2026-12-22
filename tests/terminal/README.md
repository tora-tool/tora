# Recordings for the terminal's screen

What real programs sent through a Windows pseudo console, played into
`toTerminalScreen` by the test `terminalscreen` on every platform. Each
`name.rec` has a `name.expect` that says what the screen holds at the end.

| Recording | What ran |
|---|---|
| `claude.rec` | Claude Code: the trust question, one prompt, an answer of 60 lines, the window made smaller, `/exit` |
| `cmd.rec` | `cmd.exe`: commands, forty lines of output, the window made smaller while they come, `exit` |
| `widths.rec` | A script that writes wide and combining characters and, after each text, the column the console holds its cursor at |

## Format

A recording is a sequence of

    S <columns> <rows>
    D <count>
    <count bytes, then a line end>

`S` is the size given to the pseudo console, `D` a piece of output as it
was read. The files are binary: no line end conversion.

An expectation file has one check per line:

    line <row> <text>            the text of a row of the screen
    has <text>                   the text is somewhere on the screen
    cell <row> <column> <foreground> <background> <attributes>   in hex
    cursor <row> <column>
    history <least>              lines scrolled off, at least
    alternate <0|1>
    unknown <most>               kinds of sequences not read, at most

## Making one

On Windows, with the tool `terminaldump` of the build:

    terminaldump --columns 100 --rows 30 --record new.rec --type "dir\r"@1000 --type "exit\r"@3000 cmd.exe

`--type TEXT@MS` types at a time, `--resize CxR@MS` changes the size. Take
out of a recording what names a person, a computer or an account before it
is added here, keeping each `D` count right.
