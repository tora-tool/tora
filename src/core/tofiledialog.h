// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tora_export.h"

#include <QFileDialog>

// The file dialogs of QFileDialog, the desktop's own where it has them. On
// Linux TOra's message boxes are kept Qt's own (main.cpp): a desktop's box is
// out of reach of the assistant's gate and of toQuestion. These calls let the
// desktop's dialogs through for the one dialog they open.
class TORA_EXPORT TOFileDialog
{
    public:
        static QString getOpenFileName(QWidget *parent = nullptr, const QString &caption = QString(),
                                       const QString &dir = QString(), const QString &filter = QString(),
                                       QString *selectedFilter = nullptr, QFileDialog::Options options = {});
        static QString getSaveFileName(QWidget *parent = nullptr, const QString &caption = QString(),
                                       const QString &dir = QString(), const QString &filter = QString(),
                                       QString *selectedFilter = nullptr, QFileDialog::Options options = {});
        static QString getExistingDirectory(QWidget *parent = nullptr, const QString &caption = QString(),
                                            const QString &dir = QString(),
                                            QFileDialog::Options options = QFileDialog::ShowDirsOnly);
};
