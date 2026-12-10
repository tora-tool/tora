// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks the reader of zip files under the import of workbooks: that it
// reads what a zip may hold, and refuses what a file may lie about.
#include "core/tozipreader.h"

#include "zipmaker.h"

#include <QtCore/QBuffer>
#include <QtCore/QCoreApplication>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}

// A part read whole; problem gets why not
QByteArray whole(const toZipReader &zip, const QString &name, QString *problem, quint64 limit = 1 << 30)
{
    problem->clear();
    const toZipReader::Entry *entry = zip.find(name);
    if (!entry)
    {
        *problem = "not found";
        return QByteArray();
    }
    std::unique_ptr<toZipPart> part = zip.part(*entry, limit, problem);
    if (!part)
        return QByteArray();
    QByteArray bytes;
    char piece[777];  // an odd size, so reads end in the middle of things
    for (;;)
    {
        const qint64 got = part->read(piece, sizeof piece);
        if (got <= 0)
            break;
        bytes.append(piece, got);
    }
    if (part->failed())
        *problem = part->errorString();
    return bytes;
}

struct Opened
{
    QByteArray bytes;
    QBuffer buffer;
    toZipReader zip;
    bool ok = false;
    explicit Opened(const QByteArray &file)
        : bytes(file)
    {
        buffer.setData(bytes);
        buffer.open(QIODevice::ReadOnly);
        ok = zip.open(&buffer);
    }
};
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QString problem;

    QByteArray text;
    for (int line = 0; line < 20000; ++line)
        text += "line " + QByteArray::number(line) + " of the part\n";

    // Stored and deflated parts, names, an empty part, a comment at the end
    {
        ZipMaker maker;
        ZipMaker::Options stored;
        stored.deflate = false;
        maker.add("plain.txt", "as it is", stored);
        maker.add("xl/Sheet.xml", text);
        maker.add("empty", QByteArray());
        maker.add("empty-stored", QByteArray(), stored);
        Opened file(maker.finish(false, "a comment with PK\x05\x06 in it"));
        check(file.ok && file.zip.entries().size() == 4, "a zip with a comment opens, its four parts listed");
        check(whole(file.zip, "plain.txt", &problem) == "as it is" && problem.isEmpty(), "a stored part is read");
        check(whole(file.zip, "xl/Sheet.xml", &problem) == text && problem.isEmpty(), "a deflated part is read, in pieces");
        check(whole(file.zip, "/xl/sheet.XML", &problem) == text, "a part is found with a leading slash and in another case");
        check(whole(file.zip, "empty", &problem).isEmpty() && problem.isEmpty(), "an empty deflated part is read");
        check(whole(file.zip, "empty-stored", &problem).isEmpty() && problem.isEmpty(), "an empty stored part is read");
        check(file.zip.find("missing") == nullptr, "a part that is not there is not found");

        // Two parts side by side on the one device
        std::unique_ptr<toZipPart> first = file.zip.part(*file.zip.find("xl/Sheet.xml"), 1 << 30, &problem);
        std::unique_ptr<toZipPart> second = file.zip.part(*file.zip.find("xl/Sheet.xml"), 1 << 30, &problem);
        QByteArray one, two;
        while (first && second && one.size() < text.size())
        {
            one += first->read(1000);
            two += second->read(333);
            if (first->failed() || second->failed())
                break;
        }
        check(one == text && text.startsWith(two) && !two.isEmpty(), "two parts are read side by side");

        check(file.zip.part(*file.zip.find("xl/Sheet.xml"), 1000, &problem) == nullptr && problem.contains("limit"), "a part over the caller's limit is refused");
    }

    // Zip64: figures in the extra field, counts in the Zip64 end record
    {
        ZipMaker maker;
        ZipMaker::Options big;
        big.zip64 = true;
        maker.add("first", "one");
        maker.add("second", text, big);
        Opened file(maker.finish(true));
        check(file.ok && file.zip.entries().size() == 2, "a Zip64 file opens");
        check(whole(file.zip, "second", &problem) == text && whole(file.zip, "first", &problem) == "one", "its parts are read");
    }

    // What is not a zip, and why
    {
        Opened nothing(QByteArray("just some text, long enough to hold an end record"));
        check(!nothing.ok && !nothing.zip.error().isEmpty(), "text is not a zip file");
        Opened tiny(QByteArray("PK"));
        check(!tiny.ok, "two bytes are not a zip file");
        Opened old(QByteArray::fromHex("d0cf11e0a1b11ae1") + QByteArray(600, '\0'));
        check(!old.ok && old.zip.error().contains("password"), "an .xls or a protected workbook is named as such");
    }

    // Damage
    {
        ZipMaker maker;
        maker.add("part", text);
        const QByteArray sound = maker.finish();
        Opened cut(sound.left(sound.size() - 30));
        check(!cut.ok, "a zip without its end is refused");

        // The directory in place, the data overwritten
        QByteArray spoiled = sound;
        for (int at = 200; at < 260; ++at)
            spoiled[at] = char(spoiled.at(at) ^ 0x5a);
        Opened damaged(spoiled);
        check(damaged.ok, "a zip with damaged data still opens");
        whole(damaged.zip, "part", &problem);
        check(!problem.isEmpty(), "and reading the damaged part fails with a reason");

        // The directory pointing outside the file
        QByteArray outside = sound;
        const qsizetype central = outside.lastIndexOf(QByteArray("PK\x01\x02", 4));
        qToLittleEndian<quint32>(0x7fffffff, outside.data() + central + 42);
        Opened lost(outside);
        check(!lost.ok && lost.zip.error().contains("part"), "a part placed outside the file is refused on opening");

        QByteArray counted = sound;
        const qsizetype end = counted.lastIndexOf(QByteArray("PK\x05\x06", 4));
        qToLittleEndian<quint16>(9, counted.data() + end + 8);
        qToLittleEndian<quint16>(9, counted.data() + end + 10);
        Opened miscounted(counted);
        check(!miscounted.ok, "a directory with fewer entries than counted is refused");
    }

    // Lies about size and sum
    {
        ZipMaker maker;
        ZipMaker::Options small;
        small.claimedSize = 100;
        maker.add("more", text, small);
        ZipMaker::Options large;
        large.claimedSize = text.size() + 5;
        maker.add("less", text, large);
        ZipMaker::Options sum;
        sum.claimedCrc = 12345;
        maker.add("sum", text, sum);
        ZipMaker::Options storedLie;
        storedLie.deflate = false;
        storedLie.claimedSize = 3;
        maker.add("stored", "longer than three", storedLie);
        Opened file(maker.finish());
        check(file.ok, "a zip whose directory lies opens");
        const QByteArray got = whole(file.zip, "more", &problem);
        check(problem.contains("more than") && got.size() <= 100, "a part that inflates past its stated size is stopped there");
        whole(file.zip, "less", &problem);
        check(problem.contains("damaged"), "a part shorter than stated is damaged");
        whole(file.zip, "sum", &problem);
        check(problem.contains("checksum"), "a part with another checksum is damaged");
        whole(file.zip, "stored", &problem);
        check(!problem.isEmpty(), "a stored part with two sizes is refused");
    }

    // A zip bomb: 64 MiB of zeros in some 64 KiB
    {
        ZipMaker maker;
        maker.add("bomb", QByteArray(64 * 1024 * 1024, '\0'));
        // The same, claiming to be small: caught while inflating
        ZipMaker::Options modest;
        modest.claimedSize = 1024 * 1024;
        maker.add("quiet", QByteArray(64 * 1024 * 1024, '\0'), modest);
        Opened file(maker.finish());
        check(file.ok && file.zip.part(*file.zip.find("bomb"), quint64(1) << 40, &problem) == nullptr && problem.contains("times"), "a part packed over 300 times is refused before a byte is inflated");
        const QByteArray got = whole(file.zip, "quiet", &problem, quint64(1) << 40);
        check(problem.contains("more than") && got.size() <= 1024 * 1024, "one that hides its size gives no more than it claimed");
    }

    // What is not read
    {
        ZipMaker maker;
        ZipMaker::Options secret;
        secret.flags = 1;
        maker.add("secret", "x", secret);
        ZipMaker::Options other;
        other.method = 12;
        maker.add("bzip2", "x", other);
        Opened file(maker.finish());
        check(file.ok && file.zip.part(*file.zip.find("secret"), 1000, &problem) == nullptr && problem.contains("encrypted"), "an encrypted part is refused");
        check(file.zip.part(*file.zip.find("bzip2"), 1000, &problem) == nullptr && problem.contains("method"), "a part packed another way is refused");
    }

    if (failures == 0)
        std::cout << "ok\n";
    return failures == 0 ? 0 : 1;
}
