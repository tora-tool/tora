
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

#include "tools/toplsqltext.h"
#include "core/toicons.h"
#include "tools/toplsqleditor.h"
#include "core/utils.h"
#include "core/tologger.h"
#include "core/toconnection.h"
#include "core/toconnectiontraits.h"
#include "core/toquery.h"
#include "widgets/totreewidget.h"
#include "core/tosql.h"
#include "core/tocodemodel.h"
#include "widgets/toresultschema.h"
#include "core/toglobalevent.h"
#include "widgets/topushbutton.h"
#include "editor/tosqltext.h"
#include "editor/todebugtext.h"

#include <QtCore/QSettings>
#include <QtCore/QTemporaryFile>
#include <QtCore/QProcess>
#include <QToolBar>
#include <QMenu>
#include <QTreeView>
#include <QSplitter>
#include <QToolButton>

#include "assistant/toassistanttools.h"
#include "debugger/todebugscope.h"
#include "debugger/todebugwindow.h"
#include "tools/toroutinetest.h"
#include "widgets/toworkspace.h"

#include <QtCore/QRegularExpression>

#include "todescribe.h"
#include "toresultview.h"

class toPLSQLTool : public toTool
{
        std::map<toConnection *, QWidget *> Windows;

        virtual const char *iconName(void)
        {
            return "compile";
        }
    public:
        toPLSQLTool()
            : toTool(109, "PL/SQL Editor")
        { }
        virtual const char *menuItem()
        {
            return "PL/SQL Editor";
        }
        virtual toToolWidget *toolWindow(QWidget *parent, toConnection &connection)
        {
            return new toPLSQL(parent, connection);
        }
        void closeWindow(toConnection &connection)
        {
        }
        virtual bool canHandle(const toConnection &conn)
        {
            if (conn.providerIs("Oracle"))
            {
                return true;
            }
            return false;
        }
};

static toPLSQLTool PLSQLTool;

QString toPLSQL::editorName(const QString &schema, const QString &object, const QString &type)
{
    //QString ret = connection().quote(schema) + "." + connection().quote(object);
    QString ret = schema + "." + object;
    if (type.contains("BODY"))
        ret += tr(" body");
    return ret;

}

QString toPLSQL::editorName(toPLSQLWidget *text)
{
    return editorName(text->editor()->schema(),
                      text->editor()->object(),
                      text->editor()->type());
}

QString toPLSQL::schema(void) const
{
    return Schema->selected();
}

bool toPLSQL::viewSource(const QString &schema, const QString &name, const QString &type,
                         int line, bool setCurrent)
{
    try
    {
        toPLSQLWidget *editor = NULL;
        int row = line - 1;
        int col = 0;
        // The object's own tab is shown as it is: what was typed there is
        // not read over. Else an empty sheet that belongs to nothing is
        // used: one with text, or with a file it was saved to, is the
        // user's, and the object gets a tab of its own.
        bool open = false, made = false;
        const QString tabname = editorName(schema, name, type);
        for (int i = 0; i < Editors->count(); i++)
        {
            toPLSQLWidget *te = dynamic_cast<toPLSQLWidget *>(Editors->widget(i));
            if (Editors->tabText(Editors->indexOf(te)) == tabname)
            {
                editor = te;
                open = true;
                break;
            }
            if (Editors->tabText(Editors->indexOf(te)) == tr("Untitled") && !te->editor()->isModified()
                    && te->editor()->filename().isEmpty() && te->editor()->text().trimmed().isEmpty())
                editor = te;
        }
        if (!editor)
        {
            editor = new toPLSQLWidget(Editors);
            Editors->addTab(editor, editorName(editor));
            editor->setObjectName(editorName(editor));
            made = true;
        }
        else
        {
            editor->editor()->getCursorPosition(&row, &col);
        }
        // set pointer to this PLSQLEditor to be used when saving packages/types
        editor->editor()->setEditor(this);
        if (!open)
        {
            editor->editor()->setData(schema, type, name);
            editor->editor()->readData(connection()/*, StackTrace*/);
            if (!editor->editor()->sourceRead())
            {
                // no source of that name and type (a package without a
                // body), or it could not be read: no tab that looks like one
                editor->editor()->setData(QString(), QString(), QString());
                if (made)
                {
                    Editors->removeTab(Editors->indexOf(editor));
                    delete editor;
                }
                return false;
            }
            editor->setObjectName(tabname);
            Editors->setTabText(Editors->indexOf(editor), editorName(editor));
            editor->setObjectName(editorName(editor));
            // The object list follows to the schema of the code opened (Toad)
            if (!schema.isEmpty() && schema != Schema->selected())
            {
                Schema->setSelected(schema);
                const int at = Schema->findText(schema);
                if (at >= 0)
                    Schema->setCurrentIndex(at);
                CodeModel->refresh(connection(), schema);
            }
            //TODO
//            if (editor->editor()->hasErrors())
//                Editors->setTabIcon(Editors->indexOf(editor),
//                                    toIcons::icon("nextbug"));
//            else
//                Editors->setTabIcon(Editors->indexOf(editor), QIcon());
        }
        Editors->setCurrentIndex(Editors->indexOf(editor));
        editor->editor()->setCursorPosition(row, col);
        if (setCurrent)
            editor->editor()->setCurrentDebugLine(line - 1);
        editor->setFocus();
        return true;
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        return false;
    }
}

toPLSQL::toPLSQL(QWidget *main, toConnection &connection)
    : toToolWidget(PLSQLTool, "plsqleditor.html", main, connection, "toPLSQLEditor")
    , conn(connection)
{
    createActions();
    QToolBar *toolbar = Utils::toAllocBar(this, tr("PLSQLEditor"));
    layout()->addWidget(toolbar);
    // what a look that draws its own row for a tool takes from this one, and in which order
    toolbar->setObjectName("plsqlToolbar");
    toolbar->setProperty("barPlan", QStringList { "run", "test", "debug", "warn", "|", "new", "refresh" });
    const auto part = [](QAction *action, const char *role, const char *icon, const QString &name, const char *kind)
    {
        action->setProperty("barRole", role);
        action->setProperty("barIcon", icon);
        action->setProperty("barName", name);
        action->setProperty("barKind", kind);
    };
    part(compileAct, "run", "layers", tr("Compile"), "primary");
    part(testAct, "test", "test", tr("Test"), "outlined");
    part(debugAct, "debug", "bug", tr("Debug"), "outlined");
    part(compileWarnAct, "warn", "spark", tr("With warnings"), "plain");
    part(newSheetAct, "new", "plus", tr("New sheet"), "plain");
    part(refreshAct, "refresh", "refresh", tr("Refresh"), "plain");

    toolbar->addAction(refreshAct);

    toolbar->addSeparator();

    // chosen in the main toolbar's box, which shows and sets this one
    Schema = new toResultSchema(toolbar, "PLSQLEditorSchemaCombo");
    toolbar->addWidget(Schema)->setVisible(false);
    connect(Schema,
            &QComboBox::activated,
            this,
            &toPLSQL::changeSchema);

    toolbar->addSeparator();

    toolbar->addAction(newSheetAct);
    toolbar->addAction(compileAct);
    toolbar->addAction(compileWarnAct);
    toolbar->addAction(testAct);
    toolbar->addAction(debugAct);
    // only show static check button when static checker is specified
// TODO
//    if (!toConfigurationSingle::Instance().staticChecker().isEmpty())
//    {
//        toolbar->addAction(checkCodeAct);
//    }

    toolbar->addSeparator();

    toolbar->addAction(nextErrorAct);
    toolbar->addAction(previousErrorAct);
    toolbar->addAction(describeAct);

    toolbar->addWidget(new Utils::toSpacer());

    splitter = new QSplitter(Qt::Horizontal, this);
    layout()->addWidget(splitter);

    Objects = new QTreeView(splitter);
    CodeModel = new toCodeModel(Objects);
    Objects->setModel(CodeModel);
    QString selected = Schema->selected();
    if (!selected.isEmpty())
        CodeModel->refresh(connection, selected);
    // even better (?) for reopening the tabs
//     connect(Objects->selectionModel(),
//             SIGNAL(currentChanged(const QModelIndex &, const QModelIndex &)),
//             this,
//             SLOT(changePackage(const QModelIndex &, const QModelIndex &)));
    connect(Objects, &QTreeView::doubleClicked,
            this, qOverload<const QModelIndex &>(&toPLSQL::changePackage));

    splitter->addWidget(Objects);

    Editors = new QTabWidget(this);
    Editors->setTabsClosable(true);
    connect(Editors, &QTabWidget::tabCloseRequested,
            this, qOverload<int>(&toPLSQL::closeEditor));
    splitter->addWidget(Editors);
    Editors->setTabPosition(QTabWidget::North);

    QToolButton *closeButton = new toPopupButton(Editors);
    closeButton->setIcon(toIcons::icon("close"));
    closeButton->setToolTip(tr("Close this editor"));
    closeButton->setObjectName("plsqlCloseEditor");
    closeButton->setFixedSize(20, 18);
    // HACK: disable closing the editor tabs with the global shortcut.
    // it raises: "QAction::eventFilter: Ambiguous shortcut overload: Ctrl+W"
    // on some systems. But it rejects to close unfinished.unsaved work.
    // - <petr@scribus.info>
    closeButton->setShortcut(QKeySequence::Close);
    connect(closeButton, &QToolButton::clicked, this, qOverload<>(&toPLSQL::closeEditor));

    Editors->setCornerWidget(closeButton);

    setFocusProxy(Editors);
    newSheet();

    ToolMenu = NULL;

    QSettings s;
    s.beginGroup("toPLSQLEditor");
    splitter->restoreState(s.value("splitter").toByteArray());
    s.endGroup();

    refresh();
}


void toPLSQL::createActions(void)
{
    refreshAct = new QAction(toIcons::icon("refresh"),
                             tr("Refresh"),
                             this);
    connect(refreshAct,
            &QAction::triggered,
            this,
            &toPLSQL::refresh,
            Qt::QueuedConnection);
    refreshAct->setShortcut(QKeySequence::Refresh);

    describeAct = new QAction(toIcons::icon("describe"),
                              tr("Describe under cursor"),
                              this);
    describeAct->setShortcut(Qt::Key_F4);
    connect(describeAct, &QAction::triggered, this, &toPLSQL::describe);

    newSheetAct = new QAction(toIcons::icon("toworksheet"),
                              tr("&New Sheet"),
                              this);
    connect(newSheetAct,
            &QAction::triggered,
            this,
            &toPLSQL::newSheet,
            Qt::QueuedConnection);

    compileAct = new QAction(toIcons::icon("compile"),
                             tr("&Compile"),
                             this);
    connect(compileAct,
            &QAction::triggered,
            this,
            &toPLSQL::compile,
            Qt::QueuedConnection);
    compileAct->setShortcut(Qt::Key_F9);

    compileWarnAct = new QAction(toIcons::icon("compilewarning"),
                                 tr("&Compile with Warnings"),
                                 this);
    connect(compileWarnAct,
            &QAction::triggered,
            this,
            &toPLSQL::compileWarn,
            Qt::QueuedConnection);

    testAct = new QAction(toIcons::icon("unittest"), tr("&Test"), this);
    testAct->setObjectName("plsqlTest");
    testAct->setToolTip(tr("Run the routine under the cursor with values for its parameters"));
    connect(testAct, &QAction::triggered, this, &toPLSQL::test);

    debugAct = new QAction(toIcons::icon("todebug"),
                           tr("&Debug"),
                           this);
    debugAct->setObjectName("plsqlDebug");
    debugAct->setToolTip(tr("Debug the routine under the cursor in the PL/SQL Debugger"));
    // offered unless Preferences, Global say no
    debugAct->setVisible(toDebugger::enabled());
    connect(debugAct,
            &QAction::triggered,
            this,
            &toPLSQL::debug,
            Qt::QueuedConnection);

    closeAct = new QAction(toIcons::icon("close"),
                           tr("Close"),
                           this);
    connect(closeAct,
            &QAction::triggered,
            this,
            qOverload<>(&toPLSQL::closeEditor),
            Qt::QueuedConnection);

    closeAllAct = new QAction(tr("Close All"),
                              this);
    connect(closeAllAct,
            &QAction::triggered,
            this,
            &toPLSQL::closeAllEditor,
            Qt::QueuedConnection);

    nextErrorAct = new QAction(toIcons::icon("nextbug"),
                               tr("Next &Error"),
                               this);
    connect(nextErrorAct,
            &QAction::triggered,
            this,
            &toPLSQL::nextError,
            Qt::QueuedConnection);
    nextErrorAct->setShortcut(Qt::CTRL | Qt::Key_N);

    previousErrorAct = new QAction(toIcons::icon("prevbug"),
                                   tr("Pre&vious Error"),
                                   this);
    connect(previousErrorAct,
            &QAction::triggered,
            this,
            &toPLSQL::prevError,
            Qt::QueuedConnection);
    previousErrorAct->setShortcut(Qt::CTRL | Qt::Key_P);

    // tool button to check code
    checkCodeAct = new QAction(toIcons::icon("checkcode"),
                               tr("&Check Code"),
                               this);
    connect(checkCodeAct,
            &QAction::triggered,
            this,
            &toPLSQL::checkCode,
            Qt::QueuedConnection);
    checkCodeAct->setShortcut(Qt::CTRL | Qt::Key_G); // TODO: change shortcut to something meaningful :)
}

toPLSQLWidget *toPLSQL::currentEditor(void)
{
    return dynamic_cast<toPLSQLWidget *>(Editors->currentWidget());
}

void toPLSQL::changeSchema(int)
{
    refresh();
}

void toPLSQL::refresh(void)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    Schema->refresh();
    QString selected = Schema->selected();

    CodeModel->refresh(connection(), selected);

    QApplication::restoreOverrideCursor();
}

// A tab whose text was changed is closed only by the user's word: saved to
// a file (which compiles nothing), given up, or kept open.
void toPLSQL::beginClose()
{
    Settled.clear();
    for (int i = 0; i < Editors->count(); i++)
        if (toPLSQLWidget *each = dynamic_cast<toPLSQLWidget *>(Editors->widget(i)))
            each->editor()->setDiscarded(false);
}

// `all`: every tab is being closed. Two parts kept in one .pls file are
// then asked about once, for both: the file cannot hold one part saved
// and the other discarded.
bool toPLSQL::settled(toPLSQLWidget *editor, bool all)
{
    if (!editor || Settled.contains(editor))
        return true;
    // The other part: the specification or body of the same object, kept in
    // the same file. A tab that merely has the same file name is a text of
    // its own, asked about by itself.
    toPLSQLWidget *other = nullptr, *sameFile = nullptr;
    const QString file = editor->editor()->filename();
    QString schema = editor->editor()->schema(), object = editor->editor()->object(), type = editor->editor()->type();
    toPLSQLEditor *part = file.endsWith(".pls") ? getAnotherPart(schema, object, type) : nullptr;
    for (int i = 0; i < Editors->count(); i++)
        if (toPLSQLWidget *each = dynamic_cast<toPLSQLWidget *>(Editors->widget(i)))
            if (each != editor && !file.isEmpty() && each->editor()->filename() == file)
            {
                if (each->editor() == part)
                    other = each;
                else
                    sameFile = each;
            }
    // One tab closed by itself: the other part stays open with its text
    if (!editor->editor()->isModified() && !(all && other && other->editor()->isModified()))
        return true;
    Editors->setCurrentIndex(Editors->indexOf(editor));
    const QString name = Editors->tabText(Editors->indexOf(editor));
    const int answer = Utils::toAskUser(this, QMessageBox::Question, tr("PL/SQL Editor"),
                                        other && !all
                                        ? tr("The text of \"%1\" has been changed. It is kept in one file with \"%2\", %3: "
                                             "saving writes both parts to that file as they are now, and \"%2\" stays open.\n"
                                             "Save before \"%1\" is closed? Saving to a file does not compile.")
                                        .arg(name, Editors->tabText(Editors->indexOf(other)), file)
                                        : other ? tr("\"%1\" and \"%2\" are kept in one file, %3, and their text has been changed.\n"
                                                   "Save both to that file before they are closed? Saving to a file does not compile.")
                                        .arg(name, Editors->tabText(Editors->indexOf(other)), file)
                                        : sameFile && editor->editor()->isModified()
                                        ? tr("The text of \"%1\" has been changed. Another tab, \"%2\", is kept in the same file, %3: "
                                             "saving writes the text of \"%1\" alone to that file, in place of what it holds.\n"
                                             "Save it before it is closed? Saving to a file does not compile it.")
                                        .arg(name, Editors->tabText(Editors->indexOf(sameFile)), file)
                                        : tr("The text of \"%1\" has been changed.\n"
                                             "Save it to a file before it is closed? Saving to a file does not compile it.").arg(name),
                                        QStringList() << tr("&Save") << tr("&Discard") << tr("Cancel"), 0, 2, { 1 });
    // "Cancel", or a save that fails or is canceled: the tabs stay, and
    // what was answered for the others is answered no more
    if ((answer != 0 && answer != 1)
            || (answer == 0 && !static_cast<toScintilla*>(editor->editor())->editSave(false)))
    {
        beginClose();
        return false;
    }
    if (answer == 1)
    {
        editor->editor()->setDiscarded(true);
        if (other && all)
            other->editor()->setDiscarded(true);
    }
    Settled << editor;
    if (other && all)
        Settled << other;
    return true;
}

void toPLSQL::closeEvent(QCloseEvent *e)
{
    beginClose();
    for (int i = 0; i < Editors->count(); i++)
        if (!settled(dynamic_cast<toPLSQLWidget *>(Editors->widget(i)), true))
        {
            e->ignore();
            return;
        }
    // asked once: the tabs go with the tool
    for (int i = 0; i < Editors->count(); i++)
        if (toPLSQLWidget *editor = dynamic_cast<toPLSQLWidget *>(Editors->widget(i)))
            editor->editor()->setModified(false);
    QSettings s;
    s.beginGroup("toPLSQLEditor");
    s.setValue("splitter", splitter->saveState());
    s.endGroup();

    toToolWidget::closeEvent(e);
}

void toPLSQL::updateCurrent()
{
    try
    {
        toPLSQLWidget *editor = currentEditor();

        editor->editor()->readData(connection()/*, StackTrace*/);
        editor->editor()->setFocus();
    }
    TOCATCH
}

void toPLSQL::changePackage(const QModelIndex &current)
{
    changePackage(current, QModelIndex());
}

static toSQL SQLHasCode("toPLSQLEditor:HasCode",
                        "SELECT count(1) FROM all_source\n"
                        " WHERE OWNER = :f1<char[101]>\n"
                        "   AND NAME = :f2<char[101]>\n"
                        "   AND TYPE = :f3<char[101]>\n",
                        "Checks if given object has any source");
// checks if given object has any source code
bool toPLSQL::hasCode(const QString &pSchema, const QString &pType, const QString &pName)
{
    int numberOfLines;

    try
    {
        toConnectionSubLoan c(conn);
        toQuery lines(c, SQLHasCode, toQueryParams() << pSchema << pName << pType);
        numberOfLines = lines.readValue().toInt();
        if (numberOfLines > 0)
            return true;
        else
            return false;
    }
    TOCATCH
    return true; // try displaying the code in case of error
} // hasCode

void toPLSQL::openObject(const QString &schema, const QString &name, const QString &type, bool withBody)
{
    Utils::toBusy busy;
    viewSource(schema, name, type, 0, true);
    if (withBody && (type == "PACKAGE" || (type == "TYPE" && hasCode(schema, "TYPE BODY", name))))
        viewSource(schema, name, type + " BODY", 0);
}

void toPLSQL::changePackage(const QModelIndex &current, const QModelIndex &previous)
{
    Utils::toBusy busy;

//     TLOG(2,toDecorator,__HERE__) << "toDebug::changePackage 1";
    toCodeModelItem *item = static_cast<toCodeModelItem*>(current.internalPointer());
    if (item && item->parent())
    {
        QString ctype = item->parent()->display();
        if (ctype.isEmpty() || ctype == "Code")
            return;
        ctype = ctype.toUpper();

        viewSource(Schema->selected(), item->display(), ctype, 0);
        if (ctype == "PACKAGE" ||
                (ctype == "TYPE" && hasCode(Schema->selected(), ctype + " BODY", item->display())))
            viewSource(Schema->selected(), item->display(), ctype + " BODY", 0);
    }
// TLOG(2,toDecorator,__HERE__) << "toDebug::changePackage 2";
}

void toPLSQL::compileWarn()
{
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
    compileSheet(currentEditor()->editor(), toPLSQLEditor::Warning);
    QApplication::restoreOverrideCursor();
}

bool toPLSQL::compileSheet(toPLSQLEditor *editor, toPLSQLEditor::CompilationType how)
{
    const bool ok = editor->compile(how);
    for (int i = 0; i < Editors->count(); ++i)
        if (toPLSQLWidget *each = dynamic_cast<toPLSQLWidget *>(Editors->widget(i)); each && each->editor() == editor && !editor->object().isEmpty())
        {
            Editors->setTabText(i, editorName(each));
            each->setObjectName(editorName(each));
        }
    return ok;
}

void toPLSQL::compile(void)
{
    // compile only current editor/tab
    QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
    compileSheet(currentEditor()->editor(), toPLSQLEditor::Production);
    QApplication::restoreOverrideCursor();
//     refresh();
}

toPLSQL::~toPLSQL()
{
}

void toPLSQL::prevError(void)
{
    if (currentEditor())
        currentEditor()->editor()->previousError();
}

void toPLSQL::nextError(void)
{
    if (currentEditor())
        currentEditor()->editor()->nextError();
}

void toPLSQL::newSheet(void)
{
    // (no schema of its own: it goes where the schema box says when it is compiled)
    toPLSQLWidget *text = new toPLSQLWidget(Editors);
    text->editor()->setEditor(this);
    Editors->addTab(text, tr("Untitled"));
    Editors->setCurrentIndex(Editors->indexOf(text));
}

void toPLSQL::showSource(toTreeWidgetItem *item)
{
    if (item)
        viewSource(item->text(2), item->text(0), item->text(3), item->text(1).toInt(), false);
}

void toPLSQL::slotWindowActivated(toToolWidget *widget)
{
    if (!widget)
        return;
    if (widget == this)
    {
        if (!ToolMenu)
        {
            ToolMenu = new QMenu(tr("&PL/SQL Editor"), this);

            ToolMenu->addAction(refreshAct);
            ToolMenu->addAction(describeAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(newSheetAct);
            ToolMenu->addAction(compileAct);
            ToolMenu->addAction(compileWarnAct);
            ToolMenu->addAction(closeAct);
            ToolMenu->addAction(closeAllAct);

            ToolMenu->addSeparator();

            ToolMenu->addAction(nextErrorAct);
            ToolMenu->addAction(previousErrorAct);

            toGlobalEventSingle::Instance().addCustomMenu(ToolMenu);
        }
    }
    else
    {
        delete ToolMenu;
        ToolMenu = NULL;
    }
}

void toPLSQL::closeEditor()
{
    beginClose();
    toPLSQLWidget *editor = currentEditor();
    closeEditor(editor);
}

void toPLSQL::closeEditor(int ix)
{
    toPLSQLWidget * w = qobject_cast<toPLSQLWidget*>(Editors->widget(ix));
    assert(w);
    beginClose();
    closeEditor(w);
}

void toPLSQL::closeAllEditor()
{
    int editorCount = Editors->count();
    // each changed tab is asked about first; "Cancel" at one keeps them all
    beginClose();
    for (int i = 0; i < Editors->count(); i++)
        if (!settled(dynamic_cast<toPLSQLWidget *>(Editors->widget(i)), true))
            return;
    while (editorCount > 0)
    {
        editorCount--;
        toPLSQLWidget *editor = dynamic_cast<toPLSQLWidget *>(Editors->widget(editorCount));
        if (editor)
        {
            editor->editor()->setModified(false);
            closeEditor(editor);
        }
    }
}

void toPLSQL::closeEditor(toPLSQLWidget* &editor)
{

    if (editor)
    {
        if (!settled(editor))
            return;
        QString name = editor->objectName();
//         if (Objects->selectedItem() &&
//                 Objects->selectedItem()->text(0) == editor->editor()->object() &&
//                 Schema->currentText() == editor->editor()->schema())
//             Objects->clearSelection();

        Editors->removeTab(Editors->indexOf(editor));
        delete editor;
        if (Editors->count() == 0)
            newSheet();
    }
}

void toPLSQL::describe()
{
    toCache::ObjectRef table;
    table.context = schema();
    toPLSQLEditor *marked = currentEditor()->editor();
    marked->tableAtCursor(table);
    // the words as typed become names as the database stores them
    table.first = connection().getTraits().storedName(table.first);
    table.second = connection().getTraits().storedName(table.second);
    if (table.first.isEmpty())
        table.first = Schema->selected();
    toDescribe::open(connection(), this, table);
}

/* Purpose: should find and return object containing another part of package.
   For example if specification of package A is given as parameter it should
   find toPLSQLText object containing body of the same package.
*/
toPLSQLEditor* toPLSQL::getAnotherPart(QString &pSchema, QString &pObject, QString &pType)
{
    QString other_part_type;
	toPLSQLEditor *ret = NULL;

    if (pType == "PACKAGE")
        other_part_type = "PACKAGE BODY";
    else if (pType == "PACKAGE BODY")
        other_part_type = "PACKAGE";
    else if (pType == "TYPE")
        other_part_type = "TYPE BODY";
    else if (pType == "TYPE BODY")
        other_part_type = "TYPE";
    else
        return NULL;
    if (pObject.isEmpty())
        return NULL;

    for (int i = 0; i < Editors->count(); i++)
    {
        toPLSQLWidget *te = dynamic_cast<toPLSQLWidget *>(Editors->widget(i));
        if (te && (te->editor()->schema() == pSchema) &&
                (te->editor()->object() == pObject) &&
                (te->editor()->type()   == other_part_type))
        {
            ret = te->editor();
            break;
        }
    }

    return ret;
} // getAnotherPart

void toPLSQL::parseResults(const QString buf, QMultiMap<int, QString> &res)
{
    // TODO: probably a problem on Mac as it has \r as new line character?
    QStringList list = buf.split("\n", Qt::SkipEmptyParts);
    int j;
    for (int i = 0; i < list.size(); i++)
    {
        j = list[i].indexOf(":");
        res.insert(list[i].left(j).trimmed().toInt(), list[i].right(list[i].length() - j - 1).trimmed());
    }
} // parseResults

/* Purpose: calls external static code test tool and display it's results
   TODO: call only selected part of code (if something is selected)
*/
void toPLSQL::checkCode(void)
{
    if (currentEditor()->editor()->text().isEmpty())
    {
        // do nothing if code text is empty
        return;
    }

    QTemporaryFile tf;
    if (tf.open())
    {
        if (!Utils::toWriteFile(tf.fileName(), currentEditor()->editor()->text()))
        {
#ifdef DEBUG
            TLOG(2, toDecorator, __HERE__) << "Unable to write file (" + tf.fileName() + ")";
#endif
            return;
        }
        else
        {
#ifdef DEBUG
            TLOG(2, toDecorator, __HERE__) << "Success!!! Temporary file " + tf.fileName();
#endif
        }
    }

    //TODO
    //QString program = toConfigurationSingle::Instance().staticChecker().arg(tf.fileName());
#ifdef DEBUG
    ///TODOTLOG(2, toDecorator, __HERE__) << "program to be executed: " + program;
#endif
    QProcess staticCheck(qApp);

    staticCheck.setProcessChannelMode(QProcess::MergedChannels);
    //TODO
    //staticCheck.start(program);
    staticCheck.waitForFinished(); // default timeout - 30000 miliseconds

    int exit_code = staticCheck.exitStatus();
    if (exit_code != 0)
    {
#ifdef DEBUG
        TLOG(2, toDecorator, __HERE__) << "Error executing static check. Exit code = " << exit_code;
        int run_error = staticCheck.error();
        // error values taken from Qt4.6 documentation for QProcess
        switch (run_error)
        {
            case 0:
                TLOG(2, toDecorator, __HERE__) << "The process failed to start. Either the invoked program is missing, or you may have insufficient permissions to invoke the program.";
                break;
            case 1:
                TLOG(2, toDecorator, __HERE__) << "The process crashed some time after starting successfully.";
                break;
            case 5:
                TLOG(2, toDecorator, __HERE__) << "An unknown error occurred.";
                break;
            default:
                TLOG(2, toDecorator, __HERE__) << "Error code: " << run_error << "--" << staticCheck.errorString();
        } // switch
#endif
        return;
    }
    QString qq = staticCheck.readAllStandardOutput();
#ifdef DEBUG
    TLOG(2, toDecorator, __HERE__) << "stdout" << qq;
#endif

    QMultiMap<int, QString> Observations;
    parseResults(qq, Observations);
    currentEditor()->editor()->setErrors(Observations, false);
    currentEditor()->applyResult("STATIC", Observations);
    currentEditor()->resizeResults();
} // checkCode

void toPLSQL::test(void)
{
    toPLSQLWidget *current = currentEditor();
    if (!current)
        return;
    toPLSQLEditor *editor = current->editor();
    const QString text = editor->text();
    toAssistantContext::Unit unit;
    int keywordLine = 0;
    if (!toAssistantTools::compileTarget(text, unit, &keywordLine)
        || !(unit.type == "PROCEDURE" || unit.type == "FUNCTION" || unit.type.startsWith("PACKAGE")))
    {
        Utils::toStatusMessage(tr("A test runs a procedure, a function or a routine of a package: the editor holds none"));
        return;
    }
    const QString owner = (unit.owner.isEmpty() ? (editor->schema().isEmpty() ? schema() : editor->schema()) : unit.owner).toUpper();
    // the database runs what was compiled last
    if (editor->isModified())
        Utils::toStatusMessage(tr("The test runs the code as it was compiled last: compile first to test what the editor holds"), false, false);
    if (!unit.type.startsWith("PACKAGE"))
    {
        toRoutineTest::open(connection(), owner, QString(), unit.name);
        return;
    }
    // the routine under the cursor, as Debug finds it
    int line = 0, column = 0;
    editor->getCursorPosition(&line, &column);
    QStringList lines = text.split('\n').mid(keywordLine);
    static const QRegularExpression create("^\\s*CREATE\\s+(OR\\s+REPLACE\\s+)?((NON)?EDITIONABLE\\s+)?", QRegularExpression::CaseInsensitiveOption);
    if (!lines.isEmpty())
        lines[0].remove(create);
    QString routine = toDebugScopeAt(lines.join('\n'), line - keywordLine + 1).routine;
    if (!routine.isEmpty())
        routine = toDebugNormalName(routine);
    // a routine nested in another is not one the package offers
    if (routine.isEmpty() || routine.contains(QLatin1Char('.')))
        toRoutineTest::choose(connection(), owner, unit.name);
    else
        toRoutineTest::open(connection(), owner, unit.name, routine);
}

void toPLSQL::debug(void)
{
    toPLSQLWidget *current = currentEditor();
    if (!current)
        return;
    toPLSQLEditor *editor = current->editor();
    const QString text = editor->text();
    toAssistantContext::Unit unit;
    int keywordLine = 0;
    if (!toAssistantTools::compileTarget(text, unit, &keywordLine) || unit.type == "VIEW")
    {
        Utils::toStatusMessage(tr("The debugger runs a PACKAGE, PROCEDURE, FUNCTION, TYPE or TRIGGER: the editor holds none"));
        return;
    }
    const QString owner = unit.owner.isEmpty() ? (editor->schema().isEmpty() ? schema() : editor->schema()) : unit.owner;
    toDebugUnit debugged{owner.toUpper(), unit.name, unit.type};

    // The line the cursor is on, as the stored source counts it
    int line = 0, column = 0;
    editor->getCursorPosition(&line, &column);
    const int storedLine = line - keywordLine + 1;

    // The routine under the cursor, in a package: by its stored form, which
    // begins at the keyword
    QString routine;
    if (unit.type.startsWith("PACKAGE"))
    {
        QStringList lines = text.split('\n').mid(keywordLine);
        static const QRegularExpression create("^\\s*CREATE\\s+(OR\\s+REPLACE\\s+)?((NON)?EDITIONABLE\\s+)?", QRegularExpression::CaseInsensitiveOption);
        if (!lines.isEmpty())
            lines[0].remove(create);
        routine = toDebugScopeAt(lines.join('\n'), storedLine).routine;
        if (unit.type == "PACKAGE BODY" && !routine.isEmpty())
            routine = toDebugNormalName(routine);
    }

    auto open = [this, debugged, routine, storedLine](bool compiled) {
        toDebugger *debugger = toDebugger::of(connection());
        if (!debugger)
            return;
        debugger->debug(debugged, routine, storedLine > 0 ? storedLine : 0, !compiled);
        toWorkSpaceSingle::Instance().setCurrentTool(debugger);
    };
    if (!editor->isModified())
    {
        open(false);
        return;
    }
    // Item 10 of the plan: the lines shown must be those of the code that
    // runs, so the editor's text is compiled first, if the user agrees
    QPointer<toPLSQLEditor> guarded(editor);
    toDebugger::readDependents(this, connection(), debugged, [this, guarded, debugged, open](const QStringList &dependents) {
        if (!guarded || !toDebugger::askCompileForDebug(this, connection(), debugged, true, dependents))
            return;
        // As the editor's Compile does it (in this thread, as upstream's)
        QApplication::setOverrideCursor(QCursor(Qt::WaitCursor));
        const bool ok = compileSheet(guarded, toPLSQLEditor::Debug);
        QApplication::restoreOverrideCursor();
        if (!ok || guarded->hasErrors())
        {
            Utils::toStatusMessage(tr("The code did not compile: the errors are shown in the editor"));
            return;
        }
        open(true);
    });
}
