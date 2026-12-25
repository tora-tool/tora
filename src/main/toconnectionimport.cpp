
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "main/toconnectionimport.h"
#include "core/tofiledialog.h"

#include "core/toconnectionmodel.h"

#include "migratetool/sqldeveloper.h"
#include "migratetool/squirrelsql.h"
#include "migratetool/tora3.h"
#include "main/toconnectionexport.h"

#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>

toConnectionImport::toConnectionImport(QWidget * parent)
    : QDialog(parent)
{
    setupUi(this);
    m_tool = toConnectionImport::None;
    toolComboBox->addItem("None", toConnectionImport::None);
    toolComboBox->addItem(tr("TOra connections file"), toConnectionImport::ToraFile);
    toolComboBox->addItem("TOra (1.3.x)",
                          toConnectionImport::Tora3);
    toolComboBox->addItem("Oracle SQL Developer (1.5)",
                          toConnectionImport::OracleSQLDeveloper);
    toolComboBox->addItem("SquirrelSQL (2.6.x)",
                          toConnectionImport::SquirrelSQL);

    toolComboBox_changed(0);

    availableModel = new toConnectionModel();

    tableView->setModel(availableModel);

    connect(toolComboBox, &QComboBox::currentIndexChanged, this, &toConnectionImport::toolComboBox_changed);
    connect(runButton, &QAbstractButton::clicked, this, &toConnectionImport::refreshAvailable);
}

void toConnectionImport::toolComboBox_changed(int ix)
{
    m_tool = (ToolUsed)toolComboBox->itemData(ix).toInt();
    if (m_tool == toConnectionImport::OracleSQLDeveloper)
        notificationLabel->setText(tr("Import connections from an XML file.\n"
                                      "No passwords or options are imported."));
    else if (m_tool == toConnectionImport::SquirrelSQL)
        notificationLabel->setText(tr("Import connections from tool config directory."));
    else if (m_tool == toConnectionImport::Tora3)
        notificationLabel->setText(tr("Import connections from ~/.torarc"));
    else if (m_tool == toConnectionImport::ToraFile)
        notificationLabel->setText(tr("Import connections from a file written by Export Connections.\n"
                                      "Its passwords come along if it was written with a primary password."));
    else
        notificationLabel->setText(tr("Select one of tools available.\n"
                                      "Connections could require manual changes after importing."));
}

void toConnectionImport::refreshAvailable()
{
    if (m_tool == toConnectionImport::None)
    {
        QMessageBox::information(this, "TOra",
                                 "Please select an import tool first.");
        return;
    }
    if (m_tool == toConnectionImport::OracleSQLDeveloper)
        availableModel->setupData(MigrateTool::sqlDeveloper(this));
    else if (m_tool == toConnectionImport::SquirrelSQL)
        availableModel->setupData(MigrateTool::squirrelSql(this));
    else if (m_tool == toConnectionImport::Tora3)
        availableModel->setupData(MigrateTool::tora3(this));
    else if (m_tool == toConnectionImport::ToraFile)
    {
        const QString fileName = TOFileDialog::getOpenFileName(this, tr("Import Connections"), QString(), tr("TOra connections file (*.json);;All files (*)"));
        if (fileName.isEmpty())
            return;
        QList<toConnectionOptions> found;
        QString said;
        const QString problem = toConnectionExport::read(fileName, [this](bool again)
        {
            return QInputDialog::getText(this, tr("Import Connections"),
                                         again ? tr("That is not the primary password the file was written with.\n"
                                                    "Primary password (leave empty to import without the passwords):")
                                         : tr("The file holds passwords, encrypted with a primary password.\n"
                                              "Primary password (leave empty to import without the passwords):"),
                                         QLineEdit::Password);
        }, &found, &said);
        if (!problem.isEmpty())
        {
            QMessageBox::warning(this, tr("Import Connections"), problem);
            return;
        }
        QMap<int, toConnectionOptions> list;
        for (int i = 0; i < found.size(); ++i)
            list.insert(i, found.at(i));
        availableModel->setupData(list);
        notificationLabel->setText(said);
    }

    tableView->resizeColumnsToContents();
}
