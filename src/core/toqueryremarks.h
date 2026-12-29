// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QMetaType>
#include <QtCore/QString>
#include <QtCore/QStringList>

/** What the server said of a statement that worked, beside that it worked:
 * the third result next to "done" and an error. Filled by the provider,
 * carried up by toQuery and toEventQuery, and worded in one place
 * (toRemarksMessage, core/torowsmessage.h).
 */
struct toQueryRemarks
{
    /** Warnings and notes the server counted for the statement */
    int warnings = 0;
    /** Their texts, where TOra has them: the server sends the count with its
     * answer, and the texts only to a statement that asks for them */
    QStringList texts;
    /** How the user reads the texts TOra does not have (a statement of the
     * server's), in the provider's words; empty when there is none */
    QString listedBy;

    bool isEmpty() const
    {
        return warnings == 0 && texts.isEmpty();
    }

    /** The remarks of a further statement of the same request */
    void add(const toQueryRemarks &more)
    {
        warnings += more.warnings;
        texts += more.texts;
        if (listedBy.isEmpty())
            listedBy = more.listedBy;
    }
};

Q_DECLARE_METATYPE(toQueryRemarks)
