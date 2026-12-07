// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#pragma once

#include "debugger/todebugcall.h"
#include "debugger/todebugtypes.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QTableWidget;

/** Asks for the values a debug run calls a routine with, and shows the
 * block that does it, which the user may change before the run.
 * (docs/DEBUGGER-PLAN.md, "Interface")
 *
 * A value is typed as text: numbers as written, dates and timestamps as
 * YYYY-MM-DD HH24:MI:SS[.FF], BOOLEAN as TRUE or FALSE, RAW and BLOB in hex.
 * An empty value is NULL. A parameter with a default may be left to it, and
 * is then not passed at all. Records, collections and objects get a
 * variable in the block for the user to fill there.
 *
 * What was given is remembered per routine and overload (QSettings
 * Debugger/Calls/<owner.package.routine>), the block too once the user has
 * changed it.
 */
class toDebugCallDialog : public QDialog
{
    Q_OBJECT

public:
    toDebugCallDialog(const QList<toDebugRoutine> &routines, QWidget *parent = nullptr);

    /** What to run, valid after the dialog was accepted */
    toDebugCall call() const;
    /** The names to show for the values given back: the bind's name to the
     * parameter's ("P_NOTE") or "return value"
     */
    QMap<QString, QString> resultNames() const;

    /** The routine's name as shown and as the settings key holds it */
    static QString routineText(const toDebugRoutine &routine);

    void accept() override;

private:
    void showOverload(int index);
    void remake();
    QStringList omitted() const;
    QString settingsGroup() const;
    void remember() const;
    const toDebugRoutine &routine() const;

    QList<toDebugRoutine> m_routines;
    int m_overload = 0;
    QComboBox *m_overloads = nullptr;
    QTableWidget *m_grid = nullptr;
    QPlainTextEdit *m_block = nullptr;
    QLabel *m_blockNote = nullptr;
    bool m_blockChanged = false;
    bool m_remaking = false;
};
