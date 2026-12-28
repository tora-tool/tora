// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtWidgets/QApplication>

/** TOra's application object. An error thrown while an event is handled (a
 * slot, a timer, an event of a worker thread) ends at the event: it is said in
 * the status line, and TOra with its open work goes on. Without this it left
 * the event loop, and the only thing left to do was to exit.
 */
class toApplication : public QApplication
{
    public:
        toApplication(int &argc, char **argv);

        bool notify(QObject *receiver, QEvent *event) override;

        /** Errors that ended at an event since TOra started. */
        static int caught();

    private:
        static void report(const QString &text) noexcept;
};
