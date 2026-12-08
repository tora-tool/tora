// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "debugger/todebugtypes.h"

#include <QDialog>

class QCheckBox;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTimer;
class toConnection;
class toDebugSession;

/** Test Debugging: where the database is to connect back to for this
 * connection, and a test of both engines that says what is missing and how
 * it is put right. A test that passes makes the debugger use JDWP again
 * where it had fallen back to DBMS_DEBUG.
 */
class toDebugTestDialog : public QDialog
{
    Q_OBJECT

public:
    toDebugTestDialog(toConnection &connection, QWidget *parent);
    ~toDebugTestDialog() override;

    /** Starts the test, as the button does */
    void test();
    /** No test is running */
    bool idle() const
    {
        return m_probe == nullptr;
    }
    /** How the last test of each engine ended; false before one has */
    bool jdwpWorks() const
    {
        return m_jdwpWorks;
    }
    bool dbmsDebugWorks() const
    {
        return m_dbmsWorks;
    }

private:
    void save();
    void probe(bool jdwp);
    void probed(bool jdwp, const toDebugOutcome &outcome);
    void say(const QString &line);

    toConnection &m_connection;
    QLineEdit *m_host = nullptr;
    QSpinBox *m_firstPort = nullptr;
    QSpinBox *m_lastPort = nullptr;
    QCheckBox *m_own = nullptr;
    QPushButton *m_test = nullptr;
    QPlainTextEdit *m_result = nullptr;
    toDebugSession *m_probe = nullptr;
    QTimer *m_slow = nullptr;
    bool m_jdwpWorks = false;
    bool m_dbmsWorks = false;
};
