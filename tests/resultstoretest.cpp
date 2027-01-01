// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The store of a result's rows, without a database: rows in and out by
// number in memory and on disk, every kind of value, damaged files, write
// failures, the limits, file permissions and lifetime, and the cleanup of
// folders a TOra left behind.

#include "core/toresultstore.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDate>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QLockFile>
#include <QtCore/QProcess>
#include <QtCore/QRandomGenerator>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTime>
#include <QtCore/QTimeZone>
#include <QtCore/QPoint>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

using Store = toResultStore;
using Added = toResultStore::Added;

static int failures = 0;

static void check(bool ok, const QString &what)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", qPrintable(what));
        ++failures;
    }
}

static bool same(const QVariant &a, const QVariant &b)
{
    if (a.isValid() != b.isValid())
        return false;
    if (!a.isValid())
        return true;
    if (a.metaType() != b.metaType())
        return false;
    if (a.metaType().id() == QMetaType::Double)
    {
        const double x = a.toDouble(), y = b.toDouble();
        return std::memcmp(&x, &y, sizeof x) == 0;
    }
    if (a.metaType().id() == QMetaType::Float)
    {
        const float x = a.toFloat(), y = b.toFloat();
        return std::memcmp(&x, &y, sizeof x) == 0;
    }
    return a == b;
}

static bool sameRow(const QVector<QVariant> &a, const QVector<QVariant> &b)
{
    if (a.size() != b.size())
        return false;
    for (int i = 0; i < a.size(); ++i)
        if (!same(a.at(i), b.at(i)))
            return false;
    return true;
}

// a row of every kind, varied by its number
static QVector<QVariant> rowOf(qint64 n)
{
    QString text = QStringLiteral("row %1 ").arg(n);
    text += QString(int(n % 50), QChar(0x00e9 + int(n % 7)));
    QByteArray bytes(int(n % 13), '\0');
    for (int i = 0; i < bytes.size(); ++i)
        bytes[i] = char((n * 31 + i) & 0xff);
    return {
        QVariant(qlonglong(n)),
        n % 5 == 0 ? QVariant() : QVariant(text),
        n % 7 == 0 ? QVariant(QString()) : QVariant(QStringLiteral("%1.%2000").arg(n).arg(n % 10)),
        QVariant(bytes),
        QVariant(double(n) / 3.0),
    };
}

static QString rootDir;

static Store::Limits small()
{
    Store::Limits limits;
    limits.memory = 64 << 10;
    limits.reserve = 0;
    return limits;
}

static void fill(Store &store, qint64 from, qint64 to)
{
    for (qint64 n = from; n < to; ++n)
        if (store.append(rowOf(n)) != Added::Stored)
        {
            check(false, QStringLiteral("row %1 could not be appended: %2").arg(n).arg(store.failure()));
            return;
        }
}

static void readAll(Store &store, const QString &what)
{
    auto reader = store.reader();
    QVector<QVariant> values;
    QString problem;
    int wrong = 0;
    for (qint64 n = 0; n < store.rows(); ++n)
        if (!reader->read(n, values, &problem) || !sameRow(values, rowOf(n)))
            if (++wrong < 3)
                check(false, QStringLiteral("%1: row %2 differs: %3").arg(what).arg(n).arg(problem));
}

static void memoryAndDisk()
{
    {
        auto store = Store::make(5, Store::Limits());
        fill(*store, 0, 100);
        check(!store->onDisk(), "a small result stays in memory");
        check(store->rows() == 100, "100 rows in memory");
        readAll(*store, "in memory");
        check(store->seal(), "a memory result seals");
        check(store->append(rowOf(100)) == Added::Sealed, "no row after the seal");
    }
    {
        auto store = Store::make(5, Store::Limits());
        check(store->seal() && store->rows() == 0, "a result with no rows is complete");
    }
    {
        auto store = Store::make(5, small());
        fill(*store, 0, 20000);
        check(store->onDisk(), "past the memory limit the rows go to disk");
        check(store->publish(), "publish");
        check(store->rows() == 20000, "all rows readable after publish");
        readAll(*store, "on disk, first reader");
        // several readers at once, rows in no order, past the cache
        auto a = store->reader();
        auto b = store->reader();
        QVector<QVariant> va, vb;
        int wrong = 0;
        for (int i = 0; i < 5000; ++i)
        {
            const qint64 x = QRandomGenerator::global()->bounded(20000);
            const qint64 y = QRandomGenerator::global()->bounded(20000);
            if (!a->read(x, va) || !b->read(y, vb) || !sameRow(va, rowOf(x)) || !sameRow(vb, rowOf(y)))
                ++wrong;
        }
        check(wrong == 0, QStringLiteral("random reads by two readers: %1 wrong").arg(wrong));
        check(store->seal(), "a disk result seals");
        readAll(*store, "after the seal");
        QVector<QVariant> none;
        check(!a->read(20000, none) && !a->read(-1, none), "rows outside the result are refused");
    }
    {
        // rows on disk are readable only once published
        auto store = Store::make(5, small());
        fill(*store, 0, 3000);
        const qint64 before = store->rows();
        fill(*store, 3000, 3010);
        check(store->rows() == before, "appended rows wait for publish");
        check(store->publish() && store->rows() == 3010, "publish shows them");
    }
}

static void values()
{
    const QString big(300000, QChar(0x20ac));
    const QVector<QVariant> row {
        QVariant(),
        QVariant(QStringLiteral("")),
        QVariant(QStringLiteral("123456789012345678901234567890.1230000")),
        QVariant(QByteArray("\0a\0b\0", 5)),
        QVariant(QStringLiteral("{1,NULL,\"x y\"}")),
        QVariant(QStringLiteral("[2026-01-01,2026-02-01)")),
        QVariant(QStringLiteral("1 year 2 mons 3 days 04:05:06.789")),
        QVariant(QStringLiteral("{\"a\": [1, 2.50, null]}")),
        QVariant(int(-2147483647 - 1)),
        QVariant(uint(4294967295u)),
        QVariant(qlonglong(std::numeric_limits<qint64>::min())),
        QVariant(qulonglong(std::numeric_limits<quint64>::max())),
        QVariant(-0.0),
        QVariant(std::nan("")),
        QVariant(1e308),
        QVariant(float(1.5f)),
        QVariant(true),
        QVariant(false),
        QVariant(QDate(1, 1, 1)),
        QVariant(QDate(9999, 12, 31)),
        QVariant(QTime(23, 59, 59, 999)),
        QVariant(QDateTime(QDate(2026, 12, 18), QTime(1, 2, 3, 4), QTimeZone::fromSecondsAheadOfUtc(3600))),
        QVariant(big),
        QVariant(QByteArray(200000, 'z')),
    };
    for (const bool disk : {false, true})
    {
        Store::Limits limits = small();
        if (!disk)
            limits.memory = 64 << 20;
        auto store = Store::make(row.size(), limits);
        for (int i = 0; i < 3; ++i)
            check(store->append(row) == Added::Stored, QStringLiteral("value row %1: %2").arg(i).arg(store->failure()));
        check(store->onDisk() == disk, disk ? "the large values went to disk" : "the values stayed in memory");
        store->seal();
        auto reader = store->reader();
        for (int pass = 0; pass < 2; ++pass)
            for (qint64 n = 0; n < 3; ++n)
            {
                QVector<QVariant> got;
                QString problem;
                check(reader->read(n, got, &problem), QStringLiteral("value row %1: %2").arg(n).arg(problem));
                for (int c = 0; c < row.size() && c < got.size(); ++c)
                    check(same(got.at(c), row.at(c)), QStringLiteral("%1 value %2 (%3) reads back as %4")
                          .arg(disk ? "disk" : "memory").arg(c).arg(row.at(c).toString().left(40), got.at(c).toString().left(40)));
            }
        check(!same(row.at(0), row.at(1)), "NULL and the empty text are different");
    }
    {
        auto store = Store::make(1, Store::Limits());
        check(store->append({QVariant(QPointF(1, 2))}) == Added::UnknownKind, "a kind the store does not keep fails the row");
        check(store->failure().contains("QPointF"), "and names it: " + store->failure());
        check(store->append({QVariant(1)}) == Added::UnknownKind, "and the result stays failed");
        check(store->append({}) == Added::UnknownKind, "a row of the wrong width too");
    }
}

static QString filesOf(Store &store, const char *suffix)
{
    const QStringList files = QDir(store.folder()).entryList({QStringLiteral("*.") + suffix}, QDir::Files);
    return files.size() == 1 ? store.folder() + QLatin1Char('/') + files.first() : QString();
}

static void damage()
{
    auto make = []
    {
        auto store = Store::make(5, small());
        fill(*store, 0, 5000);
        store->seal();
        return store;
    };
    auto expectFailure = [](Store &store, qint64 row, const QString &contains, const QString &what)
    {
        auto reader = store.reader();
        QVector<QVariant> got;
        QString problem;
        const bool read = reader->read(row, got, &problem);
        check(!read && problem.contains(contains), what + ": " + problem);
    };
    {
        auto store = make();
        QFile rows(filesOf(*store, "rows"));
        check(rows.open(QIODevice::ReadWrite), "open for damage");
        rows.seek(20);
        char c;
        rows.read(&c, 1);
        rows.seek(20);
        c ^= 0x40;
        rows.write(&c, 1);
        rows.close();
        expectFailure(*store, 0, "checksum", "a changed byte");
    }
    {
        auto store = make();
        // entries of rows 10 and 11 exchanged
        QFile index(filesOf(*store, "index"));
        check(index.open(QIODevice::ReadWrite), "open for damage");
        index.seek(10 * 16);
        QByteArray two = index.read(32);
        index.seek(10 * 16);
        index.write(two.mid(16) + two.left(16));
        index.close();
        expectFailure(*store, 10, "holds row 12", "an index entry pointing at another row");
    }
    {
        auto store = make();
        QFile index(filesOf(*store, "index"));
        check(index.open(QIODevice::ReadWrite), "open for damage");
        index.seek(20 * 16);
        QByteArray far(16, '\x7f');
        index.write(far);
        index.close();
        expectFailure(*store, 20, "outside", "an index entry pointing outside the records");
    }
    {
        auto store = make();
        QFile::resize(filesOf(*store, "rows"), 1000);
        expectFailure(*store, 4999, "could not be read", "a records file cut short");
    }
    {
        auto store = make();
        QFile::resize(filesOf(*store, "index"), 16 * 100);
        expectFailure(*store, 200, "could not be read", "an index file cut short");
    }
}

static void writeFailures()
{
    {
        Store::Limits limits = small();
        limits.failAtByte = 3 << 20;
        auto store = Store::make(5, limits);
        qint64 n = 0;
        Added added = Added::Stored;
        while (n < 200000 && (added = store->append(rowOf(n))) == Added::Stored)
            ++n;
        check(added == Added::WriteFailed, "a write failing at a chosen byte ends the store");
        check(store->failure().contains("writing to"), "and says so: " + store->failure());
        check(store->append(rowOf(n)) == Added::WriteFailed, "and stays failed");
        check(!store->publish() && !store->seal(), "it neither publishes nor seals");
        auto reader = store->reader();
        QVector<QVariant> got;
        check(store->rows() > 0 && reader->read(store->rows() - 1, got) && sameRow(got, rowOf(store->rows() - 1)),
              "the rows written before stay readable");
    }
    {
        Store::Limits limits = small();
        limits.failAtSeal = true;
        auto store = Store::make(5, limits);
        fill(*store, 0, 5000);
        check(!store->seal() && store->failure().contains("closing"), "a failing seal is a failure: " + store->failure());
        check(!store->sealed(), "and the store is not sealed");
    }
}

static void limits()
{
    {
        Store::Limits limits = small();
        limits.result = 10 << 20;
        auto store = Store::make(5, limits);
        qint64 n = 0;
        Added added = Added::Stored;
        while (n < 200000 && (added = store->append(rowOf(n))) == Added::Stored)
            ++n;
        check(added == Added::ResultLimit, "the limit for one result is met");
        check(store->diskBytes() <= limits.result, QStringLiteral("and not passed: %1").arg(store->diskBytes()));
        check(store->publish() && store->rows() == n, "the rows before it are kept");
        check(store->append(rowOf(n)) == Added::ResultLimit, "the next row meets it again");
        store->liftResultLimit();
        check(store->append(rowOf(n)) == Added::Stored, "Read Remaining Rows lets the result go on");
        fill(*store, n + 1, n + 10000);
        check(store->publish(), "publish after the lift");
        readAll(*store, "after the lift");
    }
    check(Store::reservedInProcess() == 0, QStringLiteral("all space given back: %1").arg(Store::reservedInProcess()));
    {
        // the total, taken by stores on several threads at once
        Store::Limits limits = small();
        limits.total = 40 << 20;
        std::vector<std::shared_ptr<Store>> stores;
        for (int i = 0; i < 8; ++i)
            stores.push_back(Store::make(5, limits));
        std::vector<Added> ended(8, Added::Stored);
        std::vector<std::thread> threads;
        for (int i = 0; i < 8; ++i)
            threads.emplace_back([&, i]
            {
                // bounded, past the total: however the threads take turns, no
                // store has room for all of these rows
                for (qint64 n = 0; n < 1000000; ++n)
                {
                    const Added added = stores[i]->append(rowOf(n));
                    if (added != Added::Stored)
                    {
                        ended[i] = added;
                        return;
                    }
                }
            });
        for (auto &t : threads)
            t.join();
        int atTotal = 0;
        qint64 sum = 0;
        for (int i = 0; i < 8; ++i)
        {
            atTotal += ended[i] == Added::TotalLimit;
            sum += stores[i]->diskBytes();
        }
        check(atTotal == 8, QStringLiteral("every store met the total: %1 of 8").arg(atTotal));
        check(sum <= limits.total && Store::reservedInProcess() == sum,
              QStringLiteral("the total is not passed: %1 of %2").arg(sum).arg(limits.total));
        stores.clear();
        check(Store::reservedInProcess() == 0, "the total is given back when they close");
    }
    {
        Store::Limits limits = small();
        limits.reserve = std::numeric_limits<qint64>::max() / 2;
        auto store = Store::make(5, limits);
        qint64 n = 0;
        Added added = Added::Stored;
        while (n < 100000 && (added = store->append(rowOf(n))) == Added::Stored)
            ++n;
        check(added == Added::Reserve, "the free space to leave is met");
        check(store->rows() == n && !store->onDisk(), "and the rows in memory are kept");
        readAll(*store, "at the reserve");
    }
    {
        // the total lowered in Preferences under what two results hold:
        // the complete one stays readable, the one still being written
        // ends at its next step, a new one is refused at its first
        auto complete = Store::make(5, small());
        fill(*complete, 0, 20000);
        check(complete->seal() && complete->onDisk(), "a complete result on disk");
        auto fetching = Store::make(5, small());
        fill(*fetching, 0, 20000);
        check(fetching->publish() && fetching->onDisk(), "and one still being written");
        Store::setTotal(Store::reservedInProcess() / 2);
        qint64 n = 20000;
        Added added = Added::Stored;
        while (n < 200000 && (added = fetching->append(rowOf(n))) == Added::Stored)
            ++n;
        check(added == Added::TotalLimit, QStringLiteral("the one being written meets the lowered total: %1 rows").arg(n));
        check(fetching->publish() && fetching->rows() == n, "and keeps the rows it has");
        readAll(*fetching, "the one stopped by the lowered total");
        readAll(*complete, "the complete one under the lowered total");
        auto later = Store::make(5, small());
        n = 0;
        while (n < 200000 && (added = later->append(rowOf(n))) == Added::Stored)
            ++n;
        check(added == Added::TotalLimit && !later->onDisk(), "a new one is refused at its first step to disk");
        Store::setTotal(-1);
        check(later->append(rowOf(n)) == Added::Stored, "and goes on when the total is raised again");
    }
    check(Store::reservedInProcess() == 0, QStringLiteral("all space given back: %1").arg(Store::reservedInProcess()));
}

static void filesAndLifetime()
{
    auto store = Store::make(5, small());
    fill(*store, 0, 5000);
    store->publish();
    const QString folder = store->folder();
    const QString rows = filesOf(*store, "rows");
    const QString index = filesOf(*store, "index");
    check(!rows.isEmpty() && !index.isEmpty(), "two files for a result on disk");
#ifndef Q_OS_WIN
    const auto owner = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    const auto mask = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner | QFileDevice::ReadGroup
                      | QFileDevice::WriteGroup | QFileDevice::ExeGroup | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    check((QFileInfo(rows).permissions() & mask) == owner, "the records file is the user's only");
    check((QFileInfo(index).permissions() & mask) == owner, "the index file is the user's only");
    check((QFileInfo(folder).permissions() & mask) == (owner | QFileDevice::ExeOwner), "the folder is the user's only");
    check((QFileInfo(rootDir).permissions() & mask) == (owner | QFileDevice::ExeOwner), "the root is the user's only");
#endif
    check(QFile::exists(rootDir + "/CACHEDIR.TAG"), "the root is marked as a cache");
    auto reader = store->reader();
    store.reset();
    check(QFile::exists(rows), "the files stay while a reader holds the result");
    QVector<QVariant> got;
    check(reader->read(4999, got) && sameRow(got, rowOf(4999)), "and the reader reads to the end");
    reader.reset();
    check(!QFile::exists(rows) && !QFile::exists(index), "the files go when the last holder lets go");
    check(Store::reservedInProcess() == 0, "and so does their space");
}

static void gaps()
{
    auto store = Store::make(5, Store::Limits());
    fill(*store, 0, 200);
    store->skipped(300);
    store->skipped(200);
    fill(*store, 200, 500);
    check(store->gaps().size() == 1 && store->gaps().first().after == 200 && store->gaps().first().count == 500, "one gap of 500 after row 200");
    check(store->sentNumber(199) == 199 && store->sentNumber(200) == 700 && store->sentNumber(499) == 999, "rows keep their true numbers");
}

static void concurrentReader()
{
    auto store = Store::make(5, small());
    std::atomic<bool> done {false};
    std::atomic<int> wrong {0};
    std::thread reading([&]
    {
        auto reader = store->reader();
        QVector<QVariant> got;
        while (!done.load())
        {
            const qint64 rows = store->rows();
            if (rows == 0)
                continue;
            const qint64 n = QRandomGenerator::global()->bounded(rows);
            if (!reader->read(n, got) || !sameRow(got, rowOf(n)))
                ++wrong;
        }
    });
    for (qint64 n = 0; n < 50000; ++n)
    {
        store->append(rowOf(n));
        if (n % 500 == 0)
            store->publish();
    }
    store->seal();
    done = true;
    reading.join();
    check(wrong.load() == 0, QStringLiteral("a reader while rows are appended: %1 wrong").arg(wrong.load()));
}

static int child(const QString &root)
{
    Store::setRoot(root);
    auto store = Store::make(5, small());
    fill(*store, 0, 5000);
    store->publish();
    std::printf("%s\n", qPrintable(store->folder()));
    std::fflush(stdout);
    std::abort();
}

static void cleanUp(const QString &program)
{
    // a TOra ended by the system while it held a result on disk
    QProcess crashed;
    crashed.start(program, {QStringLiteral("--child"), rootDir});
    crashed.waitForFinished(30000);
    const QString left = QString::fromLocal8Bit(crashed.readAllStandardOutput()).trimmed();
    check(!left.isEmpty() && QFileInfo(left).isDir(), "the ended TOra left its folder: " + left);

    const QString held = rootDir + "/tora-00000000000000aa";
    QDir().mkdir(held);
    QLockFile heldLock(held + "/lifetime.lock");
    heldLock.setStaleLockTime(0);
    check(heldLock.tryLock(0), "a folder whose lock is held");
    const QString unlocked = rootDir + "/tora-00000000000000bb";
    QDir().mkdir(unlocked);
    const QString foreign = rootDir + "/keep-me";
    QDir().mkdir(foreign);
    const QString target = rootDir + "/../outside";
    QDir().mkpath(target);
    QFile precious(target + "/precious");
    check(precious.open(QIODevice::WriteOnly), "a file outside the root");
    precious.close();
    const QString link = rootDir + "/tora-00000000000000cc";
#ifdef Q_OS_WIN
    // QFile::link makes a shortcut file there; a junction is what is followed
    QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                      QDir::toNativeSeparators(link), QDir::toNativeSeparators(QFileInfo(target).absoluteFilePath())});
#else
    QFile::link(target, link);
#endif

    auto mine = Store::make(5, small());
    fill(*mine, 0, 5000);
    mine->publish();

    const QStringList said = Store::cleanUp();
    check(!QFileInfo::exists(left), "the folder of the ended TOra is removed");
    check(!QFileInfo::exists(unlocked), "a folder whose lock nobody holds is removed");
    check(QFileInfo(held).isDir(), "a folder whose lock is held stays");
    check(QFileInfo(foreign).isDir(), "a folder not named by TOra stays");
    check((QFileInfo(link).isSymLink() || QFileInfo(link).isJunction()) && QFile::exists(target + "/precious"),
          "a link stays and what it points at is untouched");
    check(QFileInfo(mine->folder()).isDir(), "this TOra's own folder stays");
    check(said.join('\n').contains("keep-me") && said.join('\n').contains("link"), "what was left is said: " + said.join("; "));
    readAll(*mine, "after the cleanup");
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc == 3 && QByteArray(argv[1]) == "--child")
        return child(QString::fromLocal8Bit(argv[2]));
    QTemporaryDir temp;
    rootDir = temp.path() + "/results";
    Store::setRoot(rootDir);

    check(Store::crc32c("123456789", 9) == 0xE3069283u, "CRC-32C of the standard check text");
    memoryAndDisk();
    values();
    damage();
    writeFailures();
    limits();
    filesAndLifetime();
    gaps();
    concurrentReader();
    cleanUp(QCoreApplication::applicationFilePath());

    if (failures)
        std::fprintf(stderr, "%d failed\n", failures);
    else
        std::printf("all passed\n");
    return failures ? 1 : 0;
}
