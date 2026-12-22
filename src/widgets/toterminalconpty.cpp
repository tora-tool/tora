// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/toterminalconpty.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QEvent>
#include <QtCore/QFileInfo>
#include <QtCore/QStandardPaths>
#include <QtCore/QWinEventNotifier>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include <qt_windows.h>

#ifndef PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE
#define PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE 0x00020016
#endif

namespace
{
    // The three functions are asked of kernel32 by name: an older Windows
    // does not have them, and TOra is to start there all the same.
    typedef HRESULT (WINAPI *CreateConsole)(COORD, HANDLE, HANDLE, DWORD, void **);
    typedef HRESULT (WINAPI *ResizeConsole)(void *, COORD);
    typedef void (WINAPI *CloseConsole)(void *);

    struct Api
    {
        CreateConsole create = nullptr;
        ResizeConsole resize = nullptr;
        CloseConsole close = nullptr;
        Api()
        {
            if (const HMODULE kernel = GetModuleHandleW(L"kernel32.dll"))
            {
                create = reinterpret_cast<CreateConsole>(reinterpret_cast<void *>(GetProcAddress(kernel, "CreatePseudoConsole")));
                resize = reinterpret_cast<ResizeConsole>(reinterpret_cast<void *>(GetProcAddress(kernel, "ResizePseudoConsole")));
                close = reinterpret_cast<CloseConsole>(reinterpret_cast<void *>(GetProcAddress(kernel, "ClosePseudoConsole")));
            }
        }
        bool whole() const { return create && resize && close; }
    };

    const Api &api()
    {
        static const Api found;
        return found;
    }

    const int Wake = QEvent::registerEventType();
    const qsizetype MostRead = 1024 * 1024;        // unread output held before the program has to wait
    const qsizetype MostWritten = 16 * 1024 * 1024; // input the program has not taken

    COORD cells(int columns, int rows)
    {
        COORD size;
        size.X = static_cast<SHORT>(qBound(2, columns, 32000));
        size.Y = static_cast<SHORT>(qBound(1, rows, 32000));
        return size;
    }

    // One argument as the C runtime of the program takes it apart again
    // @param always in quotes whatever it holds: the command interpreter
    // reads & | < > ^ ( ) outside quotes as its own
    QString quoted(const QString &argument, bool always = false)
    {
        if (!always && !argument.isEmpty() && !argument.contains(' ') && !argument.contains('\t') && !argument.contains('"'))
            return argument;
        QString result = "\"";
        int slashes = 0;
        for (const QChar one : argument)
        {
            if (one == '\\')
                slashes++;
            else if (one == '"')
            {
                // the backslashes before a quote count double, and one more for the quote
                result += QString(slashes + 1, '\\');
                slashes = 0;
            }
            else
                slashes = 0;
            result += one;
        }
        // and those at the end, which stand before the closing quote
        result += QString(slashes, '\\');
        return result + "\"";
    }
}

struct toTerminalConPty::Shared
{
    std::mutex lock;
    std::condition_variable room, work;
    // from the program, for the object's thread
    QByteArray in;
    bool eof = false, posted = false;
    QObject *target = nullptr;
    // for the program
    std::deque<QByteArray> out;
    qsizetype outBytes = 0;
    bool quit = false;

    std::mutex consoleLock;
    void *console = nullptr;
    HANDLE process = nullptr, job = nullptr;
    HANDLE toProgram = INVALID_HANDLE_VALUE, fromProgram = INVALID_HANDLE_VALUE;
    DWORD processId = 0;
    std::thread reader, writer;
    std::atomic<bool> readerDone { false }, writerDone { false };

    // called with the lock held
    void wake()
    {
        if (target && !posted)
        {
            posted = true;
            QCoreApplication::postEvent(target, new QEvent(QEvent::Type(Wake)));
        }
    }

    // Ends the console's host and with it the output pipe. May wait for
    // the host (Windows before 11 24H2), so never on the object's thread.
    void closeConsole()
    {
        const std::lock_guard<std::mutex> guard(consoleLock);
        if (console)
        {
            api().close(console);
            console = nullptr;
        }
    }

    static void read(const std::shared_ptr<Shared> &run)
    {
        char buffer[16384];
        for (;;)
        {
            DWORD got = 0;
            if (!ReadFile(run->fromProgram, buffer, sizeof buffer, &got, nullptr) || got == 0)
                break;
            std::unique_lock<std::mutex> guard(run->lock);
            run->room.wait(guard, [&]()
            {
                return run->in.size() < MostRead || !run->target;
            });
            // nobody listens any more: read on, so that the host can end
            if (!run->target)
                continue;
            run->in.append(buffer, qsizetype(got));
            run->wake();
        }
        {
            const std::lock_guard<std::mutex> guard(run->lock);
            run->eof = true;
            run->wake();
        }
        run->readerDone = true;
    }

    static void write(const std::shared_ptr<Shared> &run)
    {
        for (;;)
        {
            QByteArray next;
            {
                std::unique_lock<std::mutex> guard(run->lock);
                run->work.wait(guard, [&]()
                {
                    return run->quit || !run->out.empty();
                });
                if (run->quit)
                    break;
                next = std::move(run->out.front());
                run->out.pop_front();
                run->outBytes -= next.size();
            }
            qsizetype done = 0;
            while (done < next.size())
            {
                DWORD written = 0;
                if (!WriteFile(run->toProgram, next.constData() + done, DWORD(next.size() - done), &written, nullptr))
                    break;
                done += written;
            }
            if (done < next.size())
                break; // the pipe is gone
        }
        run->writerDone = true;
    }

    // A thread that may sit in a read or write of a pipe is taken out of it
    // until it is over.
    static void finish(std::thread &thread, const std::atomic<bool> &done, int patience)
    {
        if (!thread.joinable())
            return;
        for (int waited = 0; !done; waited += 50)
        {
            if (waited >= patience)
                CancelSynchronousIo(thread.native_handle());
            Sleep(50);
        }
        thread.join();
    }

    // Everything that ends the program and gives back what was taken.
    // The last use of the object; on a thread of its own.
    static void end(const std::shared_ptr<Shared> &run)
    {
        // the programs on the console are told that it closes
        run->closeConsole();
        if (run->process)
            WaitForSingleObject(run->process, 2000);
        // what did not go by itself, and what the program left behind
        if (run->job)
            TerminateJobObject(run->job, 1);
        {
            const std::lock_guard<std::mutex> guard(run->lock);
            run->quit = true;
        }
        run->work.notify_all();
        run->room.notify_all();
        finish(run->writer, run->writerDone, 0);
        finish(run->reader, run->readerDone, 5000);
        if (run->toProgram != INVALID_HANDLE_VALUE)
            CloseHandle(run->toProgram);
        if (run->fromProgram != INVALID_HANDLE_VALUE)
            CloseHandle(run->fromProgram);
        if (run->process)
            CloseHandle(run->process);
        if (run->job)
            CloseHandle(run->job);
    }
};

bool toTerminalConPty::available()
{
    return api().whole();
}

toTerminalConPty::toTerminalConPty(QObject *parent)
    : QObject(parent)
{
}

toTerminalConPty::~toTerminalConPty()
{
    if (!Run)
        return;
    {
        // from here on no thread posts to this object
        const std::lock_guard<std::mutex> guard(Run->lock);
        Run->target = nullptr;
    }
    Run->room.notify_all();
    delete Exited;
    std::thread(&Shared::end, Run).detach();
}

QString toTerminalConPty::commandLine(const QString &program, const QStringList &arguments)
{
    QString line = quoted(QDir::toNativeSeparators(program));
    for (const QString &argument : arguments)
        line += " " + quoted(argument);
    return line;
}

bool toTerminalConPty::start(const QString &program, const QStringList &arguments, const QStringList &environment, const QString &workingDirectory,
                             int columns, int rows, QString *problem)
{
    const auto failed = [problem](const QString &why)
    {
        if (problem)
            *problem = why;
        return false;
    };
    if (Run)
        return failed(tr("A program was started here already."));
    if (!available())
        return failed(tr("This version of Windows has no pseudo console."));

    // by its full path: a bare name would be looked for in the current folder first
    QString file = program;
    if (QFileInfo(file).isRelative() && !file.contains('/') && !file.contains('\\'))
        file = QStandardPaths::findExecutable(program);
    if (file.isEmpty() || !QFileInfo(file).isFile())
        return failed(tr("The program %1 was not found.").arg(program));
    QString line = commandLine(file, arguments);
    const QString suffix = QFileInfo(file).suffix().toLower();
    if (suffix == "cmd" || suffix == "bat")
    {
        // A batch file is run by the command interpreter, which reads
        // quotes and percent signs its own way: an argument with them
        // would not arrive as it was given. Everything else is literal to
        // it inside quotes, so every piece goes in quotes, and /v:off
        // keeps an exclamation mark from naming a variable.
        const QStringList pieces = QStringList(arguments) << file;
        for (const QString &piece : pieces)
            if (piece.contains('"') || piece.contains('%') || piece.contains('\n') || piece.contains('\r'))
                return failed(tr("%1 is a batch file, and an argument for it holds a character a batch file cannot be given safely.").arg(program));
        wchar_t system[MAX_PATH + 1];
        const UINT length = GetSystemDirectoryW(system, MAX_PATH);
        if (length == 0 || length > MAX_PATH)
            return failed(qt_error_string(int(GetLastError())));
        line = quoted(QDir::toNativeSeparators(file), true);
        for (const QString &argument : arguments)
            line += " " + quoted(argument, true);
        line = quoted(QString::fromWCharArray(system, int(length)) + "\\cmd.exe") + " /d /v:off /s /c \"" + line + "\"";
    }

    const std::shared_ptr<Shared> run = std::make_shared<Shared>();
    HANDLE programReads = INVALID_HANDLE_VALUE, programWrites = INVALID_HANDLE_VALUE;
    HANDLE thread = nullptr;
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = nullptr;
    std::vector<char> attributeSpace;
    // what was made so far goes again when a later step fails
    const auto undo = [&](const QString &why)
    {
        const QString text = why.isEmpty() ? qt_error_string(int(GetLastError())) : why;
        if (attributes)
            DeleteProcThreadAttributeList(attributes);
        if (run->process)
        {
            TerminateProcess(run->process, 1);
            CloseHandle(run->process);
        }
        if (thread)
            CloseHandle(thread);
        if (run->job)
            CloseHandle(run->job);
        if (run->console)
            api().close(run->console);
        for (const HANDLE handle : { programReads, programWrites, run->toProgram, run->fromProgram })
            if (handle != INVALID_HANDLE_VALUE)
                CloseHandle(handle);
        return failed(text);
    };

    if (!CreatePipe(&programReads, &run->toProgram, nullptr, 0) || !CreatePipe(&run->fromProgram, &programWrites, nullptr, 0))
        return undo(QString());
    const HRESULT made = api().create(cells(columns, rows), programReads, programWrites, 0, &run->console);
    if (FAILED(made))
    {
        run->console = nullptr;
        return undo(qt_error_string(int(made)));
    }
    // the console's host has these ends now; with ours open the output
    // pipe would never end
    CloseHandle(programReads);
    CloseHandle(programWrites);
    programReads = programWrites = INVALID_HANDLE_VALUE;

    SIZE_T space = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &space);
    attributeSpace.resize(space);
    if (!InitializeProcThreadAttributeList(reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeSpace.data()), 1, 0, &space))
        return undo(QString());
    attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attributeSpace.data());
    if (!UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, run->console, sizeof(void *), nullptr, nullptr))
        return undo(QString());

    STARTUPINFOEXW startup;
    ZeroMemory(&startup, sizeof startup);
    startup.StartupInfo.cb = sizeof startup;
    // no handles of ours: where TOra's own output is redirected the
    // program would write there and not to its console
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.lpAttributeList = attributes;

    // the environment as one block, sorted the way Windows keeps it
    std::wstring block;
    if (!environment.isEmpty())
    {
        QStringList sorted = environment;
        std::sort(sorted.begin(), sorted.end(), [](const QString &one, const QString &other)
        {
            return one.section('=', 0, 0).toUpper() < other.section('=', 0, 0).toUpper();
        });
        for (const QString &entry : std::as_const(sorted))
            if (!entry.isEmpty())
            {
                block += entry.toStdWString();
                block += L'\0';
            }
        block += L'\0';
    }
    std::wstring command = line.toStdWString();
    const std::wstring folder = QDir::toNativeSeparators(workingDirectory).toStdWString();

    PROCESS_INFORMATION made2;
    ZeroMemory(&made2, sizeof made2);
    // suspended: it is in its job before it can start anything itself
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE,
                        EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
                        block.empty() ? nullptr : block.data(), folder.empty() ? nullptr : folder.c_str(), &startup.StartupInfo, &made2))
        return undo(QString());
    run->process = made2.hProcess;
    run->processId = made2.dwProcessId;
    thread = made2.hThread;

    // The job: whatever the program starts is in it, and the system ends
    // all of it when the last handle to the job closes, which is ours.
    run->job = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits;
    ZeroMemory(&limits, sizeof limits);
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!run->job || !SetInformationJobObject(run->job, JobObjectExtendedLimitInformation, &limits, sizeof limits)
            || !AssignProcessToJobObject(run->job, run->process))
        return undo(QString());
    ResumeThread(thread);
    CloseHandle(thread);
    thread = nullptr;
    DeleteProcThreadAttributeList(attributes);
    attributes = nullptr;

    run->target = this;
    Run = run;
    run->reader = std::thread(&Shared::read, run);
    run->writer = std::thread(&Shared::write, run);
    QWinEventNotifier *exited = new QWinEventNotifier(run->process, this);
    Exited = exited;
    connect(exited, &QWinEventNotifier::activated, this, [this, exited]()
    {
        // The program is over. Its console's host still holds the output
        // pipe: closed, it writes what is left and the pipe ends.
        exited->setEnabled(false);
        std::thread(&Shared::closeConsole, Run).detach();
    });
    return true;
}

void toTerminalConPty::write(const QByteArray &bytes)
{
    if (!Run || bytes.isEmpty())
        return;
    {
        const std::lock_guard<std::mutex> guard(Run->lock);
        if (Run->outBytes + bytes.size() > MostWritten)
            return; // a program that reads nothing: more is not kept for it
        Run->out.push_back(bytes);
        Run->outBytes += bytes.size();
    }
    Run->work.notify_one();
}

void toTerminalConPty::resize(int columns, int rows)
{
    if (!Run)
        return;
    // not while the console is being closed, which can take its time
    const std::unique_lock<std::mutex> guard(Run->consoleLock, std::try_to_lock);
    if (guard.owns_lock() && Run->console)
        api().resize(Run->console, cells(columns, rows));
}

QByteArray toTerminalConPty::take(int most)
{
    if (!Run)
        return QByteArray();
    QByteArray result;
    {
        const std::lock_guard<std::mutex> guard(Run->lock);
        if (Run->in.size() <= most)
            result.swap(Run->in);
        else
        {
            result = Run->in.left(most);
            Run->in.remove(0, most);
        }
    }
    Run->room.notify_all();
    return result;
}

bool toTerminalConPty::pending() const
{
    if (!Run)
        return false;
    const std::lock_guard<std::mutex> guard(Run->lock);
    return !Run->in.isEmpty();
}

bool toTerminalConPty::ended() const
{
    if (!Run)
        return false;
    const std::lock_guard<std::mutex> guard(Run->lock);
    return Run->eof && Run->in.isEmpty();
}

qint64 toTerminalConPty::processId() const
{
    return Run ? qint64(Run->processId) : 0;
}

bool toTerminalConPty::event(QEvent *event)
{
    if (int(event->type()) == Wake)
    {
        if (Run)
        {
            const std::lock_guard<std::mutex> guard(Run->lock);
            Run->posted = false;
        }
        emit readyRead();
        return true;
    }
    return QObject::event(event);
}
