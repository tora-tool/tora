// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toresultstore.h"

#include <QtCore/QDate>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QRandomGenerator>
#include <QtCore/QRegularExpression>
#include <QtCore/QStandardPaths>
#include <QtCore/QStorageInfo>
#include <QtCore/QTime>
#include <QtCore/QtEndian>

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>

#ifndef Q_OS_WIN
#include <unistd.h>
#endif

namespace
{
    // index entry: offset and length of the record, 64 bits each
    constexpr qint64 IndexEntry = 16;
    constexpr qint64 PageSize = 64 << 10;
    constexpr qint64 FlushAt = 1 << 20;
    constexpr qint64 Step = 8 << 20;
    // held per value in memory beyond its bytes
    constexpr qint64 ValueOverhead = 48;
    // number, column count, checksum
    constexpr qint64 RecordFrame = 8 + 4 + 4;

    enum Tag : quint8
    {
        TagNull = 0,
        TagString,
        TagInt,
        TagUInt,
        TagLongLong,
        TagULongLong,
        TagDouble,
        TagFloat,
        TagBool,
        TagBytes,
        TagDate,
        TagTime,
        TagDateTime,
    };

    const QString FolderPrefix = QStringLiteral("tora-");
    const QString LifeLock = QStringLiteral("lifetime.lock");
    const QString RootLock = QStringLiteral("root.lock");

    struct Process
    {
        QMutex lock;
        QString root;
        QString folder;
        std::unique_ptr<QLockFile> life;
        qint64 reserved = 0;
        qint64 total = -1;      // set from Preferences; -1 = each store's own
    };

    Process &process()
    {
        static Process p;
        return p;
    }

    QString rootLocked(Process &p)
    {
        if (p.root.isEmpty())
            p.root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/results");
        return p.root;
    }

    bool makeRoot(const QString &root)
    {
        QDir dir(root);
        if (!dir.exists() && !QDir().mkpath(root))
            return false;
        QFile::setPermissions(root, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QString tag = root + QStringLiteral("/CACHEDIR.TAG");
        if (!QFile::exists(tag))
        {
            QFile file(tag);
            if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly, QFileDevice::ReadOwner | QFileDevice::WriteOwner))
                file.write("Signature: 8a477f597d28d172789f06886806bc55\n"
                           "# Temporary result files of TOra, removed when the result closes.\n");
        }
        return true;
    }

    // this TOra's folder, made and locked under the root lock so that a
    // cleanup by another TOra cannot fall between the two
    QString folderLocked(Process &p, QString *problem)
    {
        if (!p.folder.isEmpty())
            return p.folder;
        const QString root = rootLocked(p);
        if (!makeRoot(root))
        {
            *problem = QStringLiteral("the folder %1 could not be made").arg(QDir::toNativeSeparators(root));
            return QString();
        }
        QLockFile rootLock(root + QLatin1Char('/') + RootLock);
        rootLock.setStaleLockTime(0);
        if (!rootLock.tryLock(10000))
        {
            *problem = QStringLiteral("the folder %1 is locked").arg(QDir::toNativeSeparators(root));
            return QString();
        }
        for (int attempt = 0; attempt < 8; ++attempt)
        {
            const QString name = FolderPrefix + QString::number(QRandomGenerator::system()->generate64(), 16).rightJustified(16, QLatin1Char('0'));
            if (!QDir(root).mkdir(name, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner))
                continue;
            const QString folder = root + QLatin1Char('/') + name;
            auto life = std::make_unique<QLockFile>(folder + QLatin1Char('/') + LifeLock);
            life->setStaleLockTime(0);
            if (!life->tryLock(0))
            {
                QDir(folder).removeRecursively();
                continue;
            }
            p.life = std::move(life);
            p.folder = folder;
            return folder;
        }
        *problem = QStringLiteral("no folder could be made in %1").arg(QDir::toNativeSeparators(root));
        return QString();
    }

    template <typename T> void put(QByteArray &to, T value)
    {
        char bytes[sizeof(T)];
        qToLittleEndian(value, bytes);
        to.append(bytes, sizeof(T));
    }

    template <typename T> T get(const char *from)
    {
        return qFromLittleEndian<T>(from);
    }

    void putValue(QByteArray &to, Tag tag, const QByteArray &bytes)
    {
        to.append(char(tag));
        put<quint32>(to, quint32(bytes.size()));
        to.append(bytes);
    }

    template <typename T> QByteArray bytesOf(T value)
    {
        QByteArray bytes;
        put<T>(bytes, value);
        return bytes;
    }

    QString kindName(const QVariant &value)
    {
        return QString::fromLatin1(value.metaType().name() ? value.metaType().name() : "unnamed");
    }

    QString where(const QString &path)
    {
        return QDir::toNativeSeparators(path);
    }
}

quint32 toResultStore::crc32c(const char *data, qint64 length, quint32 crc)
{
    static const auto table = []
    {
        std::array<quint32, 256> t {};
        for (quint32 i = 0; i < 256; ++i)
        {
            quint32 c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? (c >> 1) ^ 0x82F63B78u : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (qint64 i = 0; i < length; ++i)
        crc = table[(crc ^ quint8(data[i])) & 0xff] ^ (crc >> 8);
    return ~crc;
}

std::shared_ptr<toResultStore> toResultStore::make(int columns, const Limits &limits)
{
    return std::shared_ptr<toResultStore>(new toResultStore(columns, limits));
}

toResultStore::toResultStore(int columns, const Limits &limits)
    : Columns(columns)
    , Limit(limits)
{
}

toResultStore::~toResultStore()
{
    RecordsOut.close();
    IndexOut.close();
    if (!RecordsOut.fileName().isEmpty())
        QFile::remove(RecordsOut.fileName());
    if (!IndexOut.fileName().isEmpty())
        QFile::remove(IndexOut.fileName());
    if (Charged > 0)
    {
        Process &p = process();
        QMutexLocker lock(&p.lock);
        p.reserved -= Charged;
    }
}

bool toResultStore::encode(qint64 number, const QVector<QVariant> &row, QByteArray &record)
{
    record.clear();
    put<quint64>(record, quint64(number));
    put<quint32>(record, quint32(row.size()));
    for (const QVariant &value : row)
    {
        if (!value.isValid() || value.isNull())
        {
            putValue(record, TagNull, QByteArray());
            continue;
        }
        switch (value.metaType().id())
        {
            case QMetaType::QString:
                putValue(record, TagString, value.toString().toUtf8());
                break;
            case QMetaType::Int:
                putValue(record, TagInt, bytesOf<qint32>(value.toInt()));
                break;
            case QMetaType::UInt:
                putValue(record, TagUInt, bytesOf<quint32>(value.toUInt()));
                break;
            case QMetaType::LongLong:
                putValue(record, TagLongLong, bytesOf<qint64>(value.toLongLong()));
                break;
            case QMetaType::ULongLong:
                putValue(record, TagULongLong, bytesOf<quint64>(value.toULongLong()));
                break;
            case QMetaType::Double:
            {
                const double d = value.toDouble();
                quint64 bits;
                std::memcpy(&bits, &d, sizeof bits);
                putValue(record, TagDouble, bytesOf<quint64>(bits));
                break;
            }
            case QMetaType::Float:
            {
                const float f = value.toFloat();
                quint32 bits;
                std::memcpy(&bits, &f, sizeof bits);
                putValue(record, TagFloat, bytesOf<quint32>(bits));
                break;
            }
            case QMetaType::Bool:
                putValue(record, TagBool, QByteArray(1, value.toBool() ? 1 : 0));
                break;
            case QMetaType::QByteArray:
                putValue(record, TagBytes, value.toByteArray());
                break;
            case QMetaType::QDate:
                putValue(record, TagDate, bytesOf<qint64>(value.toDate().toJulianDay()));
                break;
            case QMetaType::QTime:
                putValue(record, TagTime, bytesOf<qint32>(value.toTime().msecsSinceStartOfDay()));
                break;
            case QMetaType::QDateTime:
                putValue(record, TagDateTime, value.toDateTime().toString(Qt::ISODateWithMs).toUtf8());
                break;
            default:
                return false;
        }
    }
    put<quint32>(record, crc32c(record.constData(), record.size()));
    return true;
}

bool toResultStore::decode(qint64 number, const QByteArray &record, QVector<QVariant> &values, QString *problem) const
{
    auto bad = [&](const QString &why)
    {
        if (problem)
            *problem = QStringLiteral("Row %L1 of the kept result could not be read: %2.").arg(number + 1).arg(why);
        return false;
    };
    const char *data = record.constData();
    const qint64 size = record.size();
    if (size < RecordFrame)
        return bad(QStringLiteral("its record is too short"));
    if (get<quint32>(data + size - 4) != crc32c(data, size - 4))
        return bad(QStringLiteral("its checksum does not match"));
    if (get<quint64>(data) != quint64(number))
        return bad(QStringLiteral("the record holds row %L1").arg(qint64(get<quint64>(data)) + 1));
    if (get<quint32>(data + 8) != quint32(Columns))
        return bad(QStringLiteral("the record holds %1 values, not %2").arg(get<quint32>(data + 8)).arg(Columns));
    values.clear();
    values.reserve(Columns);
    qint64 at = 12;
    const qint64 end = size - 4;
    for (int column = 0; column < Columns; ++column)
    {
        if (at + 5 > end)
            return bad(QStringLiteral("value %1 is cut short").arg(column + 1));
        const quint8 tag = quint8(data[at]);
        const qint64 length = get<quint32>(data + at + 1);
        at += 5;
        if (at + length > end)
            return bad(QStringLiteral("value %1 is cut short").arg(column + 1));
        const char *bytes = data + at;
        auto fixed = [&](qint64 wanted) { return length == wanted; };
        switch (tag)
        {
            case TagNull:
                if (!fixed(0))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant());
                break;
            case TagString:
                values.append(QString::fromUtf8(bytes, length));
                break;
            case TagInt:
                if (!fixed(4))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(int(get<qint32>(bytes))));
                break;
            case TagUInt:
                if (!fixed(4))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(uint(get<quint32>(bytes))));
                break;
            case TagLongLong:
                if (!fixed(8))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(qlonglong(get<qint64>(bytes))));
                break;
            case TagULongLong:
                if (!fixed(8))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(qulonglong(get<quint64>(bytes))));
                break;
            case TagDouble:
            {
                if (!fixed(8))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                const quint64 bits = get<quint64>(bytes);
                double d;
                std::memcpy(&d, &bits, sizeof d);
                values.append(QVariant(d));
                break;
            }
            case TagFloat:
            {
                if (!fixed(4))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                const quint32 bits = get<quint32>(bytes);
                float f;
                std::memcpy(&f, &bits, sizeof f);
                values.append(QVariant(f));
                break;
            }
            case TagBool:
                if (!fixed(1))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(bytes[0] != 0));
                break;
            case TagBytes:
                values.append(QVariant(QByteArray(bytes, length)));
                break;
            case TagDate:
                if (!fixed(8))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(QDate::fromJulianDay(get<qint64>(bytes))));
                break;
            case TagTime:
                if (!fixed(4))
                    return bad(QStringLiteral("value %1 is malformed").arg(column + 1));
                values.append(QVariant(QTime::fromMSecsSinceStartOfDay(get<qint32>(bytes))));
                break;
            case TagDateTime:
                values.append(QVariant(QDateTime::fromString(QString::fromUtf8(bytes, length), Qt::ISODateWithMs)));
                break;
            default:
                return bad(QStringLiteral("value %1 has an unknown kind").arg(column + 1));
        }
        at += length;
    }
    if (at != end)
        return bad(QStringLiteral("the record is longer than its values"));
    return true;
}

void toResultStore::fail(const QString &why)
{
    Final = true;
    FinalReason = Added::WriteFailed;
    QMutexLocker lock(&StateLock);
    if (Failure.isEmpty())
        Failure = why;
}

toResultStore::Added toResultStore::reserve(qint64 bytes)
{
    if (Used + bytes <= Charged)
    {
        Used += bytes;
        return Added::Stored;
    }
    const qint64 need = Used + bytes - Charged;
    const qint64 own = Lifted ? std::numeric_limits<qint64>::max() : Limit.result;
    if (Charged + need > own)
        return Added::ResultLimit;
    qint64 step = std::min(std::max(need, Step), own - Charged);

    Process &p = process();
    QMutexLocker lock(&p.lock);
    // a total lowered in Preferences holds for results still being fetched
    const qint64 total = p.total >= 0 ? std::min(p.total, Limit.total) : Limit.total;
    if (p.reserved + need > total)
        return Added::TotalLimit;
    step = std::min(step, total - p.reserved);
    const QString on = p.folder.isEmpty() ? rootLocked(p) : p.folder;
    QStorageInfo volume(on);
    volume.refresh();
    const qint64 free = volume.isValid() ? volume.bytesAvailable() : -1;
    if (free >= 0)
    {
        if (free - need < Limit.reserve)
            return Added::Reserve;
        step = std::min(step, free - Limit.reserve);
    }
    p.reserved += step;
    Charged += step;
    Used += bytes;
    return Added::Stored;
}

bool toResultStore::flush()
{
    if (PendingRecords.isEmpty() && PendingIndex.isEmpty())
        return true;
    qint64 toWrite = PendingRecords.size();
    bool injected = false;
    if (Limit.failAtByte >= 0 && Written + toWrite > Limit.failAtByte)
    {
        toWrite = std::max<qint64>(0, Limit.failAtByte - Written);
        injected = true;
    }
    if (RecordsOut.write(PendingRecords.constData(), toWrite) != toWrite || injected || !RecordsOut.flush())
    {
        fail(QStringLiteral("The result could not be kept: writing to %1 failed (%2).")
             .arg(where(RecordsOut.fileName()), injected ? QStringLiteral("a failure made by a test") : RecordsOut.errorString()));
        return false;
    }
    if (IndexOut.write(PendingIndex) != PendingIndex.size() || !IndexOut.flush())
    {
        fail(QStringLiteral("The result could not be kept: writing to %1 failed (%2).")
             .arg(where(IndexOut.fileName()), IndexOut.errorString()));
        return false;
    }
    Written += PendingRecords.size();
    WrittenIndex += PendingIndex.size();
    PendingRecords.clear();
    PendingIndex.clear();
    {
        QMutexLocker lock(&StateLock);
        VisibleBytes = Written;
    }
    Visible.store(WrittenIndex / IndexEntry);
    return true;
}

bool toResultStore::spill()
{
    QString problem;
    QString folder;
    {
        Process &p = process();
        QMutexLocker lock(&p.lock);
        folder = folderLocked(p, &problem);
    }
    if (folder.isEmpty())
    {
        fail(QStringLiteral("The result could not be kept: %1.").arg(problem));
        return false;
    }
    static std::atomic<int> files {0};
    const QString name = folder + QStringLiteral("/r%1").arg(++files);
    RecordsOut.setFileName(name + QStringLiteral(".rows"));
    IndexOut.setFileName(name + QStringLiteral(".index"));
    const auto owner = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    if (!RecordsOut.open(QIODevice::WriteOnly | QIODevice::NewOnly, owner)
            || !IndexOut.open(QIODevice::WriteOnly | QIODevice::NewOnly, owner))
    {
        const QFile &bad = RecordsOut.isOpen() ? IndexOut : RecordsOut;
        fail(QStringLiteral("The result could not be kept: %1 could not be made (%2).").arg(where(bad.fileName()), bad.errorString()));
        return false;
    }
    {
        QMutexLocker lock(&StateLock);
        Folder = folder;
    }
    return true;
}

toResultStore::Added toResultStore::append(const QVector<QVariant> &row)
{
    if (IsSealed.load())
        return Added::Sealed;
    if (Final)
        return FinalReason;
    QByteArray record;
    if (row.size() != Columns || !encode(Appended, row, record))
    {
        QString kind = QStringLiteral("a row of %1 values").arg(row.size());
        for (const QVariant &value : row)
        {
            QByteArray ignored;
            if (value.isValid() && !value.isNull() && !encode(0, {value}, ignored))
            {
                kind = QStringLiteral("a value of kind %1").arg(kindName(value));
                break;
            }
        }
        Final = true;
        FinalReason = Added::UnknownKind;
        QMutexLocker lock(&StateLock);
        Failure = QStringLiteral("The result could not be kept: row %L1 holds %2, which TOra does not keep.").arg(Appended + 1).arg(kind);
        return Added::UnknownKind;
    }

    if (!OnDisk.load())
    {
        const qint64 cost = record.size() + ValueOverhead * Columns;
        if (MemoryBytes + cost <= Limit.memory)
        {
            QWriteLocker lock(&MemoryLock);
            Memory.append(row);
            MemoryBytes += cost;
            ++Appended;
            Visible.store(Appended);
            return Added::Stored;
        }
        // all rows go to disk, those already shown included
        QByteArray records;
        QByteArray index;
        {
            QReadLocker lock(&MemoryLock);
            QByteArray one;
            for (qint64 i = 0; i < Memory.size(); ++i)
            {
                encode(i, Memory.at(i), one);
                put<quint64>(index, quint64(records.size()));
                put<quint64>(index, quint64(one.size()));
                records += one;
            }
        }
        const Added room = reserve(records.size() + index.size());
        if (room != Added::Stored)
            return room;
        if (!spill())
            return Added::WriteFailed;
        PendingRecords = records;
        PendingIndex = index;
        if (!flush())
            return Added::WriteFailed;
        {
            QWriteLocker lock(&MemoryLock);
            OnDisk.store(true);
            Memory.clear();
            Memory.squeeze();
            MemoryBytes = 0;
        }
    }

    const Added room = reserve(record.size() + IndexEntry);
    if (room != Added::Stored)
        return room;
    put<quint64>(PendingIndex, quint64(Written + PendingRecords.size()));
    put<quint64>(PendingIndex, quint64(record.size()));
    PendingRecords += record;
    ++Appended;
    if (PendingRecords.size() >= FlushAt && !flush())
        return Added::WriteFailed;
    return Added::Stored;
}

void toResultStore::skipped(qint64 count)
{
    if (count <= 0)
        return;
    QMutexLocker lock(&StateLock);
    if (!Gaps.isEmpty() && Gaps.last().after == Appended)
        Gaps.last().count += count;
    else
        Gaps.append(Gap {Appended, count});
}

void toResultStore::liftResultLimit()
{
    Lifted = true;
}

bool toResultStore::publish()
{
    if (Final && FinalReason == Added::WriteFailed)
        return false;
    return !OnDisk.load() || flush();
}

bool toResultStore::seal()
{
    if (IsSealed.load())
        return true;
    if (Final && FinalReason == Added::WriteFailed)
        return false;
    if (OnDisk.load())
    {
        if (!flush())
            return false;
        if (Limit.failAtSeal)
        {
            fail(QStringLiteral("The result could not be kept: closing %1 failed (a failure made by a test).").arg(where(RecordsOut.fileName())));
            return false;
        }
        RecordsOut.close();
        IndexOut.close();
        const qint64 records = QFileInfo(RecordsOut.fileName()).size();
        const qint64 index = QFileInfo(IndexOut.fileName()).size();
        if (RecordsOut.error() != QFileDevice::NoError || IndexOut.error() != QFileDevice::NoError
                || records != Written || index != WrittenIndex || index != Appended * IndexEntry)
        {
            fail(QStringLiteral("The result could not be kept: %1 holds %L2 bytes where %L3 were written.")
                 .arg(where(RecordsOut.fileName())).arg(records).arg(Written));
            return false;
        }
    }
    IsSealed.store(true);
    return true;
}

qint64 toResultStore::diskBytes() const
{
    return Charged;
}

QString toResultStore::failure() const
{
    QMutexLocker lock(&StateLock);
    return Failure;
}

QVector<toResultStore::Gap> toResultStore::gaps() const
{
    QMutexLocker lock(&StateLock);
    return Gaps;
}

qint64 toResultStore::sentNumber(qint64 stored) const
{
    QMutexLocker lock(&StateLock);
    qint64 number = stored;
    for (const Gap &gap : Gaps)
        if (gap.after <= stored)
            number += gap.count;
    return number;
}

QString toResultStore::folder() const
{
    QMutexLocker lock(&StateLock);
    return Folder;
}

std::unique_ptr<toResultStore::Reader> toResultStore::reader()
{
    return std::unique_ptr<Reader>(new Reader(shared_from_this()));
}

toResultStore::Reader::Reader(std::shared_ptr<toResultStore> store)
    : Store(std::move(store))
{
}

toResultStore::Reader::~Reader() = default;

bool toResultStore::Reader::readBytes(int which, qint64 offset, qint64 length, QByteArray &bytes, QString *problem)
{
    QFile &file = which == 0 ? Records : Index;
    if (!file.isOpen())
    {
        file.setFileName(which == 0 ? Store->RecordsOut.fileName() : Store->IndexOut.fileName());
        if (!file.open(QIODevice::ReadOnly))
        {
            if (problem)
                *problem = QStringLiteral("%1 could not be opened (%2)").arg(where(file.fileName()), file.errorString());
            return false;
        }
    }
    auto direct = [&](qint64 at, qint64 count, QByteArray &out)
    {
        out.resize(count);
        if (!file.seek(at) || file.read(out.data(), count) != count)
        {
            if (problem)
                *problem = QStringLiteral("%1 could not be read at byte %L2 (%3)").arg(where(file.fileName())).arg(at).arg(file.errorString());
            return false;
        }
        return true;
    };
    if (length > PageSize)
        return direct(offset, length, bytes);

    bytes.clear();
    const qint64 capacity = std::max<qint64>(4, Store->Limit.memory / PageSize);
    for (qint64 page = offset / PageSize; page <= (offset + length - 1) / PageSize; ++page)
    {
        const qint64 start = page * PageSize;
        const qint64 from = std::max(offset, start) - start;
        const qint64 to = std::min(offset + length, start + PageSize) - start;
        const quint64 key = (quint64(which) << 56) | quint64(page);
        QByteArray content;
        {
            QMutexLocker lock(&Store->CacheLock);
            auto found = Store->Cache.find(key);
            if (found != Store->Cache.end() && found->bytes.size() >= to)
            {
                found->used = ++Store->CacheClock;
                content = found->bytes;
            }
        }
        if (content.isEmpty())
        {
            const qint64 available = std::min(PageSize, file.size() - start);
            if (available < to || !direct(start, available, content))
            {
                if (problem && available < to)
                    *problem = QStringLiteral("%1 ends before byte %L2").arg(where(file.fileName())).arg(start + to);
                return false;
            }
            QMutexLocker lock(&Store->CacheLock);
            if (Store->Cache.size() >= capacity && !Store->Cache.contains(key))
            {
                auto oldest = Store->Cache.begin();
                for (auto i = Store->Cache.begin(); i != Store->Cache.end(); ++i)
                    if (i->used < oldest->used)
                        oldest = i;
                Store->Cache.erase(oldest);
            }
            Store->Cache.insert(key, Page {content, ++Store->CacheClock});
        }
        bytes.append(content.constData() + from, to - from);
    }
    return true;
}

bool toResultStore::Reader::read(qint64 row, QVector<QVariant> &values, QString *problem)
{
    if (row < 0 || row >= Store->rows())
    {
        if (problem)
            *problem = QStringLiteral("Row %L1 is not in the kept result.").arg(row + 1);
        return false;
    }
    {
        QReadLocker lock(&Store->MemoryLock);
        if (!Store->OnDisk.load())
        {
            if (row >= Store->Memory.size())
            {
                if (problem)
                    *problem = QStringLiteral("Row %L1 is not in the kept result.").arg(row + 1);
                return false;
            }
            values = Store->Memory.at(row);
            return true;
        }
    }
    QString why;
    QByteArray entry;
    if (!readBytes(1, row * IndexEntry, IndexEntry, entry, &why))
    {
        if (problem)
            *problem = QStringLiteral("Row %L1 of the kept result could not be read: %2.").arg(row + 1).arg(why);
        return false;
    }
    const qint64 offset = qint64(get<quint64>(entry.constData()));
    const qint64 length = qint64(get<quint64>(entry.constData() + 8));
    qint64 visibleBytes;
    {
        QMutexLocker lock(&Store->StateLock);
        visibleBytes = Store->VisibleBytes;
    }
    if (offset < 0 || length < RecordFrame || offset > visibleBytes || length > visibleBytes - offset)
    {
        if (problem)
            *problem = QStringLiteral("Row %L1 of the kept result could not be read: its index entry points outside the records.").arg(row + 1);
        return false;
    }
    QByteArray record;
    if (!readBytes(0, offset, length, record, &why))
    {
        if (problem)
            *problem = QStringLiteral("Row %L1 of the kept result could not be read: %2.").arg(row + 1).arg(why);
        return false;
    }
    return Store->decode(row, record, values, problem);
}

void toResultStore::setRoot(const QString &root)
{
    Process &p = process();
    QMutexLocker lock(&p.lock);
    p.root = root;
}

QString toResultStore::root()
{
    Process &p = process();
    QMutexLocker lock(&p.lock);
    return rootLocked(p);
}

qint64 toResultStore::reservedInProcess()
{
    Process &p = process();
    QMutexLocker lock(&p.lock);
    return p.reserved;
}

void toResultStore::setTotal(qint64 bytes)
{
    Process &p = process();
    QMutexLocker lock(&p.lock);
    p.total = bytes;
}

QStringList toResultStore::cleanUp()
{
    QStringList left;
    Process &p = process();
    QMutexLocker lock(&p.lock);
    const QString root = rootLocked(p);
    if (!QFileInfo(root).isDir())
        return left;
    QLockFile rootLock(root + QLatin1Char('/') + RootLock);
    rootLock.setStaleLockTime(0);
    if (!rootLock.tryLock(10000))
    {
        left << QStringLiteral("%1: locked by another TOra; not cleaned up").arg(where(root));
        return left;
    }
    static const QRegularExpression named(QStringLiteral("^tora-[0-9a-f]{16}$"));
    const QFileInfoList entries = QDir(root).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo &entry : entries)
    {
        const QString name = entry.fileName();
        if (name == RootLock || name == QLatin1String("CACHEDIR.TAG") || name.startsWith(RootLock))
            continue;
        const QString path = entry.filePath();
        if (path == p.folder)
            continue;
        // a junction is followed as a folder would be: what it points at
        // would be emptied
        if (entry.isSymLink() || entry.isJunction())
        {
            left << QStringLiteral("%1: a link; left alone").arg(where(path));
            continue;
        }
        if (!entry.isDir() || !named.match(name).hasMatch())
        {
            left << QStringLiteral("%1: not named by TOra; left alone").arg(where(path));
            continue;
        }
#ifndef Q_OS_WIN
        if (entry.ownerId() != ::getuid())
        {
            left << QStringLiteral("%1: owned by another user; left alone").arg(where(path));
            continue;
        }
#endif
        QLockFile life(path + QLatin1Char('/') + LifeLock);
        life.setStaleLockTime(0);
        if (!life.tryLock(0))
            continue;
        // The lock is held while the rows go; its own file, open while it
        // is held, cannot be removed on Windows until it is let go.
        bool removed = true;
        for (const QFileInfo &file : QDir(path).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System))
            if (file.fileName() != LifeLock)
                removed = (file.isDir() && !file.isSymLink() && !file.isJunction() ? QDir(file.filePath()).removeRecursively()
                           : QFile::remove(file.filePath())) && removed;
        life.unlock();
        if (!removed || !QDir(path).removeRecursively())
            left << QStringLiteral("%1: could not be removed; tried again at the next start").arg(where(path));
    }
    return left;
}
