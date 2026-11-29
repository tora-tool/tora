// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

/** The words on a toolbar button, for the preference that shows text with
 * the icons: one or two words for each icon, since an icon stands for one
 * thing to do. What a button does in a sentence is its tooltip.
 */
namespace toToolbarLabels
{
    /** The label that goes with an icon; empty for a name that is not an icon. */
    QString label(const QString &iconName);

    /** The words a button shows: the text the action was given for it if
     * that is one or two words, else the label of its icon, else the first
     * two words of the text. */
    QString shown(const QString &iconText, const QString &iconName);
}
