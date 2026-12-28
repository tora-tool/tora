#include "shortcuteditor/shortcuteditordialog.h"
#include "core/tofiledialog.h"
#include "core/toquestion.h"
#include "shortcuteditor/shortcutmodel.h"

/*
For general Sqliteman copyright and licensing information please refer
to the COPYING file provided with the program. Following this notice may exist
a copyright and/or license notice that predates the release of Sqliteman
for which a new license (GPL+exception) is in place.
*/
#include <QMessageBox>
#include <QFileDialog>
#include <QtCore/QTextStream>
#include <QtCore/QXmlStreamReader>

ShortcutEditorDialog::ShortcutEditorDialog(QWidget * parent)
    : QDialog(parent)
{
    setupUi(this);

    model = new ShortcutModel();
    tableView->setModel(model);
    tableView->resizeColumnsToContents();

    connect(removeAllButton, &QAbstractButton::clicked, this, &ShortcutEditorDialog::removeAllButton_clicked);
    connect(removeButton, &QAbstractButton::clicked, this, &ShortcutEditorDialog::removeButton_clicked);
    connect(addButton, &QAbstractButton::clicked, this, &ShortcutEditorDialog::addButton_clicked);
    connect(model, &ShortcutModel::keysNotUnique, this, &ShortcutEditorDialog::keysNotUnique);
    connect(buttonBox, &QDialogButtonBox::accepted, this, &ShortcutEditorDialog::acceptDialog);

    connect(exportButton, &QAbstractButton::clicked, this, &ShortcutEditorDialog::exportButton_clicked);
    connect(importButton, &QAbstractButton::clicked, this, &ShortcutEditorDialog::importButton_clicked);
}

ShortcutEditorDialog::~ShortcutEditorDialog()
{
}

void ShortcutEditorDialog::removeAllButton_clicked()
{
    model->removeRows(0, model->rowCount());
}

void ShortcutEditorDialog::removeButton_clicked()
{
    model->removeRows(tableView->currentIndex().row(), 1);
}

void ShortcutEditorDialog::addButton_clicked()
{
    model->insertRow();
}

void ShortcutEditorDialog::keysNotUnique(QString value)
{
    QMessageBox::warning(this, tr("Shortcut Error"),
                         tr("The value you entered as a key (%1) is not unique. Enter another one, please.").arg(value));
}

void ShortcutEditorDialog::acceptDialog()
{
    for (const auto values = model->values(); const QPair<QString, QString> &p : values)
    {
        if (p.first.isEmpty())
        {
            QMessageBox box(QMessageBox::Question, tr("Shortcut Error"),
                            tr("Some of key values are empty. These items will be lost. Do you want to return to the shortcut editor to fix it?"),
                            QMessageBox::Yes | QMessageBox::No, this);
            box.setDefaultButton(QMessageBox::Yes);
            // here No is the answer that loses something, and Escape goes back
            box.setEscapeButton(QMessageBox::Yes);
            toQuestion::destroys(box.button(QMessageBox::No));
            if (toQuestion::exec(&box) == QMessageBox::Yes)
                return;
        }
    }
    model->saveValues();
    accept();
}

void ShortcutEditorDialog::exportButton_clicked()
{
    QString fileName = TOFileDialog::getSaveFileName(this, tr("Save Shortcuts"),
                       QDir::currentPath(), tr("Sqliteman Shortcuts XML (*.xml);;All Files (*)"));
    if (fileName.isEmpty())
        return;

    QFile file(fileName);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, tr("Export Error"), tr("Cannot open file %1 for writting.").arg(fileName));
        return;
    }

    QXmlStreamWriter xml(&file);
    xml.writeStartDocument();
    xml.writeStartElement("sqliteman-shortcuts");

    for (const auto values = model->values(); const QPair<QString, QString> &p : values)
    {
        xml.writeStartElement("pair");
        xml.writeAttribute("key", p.first);
        xml.writeAttribute("value", p.second);
        xml.writeEndElement();
    }
    xml.writeEndElement(); //"sqliteman-shortcuts"
    xml.writeEndDocument();

    file.close();
}

void ShortcutEditorDialog::importButton_clicked()
{
    QString fileName = TOFileDialog::getOpenFileName(this, tr("Load Shortcuts"),
                       QDir::currentPath(), tr("Sqliteman Shortcuts XML (*.xml);;All Files (*)"));
    if (fileName.isEmpty())
        return;

    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        QMessageBox::warning(this, tr("Load Error"), tr("Cannot open file %1 for reading.").arg(fileName));
        return;
    }

    QXmlStreamReader xml(&file);
    bool isXML = false;

    while (!xml.atEnd())
    {
        xml.readNext();
        if (xml.isStartElement())
        {
            if (xml.name() == QLatin1String("sqliteman-shortcuts"))
                isXML = true;
            if (isXML && xml.name() == QLatin1String("pair"))
            {
                model->insertRow(xml.attributes().value("key").toString(),
                                 xml.attributes().value("value").toString());
            }
        }
    }
    if (xml.error() && xml.error() != QXmlStreamReader::PrematureEndOfDocumentError)
    {
//         qWarning() << "XML ERROR:" << xml.lineNumber() << ": " << xml.errorString();
    }

    file.close();
}
