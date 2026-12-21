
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

#include "core/toeditmenu.h"
#include "core/toicons.h"
#include "core/tosingletonimpl.h"
#include "core/toeditwidget.h"
#include "core/toglobalevent.h"
#include "ts_log/ts_log_utils.h"
#include "widgets/tosearch.h"

#include "main/topreferences.h"


#include <QApplication>
#include <QtGui/QClipboard>
#include <QtCore/QMimeData>

toEditMenu::toEditMenu()
    : QMenu(tr("&Edit"), NULL)
    , m_clipboardContent(false)
    , m_pasteSupported(false)
{
    QClipboard const *clipBoard = QApplication::clipboard();
    QMimeData const *mimeData = clipBoard->mimeData();
    connect(clipBoard, &QClipboard::dataChanged, this, &toEditMenu::clipBoardChanged);
    connect(this, &QMenu::aboutToShow, this, &toEditMenu::slotAboutToShow);
    // The toolbar buttons and the keys of these actions follow the window
    // the keyboard is in. They were set only when this menu opened, and
    // showed what it found then (focus leaving TOra changes nothing)
    connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) { if (now) focusMoved(now); });

    // The clipboard has no data object at all on some platforms
    m_clipboardContent = mimeData && mimeData->hasText() && !clipBoard->text().isEmpty();

    undoAct = new QAction(toIcons::icon("undo"), tr("&Undo"), this);

    undoAct->setToolTip(tr("Take back the last change in the editor"));
    undoAct->setShortcut(QKeySequence::Undo);

    redoAct = new QAction(toIcons::icon("redo"), tr("&Redo"), this);

    redoAct->setToolTip(tr("Do again what Undo took back"));
    redoAct->setShortcut(QKeySequence::Redo);

    cutAct = new QAction(toIcons::icon("cut"), tr("Cu&t"), this);
    cutAct->setShortcut(QKeySequence::Cut);
    cutAct->setToolTip(tr("Cut to clipboard"));

    copyAct = new QAction(toIcons::icon("copy"), tr("&Copy"), this);
    copyAct->setShortcut(QKeySequence::Copy);
    copyAct->setToolTip(tr("Copy to clipboard"));

    pasteAct = new QAction(toIcons::icon("paste"), tr("&Paste"), this);
    pasteAct->setShortcut(QKeySequence::Paste);
    pasteAct->setToolTip(tr("Paste from clipboard"));

    searchReplaceAct = new QAction(toIcons::icon("search"), tr("&Search && Replace..."), this);
    searchReplaceAct->setShortcut(QKeySequence::Find);
    searchReplaceAct->setToolTip(tr("Search & replace"));

    searchNextAct = new QAction(tr("Search &Next"), this);

    searchNextAct->setToolTip(tr("Go to the next place the text searched for occurs"));
    searchNextAct->setShortcut(QKeySequence::FindNext);

    selectAllAct = new QAction(tr("Select &All"), this);

    selectAllAct->setToolTip(tr("Select the whole text, or every row of the grid"));
    selectAllAct->setShortcut(QKeySequence::SelectAll);

#if 0
    // TODO: this part is waiting for QScintilla backend feature (yet unimplemented).
    selectBlockAct = new QAction(tr("Block Selection"), this);
    selectBlockAct->setToolTip(tr("Select a rectangle of text: columns across several lines"));
    selectBlockAct->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_B);
    selectBlockAct->setCheckable(true);
#endif

    readAllAct = new QAction(tr("Read All &Items"), this);

    readAllAct->setToolTip(tr("Read every remaining row of the result into the grid the keyboard is in (click the grid first)"));

    prefsAct = new QAction(tr("&Preferences..."), this);

    prefsAct->setToolTip(tr("The settings of TOra: editor, fonts, keys, connections, tools"));

    addAction(undoAct);
    addAction(redoAct);
    addSeparator();

    addAction(cutAct);
    addAction(copyAct);
    addAction(pasteAct);
    addSeparator();

    addAction(searchReplaceAct);
    addAction(searchNextAct);
    addAction(selectAllAct);
#if 0
// TODO: this part is waiting for QScintilla backend feature (yet unimplemented).
    addAction(selectBlockAct);
#endif
    addAction(readAllAct);
    addSeparator();

    addAction(prefsAct);

    disableAll();

    connect(this,
            &QMenu::triggered,
            this,
            &toEditMenu::commandCallback);
}

void toEditMenu::disableAll()
{
    undoAct->setEnabled(false);
    redoAct->setEnabled(false);

    cutAct->setEnabled(false);
    copyAct->setEnabled(false);
    pasteAct->setEnabled(false);
    searchReplaceAct->setEnabled(false);
    searchNextAct->setEnabled(false);
    selectAllAct->setEnabled(false);
    readAllAct->setEnabled(false);
    m_pasteSupported = false;
}

void toEditMenu::commandCallback(QAction *action)
{
    QWidget *focus = qApp->focusWidget();

    if (action == prefsAct)
    {
        toGlobalEventSingle::Instance().openPreferences();
        return;
    }

    toEditWidget *edit = toEditWidget::findEdit(focus);
    if (!edit)
        return;

    if (action == redoAct)
        edit->editRedo();
    else if (action == undoAct)
        edit->editUndo();
    else if (action == copyAct)
        edit->editCopy();
    else if (action == pasteAct)
        edit->editPaste();
    else if (action == cutAct)
        edit->editCut();
    else if (action == selectAllAct)
        edit->editSelectAll();
#if 0
// TODO: this part is waiting for QScintilla backend feature (yet unimplemented).
    else if (action == selectBlockAct)
    {
        // OK, this looks ugly but it's pretty functional.
        // Here I need to setup chosen selection type for
        // all QScintilla based editors.
        int selectionType = action->isChecked()
                                        ? QsciScintillaBase::SC_SEL_RECTANGLE
                                                : QsciScintillaBase::SC_SEL_STREAM;
        for (const auto allWidgets = QApplication::allWidgets(); QWidget *i : allWidgets)
        {
            toScintilla * w = qobject_cast<toScintilla*>(i);
            if (w)
            {
                w->setSelectionType(selectionType);
                TLOG(2, toDecorator, __HERE__) << "setting" << w << selectionType;
            }
        }
        SelectionLabel->setText(action->isChecked() ? "Sel: Block" : "Sel: Normal");
    }
#endif
    else if (action == readAllAct)
        edit->editReadAll();
    else if (action == searchReplaceAct)
    {
        toSearchReplaceDockletSingle::Instance().activate();
    }
    else if (action == searchNextAct)
    {
#if TORA3_SEARCH
        edit->searchNext();
#endif
    }
}

toEditMenu::~toEditMenu()
{
    //TOTO CLEAN ALL
}

void toEditMenu::clipBoardChanged()
{
    QClipboard const *clipBoard = QApplication::clipboard();
    QMimeData const *mimeData = clipBoard->mimeData();
    m_clipboardContent = mimeData && mimeData->hasText() && !clipBoard->text().isEmpty();

    // NOTE: lauzy workaround for Ubuntu - Signal QMenu::aboutToShow is not triggered when using globalmenu
    //slotAboutToShow();
}

void toEditMenu::menuAboutToShow()
{
    focusMoved(QApplication::focusWidget());
}

void toEditMenu::focusMoved(QWidget *now)
{
    disableAll();

    toEditWidget *editWidget = toEditWidget::findEdit(now);
    if (editWidget)
    {
        toEditWidget::FlagSetStruct FlagSet = editWidget->flagSet();
        m_pasteSupported = FlagSet.Paste;
        undoAct->setEnabled(FlagSet.Undo);
        redoAct->setEnabled(FlagSet.Redo);

        cutAct->setEnabled(FlagSet.Cut);
        copyAct->setEnabled(FlagSet.Copy);
        pasteAct->setEnabled(m_pasteSupported && m_clipboardContent);
        searchReplaceAct->setEnabled(FlagSet.Search);
        searchNextAct->setEnabled(FlagSet.Search);
        selectAllAct->setEnabled(FlagSet.SelectAll);
#if 0 // TODO: this part is waiting for QScintilla backend feature (yet unimplemented).
        selectBlockAct->setEnabled(FlagSet.SelectAll);
#endif
        readAllAct->setEnabled(FlagSet.ReadAll);
    }
}

void toEditMenu::slotAboutToShow()
{
	menuAboutToShow();
}

// The only instance, see core/tosingleton.h
template class toSingleton<toEditMenu, toSingletonNoDestroy>;
