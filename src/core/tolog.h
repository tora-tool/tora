// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QtCore/QMutex>
#include <QtCore/QObject>
#include <QtCore/QStringList>

/** The lines of the TLOG channels routed to the Logging docklet
 *  (DOCKLET_LOG in core/tologger.h; built with TORA_EXPERIMENTAL or in
 *  Debug builds), kept from the start of the program, before any window
 *  exists, up to a limit, for the docklet to show when it is opened.
 *  Lines come from any thread. */
class TORA_EXPORT toLog : public QObject
{
    Q_OBJECT
public:
    static toLog &instance();

    /** The lines kept so far, oldest first */
    QStringList lines() const;

    /** Adds a line */
    void append(const QString &line);

    static constexpr int Limit = 5000;

signals:
    /** A line was added; from the thread that logged it */
    void lineAdded(const QString &line);

private:
    toLog() = default;
    mutable QMutex m_lock;
    QStringList m_lines;
    QString m_before;  // the line before, if a password may follow it
};
