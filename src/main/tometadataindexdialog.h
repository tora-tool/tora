// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtWidgets/QDialog>

class toConnection;
class toMetadataIndexer;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProgressBar;
class QPushButton;

/** The local index of a connection: what is in it, which schemas it is to
 * hold, and the buttons to build, rebuild and delete it. */
class toMetadataIndexDialog : public QDialog
{
        Q_OBJECT;
    public:
        toMetadataIndexDialog(toConnection &connection, QWidget *parent);

    private slots:
        void update();
        void addSchema();
        void removeSchema();
        void build();
        void remove();

    private:
        void storeSchemas();

        toMetadataIndexer &m_indexer;
        QLineEdit *m_file;
        QLabel *m_state, *m_step;
        void fitSize();
        QListWidget *m_schemas;
        QCheckBox *m_never;
        QProgressBar *m_progress;
        QPushButton *m_add, *m_remove, *m_build, *m_delete;
};
