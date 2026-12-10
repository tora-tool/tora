// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QCoreApplication>
#include <QtCore/QIODevice>
#include <QtCore/QList>
#include <QtCore/QString>

#include <memory>

class QFile;
class toZipPart;

// Reads a zip file a part at a time, as a stream: what an Excel workbook
// is kept in. Nothing is unpacked to disk and no part is held whole.
//
// The file comes from outside, so nothing in it is believed: every offset
// and length is checked against the file, a part that inflates to more than
// its directory entry says is refused, and so is one over the caller's
// limit or packed tighter than MaxRatio (a "zip bomb").
//
// Read: stored and deflated parts, Zip64. Not read: encrypted parts, other
// methods, archives in several volumes.
class toZipReader
{
    Q_DECLARE_TR_FUNCTIONS(toZipReader)
public:
    struct Entry
    {
        QString name;
        quint64 packed = 0;  // bytes in the file
        quint64 size = 0;    // bytes inflated, as the directory says
        quint64 header = 0;  // where its local header is
        quint32 crc = 0;
        quint16 method = 0;  // 0 stored, 8 deflated
        bool encrypted = false;
    };

    // Inflated bytes to each packed one above which a part is refused, once
    // it is past RatioFrom bytes. Deflate itself cannot pass about 1,030;
    // sheets of a workbook stay well under 100.
    static constexpr quint64 MaxRatio = 300;
    static constexpr quint64 RatioFrom = 8 * 1024 * 1024;
    // More entries than this is no workbook
    static constexpr quint64 MaxEntries = 100000;

    toZipReader();
    ~toZipReader();
    toZipReader(const toZipReader &) = delete;
    toZipReader &operator=(const toZipReader &) = delete;

    // false: error() says why
    bool open(const QString &file);
    // A device with random access, which stays the caller's
    bool open(QIODevice *device);
    QString error() const { return m_error; }

    const QList<Entry> &entries() const { return m_entries; }
    // By its name in the file, a leading slash aside; the case of letters
    // only matters when two names differ in nothing else
    const Entry *find(const QString &name) const;

    // The part as a stream, open for reading; null, with the reason in
    // problem, when it cannot be read or would inflate to more than limit
    // bytes. Parts may be read side by side. The reader has to outlive them.
    std::unique_ptr<toZipPart> part(const Entry &entry, quint64 limit, QString *problem) const;

private:
    bool readDirectory();
    bool fail(const QString &why);

    std::unique_ptr<QFile> m_file;
    QIODevice *m_device = nullptr;
    QList<Entry> m_entries;
    QString m_error;
};

// One part of a zip file, inflated as it is read. A read that fails gives
// -1 and errorString() the reason: the file is cut short, damaged (its
// checksum is checked at the end) or larger than it said.
class toZipPart : public QIODevice
{
    Q_DECLARE_TR_FUNCTIONS(toZipPart)
public:
    ~toZipPart() override;
    bool isSequential() const override { return true; }
    // Whether a read failed; at the end of a part read whole, whether it was sound
    bool failed() const;

protected:
    qint64 readData(char *data, qint64 size) override;
    qint64 writeData(const char *, qint64) override { return -1; }

private:
    friend class toZipReader;
    struct State;
    toZipPart(QIODevice *device, const toZipReader::Entry &entry, quint64 start);
    qint64 fail(const QString &why);

    std::unique_ptr<State> m;
};
