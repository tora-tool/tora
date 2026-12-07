// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/toconnectionfile.h"
#include "core/toconnectionoptions.h"

#include <QtWidgets/QDialog>

#include <functional>

class QCheckBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

/** Export of the saved connections to a file (core/toconnectionfile.h),
 * and what the import of such a file shares with it.
 *
 * The dialog asks whether the passwords go along. They do only under a
 * primary password, typed twice, which is kept nowhere; without one the
 * file holds no password. Where passwords are not saved (no keychain, or
 * switched off by the administrator) the choice is not offered and the
 * dialog says why.
 */
class toConnectionExport : public QDialog
{
        Q_OBJECT

    public:
        toConnectionExport(const QList<toConnectionOptions> &saved, QWidget *parent = nullptr);

        /** Asks for the file and writes it. True when a file was written. */
        bool run();

        /** The saved connections as the file's entries, without passwords */
        static QList<toConnectionFile::Entry> entries(const QList<toConnectionOptions> &saved);

        /** The entries of a file as connections (with the passwords the
         * entries hold) */
        static QList<toConnectionOptions> connections(const QList<toConnectionFile::Entry> &entries);

        /** Reads the passwords of the entries from the keychain, one after
         * the other, and answers when all are asked for. missing counts
         * those the keychain has none for; problem is the first error. */
        static void withPasswords(const QList<toConnectionFile::Entry> &entries,
                                  const std::function<void(const QList<toConnectionFile::Entry> &, int missing, const QString &problem)> &done);

        /** Writes the file: with a primary password the passwords are read
         * from the keychain first (waits for them, the window stays alive).
         * Empty when written, else what went wrong. said gets a sentence
         * for the user about what the file holds. */
        static QString write(const QString &fileName, const QList<toConnectionOptions> &saved, const QString &primaryPassword, QString *said);

        /** Reads a file for the import. The primary password is asked for
         * through ask (an empty answer: go on without the passwords), again
         * while it is wrong. Empty when read, else what went wrong; said as
         * above. */
        static QString read(const QString &fileName, const std::function<QString(bool again)> &ask,
                            QList<toConnectionOptions> *connections, QString *said);

    private slots:
        void changed();

    private:
        QList<toConnectionOptions> Saved;
        QCheckBox *Include;
        QLineEdit *First, *Second;
        QLabel *Note;
        QDialogButtonBox *Buttons;
};
