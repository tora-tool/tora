// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QStringEncoder>

/** The bytes of a text file TOra writes and reads: a script, an export.
 *
 * The encoding is the one of the settings ("Default" or nothing: the
 * system's). A text that encoding cannot hold - Chinese in a file of a
 * Western code page, the usual case on Windows - is written as UTF-8 with a
 * byte order mark instead: written in the encoding, every such character
 * became a question mark and was lost. Reading knows such a file by its
 * mark, and takes a file without one for UTF-8 where its bytes are UTF-8
 * and say more than ASCII. */
namespace toTextFile
{
    /** @param encoding the name of the settings; empty or "Default" is the system's
     *  @param asUtf8 set when the encoding could not hold the text */
    QByteArray encode(const QString &text, const QString &encoding, bool *asUtf8 = nullptr);

    QString decode(const QByteArray &bytes, const QString &encoding);

    /** The encoder encode() uses for the encoding of the settings, for a
     *  text written in pieces (one encoder for the whole text). */
    QStringEncoder encoder(const QString &encoding);

    /** The UTF-8 byte order mark encode() writes. */
    QByteArray byteOrderMark();
}
