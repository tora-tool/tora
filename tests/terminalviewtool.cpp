// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// The terminal's view with a program under a pseudo terminal of Unix: a way
// to look at the view and the screen class where TOra itself uses another
// terminal. Not a test that runs by itself and not installed.
//
//   terminalviewtool [--light] [--size WxH] [--type TEXT] [--shot FILE --after MS] program [arguments]
//
// --type sends the text as if typed, a second after the start ("\r" and
// "\e" are read as Return and Escape); --shot saves a picture and ends.

#include "widgets/toterminalview.h"

#include <QtCore/QSocketNotifier>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>

#include <pty.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QStringList arguments = app.arguments().mid(1);
    QSize size(900, 600);
    QString shot, type;
    int after = 2000;
    bool light = false;
    while (!arguments.isEmpty() && arguments.first().startsWith("--"))
    {
        const QString option = arguments.takeFirst();
        if (option == "--light")
            light = true;
        else if (option == "--size" && !arguments.isEmpty())
        {
            const QStringList parts = arguments.takeFirst().split('x');
            size = QSize(parts.value(0).toInt(), parts.value(1).toInt());
        }
        else if (option == "--shot" && !arguments.isEmpty())
            shot = arguments.takeFirst();
        else if (option == "--after" && !arguments.isEmpty())
            after = arguments.takeFirst().toInt();
        else if (option == "--type" && !arguments.isEmpty())
            type = arguments.takeFirst().replace("\\r", "\r").replace("\\e", "\x1b");
    }
    if (arguments.isEmpty())
        arguments << qEnvironmentVariable("SHELL", "/bin/sh");

    toTerminalView view;
    view.setDark(!light);
    view.resize(size);
    view.show();
    app.processEvents();

    winsize cells {};
    cells.ws_col = static_cast<unsigned short>(view.columns());
    cells.ws_row = static_cast<unsigned short>(view.rows());
    int master = -1;
    const pid_t child = forkpty(&master, nullptr, nullptr, &cells);
    if (child < 0)
        return 2;
    if (child == 0)
    {
        setenv("TERM", "xterm-256color", 1);
        setenv("COLORTERM", "truecolor", 1);
        QList<QByteArray> held;
        QList<char *> list;
        for (const QString &argument : std::as_const(arguments))
        {
            held << argument.toLocal8Bit();
            list << held.last().data();
        }
        list << nullptr;
        execvp(list.first(), list.data());
        _exit(127);
    }

    QSocketNotifier notifier(master, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &view, [&]()
    {
        char buffer[65536];
        const ssize_t got = read(master, buffer, sizeof buffer);
        if (got > 0)
            view.feed(QByteArray(buffer, got));
        else
        {
            notifier.setEnabled(false);
            if (shot.isEmpty())
                app.quit();
        }
    });
    QObject::connect(&view, &toTerminalView::typed, &view, [&](const QByteArray &bytes)
    {
        (void)!write(master, bytes.constData(), size_t(bytes.size()));
    });
    QObject::connect(&view, &toTerminalView::sized, &view, [&](int columns, int rows)
    {
        winsize now {};
        now.ws_col = static_cast<unsigned short>(columns);
        now.ws_row = static_cast<unsigned short>(rows);
        ioctl(master, TIOCSWINSZ, &now);
    });
    if (!type.isEmpty())
        QTimer::singleShot(1000, &view, [&]()
        {
            (void)!write(master, type.toUtf8().constData(), size_t(type.toUtf8().size()));
        });
    if (!shot.isEmpty())
        QTimer::singleShot(after, &view, [&]()
        {
            view.grab().save(shot);
            for (const QByteArray &what : view.screen().unknown().keys())
                printf("not read: %s (%d)\n", what.constData(), view.screen().unknown().value(what));
            app.quit();
        });
    const int result = app.exec();
    kill(child, SIGHUP);
    close(master);
    waitpid(child, nullptr, 0);
    return result;
}
