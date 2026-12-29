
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
#include "core/toconnectionlife.h"
#include "core/utils.h"
#include "core/tojsonpretty.h"
#include "core/toquestion.h"
#include "core/toeditortheme.h"
#include "widgets/toresultmodeledit.h"
#include "widgets/toscintilla.h"
#include "editor/tosqltext.h"

#include <QtWidgets/QAbstractItemView>
#include <QtGui/QKeyEvent>
#include <QVBoxLayout>
#include <QDialogButtonBox>
#include <QtCore/QSettings>
#include <QtCore/QSaveFile>
#include <QtCore/QAbstractItemModel>
#include <QCheckBox>
#include <QtGui/QCloseEvent>
#include <QMessageBox>
#include <QAction>
#include <Qsci/qsciscintilla.h>
#include <Qsci/qscilexerjson.h>


void toModelEditor::openFile()
{
    Editor->editOpen();
}

void toModelEditor::saveFile()
{
    QVariant const &data = Model->data(Current, Qt::UserRole);
    if (data.typeId() >= QMetaType::User)
    {
        toQValue::complexType *value = data.value<toQValue::complexType*>();
        const QString fn = Utils::toSaveFilename(QString(), QString(), this);
        if (fn.isEmpty() || !value)
            return;
        // Written beside the file and put in its place when all of the value
        // is there: a read or a write that fails leaves the file that was.
        QSaveFile file(fn);
        QString problem;
        if (!file.open(QIODevice::WriteOnly))
            problem = file.errorString();
        else if (!value->readable())
            problem = tr("a value of type %1 is not written to a file").arg(value->dataTypeName());
        else
        {
            try
            {
                quint64 position = 0;
                while (problem.isEmpty())
                {
                    toTestBarrier::failAt("memo.save");
                    const QByteArray piece = value->readNext(position);
                    if (piece.isEmpty())
                        break;
                    if (file.write(piece) != piece.size())
                        problem = file.errorString();
                }
            }
            catch (const QString &error)
            {
                problem = error.simplified();
            }
            catch (...)
            {
                problem = tr("the value could not be read");
            }
            if (problem.isEmpty() && !file.commit())
                problem = file.errorString();
        }
        if (!problem.isEmpty())
        {
            file.cancelWriting();
            TOMessageBox::warning(this, tr("File error"),
                                  tr("The value was not saved to %1: %2.\nA file of that name that was there is as it was.").arg(fn, problem));
            return;
        }
        toGlobalEventSingle::Instance().addRecentFile(fn);
        Utils::toStatusMessage(tr("Saved to %1").arg(fn), false, false);
    }
    else
    {
        Editor->editSave(true);
    }
};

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
    // a grid switched to Read Only keeps its model's cells editable
    if (const QAbstractItemView *view = qobject_cast<QAbstractItemView*>(parent))
        if (view->editTriggers() == QAbstractItemView::NoEditTriggers)
            Editable = false;
    Editor->setReadOnly(!Editable);
    if (!Editable)
    {
        // why nothing can be typed here
        setWindowTitle(tr("Memo Editor (read-only)"));
        const bool bytes = Model->data(Current, Qt::UserRole).typeId() == QMetaType::QByteArray;
        QLabel *hint = new QLabel(bytes ? tr("Read-only: these are bytes, shown as hexadecimal digits. They are not edited as a text.")
                                  : tr("Read-only: this value cannot be changed here. "
                                       "The rows of a table are edited on the Data tab of the Schema Browser."), this);
        hint->setObjectName("memoReadOnlyHint");
        hint->setWordWrap(true);
        hint->setContentsMargins(6, 4, 6, 4);
        vbox->insertWidget(1, hint);
    }
    Editor->installEventFilter(this);
    Editor->setFocus();
    Editor->setWordWrap(true);

    // A value that is JSON can be read laid out: one member a line, folding
    // at each object and array. A view of its own, read-only: the editor
    // keeps the value as it is, and that is what is stored.
    JsonView = new QsciScintilla(this);
    JsonView->setObjectName("memoJson");
    JsonView->setReadOnly(true);
    JsonView->setUtf8(true);
    {
        const toEditorTheme::Colors colors = toEditorTheme::colors();
        QsciLexerJSON *lexer = new QsciLexerJSON(JsonView);
        lexer->setFont(Editor->font());
        lexer->setDefaultPaper(colors.paper);
        lexer->setPaper(colors.paper);
        lexer->setDefaultColor(colors.text);
        lexer->setColor(colors.text, QsciLexerJSON::Default);
        lexer->setColor(colors.text, QsciLexerJSON::Operator);
        if (toEditorTheme::isDark())
        {
            // the lexer's own colors are made for a white page
            lexer->setColor(QColor(0x9c, 0xdc, 0xfe), QsciLexerJSON::Property);
            lexer->setColor(QColor(0xce, 0x91, 0x78), QsciLexerJSON::String);
            lexer->setColor(QColor(0xce, 0x91, 0x78), QsciLexerJSON::UnclosedString);
            lexer->setColor(QColor(0xb5, 0xce, 0xa8), QsciLexerJSON::Number);
            lexer->setColor(QColor(0x56, 0x9c, 0xd6), QsciLexerJSON::Keyword);
            lexer->setColor(QColor(0xd7, 0xba, 0x7d), QsciLexerJSON::EscapeSequence);
            lexer->setColor(QColor(0xf4, 0x47, 0x47), QsciLexerJSON::Error);
        }
        JsonView->setLexer(lexer);
        JsonView->setMarginsBackgroundColor(colors.marginPaper);
        JsonView->setMarginsForegroundColor(colors.marginText);
        JsonView->setFoldMarginColors(colors.marginPaper, colors.marginPaper);
        JsonView->setCaretForegroundColor(colors.text);
    }
    JsonView->setMarginWidth(1, 0);
    JsonView->setFolding(QsciScintilla::BoxedTreeFoldStyle);
    JsonView->setWrapMode(QsciScintilla::WrapWord);
    JsonView->installEventFilter(this);
    JsonView->hide();
    vbox->addWidget(JsonView);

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

    // (of the view on screen: the editor or the JSON view)
    QAction *act =
        Toolbar->addAction(toIcons::icon("copy"),
                           tr("Copy to clipboard"),
                           this,
                           [this]()
    {
        if (JsonView->isVisible())
            JsonView->copy();
        else
            Editor->copy();
    });
    connect(Editor,
            &QsciScintilla::copyAvailable,
            act,
            &QAction::setEnabled);
    connect(JsonView,
            &QsciScintilla::copyAvailable,
            act,
            &QAction::setEnabled);
    act->setEnabled(false);

    QAction * WordWrapAct = new QAction(toIcons::icon("wordwrap"),
                                        tr("Word Wrap"), Toolbar);
    WordWrapAct->setCheckable(true);
    WordWrapAct->setChecked(true);
    connect(WordWrapAct, &QAction::toggled, Editor, &toScintilla::setWordWrap);
    connect(WordWrapAct, &QAction::toggled, JsonView, [this](bool wrap)
    {
        JsonView->setWrapMode(wrap ? QsciScintilla::WrapWord : QsciScintilla::WrapNone);
    });
    Toolbar->addAction(WordWrapAct);

    Toolbar->addSeparator();
    JsonAct = new QAction(tr("JSON"), Toolbar);
    JsonAct->setObjectName("memoJsonView");
    JsonAct->setCheckable(true);
    JsonAct->setEnabled(false);
    JsonAct->setToolTip(tr("Show the value as JSON, laid out: one member a line, "
                           "objects and arrays fold at the margin. Nothing of the value is changed."));
    connect(JsonAct, &QAction::triggered, this, [this](bool on)
    {
        // what the user chose is how the next JSON value opens
        QSettings settings;
        settings.setValue("memoEditor/jsonView", on);
        showJson(on);
    });
    Toolbar->addAction(JsonAct);
    JsonFoldAct = new QAction(tr("Fold"), Toolbar);
    JsonFoldAct->setObjectName("memoJsonFold");
    JsonFoldAct->setCheckable(true);
    JsonFoldAct->setEnabled(false);
    JsonFoldAct->setToolTip(tr("Fold every object and array below the first level, or unfold them all"));
    connect(JsonFoldAct, &QAction::triggered, this, &toModelEditor::foldJson);
    Toolbar->addAction(JsonFoldAct);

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
    if (obj != Editor && obj != JsonView)
        return false;
    if(event->type() == QEvent::KeyPress)
    {
        QKeyEvent *keyEvent = static_cast<QKeyEvent*>(event);
        // where the value can be changed Return is a line of the text
        const bool newLine = (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) && Editable && obj == Editor;
        if (!newLine && (keyEvent->key() == Qt::Key_Escape || keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter))
        {
            close();
            return true; // mark the event as handled
        }
    }
    return false;
}

// A changed value is not given up unasked
void toModelEditor::closeEvent(QCloseEvent *event)
{
    if (Editable && !Editor->isReadOnly() && changed() && result() != QDialog::Accepted)
    {
        QMessageBox box(QMessageBox::Question, tr("Keep the change?"),
                        tr("You changed this value. Put the change back into the cell?"),
                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
        box.setObjectName("memoDiscardQuestion");
        box.setProperty("assistantGate", true);   // the user's to answer
        box.setDefaultButton(QMessageBox::Save);
        box.setEscapeButton(QMessageBox::Cancel);
        const int answer = toQuestion::exec(&box);
        if (answer == QMessageBox::Cancel)
        {
            event->ignore();
            return;
        }
        if (answer == QMessageBox::Save)
        {
            store();
            event->accept();
            return;
        }
    }
    QDialog::closeEvent(event);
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
    WasNull = NullCheck->isChecked();
    Editor->setModified(false);
}

bool toModelEditor::jsonOffered() const
{
    return JsonAct->isEnabled();
}

bool toModelEditor::jsonShown() const
{
    return JsonAct->isChecked() && JsonAct->isEnabled();
}

QString toModelEditor::jsonText() const
{
    return JsonView->text();
}

void toModelEditor::offerJson(const QString &value)
{
    QString laid;
    const bool json = toJsonPretty::format(value, laid);
    JsonView->setReadOnly(false);
    JsonView->setText(json ? laid : QString());
    JsonView->setReadOnly(true);
    JsonAct->setEnabled(json);
    JsonFoldAct->setChecked(false);
    // A value that cannot be changed here is opened to be read: as JSON,
    // unless the user chose the text the last time. One that can be changed
    // opens as the text that is stored, the JSON view a click away.
    const bool wanted = json && !Editable && QSettings().value("memoEditor/jsonView", true).toBool();
    JsonAct->setChecked(wanted);
    showJson(wanted);
}

void toModelEditor::showJson(bool on)
{
    on = on && JsonAct->isEnabled();
    JsonView->setVisible(on);
    Editor->setVisible(!on);
    JsonFoldAct->setEnabled(on);
    if (on)
        JsonView->setFocus();
    else
        Editor->setFocus();
}

void toModelEditor::foldJson(bool fold)
{
    // QScintilla's foldAll() is a switch of the state it finds; this is
    // told which way: every fold point but the first line's. (The fold
    // points of lines not yet drawn are found by styling the whole text.)
    JsonView->SendScintilla(QsciScintilla::SCI_COLOURISE, 0, -1);
    for (int line = 1; line < JsonView->lines(); ++line)
    {
        const long level = JsonView->SendScintilla(QsciScintilla::SCI_GETFOLDLEVEL, line);
        if (!(level & QsciScintilla::SC_FOLDLEVELHEADERFLAG))
            continue;
        const bool open = JsonView->SendScintilla(QsciScintilla::SCI_GETFOLDEXPANDED, line);
        if (open == fold)
            JsonView->foldLine(line);
    }
}

void toModelEditor::setNull(bool nul)
{
    Editor->setModified(true);
    Editor->setDisabled(nul);
}

// The text was typed in, or the NULL box is not as the value had it (the
// editor does not take "modified" from outside, so the box says so itself)
bool toModelEditor::changed() const
{
    return Editor->isModified() || NullCheck->isChecked() != WasNull;
}

void toModelEditor::store()
{
    if (Editor->isReadOnly())
        return;
    // In a new row a NULL saved here is a value given to the cell: one left
    // alone gets the column's default.
    const toResultModelEdit *rows = qobject_cast<const toResultModelEdit*>(Model);
    if (changed() || (NullCheck->isChecked() && rows && rows->rowAdded(Current.row())))
    {
        if (!Editor->isEnabled())
            Model->setData(Current, QVariant());   // no value: a variant holding an empty text is not NULL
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
		// Bytes are shown as hexadecimal digits, and what would be typed over
		// those is another value: read only, whichever column this came from
		const bool bytes = data.typeId() == QMetaType::QByteArray;
		Editor->setReadOnly(!Editable || bytes);
		if (data.typeId() >= QMetaType::User && data.canConvert<toQValue::complexType*>())
		{
			toQValue::complexType *i = data.value<toQValue::complexType*>();
			setText(i->editData());
			// (the value itself, not the description the editor shows before it)
			offerJson(i->isBinary() ? QString() : i->userData());
			return;
		}

		if (Editable && !bytes)
			setText(Model->data(Current, Qt::EditRole).toString());
		else
		{
			setText(Model->data(Current, Qt::DisplayRole).toString());
		}
		offerJson(Editor->text());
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
