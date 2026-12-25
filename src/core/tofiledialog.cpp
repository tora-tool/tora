// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tofiledialog.h"

#include <QCoreApplication>

namespace
{
    // the desktop's dialogs allowed while one file dialog is open
    class NativeAllowed
    {
        public:
            NativeAllowed()
                : m_was(QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs))
            {
                QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
            }
            ~NativeAllowed()
            {
                QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, m_was);
            }
        private:
            const bool m_was;
    };
}

QString TOFileDialog::getOpenFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                                      QString *selectedFilter, QFileDialog::Options options)
{
    NativeAllowed allowed;
    return QFileDialog::getOpenFileName(parent, caption, dir, filter, selectedFilter, options);
}

QString TOFileDialog::getSaveFileName(QWidget *parent, const QString &caption, const QString &dir, const QString &filter,
                                      QString *selectedFilter, QFileDialog::Options options)
{
    NativeAllowed allowed;
    return QFileDialog::getSaveFileName(parent, caption, dir, filter, selectedFilter, options);
}

QString TOFileDialog::getExistingDirectory(QWidget *parent, const QString &caption, const QString &dir,
                                           QFileDialog::Options options)
{
    NativeAllowed allowed;
    return QFileDialog::getExistingDirectory(parent, caption, dir, options);
}
