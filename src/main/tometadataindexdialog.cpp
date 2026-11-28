
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "main/tometadataindexdialog.h"

#include "core/toconnection.h"
#include "core/tometadataindexer.h"

#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QLocale>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressBar>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QVBoxLayout>

toMetadataIndexDialog::toMetadataIndexDialog(toConnection &connection, QWidget *parent)
    : QDialog(parent)
    , m_indexer(toMetadataIndexer::of(connection))
{
    setWindowTitle(tr("Local Index"));
    QVBoxLayout *layout = new QVBoxLayout(this);

    QLabel *about = new QLabel(tr("The local index holds the structure of the schemas below - objects, columns, keys, indexes, "
                                  "the parameters of procedures and functions, comments - and no data. "
                                  "Completion and the assistant read from it instead of asking the database."), this);
    about->setWordWrap(true);
    layout->addWidget(about);

    QFormLayout *form = new QFormLayout;
    form->addRow(tr("Connection:"), new QLabel(connection.description(false), this));
    m_file = new QLabel(this);
    m_file->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_file->setWordWrap(true);
    form->addRow(tr("File:"), m_file);
    m_state = new QLabel(this);
    m_state->setWordWrap(true);
    form->addRow(tr("State:"), m_state);
    layout->addLayout(form);

    layout->addWidget(new QLabel(tr("Schemas, besides %1:").arg(m_indexer.ownSchema()), this));
    QHBoxLayout *schemas = new QHBoxLayout;
    m_schemas = new QListWidget(this);
    m_schemas->setToolTip(tr("Schemas of other users to index too. Only what you may see of them is read."));
    schemas->addWidget(m_schemas);
    QVBoxLayout *schemaButtons = new QVBoxLayout;
    m_add = new QPushButton(tr("&Add..."), this);
    m_remove = new QPushButton(tr("&Remove"), this);
    schemaButtons->addWidget(m_add);
    schemaButtons->addWidget(m_remove);
    schemaButtons->addStretch();
    schemas->addLayout(schemaButtons);
    layout->addLayout(schemas);

    m_never = new QCheckBox(tr("Do not ask to build an index when connecting to this database as this user"), this);
    layout->addWidget(m_never);

    m_step = new QLabel(this);
    layout->addWidget(m_step);
    m_progress = new QProgressBar(this);
    layout->addWidget(m_progress);

    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_build = buttons->addButton(tr("&Build index"), QDialogButtonBox::ActionRole);
    m_delete = buttons->addButton(tr("&Delete index"), QDialogButtonBox::DestructiveRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_add, &QPushButton::clicked, this, &toMetadataIndexDialog::addSchema);
    connect(m_remove, &QPushButton::clicked, this, &toMetadataIndexDialog::removeSchema);
    connect(m_build, &QPushButton::clicked, this, &toMetadataIndexDialog::build);
    connect(m_delete, &QPushButton::clicked, this, &toMetadataIndexDialog::remove);
    connect(m_never, &QCheckBox::toggled, this, [this](bool on)
    {
        m_indexer.setNeverAsk(on);
    });
    connect(m_schemas, &QListWidget::itemSelectionChanged, this, &toMetadataIndexDialog::update);
    connect(&m_indexer, &toMetadataIndexer::changed, this, &toMetadataIndexDialog::update);
    connect(&m_indexer, &toMetadataIndexer::finished, this, &toMetadataIndexDialog::update);
    connect(&m_indexer, &toMetadataIndexer::progress, this, [this](int done, int total, const QString &what)
    {
        m_progress->setRange(0, qMax(total, 1));
        m_progress->setValue(done);
        m_step->setText(what);
        update();
    });

    m_schemas->addItems(m_indexer.extraSchemas());
    m_never->setChecked(m_indexer.neverAsk());
    update();
    resize(560, 460);
}

void toMetadataIndexDialog::update()
{
    const bool known = m_indexer.identified(), busy = m_indexer.busy();
    const toMetadataIndex *index = m_indexer.index();
    const bool there = index && !index->schemas().isEmpty();

    m_file->setText(known ? QDir::toNativeSeparators(m_indexer.file()) : tr("not known yet: the database has not answered"));
    QString state;
    if (busy)
        state = tr("Being read from the database...");
    else if (!there)
        state = tr("There is no index.");
    else
    {
        state = tr("%1 indexed, %2.").arg(index->schemas().join(", "), QLocale().formattedDataSize(index->fileSize()));
        const QDateTime built = QDateTime::fromString(index->note("built"), Qt::ISODate);
        const QDateTime checked = QDateTime::fromString(index->note("checked"), Qt::ISODate);
        if (built.isValid())
            state += " " + tr("Built %1.").arg(QLocale().toString(built, QLocale::ShortFormat));
        if (checked.isValid() && checked > built)
            state += " " + tr("Last checked for changes %1.").arg(QLocale().toString(checked, QLocale::ShortFormat));
    }
    const QString result = m_indexer.lastResult().isEmpty() && index ? index->note("result") : m_indexer.lastResult();
    if (!busy && !result.isEmpty())
        state += "\n" + result;
    m_state->setText(state);

    m_progress->setVisible(busy);
    m_step->setVisible(busy);
    m_build->setText(there ? tr("Re&build index") : tr("&Build index"));
    m_build->setEnabled(known && !busy);
    m_delete->setEnabled(known && !busy && index);
    m_add->setEnabled(known && !busy);
    m_remove->setEnabled(known && !busy && m_schemas->currentItem());
    m_never->setEnabled(known);
}

void toMetadataIndexDialog::storeSchemas()
{
    QStringList schemas;
    for (int i = 0; i < m_schemas->count(); ++i)
        schemas << m_schemas->item(i)->text();
    m_indexer.setExtraSchemas(schemas);
    // what is new is read, what was taken off the list is taken out
    if (m_indexer.index() && !m_indexer.index()->schemas().isEmpty())
        m_indexer.refresh();
}

void toMetadataIndexDialog::addSchema()
{
    bool ok = false;
    QString schema = QInputDialog::getText(this, tr("Add a schema"),
                                           tr("Schema to index too. Write a name in double quotes to keep its case."),
                                           QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || schema.isEmpty())
        return;
    if (schema.size() > 1 && schema.startsWith('"') && schema.endsWith('"'))
        schema = schema.mid(1, schema.size() - 2);
    else
        schema = schema.toUpper();
    if (schema == m_indexer.ownSchema() || !m_schemas->findItems(schema, Qt::MatchExactly).isEmpty())
        return;
    m_schemas->addItem(schema);
    storeSchemas();
}

void toMetadataIndexDialog::removeSchema()
{
    delete m_schemas->currentItem();
    storeSchemas();
}

void toMetadataIndexDialog::build()
{
    m_indexer.build();
    update();
}

void toMetadataIndexDialog::remove()
{
    if (QMessageBox::question(this, tr("Delete index"),
                              tr("Delete the local index of this connection? Completion and the assistant will ask the database again."))
            != QMessageBox::Yes)
        return;
    m_indexer.remove();
}
