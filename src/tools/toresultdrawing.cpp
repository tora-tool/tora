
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

#include "toresultdrawing.h"
#include "core/toicons.h"

#include <QVBoxLayout>

#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"

#include "dotgraph.h"
#include "dotgraphview.h"


#include <QStyle>
#include <QSlider>
#include <QVBoxLayout>
#include <QToolBar>
#include <QAction>
#include <QMouseEvent>
#include <QStyleOptionSlider>

class MySlider : public QSlider
{
    public:
        explicit MySlider(QWidget *parent = 0) : QSlider(parent) {};
        explicit MySlider(Qt::Orientation orientation, QWidget *parent = 0) : QSlider(orientation, parent) {};
    protected:
        void mousePressEvent ( QMouseEvent * event )
        {
            QStyleOptionSlider opt;
            initStyleOption(&opt);
            QRect sr = style()->subControlRect(QStyle::CC_Slider, &opt, QStyle::SC_SliderHandle, this);

            if (event->button() == Qt::LeftButton &&
                    sr.contains(event->pos()) == false)
            {
                int newVal;
                if (orientation() == Qt::Vertical)
                    newVal = minimum() + ((maximum()-minimum()) * (height()-event->position().toPoint().y())) / height();
                else
                    newVal = minimum() + ((maximum()-minimum()) * event->position().toPoint().x()) / width();

                if (invertedAppearance() == true)
                    setValue( maximum() - newVal );
                else
                    setValue(newVal);

                event->accept();
            }
            QSlider::mousePressEvent(event);
        }
};

// BIG FAT WARNING - this query causes: ORA-07445: exception encountered: core dump [lnxmin()+2384] [SIGSEGV]
// on 11gR1. Use "alter session set OPTIMIZER_FEATURES_ENABLE='10.2.0.4';" as a workaround
// Note: the query is not bi-directional
static toSQL SQLTableFKWithDistance(
    "toResultDrawing:FKConstraintsWithDistance",
    " SELECT /*+ optimizer_features_enable('10.2.0.4') */ R.*                      \n"
    " --, LEVEL as LVL                                                             \n"
    " FROM (                                                           \n"
    " SELECT                                                                       \n"
    " c.constraint_name                                                            \n" // c1
    " -- max(a.constraint_name) as constraint_name                                 \n"
    " -- , c.constraint_name                                                       \n"
    " , max(r.constraint_name) as r_constraint_name                                \n" // c2
    " , max(c.owner)           as owner                                            \n" // c3
    " , max(c.table_name)      as table_name                                       \n" // c4
    " , c.column_name          as column_name                                      \n" // c5
    " , max(r.owner)           as r_owner                                          \n" // c6
    " , max(r.table_name)      as r_table_name                                     \n" // c7
    " , max(r.column_name)     as r_column_name                                    \n" // c8
    " , max(a.constraint_type)                                                     \n" // c9
    " FROM sys.all_constraints a                                                   \n"
    " JOIN sys.all_cons_columns c ON (c.constraint_name = a.constraint_name AND c.owner = a.owner)                                 \n"
    " JOIN sys.all_cons_columns r ON (r.constraint_name = a.r_constraint_name AND r.owner = a.r_owner AND r.position = c.position) \n"
    " WHERE                                                                        \n"
    " a.r_owner =                   :f1<char[101]>                                 \n"
    " AND a.constraint_type = 'R'                                                  \n"
    " GROUP BY c.constraint_name, ROLLUP (c.column_name)                           \n"
    " ) R                                                                          \n"
    " WHERE LEVEL <= :lvl<int>                                                     \n"
    " START WITH r_table_name = :f2<char[101]>                                     \n"
    " CONNECT BY NOCYCLE r_table_name = PRIOR table_name AND r_owner = PRIOR owner \n"
    " UNION ALL                                                                    \n"
    " SELECT R.*                                                                   \n"
    " --, LEVEL as LVL                                                             \n"
    " FROM (                                                                       \n"
    " SELECT                                                                       \n"
    " c.constraint_name                                                            \n"
    " -- max(a.constraint_name) as constraint_name                                 \n"
    " -- , c.constraint_name                                                       \n"
    " , max(r.constraint_name) as r_constraint_name                                \n"
    " , max(c.owner)           as owner                                            \n"
    " , max(c.table_name)      as table_name                                       \n"
    " , c.column_name          as column_name                                      \n"
    " , max(r.owner)           as r_owner                                          \n"
    " , max(r.table_name)      as r_table_name                                     \n"
    " , max(r.column_name)     as r_column_name                                    \n"
    " , max(a.constraint_type)                                                     \n"
    " FROM sys.all_constraints a                                                   \n"
    " JOIN sys.all_cons_columns c ON (c.constraint_name = a.constraint_name AND c.owner = a.owner)                                 \n"
    " JOIN sys.all_cons_columns r ON (r.constraint_name = a.r_constraint_name AND r.owner = a.r_owner AND r.position = c.position) \n"
    " WHERE                                                                        \n"
    " a.r_owner =                   :f1<char[101]>                                 \n"
    " AND a.constraint_type = 'R'                                                  \n"
    " GROUP BY c.constraint_name, ROLLUP( c.column_name)                           \n"
    " ) R                                                                          \n"
    " WHERE LEVEL <= :lvl<int>                                                     \n"
    " START WITH table_name = :f2<char[101]>                                       \n"
    " CONNECT BY NOCYCLE PRIOR r_table_name = table_name AND PRIOR r_owner = owner \n",
    "Get list of all the FK referenced/referencing tables within specified distance",
    "1000",
    "Oracle");

toResultDrawing::Table::Table(QString const& _name)
    : name(_name)
    , edges(0)
{
}

inline size_t qHash(const toResultDrawing::Table &key, size_t seed)
{
    return qHash(key.name, seed);
}

inline bool operator==(toResultDrawing::Table const& one, toResultDrawing::Table const& other)
{
	return one.name == other.name;
}

toResultDrawing::Edge::Edge(QString const& _name, QString const& _from, QString const& _to)
    : name(_name)
    , from(_from)
    , to(_to)
    , minlen(1)
{
}

toResultDrawing::Edge::Edge(QString const& _name, QString const& _from, QString const& _to, unsigned _minlen)
    : name(_name)
    , from(_from)
    , to(_to)
    , minlen(_minlen)
{
}

inline size_t qHash(const toResultDrawing::Edge &key, size_t seed)
{
    return qHash(key.name, seed) ^ qHash(key.from, seed) ^ qHash(key.to, seed);
}

inline bool operator==(toResultDrawing::Edge const& one, toResultDrawing::Edge const& other)
{
	return one.name == other.name && one.from == other.from && one.to == other.to;
}

toResultDrawing::toResultDrawing(QWidget *parent, const char *name, toWFlags f)
    : QWidget(parent, f)
    , toResult()
    , distance(1)
{
    if (name)
        setObjectName(name);

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setContentsMargins(0, 0, 0, 0);
    vbox->setSpacing(0);

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Schema attributes"));
    vbox->addWidget(toolbar);

    refreshAct = toolbar->addAction(
                     toIcons::icon("refresh"),
                     tr("Refresh data"));
    connect(refreshAct, &QAction::triggered, this, [this]() { refresh(); });

    toolbar->addSeparator();

    slider = new MySlider(Qt::Horizontal, toolbar);
    slider->setMinimum(1);
    slider->setMaximum(10);
    slider->setTickPosition(QSlider::TicksAbove);
    slider->setTickInterval(1);
    slider->setToolTip(tr("Distance between the tables in the drawing"));
    toolbar->addWidget(slider);
    connect(slider, &QAbstractSlider::valueChanged, this, &toResultDrawing::setDistance);

    m_dotGraphView = new DotGraphView(NULL, this);
    m_dotGraphView->setEmptyText(tr("The table chosen and the tables\nits foreign keys lead to"));
    m_dotGraphView ->initEmpty();
    m_dotGraphView->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    m_dotGraphView->prepareSelectSinlgeElement();
    vbox->addWidget(m_dotGraphView);
    this->setFocusProxy(m_dotGraphView);
    this->setLayout(vbox);
};


void toResultDrawing::query(const QString &, toQueryParams const& params)
{
    QFont fixed(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfTextFont).toString()));
    toResult::setParams(params);
    toConnection &conn = connection();

    m_dotGraphView->initEmpty();
    QString schema(params.at(0)), table(params.at(1));
    QSet<Table> tables;
    QSet<Edge> edges;

    tables.insert(table);

    DotGraph newGraph("dot");
    QMap<QString,QString> ga;
    ga["id"] = "Schema";
    ga["compound"] = "true";
    ga["shape"] = "box";
    ga["rankdir"] = "BT"; // BOTTOM to TOP arrows
    ga["splines"] = "polyline"; // line polyline curved ortho spline
    // the colors of the window it is drawn in, light or dark
    const QPalette colors = palette();
    m_drawn = true;
    m_drawnOn = colors.color(QPalette::Window);
    const QString ground = colors.color(QPalette::Base).name();
    const QString card = colors.color(QPalette::AlternateBase).name();
    const QString ink = colors.color(QPalette::Text).name();
    const QString line = colors.color(QPalette::Mid).name();
    const QString chosen = colors.color(QPalette::Highlight).name();
    ga["bgcolor"] = ground;
    ga["fillcolor"] = ground;   // what the view takes its ground from

    newGraph.setGraphAttributes(ga);

    toQValue c1, c2, c3, c4, c5, c6, c7, c8, c9;
    // TODO: use toCache here - additional attributes
    toConnectionSubLoan c(conn);
    toQuery QueryC(c, SQLTableFKWithDistance, toQueryParams() << schema.toUpper() << distance << table.toUpper());
    while (!QueryC.eof())
    {
        c1 = QueryC.readValue();
        c2 = QueryC.readValue();
        c3 = QueryC.readValue();
        c4 = QueryC.readValue();
        c5 = QueryC.readValue();
        c6 = QueryC.readValue();
        c7 = QueryC.readValue();
        c8 = QueryC.readValue();
        c9 = QueryC.readValue();

        if ( c5.isNull() && c1.isNull())
        {
            // Here collect FK details (a column list for compound keys)
        }

        if ( c5.isNull() && !c1.isNull()) // c5 (column_name) is null - see rollup def
        {
            unsigned i4 = 1, i7 = 1;
            Table t4(c4), t7(c7);
            if (tables.contains(t4))
                i4 = tables.find(t4)->increment();
            else
                tables.insert(t4); // table_name

            if (tables.contains(t7))
                i7 = tables.find(t7)->increment();
            else
                tables.insert(t7); // r_table_name

            unsigned minlen = (std::max)(i4, i7); minlen /= 10; minlen += 1;
            edges.insert(Edge((QString)c1, (QString)c4, (QString)c7, minlen));
        }
    }


    for (Table const&t : std::as_const(tables))
    {
        QMap<QString,QString> ta; // table attributes
        ta["name"] = t.name;
        ta["label"] = t.name;
        ta["fontsize"] = "12";
        ta["comment"]= t.name;
        ta["id"]= t.name;
        ta["tooltip"] = t.name;
        ta["fontname"] = fixed.family();
        ta["shape"] = "box";
        ta["style"] = "filled";
        ta["fillcolor"] = card;
        ta["fontcolor"] = ink;
        // the table the diagram is of stands out among those it is tied to
        ta["color"] = t.name.compare(table, Qt::CaseInsensitive) == 0 ? chosen : line;
        newGraph.addNewNode(ta);
    }

    for (Edge const&r : std::as_const(edges))
    {
        QMap<QString,QString> ea; // edge attributes
        ea["fontname"] = fixed.family();
        ea["fontsize"] = "12";
        ea["tooltip"] = r.name;
        //ea["label"] = r.name;
        //ea["comment"] = r.name;
        ea["minlen"] = QString::number(r.minlen);
        ea["color"] = line;
        newGraph.addNewEdge(r.from, r.to, ea);
    }

    m_dotGraphView->graph()->updateWithGraph(newGraph);
    m_dotGraphView->graph()->update();
}

/** Clear result widget */
void toResultDrawing::clearData()
{
    m_drawn = false;
    m_dotGraphView->initEmpty();
}

void toResultDrawing::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange && m_drawn && palette().color(QPalette::Window) != m_drawnOn)
    {
        m_drawnOn = palette().color(QPalette::Window);      // once for a change, however many events tell of it
        if (isVisible())
            QMetaObject::invokeMethod(this, &toResultDrawing::redraw, Qt::QueuedConnection);
        else
            m_stale = true;     // a hidden drawing asks the database only when it is looked at again
    }
}

void toResultDrawing::redraw()
{
    m_stale = false;
    if (!m_drawn)
        return;
    try     // called from the event loop: a query that fails must not leave it
    {
        refresh();
    }
    catch (const QString &text)
    {
        Utils::toStatusMessage(text, false, false);
    }
    catch (...)
    {
        Utils::toStatusMessage(tr("The diagram could not be drawn again."), false, false);
    }
}

void toResultDrawing::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_stale)
        QMetaObject::invokeMethod(this, &toResultDrawing::redraw, Qt::QueuedConnection);
}

void toResultDrawing::setDistance(int d)
{
    distance = d;
    refresh();
}
