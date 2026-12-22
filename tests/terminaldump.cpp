// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Runs a program under a pseudo console of Windows without a window and
// prints what is on its screen at the end: the terminal of the Assistant
// panel without the panel. For the cases of docs/WINDOWS-TERMINAL.md, and
// for making the recordings in tests/terminal. Not installed.
//
//   terminaldump [options] program [arguments]
//     --columns N, --rows N    the size of the screen (80, 24)
//     --type TEXT@MS           send TEXT after MS milliseconds (\r, \e, \x03 are read)
//     --resize CxR@MS          another size after MS milliseconds
//     --drop MS                destroy the terminal after MS, as closing its tab does
//     --abandon MS             end this process at once after MS, cleaning nothing up
//     --limit MS               give up after MS (60000)
//     --record FILE            write what the program sent, for terminalscreentest
//
// Prints "pid N" of the program first, so that what is left running can be
// looked for afterwards.

#include "widgets/toterminalconpty.h"
#include "widgets/toterminalscreen.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QElapsedTimer>
#include <QtCore/QFile>
#include <QtCore/QSize>
#include <QtCore/QTimer>

#include <cstdio>
#include <cstdlib>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QStringList arguments = app.arguments().mid(1);
    int columns = 80, rows = 24, drop = -1, abandon = -1, limit = 60000;
    QList<QPair<int, QByteArray>> typed;
    QList<QPair<int, QSize>> sizes;
    QFile record;
    const auto timed = [](const QString &text, QString &what)
    {
        const int at = text.lastIndexOf('@');
        what = at < 0 ? text : text.left(at);
        return at < 0 ? 1000 : text.mid(at + 1).toInt();
    };
    while (!arguments.isEmpty() && arguments.first().startsWith("--"))
    {
        const QString option = arguments.takeFirst();
        const QString value = arguments.isEmpty() ? QString() : arguments.takeFirst();
        QString what;
        if (option == "--columns")
            columns = value.toInt();
        else if (option == "--rows")
            rows = value.toInt();
        else if (option == "--drop")
            drop = value.toInt();
        else if (option == "--abandon")
            abandon = value.toInt();
        else if (option == "--limit")
            limit = value.toInt();
        else if (option == "--record")
            record.setFileName(value);
        else if (option == "--type")
        {
            const int after = timed(value, what);
            typed.append({ after, what.replace("\\r", "\r").replace("\\e", "\x1b").replace("\\x03", "\x03").toUtf8() });
        }
        else if (option == "--resize")
        {
            const int after = timed(value, what);
            sizes.append({ after, QSize(what.section('x', 0, 0).toInt(), what.section('x', 1, 1).toInt()) });
        }
        else
        {
            fprintf(stderr, "unknown option %s\n", qPrintable(option));
            return 2;
        }
    }
    if (arguments.isEmpty())
    {
        fprintf(stderr, "no program given\n");
        return 2;
    }
    if (!toTerminalConPty::available())
    {
        printf("no pseudo console on this system\n");
        return 3;
    }
    if (!record.fileName().isEmpty() && !record.open(QIODevice::WriteOnly))
    {
        fprintf(stderr, "cannot write %s\n", qPrintable(record.fileName()));
        return 2;
    }

    toTerminalScreen screen(columns, rows);
    toTerminalConPty *program = new toTerminalConPty;
    QElapsedTimer clock;
    clock.start();
    qint64 bytes = 0;
    const auto report = [&](const char *how)
    {
        printf("%s after %lld ms, %lld bytes\n", how, clock.elapsed(), bytes);
        const QStringList lines = screen.screenText();
        for (const QString &line : lines)
            printf("|%s\n", line.toUtf8().constData());
        printf("cursor %d,%d history %d alternate %d title \"%s\"\n", screen.cursorRow(), screen.cursorColumn(), screen.history(),
               screen.alternate() ? 1 : 0, screen.title().toUtf8().constData());
        const QList<QByteArray> unknown = screen.unknown().keys();
        for (const QByteArray &what : unknown)
            printf("not read: %s (%d)\n", what.constData(), screen.unknown().value(what));
        fflush(stdout);
    };
    if (record.isOpen())
        record.write("S " + QByteArray::number(columns) + " " + QByteArray::number(rows) + "\n");

    QObject::connect(program, &toTerminalConPty::readyRead, &app, [&]()
    {
        for (;;)
        {
            const QByteArray got = program->take(64 * 1024);
            if (got.isEmpty())
                break;
            bytes += got.size();
            if (record.isOpen())
                record.write("D " + QByteArray::number(got.size()) + "\n" + got + "\n");
            screen.feed(got);
            const QByteArray answers = screen.takeAnswers();
            if (!answers.isEmpty())
                program->write(answers);
        }
        if (program->ended())
        {
            report("ended");
            delete program;
            program = nullptr;
            // the ending runs on a thread of its own: give it its time
            QTimer::singleShot(1500, &app, &QCoreApplication::quit);
        }
    });

    QString problem;
    if (!program->start(arguments.first(), arguments.mid(1), QStringList(), QString(), columns, rows, &problem))
    {
        printf("not started: %s\n", problem.toUtf8().constData());
        delete program;
        return 4;
    }
    printf("pid %lld\n", program->processId());
    fflush(stdout);

    for (const auto &entry : std::as_const(typed))
        QTimer::singleShot(entry.first, &app, [&program, text = entry.second]()
        {
            if (program)
                program->write(text);
        });
    for (const auto &entry : std::as_const(sizes))
        QTimer::singleShot(entry.first, &app, [&, size = entry.second]()
        {
            if (!program)
                return;
            screen.resize(size.width(), size.height());
            program->resize(size.width(), size.height());
            if (record.isOpen())
                record.write("S " + QByteArray::number(size.width()) + " " + QByteArray::number(size.height()) + "\n");
        });
    if (drop >= 0)
        QTimer::singleShot(drop, &app, [&]()
        {
            if (!program)
                return;
            report("dropped");
            QElapsedTimer took;
            took.start();
            delete program;
            program = nullptr;
            printf("destroying took %lld ms\n", took.elapsed());
            fflush(stdout);
            QTimer::singleShot(4000, &app, &QCoreApplication::quit);
        });
    if (abandon >= 0)
        QTimer::singleShot(abandon, &app, [&]()
        {
            report("abandoned");
            _exit(0);
        });
    QTimer::singleShot(limit, &app, [&]()
    {
        report("gave up");
        app.exit(5);
    });
    return app.exec();
}
