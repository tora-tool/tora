// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/tosubstitution.h"

class QWidget;

/** The questions substitution variables ask (core/tosubstitution.h): one
 * window with a field for each name a statement needs, and the question of
 * an ACCEPT. The window is named "substitutionDialog", its fields
 * "substitution_<NAME>". */
namespace toSubstitutionAsk
{
    /** Asks for the names; false when the user backed out. What was answered
     * is remembered in state and offered the next time. */
    bool values(QWidget *parent, const QList<toSubstitution::Wanted> &wanted, toSubstitution::State &state, QMap<QString, QString> &values);

    /** Asks the question of an ACCEPT; false when the user backed out. */
    bool accept(QWidget *parent, const toSubstitution::Command &command, QString &value);
}
