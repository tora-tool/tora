// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toexportsink.h"
#include "core/totextfile.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QStringConverter>

#include <limits>

toExportSink::~toExportSink() = default;

toExportText::toExportText(qint64 limit)
    : Limit(limit)
{
}

bool toExportText::add(const QString &text)
{
    if (!going())
        return false;
    if (Limit >= 0)
    {
        // in bytes of UTF-16, without passing the range of a qint64
        const qint64 now = qint64(Text.size());
        const qint64 more = qint64(text.size());
        const qint64 room = Limit / 2 - now;
        if (room < 0 || more > room)
        {
            Over = true;
            return false;
        }
    }
    Text += text;
    return true;
}

QString toExportText::take()
{
    QString taken;
    taken.swap(Text);
    return taken;
}

toExportFile::LineEnds toExportFile::lineEnds(const QString &preference)
{
    if (preference == QLatin1String("Linux"))
        return LineEnds::Unix;
    if (preference == QLatin1String("Windows"))
        return LineEnds::Windows;
    if (preference == QLatin1String("Mac"))
        return LineEnds::Mac;
    return LineEnds::AsWritten;
}

toExportFile::toExportFile(const QString &file, const QString &encoding, LineEnds ends, bool asUtf8, int piece)
    : FileName(file)
    , Encoding(encoding)
    , Ends(ends)
    , AsUtf8(asUtf8)
    , Piece(piece < 2 ? 2 : piece)
{
}

toExportFile::~toExportFile()
{
    // dropped without commit(): the staged file goes, the file stays
    if (File && !Done)
        File->cancelWriting();
}

bool toExportFile::open()
{
    File = std::make_unique<QSaveFile>(FileName);
    // never written in place: a failure or Cancel must leave the old file
    File->setDirectWriteFallback(false);
    if (!File->open(QIODevice::WriteOnly))
        return fail(QCoreApplication::translate("toExportFile", "%1 could not be opened for writing: %2").arg(FileName, File->errorString()));
    return true;
}

bool toExportFile::fail(const QString &why)
{
    if (Problem.isEmpty())
        Problem = why;
    Failed = true;
    if (File && !Done)
        File->cancelWriting();
    return false;
}

bool toExportFile::put(const QByteArray &bytes)
{
    if (bytes.isEmpty())
        return true;
    if (failAtByte >= 0 && Bytes + bytes.size() > failAtByte)
    {
        File->write(bytes.left(int(qMax<qint64>(0, failAtByte - Bytes))));
        return fail(QCoreApplication::translate("toExportFile", "%1 could not be written: No space left on device").arg(FileName));
    }
    if (File->write(bytes) != bytes.size())
        return fail(QCoreApplication::translate("toExportFile", "%1 could not be written: %2").arg(FileName, File->errorString()));
    Bytes += bytes.size();
    return true;
}

bool toExportFile::add(const QString &text)
{
    if (Failed || Done || !File)
        return false;
    if (!going())
        return false;
    // a long value goes in pieces too: the bytes of a piece are bounded
    for (qsizetype at = 0; at < text.size(); at += Piece)
    {
        qsizetype length = qMin<qsizetype>(Piece, text.size() - at);
        if (!take(QStringView(text).mid(at, length), false))
            return false;
    }
    return true;
}

bool toExportFile::take(QStringView piece, bool last)
{
    QString text;
    if (Ends == LineEnds::AsWritten)
        text = piece.toString();
    else
    {
        if (HeldCr)
            text += QLatin1Char('\r');
        HeldCr = false;
        text += piece;
        // a \r at the end may be the first half of a \r\n in the next piece
        if (!last && text.endsWith(QLatin1Char('\r')))
        {
            text.chop(1);
            HeldCr = true;
        }
        text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        if (Ends == LineEnds::Windows)
            text.replace(QLatin1Char('\n'), QLatin1String("\r\n"));
        else if (Ends == LineEnds::Mac)
            text.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    }
    if (text.isEmpty())
        return true;

    if (!Begun)
    {
        Begun = true;
        // a text beginning with the mark is UTF-8 with the mark, whatever the
        // encoding (a CSV for Excel); begun again as UTF-8, the mark once
        const bool marked = text.startsWith(QChar(0xFEFF));
        if (marked || AsUtf8)
        {
            Encoder = QStringEncoder(QStringConverter::Utf8);
            if (marked)
                text.remove(0, 1);
            if (!put(toTextFile::byteOrderMark()))
                return false;
        }
        else
            Encoder = toTextFile::encoder(Encoding);
    }
    const QByteArray bytes = Encoder(text);
    if (Encoder.hasError())
    {
        EncodingFailed = true;
        return fail(QCoreApplication::translate("toExportFile", "The file encoding cannot hold every character of the text"));
    }
    return put(bytes);
}

bool toExportFile::commit()
{
    if (Failed || Done || !File)
        return false;
    if (HeldCr && !take(QStringView(), true))
        return false;
    if (!File->commit())
        return fail(QCoreApplication::translate("toExportFile", "%1 could not be written: %2").arg(FileName, File->errorString()));
    Done = true;
    return true;
}

void toExportFile::cancel()
{
    if (File && !Done)
        File->cancelWriting();
    Done = true;
    Failed = true;
}
