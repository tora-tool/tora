// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Tests of a program under a pseudo console (widgets/toterminalconpty),
// Windows only: what it writes arrives, what is typed reaches it, and
// nothing is left running however it ends: by itself, with the terminal
// destroyed while it runs, with this process gone while it runs, and when
// it cannot be started at all.

#include "widgets/toterminalconpty.h"
#include "widgets/toterminalscreen.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QProcess>
#include <QtCore/QThread>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>

#include <qt_windows.h>
#include <tlhelp32.h>

static int failed = 0, checks = 0;

static void check(bool good, const char *what, const QString &detail = QString())
{
    ++checks;
    if (!good)
    {
        ++failed;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
    fflush(stdout);
}

template <class Condition> static bool waitFor(Condition condition, int milliseconds)
{
    QElapsedTimer clock;
    clock.start();
    while (!condition())
    {
        if (clock.elapsed() > milliseconds)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(5);
    }
    return true;
}

static bool running(qint64 processId)
{
    const HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, DWORD(processId));
    if (!process)
        return false;
    const bool alive = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    CloseHandle(process);
    return alive;
}

// The processes a process started
static QList<qint64> startedBy(qint64 parent)
{
    QList<qint64> result;
    const HANDLE all = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (all == INVALID_HANDLE_VALUE)
        return result;
    PROCESSENTRY32W entry;
    entry.dwSize = sizeof entry;
    for (BOOL more = Process32FirstW(all, &entry); more; more = Process32NextW(all, &entry))
        if (qint64(entry.th32ParentProcessID) == parent)
            result << qint64(entry.th32ProcessID);
    CloseHandle(all);
    return result;
}

// One terminal: the program, its screen, and the answers passed back
struct Terminal
{
    toTerminalConPty *program = new toTerminalConPty;
    toTerminalScreen screen { 80, 24 };
    qint64 bytes = 0;
    int piece = 64 * 1024;

    Terminal()
    {
        QObject::connect(program, &toTerminalConPty::readyRead, program, [this]()
        {
            read();
        });
    }
    ~Terminal()
    {
        delete program;
    }
    void read()
    {
        for (;;)
        {
            const QByteArray got = program->take(piece);
            if (got.isEmpty())
                break;
            bytes += got.size();
            screen.feed(got);
            const QByteArray answers = screen.takeAnswers();
            if (!answers.isEmpty())
                program->write(answers);
        }
    }
    bool start(const QStringList &command, QString *problem = nullptr)
    {
        return program->start(command.first(), command.mid(1), QStringList(), QString(), screen.columns(), screen.rows(), problem);
    }
    bool shows(const QString &text) const
    {
        return screen.text(0, 0, screen.lines() - 1, INT_MAX).contains(text);
    }
};

// A program with a child of its own that both run for a minute
static const QStringList Long { "cmd.exe", "/c", "ping", "-n", "60", "127.0.0.1" };

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // started by the test below: leaves a program running and is gone
    if (app.arguments().value(1) == "--abandon")
    {
        Terminal terminal;
        if (!terminal.start(Long))
            return 2;
        const qint64 program = terminal.program->processId();
        if (!waitFor([&]() { return !startedBy(program).isEmpty() && terminal.shows("Pinging"); }, 15000))
            return 3;
        printf("%lld %lld\n", program, startedBy(program).first());
        fflush(stdout);
        _exit(0);
    }

    if (!toTerminalConPty::available())
    {
        printf("no pseudo console on this system: nothing tested\n");
        return 77;
    }

    // --- the command line of a program
    check(toTerminalConPty::commandLine("C:/a/b.exe", { "x", "", "two words", "say \"hi\"", "C:\\dir with space\\" })
          == "C:\\a\\b.exe x \"\" \"two words\" \"say \\\"hi\\\"\" \"C:\\dir with space\\\\\"", "arguments are quoted as the program takes them apart",
          toTerminalConPty::commandLine("C:/a/b.exe", { "x", "", "two words", "say \"hi\"", "C:\\dir with space\\" }));

    // --- it ends by itself
    {
        Terminal terminal;
        QString problem;
        check(terminal.start({ "cmd.exe", "/c", "echo", "hello from the console" }, &problem), "a program starts", problem);
        const qint64 program = terminal.program->processId();
        check(program > 0, "and has a process id");
        check(waitFor([&]() { return terminal.program->ended(); }, 15000), "its end is told");
        check(terminal.shows("hello from the console"), "after all it wrote", terminal.screen.screenText().join('|'));
        check(waitFor([&]() { return !running(program); }, 5000), "and it is gone");
        check(!terminal.start({ "cmd.exe" }, &problem), "a second start is refused");
    }

    // --- what is typed reaches it
    {
        Terminal terminal;
        check(terminal.start({ "cmd.exe" }), "an interactive program starts");
        check(waitFor([&]() { return terminal.shows(">"); }, 15000), "its prompt shows");
        terminal.program->write("echo typed-%OS%\r");
        check(waitFor([&]() { return terminal.shows("typed-Windows_NT"); }, 10000), "it reads what is typed", terminal.screen.screenText().join('|'));
        terminal.program->write("exit\r");
        check(waitFor([&]() { return terminal.program->ended(); }, 10000), "and ends when told to");
    }

    // --- it cannot be started
    {
        Terminal terminal;
        QString problem;
        check(!terminal.start({ "no-such-program-of-tora.exe" }, &problem) && problem.contains("no-such-program-of-tora"), "a program that is not there", problem);
        check(terminal.program->processId() == 0 && !terminal.program->ended() && !terminal.program->pending(), "leaves nothing");
        Terminal batch;
        const QString script = QCoreApplication::applicationDirPath() + "/terminalprocesstest-batch.cmd";
        QFile file(script);
        check(file.open(QIODevice::WriteOnly) && file.write("@echo batch got %1 and %~2\r\n") > 0, "a batch file is written");
        file.close();
        check(!batch.start({ script, "100%" }, &problem) && !problem.isEmpty(), "a batch file is not given an argument it would read its own way", problem);
        check(batch.start({ script, "plain", "two words" }, &problem), "a batch file starts", problem);
        check(waitFor([&]() { return batch.program->ended(); }, 15000) && batch.shows("batch got \"plain\" and two words"), "and gets its arguments",
              batch.screen.screenText().join('|'));

        // what the command interpreter would read as its own arrives as text
        const QString teller = QCoreApplication::applicationDirPath() + "/terminalprocesstest-tell.cmd";
        const QString told = QCoreApplication::applicationDirPath() + "/terminalprocesstest-told.txt";
        QFile::remove(told);
        QFile tell(teller);
        check(tell.open(QIODevice::WriteOnly)
              && tell.write("@echo off\r\n:next\r\nif \"%~1\"==\"\" goto :eof\r\n>>\"%~dp0terminalprocesstest-told.txt\" echo \"%~1\"\r\nshift /1\r\ngoto next\r\n") > 0,
              "a batch file that tells its arguments is written");
        tell.close();
        const QStringList given { "a&b", "a|b", "a^b", "(x)", "a<b>c", "!x!", "&echo", "C:\\R&D\\mcp.json" };
        Terminal careful;
        check(careful.start(QStringList { teller } + given, &problem), "a batch file starts with arguments of that kind", problem);
        check(waitFor([&]() { return careful.program->ended(); }, 15000), "and ends");
        QFile read(told);
        QStringList got;
        if (read.open(QIODevice::ReadOnly))
            for (const QByteArray &line : read.readAll().split('\n'))
                if (!line.trimmed().isEmpty())
                    got << QString::fromLocal8Bit(line.trimmed());
        QStringList wanted;
        for (const QString &one : given)
            wanted << "\"" + one + "\"";
        check(got == wanted, "each arrives as it was given", got.join(' '));
        QFile::remove(told);
        QFile::remove(teller);
        QFile::remove(script);
    }

    // --- the terminal is destroyed while the program runs
    {
        Terminal *terminal = new Terminal;
        check(terminal->start(Long), "a program that runs long starts");
        const qint64 program = terminal->program->processId();
        check(waitFor([&]() { return !startedBy(program).isEmpty() && terminal->shows("Pinging"); }, 15000), "and has started a program of its own");
        const QList<qint64> children = startedBy(program);
        QElapsedTimer took;
        took.start();
        delete terminal;
        check(took.elapsed() < 200, "destroying the terminal does not wait", QString::number(took.elapsed()));
        check(waitFor([&]() { return !running(program); }, 10000), "the program is ended");
        check(waitFor([&]() { return std::none_of(children.cbegin(), children.cend(), running); }, 10000), "and what it had started");
    }

    // --- this process is gone while the program runs
    {
        QProcess other;
        other.start(QCoreApplication::applicationFilePath(), { "--abandon" });
        check(other.waitForFinished(30000) && other.exitCode() == 0, "a process that leaves its terminal behind", QString::number(other.exitCode()));
        const QList<QByteArray> ids = other.readAllStandardOutput().trimmed().split(' ');
        check(ids.size() == 2 && ids.at(0).toLongLong() > 0 && ids.at(1).toLongLong() > 0, "told which programs it had running");
        if (ids.size() == 2)
            check(waitFor([&]() { return !running(ids.at(0).toLongLong()) && !running(ids.at(1).toLongLong()); }, 10000), "the system ended them with it");
    }

    // --- much output, read slowly, the size changing meanwhile
    {
        Terminal terminal;
        terminal.piece = 2000;
        check(terminal.start({ "cmd.exe", "/c", "for /l %i in (1,1,8000) do @echo line %i of many" }), "a program that writes much starts");
        int sizes = 0;
        QElapsedTimer clock;
        clock.start();
        const bool over = waitFor([&]()
        {
            if (clock.elapsed() > 30 * (sizes + 1) && sizes < 12)
            {
                sizes++;
                const int columns = 60 + (sizes % 4) * 15, rows = 15 + (sizes % 3) * 10;
                terminal.screen.resize(columns, rows);
                terminal.program->resize(columns, rows);
            }
            return terminal.program->ended();
        }, 120000);
        check(over, "it comes to its end");
        check(terminal.shows("line 8000 of many"), "with its last line on the screen", terminal.screen.screenText().join('|'));
        check(sizes > 3, "after several sizes", QString::number(sizes));
        terminal.program->resize(100, 30); // after the end: nothing happens
        terminal.program->write("ignored");
    }

    // the endings run on threads of their own: let them finish before the process goes
    QThread::msleep(500);
    if (failed)
        printf("%d of %d checks failed\n", failed, checks);
    else
        printf("all %d checks passed\n", checks);
    return failed ? 1 : 0;
}
