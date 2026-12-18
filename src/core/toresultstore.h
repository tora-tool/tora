// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QReadWriteLock>
#include <QtCore/QString>
#include <QtCore/QVariant>
#include <QtCore/QVector>

#include <atomic>
#include <memory>

class toResultStore;
using toResultStorePtr = std::shared_ptr<toResultStore>;

/** Every row of one result, kept until the last holder lets go.
 *
 * Rows are appended by one thread (the fetch) and read by number by any
 * number of readers, which never remove anything. A small result stays in
 * memory; past the memory limit all of it goes to two files in a folder of
 * this TOra's own (records, and a fixed-width index of offsets), and memory
 * keeps a bounded cache of pages. Each record carries its row number and a
 * CRC-32C, so a reader never takes a damaged or misplaced row for a good
 * one. Disk space is reserved before it is written, against the limit for
 * the result, the limit for all results of the process and the free space
 * to leave on the volume.
 *
 * Values are kept with their kind and read back equal; a kind the store
 * does not know fails the row rather than being kept as something else.
 * See docs/RESULT-STORE.md. */
class TORA_EXPORT toResultStore : public std::enable_shared_from_this<toResultStore>
{
    public:
        struct Limits
        {
            /** Held in memory before the rows go to disk; also the cache. */
            qint64 memory = 16LL << 20;
            /** Disk for this result, records and index together. */
            qint64 result = 1LL << 30;
            /** Disk for all results of this TOra. */
            qint64 total = 4LL << 30;
            /** Free space left on the volume. */
            qint64 reserve = 2LL << 30;
            /** Tests: a write that reaches this byte of the records fails. */
            qint64 failAtByte = -1;
            /** Tests: the seal fails. */
            bool failAtSeal = false;
        };

        enum class Added
        {
            Stored,
            /** The disk limit for this result would be passed. */
            ResultLimit,
            /** The disk limit for all results would be passed. */
            TotalLimit,
            /** Less than the free space to leave would remain. */
            Reserve,
            /** Writing failed; failure() says how. Final. */
            WriteFailed,
            /** A value of a kind the store does not keep. Final. */
            UnknownKind,
            /** Appended after the seal. */
            Sealed,
        };

        /** Rows read from the server and not kept, after a stored row. */
        struct Gap
        {
            /** Stored rows before the gap. */
            qint64 after = 0;
            qint64 count = 0;
        };

        static std::shared_ptr<toResultStore> make(int columns, const Limits &limits);
        ~toResultStore();

        toResultStore(const toResultStore &) = delete;
        toResultStore &operator=(const toResultStore &) = delete;

        // the writer: one thread

        Added append(const QVector<QVariant> &row);
        /** Rows read and dropped after the last stored row. */
        void skipped(qint64 count);
        /** Lets the result go on past its own disk limit, up to the limit
         * for all results and the free space to leave (Read Remaining Rows). */
        void liftResultLimit();
        /** Makes every row appended so far readable. False after a failure. */
        bool publish();
        /** Flushes, checks the files against what was written, and makes
         * the store read-only. False after a failure, which failure() says. */
        bool seal();

        // anyone

        int columns() const
        {
            return Columns;
        }
        /** Rows a reader can read. */
        qint64 rows() const
        {
            return Visible.load();
        }
        bool sealed() const
        {
            return IsSealed.load();
        }
        bool onDisk() const
        {
            return OnDisk.load();
        }
        /** Bytes reserved on disk for this result. */
        qint64 diskBytes() const;
        QString failure() const;
        QVector<Gap> gaps() const;
        /** The row's number among all rows the server sent, from 0. */
        qint64 sentNumber(qint64 stored) const;
        /** The folder of the files, empty while in memory. */
        QString folder() const;

        class TORA_EXPORT Reader
        {
            public:
                ~Reader();
                /** Row `row` (from 0, below rows()). False, with the reason,
                 * when it is not there or does not check. */
                bool read(qint64 row, QVector<QVariant> &values, QString *problem = nullptr);
                std::shared_ptr<toResultStore> store() const
                {
                    return Store;
                }
            private:
                friend class toResultStore;
                explicit Reader(std::shared_ptr<toResultStore> store);
                bool readBytes(int file, qint64 offset, qint64 length, QByteArray &bytes, QString *problem);
                std::shared_ptr<toResultStore> Store;
                QFile Records;
                QFile Index;
        };
        std::unique_ptr<Reader> reader();

        // the process

        /** The folder that holds the folders of all running TOras. Tests
         * point it elsewhere before the first store goes to disk. */
        static void setRoot(const QString &root);
        static QString root();
        /** Removes the folders of TOras that no longer run. Called once at
         * start; returns what it left and why, for the log. */
        static QStringList cleanUp();
        /** Bytes reserved by all stores of the process. */
        static qint64 reservedInProcess();
        /** The disk limit for all results, as last set in Preferences; it
         * also stops results still being fetched at their next step. */
        static void setTotal(qint64 bytes);

        static quint32 crc32c(const char *data, qint64 length, quint32 crc = 0);

        /** The limits as the user set them in Preferences (defined with
         * the Database options, so that the store builds without them). */
        static Limits fromSettings();

    private:
        toResultStore(int columns, const Limits &limits);

        static bool encode(qint64 number, const QVector<QVariant> &row, QByteArray &record);
        bool decode(qint64 number, const QByteArray &record, QVector<QVariant> &values, QString *problem) const;
        bool spill();
        Added reserve(qint64 bytes);
        bool flush();
        void fail(const QString &why);

        const int Columns;
        const Limits Limit;

        std::atomic<qint64> Visible {0};
        std::atomic<bool> IsSealed {false};
        std::atomic<bool> OnDisk {false};

        // what is held in memory, until the spill
        mutable QReadWriteLock MemoryLock;
        QVector<QVector<QVariant>> Memory;
        qint64 MemoryBytes = 0;

        // the writer's side
        qint64 Appended = 0;
        QFile RecordsOut;
        QFile IndexOut;
        QByteArray PendingRecords;
        QByteArray PendingIndex;
        qint64 Written = 0;      // bytes of records in the file
        qint64 WrittenIndex = 0; // bytes of the index in the file
        qint64 Used = 0;         // bytes to be written, records and index
        qint64 Charged = 0;      // bytes reserved for them
        bool Lifted = false;
        bool Final = false;
        Added FinalReason = Added::Stored;
        int FileNumber = 0;

        mutable QMutex StateLock;
        QString Folder;
        QString Failure;
        QVector<Gap> Gaps;
        qint64 VisibleBytes = 0; // records a reader may read

        // pages of the files, shared by the readers
        friend class Reader;
        struct Page
        {
            QByteArray bytes;
            quint64 used = 0;
        };
        mutable QMutex CacheLock;
        QHash<quint64, Page> Cache;
        quint64 CacheClock = 0;
};

Q_DECLARE_METATYPE(toResultStorePtr)
