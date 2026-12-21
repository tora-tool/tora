// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtWidgets/QWidget>

class QCheckBox;
class QPlainTextEdit;

/** The program's log (core/tolog.h) as it is shown: its lines from the start
 * of the program on, and the switch of the PL/SQL debugger's log. The same
 * in the Logging panel and in the SQL Editor's Log tab. */
class toLogPane : public QWidget
{
    Q_OBJECT
public:
    explicit toLogPane(QWidget *parent = nullptr);

    QPlainTextEdit *lines() const { return Lines; }

protected:
    void showEvent(QShowEvent *event) override;

private:
    QCheckBox *Debugger;
    QPlainTextEdit *Lines;
};
