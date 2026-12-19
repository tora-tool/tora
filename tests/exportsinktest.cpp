// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// An export written in pieces gives the bytes the whole text gives in one
// (line ends of the preference, encoding, UTF-8 with a mark when the
// encoding cannot hold the text); a failure or Cancel leaves the old file;
// the text for the clipboard stops at its limit.

#include "core/toexportsink.h"
#include "core/totextfile.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QTemporaryDir>

#include <cstdio>
#include <random>

static int failures = 0;

static void check(bool ok, const QString &what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", qPrintable(what));
    if (!ok)
        ++failures;
}

// what toWriteFile makes of the whole text
static QByteArray oneShot(const QString &data, const QString &encoding, toExportFile::LineEnds ends, bool *asUtf8)
{
    QString text = data;
    if (ends != toExportFile::LineEnds::AsWritten)
    {
        text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        if (ends == toExportFile::LineEnds::Windows)
            text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
        else if (ends == toExportFile::LineEnds::Mac)
            text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    }
    return toTextFile::encode(text, encoding, asUtf8);
}

static QByteArray readAll(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray("<missing>");
    return f.readAll();
}

// written as an export is: in the given pieces, begun again as UTF-8 when
// the encoding cannot hold the text
static bool streamed(const QString &file, const QStringList &pieces, const QString &encoding, toExportFile::LineEnds ends, int piece,
                     bool *asUtf8)
{
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        toExportFile sink(file, encoding, ends, attempt == 1, piece);
        if (!sink.open())
            return false;
        bool all = true;
        for (const QString &each : pieces)
            if (!sink.add(each))
            {
                all = false;
                break;
            }
        if (all)
        {
            *asUtf8 = sink.asUtf8();
            return sink.commit();
        }
        if (!sink.encodingFailed())
            return false;
    }
    return false;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QString file = dir.filePath("export.txt");

    const QString chinese = QString::fromUtf8("\xe4\xb8\xad\xe6\x96\x87");
    const QString pair = QString::fromUtf8("\xf0\x9f\x98\x80");   // a pair of surrogates
    QString body;
    for (int i = 0; i < 400; ++i)
        body += QString::fromLatin1("row %1;caf").arg(i) + QChar(0xe9) + (i % 3 == 0 ? QStringLiteral("\r\n") : i % 3 == 1 ? QStringLiteral("\n") : QStringLiteral("\r"));
    const QStringList texts = {
        body,
        body + pair + body,                     // a pair somewhere in the middle
        body + chinese,                         // a character Latin-1 cannot hold, late
        QChar(0xFEFF) + body + chinese,         // a CSV for Excel
        body + QStringLiteral("end\r"),         // a lone \r at the very end
        QStringLiteral("\r\n"),
        QString(),
    };
    const QStringList encodings = { "UTF-8", "ISO-8859-1", "Default" };
    const QList<toExportFile::LineEnds> endsList = { toExportFile::LineEnds::AsWritten, toExportFile::LineEnds::Unix,
                                                     toExportFile::LineEnds::Windows, toExportFile::LineEnds::Mac };
    std::mt19937 random(7);
    int compared = 0, wrong = 0;
    QString firstWrong;
    for (int t = 0; t < texts.size(); ++t)
        for (const QString &encoding : encodings)
            for (toExportFile::LineEnds ends : endsList)
                for (int piece : { 2, 3, 7, 64, 1 << 20 })
                {
                    // pieces as a formatter gives them: of every size, cut
                    // anywhere (inside \r\n and between surrogates too)
                    QStringList pieces;
                    const QString &text = texts.at(t);
                    for (qsizetype at = 0; at < text.size();)
                    {
                        const qsizetype length = qMin<qsizetype>(text.size() - at, 1 + random() % 9);
                        pieces << text.mid(at, length);
                        at += length;
                    }
                    bool expectedUtf8 = false, gotUtf8 = false;
                    const QByteArray expected = oneShot(text, encoding, ends, &expectedUtf8);
                    QFile::remove(file);
                    const bool written = streamed(file, pieces, encoding, ends, piece, &gotUtf8);
                    ++compared;
                    if (!written || readAll(file) != expected || gotUtf8 != expectedUtf8)
                        if (!wrong++)
                            firstWrong = QString::fromLatin1("text %1, %2, ends %3, piece %4").arg(t).arg(encoding).arg(int(ends)).arg(piece);
                }
    check(wrong == 0, QString::fromLatin1("written in pieces = written whole, %1 cases%2").arg(compared)
          .arg(wrong ? QString::fromLatin1(" (%1 differ, first: %2)").arg(wrong).arg(firstWrong) : QString()));

    // one mark, never two: a CSV for Excel begun again as UTF-8
    {
        QFile::remove(file);
        bool asUtf8 = false;
        streamed(file, { QString(QChar(0xFEFF)), QStringLiteral("a\n"), chinese }, "ISO-8859-1", toExportFile::LineEnds::Unix, 4, &asUtf8);
        const QByteArray bytes = readAll(file);
        check(bytes.startsWith("\xef\xbb\xbf") && bytes.indexOf("\xef\xbb\xbf", 1) < 0, "a CSV for Excel has one byte order mark");
    }

    // a failure or Cancel leaves the old file as it was
    const QByteArray sentinel("the file as it was\n");
    const auto sentinelFile = [&]()
    {
        QFile f(file);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(sentinel);
    };
    {
        sentinelFile();
        toExportFile sink(file, "UTF-8", toExportFile::LineEnds::Unix, false, 16);
        sink.open();
        sink.add(body);
        sink.cancel();
        check(readAll(file) == sentinel && !sink.commit(), "Cancel: the old file stays, and nothing commits after it");
    }
    {
        sentinelFile();
        {
            toExportFile sink(file, "UTF-8", toExportFile::LineEnds::Unix, false, 16);
            sink.open();
            sink.add(body);
        }
        check(readAll(file) == sentinel, "a sink dropped without commit: the old file stays");
    }
    {
        sentinelFile();
        toExportFile sink(file, "ISO-8859-1", toExportFile::LineEnds::Unix, false, 16);
        sink.open();
        const bool taken = sink.add(body + chinese);
        check(!taken && sink.encodingFailed() && readAll(file) == sentinel, "the encoding cannot hold the text: refused, the old file stays");
        toExportFile again(file, "ISO-8859-1", toExportFile::LineEnds::Unix, true, 16);
        again.open();
        again.add(body);
        again.cancel();
        check(readAll(file) == sentinel, "the attempt as UTF-8 canceled: the old file stays");
    }
    {
        sentinelFile();
        int asked = 0;
        toExportFile sink(file, "UTF-8", toExportFile::LineEnds::Unix, false, 16);
        sink.goOn = [&asked]() { return ++asked < 3; };
        sink.open();
        bool all = true;
        for (int i = 0; i < 5 && all; ++i)
            all = sink.add(QStringLiteral("row\n"));
        check(!all && asked == 3, "the writer is asked before each piece, and a no stops it");
        check(readAll(file) == sentinel, "stopped: the old file stays");
    }
    {
        // a folder where the file cannot be made: said, nothing written
        toExportFile sink(dir.filePath("no/such/folder/x.txt"), "UTF-8", toExportFile::LineEnds::Unix);
        check(!sink.open() && !sink.problem().isEmpty(), "a file that cannot be opened is said");
    }

    // the text for the clipboard: a limit in bytes of UTF-16, exact
    {
        toExportText text(10);
        check(text.add(QStringLiteral("abc")) && text.add(QStringLiteral("de")) && !text.over(), "up to the limit: taken (10 bytes)");
        check(!text.add(QStringLiteral("f")) && text.over() && text.text() == QStringLiteral("abcde"), "one character over: refused, the text as it was");
        toExportText odd(9);
        check(odd.add(QStringLiteral("abcd")) && !odd.add(QStringLiteral("e")), "an odd limit holds what fits whole");
        toExportText none;
        check(none.add(body) && none.text() == body, "no limit: all of it");
        toExportText huge(std::numeric_limits<qint64>::max());
        check(huge.add(body), "the largest limit does not overflow");
    }

    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
