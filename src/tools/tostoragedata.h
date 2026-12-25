// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "tools/tostorageview.h"

#include <QtCore/QHash>
#include <QtCore/QObject>
#include <QtCore/QPointer>

#include <functional>


/**
 * Reads what the Storage Manager's allocation view shows of one tablespace.
 *
 * Four short statements, one after the other and none on the caller's
 * thread: the files, the segments summed by type, the largest segments and
 * the free ranges. Each may fail on its own (a login need not be allowed all
 * of them); what failed is said in its section. Which segment lies last in a
 * file is asked only on request, since the list of extents can take minutes.
 *
 * Asking for another tablespace drops what is on its way for the last one.
 */
class toStorageReader : public QObject
{
        Q_OBJECT;
    public:
        explicit toStorageReader(QObject *parent = nullptr);
        ~toStorageReader() override;

        void read(toConnection &connection, const QString &tablespace);
        void clear();

        QString tablespace() const { return Shown.tablespace; }
        bool reading() const { return Step != Idle; }
        const toStorageSpace::Picture &picture() const { return Shown; }
        /** The free space of a file of the picture; `said` gets why there is none */
        toStorageSpace::FileFree freeOf(int file, QString *said = nullptr) const;
        toStorageSpace::DataFile file(int id) const;

        void askLast(int file);
        void stopLast();
        int askedFile() const { return LastFile; }

    signals:
        /** The picture gained a section */
        void changed();
        /** All four sections are in, read or not */
        void finished();
        void lastAnswered(int file, const QString &text);

    private:
        enum What { Idle, Files, Types, Largest, Free };
        void next(What step);
        void run(const QString &sql, int binds, std::function<void(toEventQuery *)> row,
                 std::function<void(const QString &)> over);

        QPointer<toConnection> Where;
        toStorageSpace::Picture Shown;
        What Step = Idle;
        int Round = 0;
        QPointer<toEventQuery> Running, Last;
        int LastFile = 0;
        bool FreeKnown = false;
        QString FreeSaid;
        QHash<int, QList<toStorageSpace::FreeRange>> Ranges;
        QList<toStorageSpace::TypeSum> Sums;
};
