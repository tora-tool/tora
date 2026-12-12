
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

#include "core/toxlsxwriter.h"
#include "widgets/toresultlistformat.h"
#include "core/utils.h"
#include "core/tolistviewformatter.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QtCore/QSettings>

toResultListFormat::toResultListFormat(QWidget *parent, DialogType type, const char *name)
    : QDialog(parent)
    , Type(type)
{
    using namespace ToConfiguration;

    setupUi(this);
    // every change of the format, also one not made by a click (the
    // assistant's tools, the keys): with "activated" only, the CSV box stayed
    // greyed after such a change
    connect(formatCombo, &QComboBox::currentIndexChanged, this, &toResultListFormat::formatChanged);
    setModal(true);

    // One dialog for both: "Copy As" opens it set to the clipboard, "Export"
    // set to a file, and either can be changed here (as Toad's Export Dataset)
    clipboardRadio->setChecked(type != TypeExport);
    fileRadio->setChecked(type == TypeExport);
    connect(clipboardRadio, &QRadioButton::toggled, this, &toResultListFormat::destinationChanged);

    delimiterEdit->setText(toConfigurationNewSingle::Instance().option(Exporter::CsvDelimiter).toString());
    separatorEdit->setText(toConfigurationNewSingle::Instance().option(Exporter::CsvSeparator).toString());

    showDestination();
}

void toResultListFormat::destinationChanged()
{
    Type = fileRadio->isChecked() ? TypeExport : TypeCopy;
    showDestination();
}

void toResultListFormat::showDestination()
{
    using namespace ToConfiguration;
    const bool file = Type == TypeExport;

    formatCombo->clear();
    formatCombo->addItem(tr("Text"));
    formatCombo->addItem(tr("Tab delimited"));
    formatCombo->addItem(tr("CSV"));
    formatCombo->addItem(tr("HTML"));
    formatCombo->addItem(tr("SQL"));
    // the two that Excel opens, for a file only: the workbook where TOra can write it
    if (file)
    {
        formatCombo->addItem(tr("XML spreadsheet (.xml)"));
        if (toXlsxWriter::available())
            formatCombo->addItem(tr("Excel workbook (.xlsx)"));
    }

    // Each destination keeps its own choices. With one set for both, "Include
    // Row Numbers" of an export put the numbers into every copy made after
    // it, and a copy as text made the next export a text file.
    QSettings own;
    int num = toConfigurationNewSingle::Instance().option(Global::DefaultListFormatInt).toInt();
    bool useColumnHeaders = toConfigurationNewSingle::Instance().option(Global::ClipboardCHeadersBool).toBool();
    bool useRowHeaders = toConfigurationNewSingle::Instance().option(Global::ClipboardRHeadersBool).toBool();
    if (file)
    {
        num = own.value("Export/Format", num).toInt();
        useColumnHeaders = own.value("Export/ColumnHeaders", true).toBool();
        useRowHeaders = own.value("Export/RowNumbers", false).toBool();
    }
    csvByteOrderMarkCheck->setChecked(own.value("Export/CsvByteOrderMark", true).toBool());
    // the format used last may be one this destination does not offer
    if (num < 0 || num >= formatCombo->count())
        num = 0;
    formatCombo->setCurrentIndex(num);
    formatChanged(num);
    includeColumnHeaderCheck->setChecked(useColumnHeaders);
    includeRowHeaderCheck->setChecked(useRowHeaders);

    // a copy starts from what is selected, a file from everything
    (file ? allRowsRadio : selectedRowsRadio)->setChecked(true);
    (file ? allColumnsRadio : selectedColumnsRadio)->setChecked(true);
}

toExportSettings toResultListFormat::exportSettings()
{
    toExportSettings::RowExport r;
    toExportSettings::ColumnExport c;

    if (selectedRowsRadio->isChecked()) r = toExportSettings::RowsSelected;
    else if (displayedRowsRadio->isChecked()) r = toExportSettings::RowsDisplayed;
    else r = toExportSettings::RowsAll;

    if (selectedColumnsRadio->isChecked()) c = toExportSettings::ColumnsSelected;
    else c = toExportSettings::ColumnsAll;


    toExportSettings settings(r,
                              c,
                              formatCombo->currentIndex(),
                              includeRowHeaderCheck->isChecked(),
                              includeColumnHeaderCheck->isChecked(),
                              separatorEdit->text(),
                              delimiterEdit->text());
    settings.byteOrderMark = Type == TypeExport && formatCombo->currentIndex() == 2 && csvByteOrderMarkCheck->isChecked();
    return settings;
}

toExportSettings toResultListFormat::plaintextCopySettings()
{
    return toExportSettings(toExportSettings::RowsSelected,
                            toExportSettings::ColumnsSelected,
                            0,
                            toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ClipboardRHeadersBool).toBool(),
                            toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ClipboardCHeadersBool).toBool(),
                            "",
                            "");
}

void toResultListFormat::formatChanged(int pos)
{
    separatorEdit->setEnabled(pos == 2);
    delimiterEdit->setEnabled(pos == 2);
    csvByteOrderMarkCheck->setEnabled(pos == 2 && Type == TypeExport);
}


void toResultListFormat::accept()
{
    if (Type == TypeExport)
    {
        QSettings own;
        own.setValue("Export/Format", formatCombo->currentIndex());
        own.setValue("Export/ColumnHeaders", includeColumnHeaderCheck->isChecked());
        own.setValue("Export/RowNumbers", includeRowHeaderCheck->isChecked());
        own.setValue("Export/CsvByteOrderMark", csvByteOrderMarkCheck->isChecked());
    }
    else
    {
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DefaultListFormatInt, formatCombo->currentIndex());
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ClipboardCHeadersBool, includeColumnHeaderCheck->isChecked());
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ClipboardRHeadersBool, includeRowHeaderCheck->isChecked());
    }

    QDialog::accept();
}
