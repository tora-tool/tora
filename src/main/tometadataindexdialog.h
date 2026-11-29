// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

#pragma once

#include <QtWidgets/QDialog>

class toConnection;
class toMetadataIndexer;
class QCheckBox;
class QLabel;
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
        QLabel *m_file, *m_state, *m_step;
        QListWidget *m_schemas;
        QCheckBox *m_never;
        QProgressBar *m_progress;
        QPushButton *m_add, *m_remove, *m_build, *m_delete;
};
