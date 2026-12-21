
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

#include <QtCore/QRegularExpression>
#include "assistant/toassistanttools.h"
#include "tools/toplsqleditor.h"
#include "tools/toplsqltext.h"
#include "core/utils.h"
#include "core/toicons.h"
#include "core/tologger.h"
#include "core/toconnection.h"
#include "core/toconnectionsubloan.h"
#include "core/toqvalue.h"
#include "core/toquery.h"
#include "widgets/totreewidget.h"
#include "core/tosql.h"
#include "core/toglobalevent.h"
#include "widgets/toscintilla.h"

#include <QtCore/QSettings>
#include <QtCore/QFileInfo>
#include <QtCore/QDir>
#include <QApplication>
#include <QSplitter>
#include <QVBoxLayout>

#define PLSQL_ERROR "ERROR"
#define PLSQL_WARNING "WARNING"
#define PLSQL_STATIC "STATIC"
#define PLSQL_RESULT ""

static struct TypeMapType
{
    const char *Type;
    const char *Description;
    const char *Icon;
    bool WantName;
    bool Declaration;
}
TypeMap[] = { { "FUNCTION", "Fc", "function", true , true },    // Must be first in list
    { "PROCEDURE", "Pr", "procedure", true , true },
    { "PACKAGE", "Pkg", "package", true , true },
    { "DECLARE", "Anon", NULL, false, true },
    { "TYPE", "Type", "type", true , false},
    { "CURSOR", "Cursor", NULL, true , false},
    { "IF", "Condition", NULL, false, false},
    { "LOOP", "Loop", NULL, false, false},
    { "WHILE", "Loop", NULL, false, false},
    { "FOR", "Loop", NULL, false, false},
    { NULL, NULL, NULL, false, false}
};

static toTreeWidgetItem *toLastItem(toTreeWidgetItem *parent)
{
    toTreeWidgetItem *lastItem = NULL;
    for (toTreeWidgetItem *item = parent->firstChild(); item; item = item->nextSibling())
        lastItem = item;
    return lastItem;
}

// TODO/FIXME: well, icon handling and the "tree item" stuff
// is really ugly. It should be simplified one day (model-view) to
// allow searching, sorting, etc. Of course it should force me to
// understand parser output...
class toContentsItem : public toTreeWidgetItem
{
    public:
        int Line;

        toContentsItem(toTreeWidgetItem *parent, const QString & icon, const QString &name, int line)
            : toTreeWidgetItem(parent, toLastItem(parent), name)
        {
            setup(icon, line);
        }
        toContentsItem(toTreeWidget *parent, const QString & icon, const QString &name, const QString &id, int line)
            : toTreeWidgetItem(parent, name, id)
        {
            setup(icon, line);
        }

    private:
        void setup(const QString & icon, int line)
        {
            Line = line;
            if (!icon.isNull())
                setIcon(0, toIcons::icon(icon));
            int space = text(0).indexOf(" ");
            if (space != -1)
                setText(0, text(0).mid(space));
        }

};

#if TORA3_PARSING
static bool FindKeyword(toSQLParse::statement &statements, bool onlyNames,
                        bool &declaration, int &line, QString &name,
                        QString & icon, QString & itemtype)
{
    if (statements.Type == toSQLParse::statement::Keyword ||
            statements.Type == toSQLParse::statement::Token)
    {
        line = statements.Line;
        if (name.isEmpty())
        {
            name = statements.String.toUpper();

            int j;
            for (j = 0; TypeMap[j].Type && TypeMap[j].Type != name; j++)
                ;
            if (TypeMap[j].Type)
            {
                name = TypeMap[j].Description;
                icon = TypeMap[j].Icon;
                itemtype = TypeMap[j].Type;
            }
            else
                name = "Anonymous";

            declaration = TypeMap[j].Declaration;

            if (onlyNames && !TypeMap[j].WantName)
            {
                name.clear();
                return true;
            }

            return !TypeMap[j].WantName;
        }
        else if (statements.String.toUpper() != "BODY")
        {
            name += " " + statements.String;
            return true;
        }
        else
            name += " body";
    }
    for (std::list<toSQLParse::statement>::iterator i = statements.subTokens().begin(); i != statements.subTokens().end(); i++)
    {
        bool ret = FindKeyword(*i, onlyNames, declaration, line, name, icon, itemtype);
        if (ret)
            return ret;
    }
    return false;
}
#endif

/* Parameter t: toPLSQLText::Production - for production compiling (default)
                toPLSQLText::Warning - to compile with warnings enabled
*/
bool toPLSQLEditor::compile(CompilationType t)
{
    QString str = text();
    bool ret = true; // indicates if compilation action was successfull
    if (str.isEmpty())
        return true;

    // What the text creates, by the statement parser: CREATE [OR REPLACE]
    // PACKAGE [BODY] | PROCEDURE | FUNCTION | TYPE [BODY] | TRIGGER [schema.]name
    toAssistantContext::Unit unit;
    int keywordLine = 0;
    if (!toAssistantTools::compileTarget(str, unit, &keywordLine) || unit.type == "VIEW")
    {
        Utils::toStatusMessage(tr("Invalid start of code: CREATE [OR REPLACE] PACKAGE, PROCEDURE, FUNCTION, TYPE or TRIGGER"));
        return false;
    }

    // As one statement, without the slash of SQL*Plus behind it, and "or
    // replaced": the object exists as a rule
    QString sql = str;
    int last = sql.length() - 1;
    while (last > 0 && (sql.at(last).isSpace() || sql.at(last) == '/'))
        last--;
    sql.truncate(last + 1);
    static const QRegularExpression create("^((?:\\s|--[^\\n]*\\n|/\\*.*?\\*/)*)CREATE\\s+(?!OR\\s+REPLACE\\b)",
                                           QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    sql.replace(create, "\\1CREATE OR REPLACE ");

    const QString owner = unit.owner.isEmpty() ? Schema : unit.owner;
    compilation_error = "";
    try
    {
        // in the editor's schema where the text names none; a session of
        // its own: Oracle commits DDL, and nothing of the user's is in it
        toConnectionSubLoan conn(toConnection::currentConnection(this), owner);
        toQuery q(conn, sql, toQueryParams());
        q.eof();    // a toQuery runs its statement on the first read
        setModified(false);
    }
    catch (const QString &exc)
    {
        // ORA-24344: created, with compilation errors - those are read below
        if (exc.contains("ORA-24344"))
            setModified(false);
        else
        {
            // save compilation execution error to be added to error list later by readErrors()
            compilation_error = exc;
            ret = false;
        }
    }
    Schema = owner.toUpper();
    Object = unit.name;
    Type = unit.type;
    // Oracle counts the lines of its errors from the line of the keyword
    ErrorLineOffset = keywordLine;

    if (ret && (t == toPLSQLEditor::Warning || t == toPLSQLEditor::Debug))
    {
        try
        {
            const bool body = Type.endsWith(" BODY");
            QString alter = t == toPLSQLEditor::Debug
                ? QString("ALTER %1 \"%2\".\"%3\" COMPILE DEBUG%4").arg(body ? Type.left(Type.length() - 5) : Type, Schema, Object, body ? QString(" BODY") : QString())
                : QString("ALTER %1 \"%2\".\"%3\" COMPILE %4PLSQL_WARNINGS='ENABLE:ALL'")
                            .arg(body ? Type.left(Type.length() - 5) : Type, Schema, Object, body ? QString("BODY ") : QString());
            toConnectionSubLoan conn(toConnection::currentConnection(this));
            toQuery w(conn, alter, toQueryParams());
            w.eof();
        }
        catch (const QString &exc)
        {
            if (!exc.contains("ORA-24344"))
            {
                compilation_error = exc;
                ret = false;
            }
        }
    }
    readErrors(toConnection::currentConnection(this));
    emit contentChanged();
    parent_widget->resizeResults();

    return ret;
}

void toPLSQLEditor::setFilename(const QString &file)
{
    Filename = file;
}

QString const& toPLSQLEditor::filename(void) const
{
    return Filename;
}

static toSQL SQLReadSource("toPLSQLEditor:ReadSource",
                           "SELECT Text FROM SYS.All_Source\n"
                           " WHERE OWNER = :f1<char[101]>\n"
                           "   AND NAME = :f2<char[101]>\n"
                           "   AND TYPE = :f3<char[101]>\n"
                           " ORDER BY Type,Line",
                           "Read sourcecode for object");

static toSQL SQLReadErrors("toPLSQLEditor:ReadErrors",
                           "SELECT attribute, Line,Text FROM SYS.All_Errors\n"
                           " WHERE OWNER = :f1<char[101]>\n"
                           "   AND NAME = :f2<char[101]>\n"
                           "   AND TYPE = :f3<char[101]>\n"
                           " ORDER BY Attribute, Type, Line",
                           "Get lines with errors in object (Observe first line 0)",
                           "1000",
                           "Oracle");
static toSQL SQLReadErrors9("toPLSQLEditor:ReadErrors",
                            "SELECT 'ERROR', Line,Text FROM SYS.All_Errors\n"
                            " WHERE OWNER = :f1<char[101]>\n"
                            "   AND NAME = :f2<char[101]>\n"
                            "   AND TYPE = :f3<char[101]>\n"
                            " ORDER BY Type, Line",
                            "",
                            "0900");

int toPLSQLEditor::ID = 0;

toPLSQLEditor::toPLSQLEditor(QWidget *parent)
    : toDebugText(parent, QString::number(++ID).toLatin1())
    , Editor(NULL)
{
    parent_widget = (toPLSQLWidget*)parent;
}

void toPLSQLEditor::clear(void)
{
    setData(QString(), QString(), QString());
    super::clear();
}

/* This function is called after compiling the code.
   It's purpose is to read list of warnings/errors.
*/
bool toPLSQLEditor::readErrors(toConnection &conn)
{
    int errorCount = 0, warningCount = 0;

    try
    {
        toConnectionSubLoan conn(toConnection::currentConnection(this));
        toQuery errors(conn, SQLReadErrors, toQueryParams() << Schema << Object << Type);
        QMultiMap<int, QString> Errors;
        QMultiMap<int, QString> Warnings;
        QMultiMap<int, QString> Static; // dummy empty array used to clear static messages

        int line;
        QString errType;

        // add compilation execution error (if there was one)
        if (!compilation_error.isEmpty())
        {
            Errors.insert(1, compilation_error);
            errorCount++;
        }

        while (!errors.eof())
        {
            errType = (QString)errors.readValue(); // "ERROR"/"WARNING" etc.
            line = errors.readValue().toInt();
            line += ErrorLineOffset;
            if (errType == PLSQL_ERROR)
            {
                Errors.insert(line, (QString)errors.readValue());
                errorCount++;
            }
            else // "WARNING"
            {
                Warnings.insert(line, (QString)errors.readValue());
                warningCount++;
            }
        }
        setErrors(Errors);

        emit errorsChanged(PLSQL_ERROR, Errors, true);
        emit errorsChanged(PLSQL_WARNING, Warnings);
        emit errorsChanged(PLSQL_STATIC, Static); // clear all static check messages ir result pane
        setErrors(Static, false); // remove static error markers in code

        return true;
    }
    TOCATCH
    return false;
}

bool toPLSQLEditor::readData(toConnection &conn/*, toTreeWidget *Stack*/)
{
    try
    {
        toConnectionSubLoan c(conn);
        toQuery lines(c, SQLReadSource, toQueryParams() << Schema << Object << Type);

        SourceRead = false;
        QString str = "CREATE OR REPLACE ";
        bool firstLine = true; // first line of code returned, this line contains program unit type, name etc.
        while (!lines.eof())
        {
            if (firstLine)
            {
                /* Process the first line of code as the code returned may contain some extra spaces after
                * unit type and actual name which causes irritations when saving code to code versioning systems
                 */
                QString s = (QString)lines.readValue();
                int pos = -1; // of the name; none for a line that begins with something else
                if (s.startsWith("PACKAGE BODY", Qt::CaseInsensitive))
                {
                    pos = 13;
                }
                else if (s.startsWith("PACKAGE", Qt::CaseInsensitive))
                {
                    pos = 8;
                }
                else if (s.startsWith("PROCEDURE", Qt::CaseInsensitive))
                {
                    pos = 10;
                }
                else if (s.startsWith("FUNCTION", Qt::CaseInsensitive))
                {
                    pos = 9;
                }
                else if (s.startsWith("TYPE BODY", Qt::CaseInsensitive))
                {
                    pos = 10;
                }
                else if (s.startsWith("TYPE", Qt::CaseInsensitive))
                {
                    pos = 5;
                }
                while (pos >= 0 && pos < s.length() && s.at(pos) == ' ')
                    s.remove(pos, 1); // remove all extra spaces between unit type and unit name
                // Another schema's unit says whose it is: the text compiled
                // or saved as it stands would else make one of the login's.
                static const QRegularExpression qualified("^(\"[^\"]+\"|[\\w$#]+)\\s*\\.");
                if (pos >= 0 && pos < s.length() && Schema.compare(conn.user(), Qt::CaseInsensitive) != 0
                        && !qualified.match(s.mid(pos)).hasMatch())
                {
                    static const QRegularExpression plainName("^[A-Z][A-Z0-9_$#]*$");
                    s.insert(pos, (plainName.match(Schema).hasMatch() ? Schema : '"' + Schema + '"') + ".");
                }
                str += s;
                firstLine = false;
            }
            else
            {
                str += (QString)lines.readValue();
            }
        }
        // no line: there is no such source, and what would stand here is
        // no statement
        SourceRead = !firstLine;
        if (!SourceRead)
            str.clear();
        else
            str += "\n/";
        setText(str);
        setModified(false);
        setCurrentDebugLine(-1);

        emit contentChanged();

        if (str.isEmpty())
            return false;
        else
            return readErrors(conn);
    }
    TOCATCH
    return false;
}

#if TORA3_PARSING
/* Process a given statement and find any lists in it which should be block arguments.
 * Put those arguments in a code hearchy tree.
 */
void toPLSQLWidget::updateArguments(toSQLParse::statement &statements, toTreeWidgetItem *parent)
{
    for (std::list<toSQLParse::statement>::iterator i = statements.subTokens().begin(); i != statements.subTokens().end(); i++)
    {
        if ((*i).isList())
        {
            bool first = true;
            for (std::list<toSQLParse::statement>::iterator j = (*i).subTokens().begin(); j != (*i).subTokens().end(); j++)
            {
                if ((*j).String == ",")
                    first = true;
                else if (first)
                {
                    // arguments
                    new toContentsItem(parent, "argument", (*j).String, (*j).Line);
                    first = false;
                }
            }
        }
    }
}
#endif

/* Loops through given statement and fills in code hierarchy: adds corresponding
 * items (procedure/function names, parameters, loops etc.) to the given parent
 * widget item.
 */
#if TORA3_PARSING
void toPLSQLWidget::updateContent(toSQLParse::statement &statements,
                                  toTreeWidgetItem *parent,
                                  const QString &id)
{
    toTreeWidgetItem *item = NULL;
    int line;
    QString name;
    bool declaration;
    QString icon;
    QString itemtype;
//TODO
//    if (!FindKeyword(statements, statements.Type == toSQLParse::statement::Statement, declaration, line, name, icon, itemtype) || name.isNull())
//        return ;

    // Find position in code hearchy tree where information about given statement should be added
    if (parent)
        item = new toContentsItem(parent, icon, name, line);
    else
    {
        for (item = m_contents->firstChild(); item; item = item->nextSibling())
            if (item->text(0) == name && item->text(1) == id)
            {
                item->setText(2, QString());
                break;
            }
        if (!item)
        {
            item = new toContentsItem(m_contents, icon, "Item Unit Content", id, line);
        }
        else
        {
            while (item->firstChild())
                delete item->firstChild();
            toContentsItem *ci = dynamic_cast<toContentsItem *>(item);
            if (ci)
                ci->Line = line;
        }
        item->setOpen(true);
    }

    std::list<toSQLParse::statement>::iterator i = statements.subTokens().begin();
    // Process first subtoken which can be arguments
    if (statements.Type == toSQLParse::statement::Block)
    {
        if (i != statements.subTokens().end())
        {
            updateArguments(*i, item);
            i++;
        }
    }
    else
    {
        updateArguments(statements, item);
        if (i != statements.subTokens().end())
            i++;
    }
    // Process remaining subtokens
    while (i != statements.subTokens().end())
    {
        if ((*i).isBlock() || (*i).isStatement())
        {
            if (declaration)
            {
                std::list<toSQLParse::statement>::iterator j = (*i).subTokens().begin();
                if (j != (*i).subTokens().end())
                {
                    if ((*j).String.toUpper() == "BEGIN")
                        declaration = false;
                    else if ((*j).isToken() && (*j).String.toUpper() != "END")
                        // variables
                        new toContentsItem(item, "type", (*j).String, (*j).Line);
                }
            }
            updateContent(*i, item);
        }
        i++;
    }
    if (!parent && !item->firstChild())
        delete item;
}
#endif

/* This function should be called after updating editor content (procedure, funcion,
 * package etc.). This function will update code tree according to new code.
 */
void toPLSQLWidget::updateContent(toPLSQLEditor *ed)
{
#if TORA3_PARSING
    // Splits text (code) in editor to tokens
    toSQLParse::editorTokenizer tokenizer(ed);
    // Parse tokens to statements
    std::list<toSQLParse::statement> statements = toSQLParse::parse(tokenizer);

    m_contents->clear();

    // Update content tree according to newly parsed statements

    for (std::list<toSQLParse::statement>::iterator i = statements.begin(); i != statements.end(); i++)
        updateContent(*i, NULL, ed->objectName());
#endif
}

void toPLSQLEditor::setData(const QString &schema, const QString &type, const QString &object)
{
    Schema = schema;
    Type = type;
    Object = object;

    update();
}

toPLSQLWidget::toPLSQLWidget(QWidget * parent)
    : QWidget(parent)
{
#if 0
    m_contents = new toTreeWidget(this);
    m_contents->addColumn(tr("Contents"));
    m_contents->setRootIsDecorated(true);
    m_contents->setSorting( -1);
    m_contents->setTreeStepSize(10);
    m_contents->setSelectionMode(toTreeWidget::Single);
    m_contents->setResizeMode(toTreeWidget::AllColumns);
    connect(m_contents, SIGNAL(selectionChanged(toTreeWidgetItem *)),
            this, SLOT(changeContent(toTreeWidgetItem *)));
#endif

    m_editor = new toPLSQLEditor(this);

    m_result = new QTreeWidget(this);
    m_result->setColumnCount(2);
    m_result->setAlternatingRowColors(true);
    m_result->setAllColumnsShowFocus(true);

    m_result->setHeaderLabels(QStringList() << tr("Message") << tr("Line"));
    // a message of the compiler, with the object it is about, to the assistant's chat
    QAction *ask = new QAction(tr("Ask the &assistant to fix this"), m_result);
    ask->setToolTip(tr("Put this message, the line and the object into the field of the assistant's chat"));
    m_result->addAction(ask);
    m_result->setContextMenuPolicy(Qt::ActionsContextMenu);
    connect(ask, &QAction::triggered, this, [this]()
    {
        const QTreeWidgetItem *item = m_result->currentItem();
        if (!item || !item->parent())
            return;   // a heading, not a message
        const QString object = m_editor->object().isEmpty() ? tr("the code in the PL/SQL Editor")
                               : QString("%1 %2.%3").arg(m_editor->type(), m_editor->schema(), m_editor->object());
        toGlobalEventSingle::Instance().sendToAssistant(tr("Compiling %1 gives, at line %2:").arg(object, item->text(1)) + "\n```\n"
                                                        + item->text(0).trimmed() + "\n```\n" + tr("Fix it and compile again.") + "\n");
    });
    m_errItem = m_warnItem = m_staticItem = NULL;

    m_splitter = new QSplitter(Qt::Vertical, this);
    m_splitter->insertWidget(0, m_editor);
    m_splitter->insertWidget(1, m_result);

    errorCount = warningCount = staticCount = 0;
    resizeResults();

    if (layout() == 0)
        setLayout(new QVBoxLayout);
    layout()->addWidget(m_splitter);

    connect(m_editor,
            &toPLSQLEditor::errorsChanged,
            this,
            &toPLSQLWidget::applyResult);
    connect(m_result,
            &QTreeWidget::currentItemChanged,
            this,
            &toPLSQLWidget::goToError);
    connect(m_editor, &toPLSQLEditor::contentChanged,
            this, qOverload<>(&toPLSQLWidget::updateContent));

    QSettings s;
    s.beginGroup("toPLSQLEditor");
    m_splitter->restoreState(s.value("splitterWidget").toByteArray());
    s.endGroup();
}

toPLSQLWidget::~toPLSQLWidget()
{
    // closeEvent is not called at all
    QSettings s;
    s.beginGroup("toPLSQLEditor");
    s.setValue("splitterWidget", m_splitter->saveState());
    s.endGroup();
}

/* If NULL is given as type - removes all error, warning and static check messages
   from m_result list. If argument type has a value - only messages of given type
   are removed.
*/
void toPLSQLWidget::cleanupResults(const QString & type)
{
    if ((m_errItem != NULL) && (type == PLSQL_ERROR || type.isNull()))
    {
        for (const auto takeChildren = m_errItem->takeChildren(); QTreeWidgetItem *c : takeChildren)
        delete c;
        delete m_errItem;
        m_errItem = NULL;
    }

    if ((m_warnItem != NULL) && (type == PLSQL_WARNING || type.isNull()))
    {
        for (const auto takeChildren = m_warnItem->takeChildren(); QTreeWidgetItem *c : takeChildren)
        delete c;
        delete m_warnItem;
        m_warnItem = NULL;
    }

    if ((m_staticItem != NULL) && (type == PLSQL_STATIC || type.isNull()))
    {
        for (const auto takeChildren = m_staticItem->takeChildren(); QTreeWidgetItem *c : takeChildren)
        delete c;
        delete m_staticItem;
        m_staticItem = NULL;
    }
} // cleanupResults

/* Resize result pane depending on number of errors, warnings etc. That is if there is anything
   to show there - restore it's size to "visible". If there are no messages to show - collapse it.
*/
int resultSize = 1;
void toPLSQLWidget::resizeResults(void)
{
    QList<int> widget_sizes = m_splitter->sizes();

    if (errorCount == 0 && warningCount == 0 && staticCount == 0 && widget_sizes[1] > 0)
    {
        resultSize = widget_sizes[1];
        widget_sizes[1] = 0;
        m_splitter->setSizes(widget_sizes);
    }
    else if ((errorCount > 0 || warningCount > 0 || staticCount > 0) && (widget_sizes[1] == 0))
    {
        widget_sizes[1] = resultSize;
        m_splitter->setSizes(widget_sizes);
    }
} // resizeRezults

void toPLSQLWidget::setCount(const QString & type, const int count)
{
    if (type == PLSQL_ERROR)
    {
        errorCount = count;
    }
    else if (type == PLSQL_WARNING)
    {
        warningCount = count;
    }
    else if (type == PLSQL_STATIC)
    {
        staticCount = count;
    }
} // setCount

/* Applies list of errors, warnings or static check observations to corresponding node
   in results list. This will usually be called after some parts of this list have
   changed: after compiling (twice: once for errors and once for warnings) or after
   runing statick check (once: for static observations only).
   Parameters:
     type - PLSQL_ERROR, PLSQL_WARNING or PLSQL_STATIC
     values - multimap containing list of errors or warnings with
              line number and description
     cleanup - cleanup result pane of any messages (including root elements):
               if true - clears all error, warning and static test errors
               if false - only messages of given type are cleared
*/
void toPLSQLWidget::applyResult(const QString & type,
                                const QMultiMap<int, QString> & values,
                                const bool cleanup)
{
    QTreeWidgetItem * item = 0; // abstract item will be used as list of errors or
    // warnings or static check observations etc.
    int count = 0;

    if (cleanup) cleanupResults();
    else cleanupResults(type);

    if (values.empty())
    {
        setCount(type, 0);
        return;
    }

    if (type == PLSQL_ERROR)
    {
        m_errItem = new QTreeWidgetItem(m_result, QStringList() << tr("Errors") << "");
        item = m_errItem;
    }
    else if (type == PLSQL_WARNING)
    {
        m_warnItem = new QTreeWidgetItem(m_result, QStringList() << tr("Warnings") << "");
        item = m_warnItem;
    }
    else if (type == PLSQL_STATIC)
    {
        m_staticItem = new QTreeWidgetItem(m_result, QStringList() << tr("Static check") << "");
        item = m_staticItem;
    }
    else
    {
        TLOG(2, toDecorator, __HERE__) << "Unknown type " << type << " in toPLSQLWidget::applyResult";
        return; // no item to add them to
    }

    // add new items to the list
    QMultiMap<int, QString>::const_iterator i = values.constBegin();
    while (i != values.constEnd())
    {
        QStringList l(i.value());
        l.append(QString().setNum(i.key()));
        item->addChild(new QTreeWidgetItem(item, l));
        ++i;
        count++;
    }

    setCount(type, count);

    m_result->expandItem(item);
    m_result->resizeColumnToContents(0);
} // applyResult

/* Called whenever user selects an error, warning or static observation in results list.
   It should place cursor at he position of corresponding error, warning or static
   observation position.
   Parameters:
     current - newly selected item
     <second parameter> - previously selected item - not used
*/
void toPLSQLWidget::goToError(QTreeWidgetItem * current, QTreeWidgetItem *)
{
    // do not try to move cursor when "parent" item in result list is selected
    if (current != m_errItem && current != m_warnItem && current != m_staticItem)
    {
        m_editor->setCursorPosition(current->text(1).toInt() - 1, 0);
        m_editor->setFocus(Qt::OtherFocusReason);
    }
} // goToError

void toPLSQLWidget::changeContent(toTreeWidgetItem *ci)
{
    toContentsItem *item = dynamic_cast<toContentsItem *>(ci);
    if (item)
    {
        while (ci->parent())
            ci = ci->parent();
        m_editor->setCursorPosition(item->Line, 0);
    }
    m_editor->setFocus(Qt::OtherFocusReason);
#ifdef AUTOEXPAND
    else
        ci->setOpen(true);
#endif
}

/* All plsql edit widgets are inherited from toScintilla which does implement
   save feature. We need to overload it here in order to handle saving of
   package specification and body into one file.
*/
bool toPLSQLEditor::editSave(bool askfile)
{
    // Only packages should be handled differently, for all other types
    // call original version of save function
    // TODO: types as well?

    //TODO
    //	if ((Type != "PACKAGE") && (Type != "PACKAGE BODY"))
    //        return toMarkedEditor::editSave(askfile);

    QFileInfo file(filename());
    QString fn = filename();

    if (askfile || fn.isEmpty())
    {
        // get list of default extensions
        QString t;
        t = Utils::GetExtensions();
        // append extensions for package spec+body
        // TODO: make this extension configurable
        t.append(";;Spec & Body (*.pls)");
        fn = Utils::toSaveFilename(file.dir().path(), t, this);
    }

    if (fn.isEmpty())
        return false;
    QString why;
    const bool saved = saveTo(fn, askfile, why);
    if (!saved && !why.isEmpty())
        Utils::toStatusMessage(why);
    return saved;
} // editSave

// Writes this sheet to a file as Save does: a package or type saved as
// .pls goes there with its other part, the specification first.
bool toPLSQLEditor::saveTo(const QString &fn, bool askfile, QString &why)
{
    const auto refuse = [&why](const QString &reason) { why = reason; };
    // a sheet that is no object of the database, and code that has no
    // second part, is saved as it is, whatever the file is called
    if (fn.endsWith(".pls") && Editor && !Object.isEmpty()
            && (Type == "PACKAGE" || Type == "PACKAGE BODY" || Type == "TYPE" || Type == "TYPE BODY"))
    {
        // if .pls was chosen - both spec and body must be saved in one file

        // find another part of package
        toPLSQLEditor * other_part = (Editor->getAnotherPart(Schema, Object, Type));

        if (other_part == NULL)
        {
            // a specification without a body in the database is all
            // there is: it is saved as such
            const bool specAlone = (Type == "PACKAGE" || Type == "TYPE") && !Editor->hasCode(Schema, Type + " BODY", Object);
            if (!specAlone)
            {
                refuse(qApp->translate("toPLSQLText", "The other part, specification or body, is not open in a tab: nothing was "
                                                       "saved. Open it, or save this part alone as a .sql file."));
                return false;
            }
            if (!Utils::toWriteFile(fn, text() + "\n"))
                return false;
            toGlobalEventSingle::Instance().addRecentFile(fn);
            setFilename(fn);
            setModified(false);
            return true;
        }
        // The other part has a file of its own: Save does not move it
        // into this one unasked. (Save As to a .pls file is the user's
        // word that both parts go there.)
        if (!askfile && !other_part->filename().isEmpty() && other_part->filename() != fn)
        {
            refuse(qApp->translate("toPLSQLText", "The other part, specification or body, is kept in a file of its own, %1, "
                                                   "and a .pls file holds both parts: nothing was saved. Use Save As to put both into one "
                                                   "file, or to save this part alone as a .sql file.")
                                   .arg(QDir::toNativeSeparators(other_part->filename())));
            return false;
        }
        if (other_part->discarded() && other_part->isModified())
        {
            refuse(qApp->translate("toPLSQLText", "The changes of the other part were discarded, and a .pls file holds both "
                                                   "parts: nothing was saved. Save this part alone as a .sql file."));
            return false;
        }
        // half a file is none: a part without text is not written as a statement
        if (text().trimmed().isEmpty() || other_part->text().trimmed().isEmpty())
        {
            refuse(qApp->translate("toPLSQLText", "One of the two parts has no text: nothing was saved."));
            return false;
        }

        // save specification first
        if (Type == "PACKAGE" || Type == "TYPE")
        {
            if (!Utils::toWriteFile(fn, text() + "\n" + other_part->text() + "\n"))
                return false;
        }
        else
        {
            if (!Utils::toWriteFile(fn, other_part->text() + "\n" + text() + "\n"))
                return false;
        }
        toGlobalEventSingle::Instance().addRecentFile(fn);
        setFilename(fn);
        other_part->setFilename(fn);
        setModified(false);
        other_part->setModified(false);
#if 0
        emit fileSaved(fn);
        emit other_part->fileSaved(fn);
#endif
        return true;
    }
    else
    {
        // if something else (not .pls) was chosen - then default
        // functionality (save only current tab) must be performed
        // set chosen file
        // (the default save asks for a file once more, so the text is
        // written here; nothing was written at all, with no word of it)
        if (!Utils::toWriteFile(fn, text()))
            return false;
        toGlobalEventSingle::Instance().addRecentFile(fn);
        setFilename(fn);
        setModified(false);
        return true;
    }
    return false;
} // saveTo
