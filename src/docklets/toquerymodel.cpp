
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

#include "docklets/toquerymodel.h"
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include "widgets/toworkspace.h"
#include "core/toshellpart.h"
#include "core/tolook.h"
#include "core/tomainwindow.h"
#include "core/utils.h"
#include "core/toicons.h"
#include <QtCore/QRegularExpression>
#include "core/utils.h"
#include "core/tologger.h"

#include "parsing/tsqlparse.h"
#include "docklets/toastwalk.h"
#include "editor/toworksheettext.h"
#include "tools/toworksheet.h"

#include "dotgraphview.h"
#include "dotgraph.h"

#include <QtCore/QTimerEvent>
#include <QTabWidget>
#include <QListView>

#define TOOL_NAME "QueryModel"

char* workaround(char *buf, int n, FILE* fp)
{
    return fgets(buf, n, fp);
};

REGISTER_VIEW(TOOL_NAME, toQueryModel);

toQueryModel::toQueryModel(QWidget *parent, toWFlags flags)
    : toDocklet(tr(TOOL_NAME), parent, flags)
    , m_widget(NULL)
    , m_timerID(-1)
{
    setObjectName("Query model");

    {
        m_widget = new DotGraphView( NULL /*actionCollection()*/, this);
        m_widget->initEmpty();
        m_widget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        connect(m_widget, qOverload<const QMap<QString,QString>&>(&DotGraphView::selected), this, &toQueryModel::elementSelected);
        // connect( m_widget, SIGNAL( graphLoaded() ),
        //   this, SIGNAL( graphLoaded() ) );
        // connect( m_widget, SIGNAL( newEdgeAdded(const QString&, const QString&) ),
        //   this, SIGNAL( newEdgeAdded(const QString&, const QString&) ) );
        // connect( m_widget, SIGNAL( newNodeAdded(const QString&) ),
        //   this, SIGNAL( newNodeAdded(const QString&) ) );
        // connect( m_widget, SIGNAL( removeEdge(const QString&) ),
        //   this, SIGNAL( removeEdge(const QString&) ) );
        // connect( m_widget, SIGNAL( removeElement(const QString&) ),
        //   this, SIGNAL( removeElement(const QString&) ) );
        // connect( m_widget, SIGNAL( selectionIs(const QList<QString>, const QPoint&) ),
        //   this, SIGNAL( selectionIs(const QList<QString>, const QPoint&) ) );
        // connect( m_widget,
        //   SIGNAL( contextMenuEvent(const QString&, const QPoint&) ),
        //   this,
        //   SIGNAL( contextMenuEvent(const QString&, const QPoint&) ) );
        // connect( m_widget,
        //   SIGNAL( newEdgeFinished(const QString&, const QString&, const QMap<QString, QString>&) ),
        //   this,
        //   SIGNAL( newEdgeFinished(const QString&, const QString&, const QMap<QString, QString>&) ) );
        // connect( m_widget, SIGNAL( hoverEnter(const QString&)) ,
        //   this, SIGNAL( hoverEnter(const QString&) ) );
        // connect( m_widget, SIGNAL( hoverLeave(const QString&)) ,
        //   this, SIGNAL( hoverLeave(const QString&)) );
        ///m_widget->loadLibrary(QString("/tmp/example1.dot"));

        setFocusProxy(m_widget); // TODO ?? What is this??
        setWidget(m_widget); // TODO ?? What is this??
    };

    {
        //GVC_t *gvc = gvContext();

        ////graph_t *g;
        ////g = agopen("TST", AGRAPH);
        ////FILE* fp = fopen("D:\\DEVEL\\tc.dot", "r");
        ////g = agread(fp);
        ////g=agread_usergets(fp,workaround);

        ////m_widget->loadLibrary(g);

        /////QString file("D:\\DEVEL\\tc.dot");
        /////m_widget->loadDot(file);
        /////m_widget->loadLibrary(file);

        //QMap<QString,QString> ga;
        //ga["id"] = "Query";
        //ga["compound"] = "true";
        //ga["shape"] = "circle";

        //m_widget->graph()->setGraphAttributes(ga);

        //QMap<QString,QString> na;
        //na["name"] = "Acko";
        //na["label"] = "AckoL";
        //na["fontsize"] = "5";
        //na["comment"]="ACKO";
        //na["id"]="A";
        //QMap<QString,QString> nb;
        //nb["name"] = "Becko";
        //nb["label"] = "laBel";
        //nb["fontsize"] = "10";
        //nb["comment"]="BEEE";
        //nb["id"]="B";


        //m_widget->graph()->addNewNode(na);
        //m_widget->graph()->addNewNode(nb);

        //m_widget->graph()->update();
    }

    // what it shows, as text
    toShellPart *said = new toShellPart("query_model", tr("The tables of the query at the cursor and how it joins them"), toShellPart::Panel, this);
    said->read = [this]()
    {
        QJsonArray tables, joins;
        for (const toQueryShape::Table &table : m_shape.tables)
            tables << QJsonObject { { "table", table.name }, { "alias", table.alias }, { "join_columns", QJsonArray::fromStringList(table.keys) } };
        for (const toQueryShape::Join &join : m_shape.joins)
            joins << QString("%1 = %2").arg(join.left, join.right);
        QJsonObject result { { "statement", m_lastText.left(4000) }, { "tables", tables }, { "joins", joins } };
        if (m_shape.nested)
            result.insert("has_subqueries", true);
        if (!isEnabled())
            result.insert("note", "the Query Model needs Graphviz (the program dot), which was not found");
        else if (m_lastText.isEmpty())
            result.insert("note", "nothing read yet: it follows the statement at the cursor of the SQL Editor in front, within five seconds, while it shows");
        return result;
    };
    if (DotGraph::hasValidPath())
    {
        m_timerID = startTimer(5000);
    }
    else
    {
        setDisabled(true);
        blockSignals(true);
    }
    ///TLOG(0,toDecorator,__HERE__) << "void toQueryModel::timerEvent(QTimerEvent *e) fired" << std::endl;
}

void toQueryModel::timerEvent(QTimerEvent *e)
{
    QString newText;
    ///TLOG(0,toDecorator,__HERE__) << "void toQueryModel::timerEvent(QTimerEvent *e) fired" << std::endl;

    if (m_timerID == e->timerId())
    {
        // if( m_currentEditor->m_current)
        //  TLOG(0,toDecorator,__HERE__) << m_currentEditor->m_current->editText().toStdString() << std::endl;
    }
    else
    {
        toDocklet::timerEvent(e);
    }

    // Closed, it opens for a query that joins tables, if the user has it so
    // (it is theirs to close: closing it by hand ends that)
    // (on screen is where the drawing is, whatever holds it: a workspace may
    // show it as a page of its own)
    const auto onScreen = [this]() { return (m_widget && m_widget->isVisible()) || (m_standIn && m_standIn->isVisible()); };
    const bool closed = !onScreen();
    if (closed && !toLook::queryModelOpens())
        return;

    m_currentEditor = toEditWidget::findEdit(QApplication::focusWidget());
    // the keyboard is elsewhere (in the Assistant, in a side panel): the SQL Editor in front it is
    if (m_currentEditor == NULL)
        if (toWorksheet *sheet = qobject_cast<toWorksheet*>(toWorkSpaceSingle::Instance().currentTool()))
            m_currentEditor = sheet->editor();
    // no SQL Editor in front: what it drew belongs to no statement on screen
    if ( m_currentEditor == NULL)
    {
        forget();
        return;
    }

    if (toWorksheetText *t = dynamic_cast<toWorksheetText*>(m_currentEditor))
    {
        // the worksheet that holds the editor, however deep in its panes
        toWorksheet *w = nullptr;
        for (QWidget *above = t->parentWidget(); above && !w; above = above->parentWidget())
            w = dynamic_cast<toWorksheet*>(above);
        if (w)
        {
            const toSyntaxAnalyzer::statement statement = w->editor()->currentStatement();
            // its statements are being found: the picture stays until they are
            if (statement.pending)
                return;
            newText = statement.sql;
        }
    }
    else
    {
        newText = m_currentEditor->editText();
    }

    if ( newText == m_lastText)
        return;

    if (newText.isEmpty())
    {
        forget();
        return;
    }

    if (closed)
    {
        if (!joins(newText))
            return;
        if (toMainWindow *window = toMainWindow::lookup())
            window->showDocklet(this, true);
        if (!onScreen())
            return;
    }

    m_lastText = newText;

    try
    {
        std::unique_ptr <SQLParser::Statement> stat = SQLParser::parseStatement("OracleDML", m_lastText, "");
        TLOG(0, toDecorator, __HERE__) << "Parsing ok:" << std::endl
                                       << stat->root()->toStringRecursive().toStdString() << std::endl;

        //delete(m_widget);
        //m_widget = new KGraphViewer::DotGraphView( NULL /*actionCollection()*/, this);
        m_widget->initEmpty();
        //m_widget->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
        //setFocusProxy(m_widget); // TODO ?? What is this??
        //setWidget(m_widget); // TODO ?? What is this??
        toQueryShape shape;
        toASTWalk(stat.get(), m_widget->graph(), &shape);
        m_widget->prepareSelectSinlgeElement();
        m_shape = shape;
        emit shapeChanged(shape);
    }
    catch ( SQLParser::ParseException const &e)
    {

    }
    catch (...)
    {

    }
}

void toQueryModel::forget()
{
    if (m_lastText.isEmpty() && m_shape.tables.isEmpty())
        return;
    m_lastText.clear();
    m_widget->initEmpty();
    m_shape = toQueryShape();
    emit shapeChanged(m_shape);
}

void toQueryModel::setStandIn(QWidget *shown)
{
    m_standIn = shown;
}

bool toQueryModel::joins(const QString &sql)
{
    // A query of two tables or more: the word JOIN, or a comma in a FROM
    // list. A quick look at the text; what is drawn comes from the parser.
    static const QRegularExpression join("\\bjoin\\b", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression list("\\bfrom\\s+[\\w.$#\"]+(\\s+\\w+)?\\s*,\\s*[\\w.$#\"]+", QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression query("^\\s*(select|with)\\b", QRegularExpression::CaseInsensitiveOption);
    return query.match(sql).hasMatch() && (join.match(sql).hasMatch() || list.match(sql).hasMatch());
}

void toQueryModel::closeEvent(QCloseEvent *event)
{
    // closed by the user: it stays closed until they open it (View menu)
    if (isVisible() && toLook::queryModelOpens())
    {
        toLook::setQueryModelOpens(false);
        Utils::toStatusMessage(tr("QueryModel stays closed until you open it from the View menu"), false, false);
    }
    toDocklet::closeEvent(event);
}

void toQueryModel::showEvent(QShowEvent *event)
{
    // on screen (opened by hand from the View menu or its tab at the side,
    // or by itself): from here on it may open by itself again
    toLook::setQueryModelOpens(true);
    toDocklet::showEvent(event);
}

QIcon toQueryModel::icon() const
{
    return toIcons::icon("querymodel");
}


QString toQueryModel::name() const
{
    return tr(TOOL_NAME);
}

void toQueryModel::describeSlot(void)
{
#ifdef GV_LIB
    GVC_t *gvc = gvContext();
    graph_t *g = agopen("TST", AGRAPH);

    m_widget->loadLibrary(g);
#endif
    QMap<QString, QString> ga;
    ga["compound"] = "true";

    m_widget->graph()->setGraphAttributes(ga);

    QMap<QString, QString> na;
    na["name"] = "Acko";
    na["label"] = "AckoL";
    na["fontsize"] = "5";
    na["comment"] = "ACKO";

    m_widget->graph()->addNewNode(na);

    toASTWalk(NULL, m_widget->graph());

    m_widget->graph()->update();
}

void toQueryModel::elementSelected(const QMap<QString,QString>&element)
{
    // TODO if m_currentEditor already closed, this will SEGFAULT
    if (!m_currentEditor)
        return;

    if (toWorksheetText *t = dynamic_cast<toWorksheetText*>(m_currentEditor))
    {
        if (!element.contains("comment"))
            return;

        QString comment = element["comment"];

        QRegularExpression commentRegexp("\\[([0-9]+),([0-9]+)\\]");
        QRegularExpressionMatch commentMatch = commentRegexp.match(comment);
        int pos = commentMatch.capturedStart();
        if (pos > -1) {
            QString lineStr = commentMatch.captured(1);
            QString linePos = commentMatch.captured(2);

            int position = t->positionFromLineIndex(lineStr.toInt() - 1, linePos.toInt());
            t->gotoPosition(position);
            t->setFocus();
            t->ensureLineVisible(lineStr.toInt() - 1);
        }
    }
}

