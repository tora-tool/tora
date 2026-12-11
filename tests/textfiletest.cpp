// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The bytes of a text file TOra writes: nothing of a text is lost to an
// encoding that cannot hold it, and what was written is read back as it was.

#include "core/totextfile.h"

#include <cstdio>

static int failures = 0;

static void check(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        ++failures;
}

int main()
{
    const QString western = QString::fromUtf8("select 'caf\xc3\xa9' from dual");
    const QString chinese = QString::fromUtf8("select '\xe4\xb8\xad\xe6\x96\x87' from dual");

    bool asUtf8 = true;
    const QByteArray latin = toTextFile::encode(western, "ISO-8859-1", &asUtf8);
    check(!asUtf8 && latin == QByteArray("select 'caf\xe9' from dual"), "a text the encoding holds is written in it");
    check(toTextFile::decode(latin, "ISO-8859-1") == western, "and read back in it");

    const QByteArray wide = toTextFile::encode(chinese, "ISO-8859-1", &asUtf8);
    check(asUtf8 && wide.startsWith("\xef\xbb\xbf") && !wide.contains('?'), "a text the encoding cannot hold is written as UTF-8 with a mark, no question marks");
    check(toTextFile::decode(wide, "ISO-8859-1") == chinese, "and read back whole, whatever the encoding of the settings");

    check(toTextFile::decode(chinese.toUtf8(), "ISO-8859-1") == chinese, "UTF-8 without a mark is read as UTF-8");
    check(toTextFile::decode("plain", "ISO-8859-1") == "plain", "ASCII is ASCII");
    check(toTextFile::decode(QByteArray("caf\xe9 au lait"), "ISO-8859-1") == QString::fromUtf8("caf\xc3\xa9 au lait"), "bytes that are no UTF-8 are read in the encoding");

    const QByteArray utf8 = toTextFile::encode(chinese, "UTF-8", &asUtf8);
    check(!asUtf8 && utf8 == chinese.toUtf8(), "UTF-8 of the settings gets no mark");

    // a text that starts with a byte order mark (a CSV export for Excel)
    const QString marked = QChar(0xFEFF) + western;
    const QByteArray excel = toTextFile::encode(marked, "ISO-8859-1", &asUtf8);
    check(!asUtf8 && excel == QByteArray("\xef\xbb\xbf") + western.toUtf8(), "a text with a mark is written as UTF-8 with one mark, whatever the encoding");
    check(toTextFile::encode(marked, "UTF-8") == excel, "and the same with UTF-8 in the settings");
    check(toTextFile::decode(excel, "ISO-8859-1") == western, "read back without the mark");

    std::printf("%d failed\n", failures);
    return failures ? 1 : 0;
}
