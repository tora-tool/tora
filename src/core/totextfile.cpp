// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/totextfile.h"

#include <QtCore/QStringConverter>
#include <QtCore/QStringDecoder>
#include <QtCore/QStringEncoder>

namespace
{
    const char Mark[] = "\xef\xbb\xbf";

    template <class Converter>
    Converter converter(const QString &encoding)
    {
        if (!encoding.isEmpty() && encoding.compare(QLatin1String("Default"), Qt::CaseInsensitive) != 0)
        {
            Converter named(encoding.toLatin1().constData());
            if (named.isValid())
                return named;
        }
        return Converter(QStringConverter::System);
    }

    bool beyondAscii(const QByteArray &bytes)
    {
        for (const char each : bytes)
            if (static_cast<unsigned char>(each) > 0x7f)
                return true;
        return false;
    }
}

QByteArray toTextFile::encode(const QString &text, const QString &encoding, bool *asUtf8)
{
    if (asUtf8)
        *asUtf8 = false;
    // text that starts with a byte order mark asks for UTF-8 with the mark
    // (a CSV export for Excel), whatever the file encoding is
    if (text.startsWith(QChar(0xFEFF)))
        return QByteArray(Mark) + QStringView(text).mid(1).toUtf8();
    QStringEncoder encoder = converter<QStringEncoder>(encoding);
    const QByteArray bytes = encoder(text);
    if (!encoder.hasError())
        return bytes;
    // the encoding cannot hold the text: nothing of it is lost in UTF-8
    if (asUtf8)
        *asUtf8 = true;
    return QByteArray(Mark) + text.toUtf8();
}

QString toTextFile::decode(const QByteArray &bytes, const QString &encoding)
{
    if (bytes.startsWith(Mark))
        return QString::fromUtf8(bytes.mid(3));
    if (beyondAscii(bytes))
    {
        QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::Stateless);
        const QString text = utf8(bytes);
        if (!utf8.hasError())
            return text;
    }
    QStringDecoder decoder = converter<QStringDecoder>(encoding);
    return decoder(bytes);
}

QStringEncoder toTextFile::encoder(const QString &encoding)
{
    return converter<QStringEncoder>(encoding);
}

QByteArray toTextFile::byteOrderMark()
{
    return QByteArray(Mark);
}
