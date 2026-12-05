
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

#include "editor/tomodeleditor.h"
#include "core/toicons.h"
#include "core/toglobalevent.h"
#include "core/tomainwindow.h"
#include "core/toqvalue.h"
#include "widgets/toscintilla.h"
#include "editor/tosqltext.h"

#include <QtGui/QKeyEvent>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QtCore/QSettings>
#include <QtCore/QAbstractItemModel>
#include <QCheckBox>
#include <QAction>


void toModelEditor::openFile()
{
    Editor->editOpen();
}

void toModelEditor::saveFile()
{
    QVariant const &data = Model->data(Current, Qt::UserRole);
    if (data.typeId() >= QMetaType::User)
    {
        QString fn;
        fn = Utils::toSaveFilename(QString(), QString(), this);
        QFile file(fn);
        if (!file.open(QIODevice::WriteOnly))
        {
            TOMessageBox::warning(
                toMainWindow::lookup(),
                QT_TRANSLATE_NOOP("toWriteFile", "File error"),
                QT_TRANSLATE_NOOP("toWriteFile", QString("Couldn't open %1 for writing")
                                  .arg(fn).toLatin1().constData())); // TODO test this in MSVC
            return;
        }
        offset = 0;
        bool retval = Utils::toWriteLargeFile(file, *this, /*progressbar*/false, /*parent*/this);
        if (retval)
            toGlobalEventSingle::Instance().addRecentFile(fn);
    }
    else
    {
        Editor->editSave(true);
    }
};

QByteArray toModelEditor::nextData() const
{
    QVariant const &data = Model->data(Current, Qt::UserRole);
    if (data.typeId() >= QMetaType::User)
    {
        toQValue::complexType *i = data.value<toQValue::complexType*>();
        QByteArray a = i->read(offset);
        offset += a.size();
        return a;
    }
    else
    {
        return QByteArray();
    }
}

toModelEditor::toModelEditor(QWidget *parent,
                             QAbstractItemModel *model,
                             QModelIndex current,
                             bool sql,
                             bool modal) : QDialog(parent),
    Current(current),
    Model(model)
{
    setModal(modal);

    setWindowTitle("Memo Editor");

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);
    setLayout(vbox);

    Toolbar = Utils::toAllocBar(this, tr("Memo Editor"));
    vbox->addWidget(Toolbar);

    if (sql)
        Editor = new toModelEditor::toModelSQL(this);
    else
        Editor = new toModelEditor::toModelText(this);
    vbox->addWidget(Editor);

    Editable = Model->flags(Current) & Qt::ItemIsEditable;
    Editor->setReadOnly(!Editable);
    if (!Editable)
    {
        // why nothing can be typed here
        setWindowTitle(tr("Memo Editor (read-only)"));
        QLabel *hint = new QLabel(tr("Read-only: this value cannot be changed here. "
                                     "The rows of a table are edited on the Data tab of the Schema Browser."), this);
        hint->setObjectName("memoReadOnlyHint");
        hint->setWordWrap(true);
        hint->setContentsMargins(6, 4, 6, 4);
        vbox->insertWidget(1, hint);
    }
    Editor->installEventFilter(this);
    Editor->setFocus();
    Editor->setWordWrap(true);

    QDialogButtonBox * buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, Qt::Horizontal, this);
    vbox->addWidget(buttonBox);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QWidget::close);

    if (Editable)
    {
        Toolbar->addAction(toIcons::icon("commit"),
                           tr("Save changes"),
                           this,
                           &toModelEditor::store);

        Toolbar->addSeparator();

        Toolbar->addAction(toIcons::icon("fileopen"),
                           tr("Open file"),
                           this,
                           &toModelEditor::openFile);

        Toolbar->addAction(toIcons::icon("filesave"),
                           tr("Save file"),
                           this,
                           &toModelEditor::saveFile);

        Toolbar->addSeparator();

        QAction *act =
            Toolbar->addAction(toIcons::icon("cut"),
                               tr("Cut to clipboard"),
                               Editor,
                               &QsciScintilla::cut);

        connect(Editor,
                &QsciScintilla::copyAvailable,
                act,
                &QAction::setEnabled);
        act->setEnabled(false);
    }
    else
    {
        // it writes the value to a file: "Save changes" promised an edit
        // that a read-only value cannot have
        Toolbar->addAction(toIcons::icon("filesave"),
                           tr("Save to file"),
                           this,
                           &toModelEditor::saveFile);
        Toolbar->addSeparator();
    }

    QAction *act =
        Toolbar->addAction(toIcons::icon("copy"),
                           tr("Copy to clipboard"),
                           Editor,
                           &toScintilla::copy);
    connect(Editor,
            &QsciScintilla::copyAvailable,
            act,
            &QAction::setEnabled);
    act->setEnabled(false);

    QAction * WordWrapAct = new QAction(toIcons::icon("wordwrap"),
                                        tr("Word Wrap"), Toolbar);
    WordWrapAct->setCheckable(true);
    WordWrapAct->setChecked(true);
    connect(WordWrapAct, &QAction::toggled, Editor, &toScintilla::setWordWrap);
    Toolbar->addAction(WordWrapAct);

    if (Editable)
    {
        Toolbar->addAction(toIcons::icon("paste"),
                           tr("Paste from clipboard"),
                           Editor,
                           &toScintilla::paste);
    }

    Toolbar->addSeparator();

    Toolbar->addAction(toIcons::icon("rewind"),
                       tr("First column"),
                       this,
                       &toModelEditor::firstColumn);

    Toolbar->addAction(toIcons::icon("previous"),
                       tr("Previous column"),
                       this,
                       &toModelEditor::previousColumn);

    Toolbar->addAction(toIcons::icon("next"),
                       tr("Next column"),
                       this,
                       &toModelEditor::nextColumn);

    Toolbar->addAction(toIcons::icon("forward"),
                       tr("Last column"),
                       this,
                       &toModelEditor::lastColumn);

    Toolbar->addSeparator();

    NullCheck = new QCheckBox(tr("NULL"), Toolbar);
    NullCheck->setToolTip(tr("Set the value to NULL"));
    Toolbar->addWidget(NullCheck);
    connect(NullCheck, &QAbstractButton::toggled, this, &toModelEditor::setNull);
    NullCheck->setEnabled(!Editor->isReadOnly());
    NullCheck->setFocusPolicy(Qt::StrongFocus);

    Label = new QLabel(Toolbar);
    Label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    Label->setSizePolicy(QSizePolicy(QSizePolicy::MinimumExpanding,
                                     QSizePolicy::Minimum));
    Toolbar->addWidget(Label);

    readSettings();

    connect(this, &QDialog::finished, this, &toModelEditor::writeSettings);

    changePosition(Current);
    if (!modal)
        show();
}

bool toModelEditor::eventFilter(QObject *obj, QEvent *event)
{
    if (obj != Editor)
        return false;
    if(event->type() == QEvent::KeyPress)
    {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        if(keyEvent->key() == Qt::Key_Escape || keyEvent->key() == Qt::Key_Return)
        {
            close();
            return true; // mark the event as handled
        }
    }
    return false;
}

void toModelEditor::readSettings()
{
    QSettings settings;
    settings.beginGroup("memoEditor");
    resize(settings.value("size", QSize(400, 300)).toSize());
}

void toModelEditor::writeSettings() const
{
    QSettings settings;
    settings.beginGroup("memoEditor");
    settings.setValue("size", size());
}

void toModelEditor::setText(const QString &str)
{
    Editor->setText(str);
    NullCheck->setChecked(str.isNull());
    Editor->setModified(false);
}

void toModelEditor::setNull(bool nul)
{
    Editor->setModified(true);
    Editor->setDisabled(nul);
}

void toModelEditor::store()
{
    if (Editor->isReadOnly())
        return;
    if (Editor->isModified())
    {
        if (!Editor->isEnabled())
            Model->setData(Current, QVariant(QString()));
        else
            Model->setData(Current, Editor->text());
    }
    accept();
}

void toModelEditor::changePosition(QModelIndex index)
{
    Current = index;
	try
	{
		QVariant const &data = Model->data(Current, Qt::UserRole);
		if (data.typeId() >= QMetaType::User && data.canConvert<toQValue::complexType*>())
		{
			toQValue::complexType *i = data.value<toQValue::complexType*>();
			setText(i->editData());
			return;
		}

		if (Editable)
			setText(Model->data(Current, Qt::EditRole).toString());
		else
		{
			setText(Model->data(Current, Qt::DisplayRole).toString());
		}
	}
	TOCATCH
}

void toModelEditor::firstColumn()
{
    QModelIndex index = Model->index(Current.row(), 1);
    changePosition(index);
    Label->setText("<B>" + Model->headerData(index.column(), Qt::Horizontal).toString() + "</B>");
}

void toModelEditor::previousColumn()
{
    if (Current.column() <= 1)
        return;

    QModelIndex index = Model->index(Current.row(), Current.column() - 1);
    changePosition(index);
    Label->setText("<B>" + Model->headerData(index.column(), Qt::Horizontal).toString() + "</B>");
}

void toModelEditor::nextColumn()
{
    if (Current.column() >= Model->columnCount() - 1)
    {
        printf("ignore\n");
        return;
    }

    QModelIndex index = Model->index(Current.row(), Current.column() + 1);
    changePosition(index);
    Label->setText("<B>" + Model->headerData(index.column(), Qt::Horizontal).toString() + "</B>");
}

void toModelEditor::lastColumn()
{
    QModelIndex index = Model->index(Current.row(), Model->columnCount() - 1);
    changePosition(index);
    Label->setText("<B>" + Model->headerData(index.column(), Qt::Horizontal).toString() + "</B>");
}
