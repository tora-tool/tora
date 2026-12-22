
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

#include "tools/toresultplan.h"
#include "widgets/totoolwidget.h"
#include "core/tosingletonimpl.h"

#include "core/utils.h"
#include "core/toeventquery.h"
#include "core/tomainwindow.h"
#include "widgets/toresultcombo.h"
#include "widgets/toworkingwidget.h"
#include "core/toconfiguration.h"
#include "core/tomysqlplan.h"
#include "core/topgplan.h"
#include <QtCore/QRandomGenerator>
#include <QtCore/QTimer>
#include <QStackedLayout>
#include <QStatusBar>
#include <QPaintEvent>
#include <QPlainTextEdit>

#include "core/toeditorconfiguration.h"
#include "connection/tooracleconfiguration.h"
#include "tools/tooraclecluster.h"

static toSQL SQLVSQLChildSel("toResultPlan:VSQLChildSel",
                             "SELECT distinct to_char(child_number)||' ('||to_char(plan_hash_value)||')' cn_disp, child_number, sql_id, plan_hash_value\n"
                             "FROM V$SQL_PLAN /*g*/ WHERE sql_id = :sql_id<char[40],in> \n"
                             " AND address = NVL(HEXTORAW(:addr<char[40],in>), address) \n"
                             "--rac AND inst_id = :inst<char[10],in> \n"
                             "ORDER BY child_number",
                             "Get list of child plans for cursor",
                             "1000");

// see bug 2941533
static toSQL SQLViewVSQLPlan("toResultPlan:ViewVSQLPlan",
                             "SELECT /* +NO_MERGE */ ID,NVL(Parent_ID,0) \n"
                             "  , Operation    \n"
                             "  , Options      \n"
                             "  , Object_Name  \n"
                             "  , Optimizer    \n"
                             "  , cost         \n"
                             "  , io_cost      \n"
                             "  , Bytes        \n"
                             "  , Cardinality  \n"
                             "  , partition_start, partition_stop \n"
                             "  , temp_space,time,access_predicates,filter_predicates \n"
                             "FROM (SELECT * FROM V$SQL_PLAN /*g*/ WHERE sql_id = :sqlid<char[40],in> and child_number = :chld<char[10],in> \n"
                             "        AND address = NVL(HEXTORAW(:addr<char[40],in>), address) \n"
                             "--rac   AND inst_id = :inst<char[10],in> \n"
                             "     ) \n"
                             //"WHERE sql_id = :sqlid<char[40],in> and child_number = :chld<char[10],in> \n"
                             "START WITH id = 0 \n"
                             "CONNECT BY PRIOR id = parent_id and prior address=address and prior nvl(hash_value, 0) = nvl(hash_value, 0) \n",
                             "Get the contents of SQL plan from V$SQL_PLAN",
                             "1000");

static toSQL SQLViewPlan("toResultPlan:ViewPlan",
                         "SELECT ID,NVL(Parent_ID,0),Operation, Options, Object_Name \n"
                         " ,Optimizer,cost \n"
                         " ,io_cost,Bytes,Cardinality,partition_start,partition_stop \n"
                         " ,temp_space,time,access_predicates,filter_predicates \n"
                         "FROM (select * from %1 WHERE Statement_ID = '%2') \n"
                         "START WITH id = 0 \n"
                         "CONNECT BY PRIOR id = parent_id \n"
                         "ORDER by id \n",
                         "Get the contents of a plan table. Observe the %1 and %2 which must be present. Must return same columns",
                         "1000");

static toSQL SQLViewPlan8("toResultPlan:ViewPlan",
                          "SELECT ID,NVL(Parent_ID,0),Operation, Options, Object_Name, Optimizer,cost,\n"
                          "  io_cost,Bytes,Cardinality,partition_start,partition_stop,\n"
                          "  ' ',' ',' 'access_predicates,' 'filter_predicates\n"
                          "  FROM %1 WHERE Statement_ID = '%2' ORDER BY NVL(Parent_ID,0),ID",
                          "",
                          "0800");

////////////////////////////////////////////////////////////////////////////////
//                     toResultPlanView
////////////////////////////////////////////////////////////////////////////////
toResultPlanView::toResultPlanView(QWidget *parent)
	: QTreeView(parent)
	, Ready(true)
{
    setAlternatingRowColors(true);
    setAllColumnsShowFocus(true);
    setRootIsDecorated(true);

    Working = new toWorkingWidget(this);
};

void toResultPlanView::queryStarted()
{
	Ready = false;
	// sets visible true but won't show if parent is hidden
	QTimer::singleShot(300, Working, &toWorkingWidget::forceShow);
}

void toResultPlanView::queryDone()
{
	Ready = true;
	Working->hide();
}

void toResultPlanView::showEvent(QShowEvent * event)
{
    QTreeView::showEvent(event);
    QMainWindow *main = toMainWindow::lookup();
    if(main)
    {
        toExplainTypeButtonSingle::Instance().setEnabled(true);
        //main->statusBar()->insertWidget(0, &toExplainTypeButtonSingle::Instance(), 0);
        main->statusBar()->addWidget(&toExplainTypeButtonSingle::Instance(), 0);
        toExplainTypeButtonSingle::Instance().show();
    }
}

void toResultPlanView::hideEvent(QHideEvent * event)
{
    QTreeView::hideEvent(event);
    QMainWindow *main = toMainWindow::lookup();
    if(main)
    {
        main->statusBar()->removeWidget(&toExplainTypeButtonSingle::Instance());
    }
}

void toResultPlanView::paintEvent(QPaintEvent *event)
{
    if (Ready)
    {
        Working->hide();
        super::paintEvent(event);
    }
    else
    {
        Working->setGeometry(this->viewport()->frameGeometry());
        Working->show();
        event->ignore();
    }

}

void toResultPlanView::resizeEvent(QResizeEvent *event)
{
	super::resizeEvent(event);

    if (!Ready)
    {
        Working->setGeometry(this->viewport()->frameGeometry());
        Working->repaint();
    }
}

////////////////////////////////////////////////////////////////////////////////
//                     toExplainTypeButton
////////////////////////////////////////////////////////////////////////////////
toExplainTypeButton::toExplainTypeButton(QWidget *parent, const char *name)
    : toToggleButton(ENUM_REF(toResultPlanView,ExplainTypeEnum), parent, name)
{
    enablePopUp();
}

toExplainTypeButton::toExplainTypeButton()
    : toToggleButton(ENUM_REF(toResultPlanView,ExplainTypeEnum), NULL)
{
    enablePopUp();
}



toPlanTreeItem::toPlanTreeItem(const QString& id, const QVariantList& data, toPlanTreeItem *parent)
	: m_id(id)
	, m_parentItem(parent)
	, m_itemData(data)
{}
;
toPlanTreeItem::~toPlanTreeItem()
{
    qDeleteAll(m_childItems);
}

void toPlanTreeItem::appendChild(toPlanTreeItem *item)
{
    m_childItems.append(item);
}

toPlanTreeItem *toPlanTreeItem::child(int row)
{
    return m_childItems.value(row);
}

int toPlanTreeItem::childCount() const
{
    return m_childItems.count();
}

int toPlanTreeItem::columnCount() const
{
    return m_itemData.count();
}

QVariant toPlanTreeItem::data(int column) const
{
    return m_itemData.value(column);
}

QVariantList& toPlanTreeItem::childData()
{
	return m_itemData;
}

toPlanTreeItem *toPlanTreeItem::parentItem()
{
    return m_parentItem;
}

int toPlanTreeItem::row() const
{
    if (m_parentItem)
        return m_parentItem->m_childItems.indexOf(const_cast<toPlanTreeItem*>(this));

    return 0;
}

QString toPlanTreeItem::id() const
{
	return m_id;
}

toResultPlanModel::toResultPlanModel(toEventQuery *query, QObject *parent)
	: QAbstractItemModel(parent)
	, Query(query)
	, HeadersRead(false)
{
	// none for a plan given as rows (MySQL's, see addRow)
	if (Query)
		Query->setParent(this); // this will satisfy QObject's disposal

	Headers
	<< HeaderDesc{"Operation", Qt::Alignment()}
	<< HeaderDesc{"Options", Qt::Alignment()}
	<< HeaderDesc{"Object name", Qt::Alignment()}
	<< HeaderDesc{"Mode", Qt::Alignment()}
	<< HeaderDesc{"Cost", Qt::Alignment()}
	<< HeaderDesc{"%CPU", Qt::AlignRight}
	<< HeaderDesc{"Bytes", Qt::AlignRight}
	<< HeaderDesc{"Rows",  Qt::AlignRight}
	<< HeaderDesc{"Time", Qt::Alignment()}
	<< HeaderDesc{"Access pred.", Qt::Alignment()}
	<< HeaderDesc{"Filter pred.", Qt::Alignment()}
	<< HeaderDesc{"TEMP Space", Qt::AlignRight}
	<< HeaderDesc{"Startpartition", Qt::Alignment()}
	<< HeaderDesc{"Endpartition", Qt::Alignment()};
	;
	// MySQL's plan (see toMySqlPlan): the share of a table's cost spent
	// evaluating its rows, the data it reads for the join, its partitions
	if (!Query)
	{
		Headers[5].name = "%Eval";
		Headers[6].name = "Data read";
		Headers[12].name = "Partitions";
	}

	rootItem = new toPlanTreeItem("root", QList<QVariant>());
	QVariantList sqlidData;
	for (int i = sqlidData.size(); i < Headers.size(); i++) sqlidData << "";
	rootItem->appendChild(sqlidItem = new toPlanTreeItem("sqlid", sqlidData, rootItem));

    if (Query)
    {
        connect(Query, &toEventQuery::dataAvailable, this, &toResultPlanModel::receiveData);
        connect(Query, &toEventQuery::done, this, &toResultPlanModel::slotQueryDone);
        connect(Query, &toEventQuery::error, this, &toResultPlanModel::slotQueryError);
    }
}

toResultPlanModel::~toResultPlanModel()
{
	cleanup();
	delete rootItem;
}

int toResultPlanModel::columnCount(const QModelIndex &parent) const
{
// it looks like there is a bug in QT, column count in upper row affects
// column column displayed in lower rows
//    if (parent.isValid())
//        return static_cast<toPlanTreeItem*>(parent.internalPointer())->columnCount();
//    else
	return Headers.size();
}

QVariant toResultPlanModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return QVariant();

    // a figure stands under its heading: on the side the heading is on
    if (role == Qt::TextAlignmentRole && index.column() < Headers.size())
        return int(Headers[index.column()].align | Qt::AlignVCenter);
    if (role != Qt::DisplayRole)
        return QVariant();

    toPlanTreeItem *item = static_cast<toPlanTreeItem*>(index.internalPointer());

    return item->data(index.column());
}

bool toResultPlanModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
	// only sqlidItem can be changed
	if (rootIndex() != index)
		return QAbstractItemModel::setData(index, value, role);

	layoutAboutToBeChanged();
	toPlanTreeItem *item = static_cast<toPlanTreeItem*>(index.internalPointer());
	item->childData()[index.column()] = value;
	return true;
	layoutChanged();
}

Qt::ItemFlags toResultPlanModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    return QAbstractItemModel::flags(index);
}

QVariant toResultPlanModel::headerData(int section, Qt::Orientation orientation,
                               int role) const
{
	if (orientation != Qt::Horizontal)
		return QVariant();

	if (section > Headers.size() - 1)
		return QVariant();

	switch (role)
	{
	case Qt::DisplayRole:
		return Headers[section].name;
	case Qt::TextAlignmentRole:
		return (int)Headers[section].align;
	case Qt::SizeHintRole: // QSize(120, 0) col 10,11
	default:
		return QVariant();
	}

    return QVariant();
#if 0
            item->setTextAlignment (5, Qt::AlignRight);
            item->setText(6, cpupct);
            item->setTextAlignment (6, Qt::AlignRight);
            item->setText(7, bytes);
            item->setTextAlignment (7, Qt::AlignRight);
            item->setText(8, cardinality);
            item->setTextAlignment (8, Qt::AlignRight);
            item->setText(9, time);
            item->setText(10, accesspred);
            item->setToolTip(10, accesspred);
            item->setSizeHint(10, QSize(120, 0));
            item->setText(11, filterpred);
            item->setToolTip(11, filterpred);
            item->setSizeHint(11, QSize(120, 0));
            item->setText(12, tempspace);
            item->setTextAlignment (12, Qt::AlignRight);
#endif

}

QModelIndex toResultPlanModel::index(int row, int column, const QModelIndex &parent)
            const
{
    if (!hasIndex(row, column, parent))
        return QModelIndex();

    toPlanTreeItem *parentItem;

    if (!parent.isValid())
        parentItem = rootItem;
    else
        parentItem = static_cast<toPlanTreeItem*>(parent.internalPointer());

    toPlanTreeItem *childItem = parentItem->child(row);
    if (childItem)
        return createIndex(row, column, childItem);
    else
        return QModelIndex();
}

QModelIndex toResultPlanModel::parent(const QModelIndex &index) const
{
    if (!index.isValid())
        return QModelIndex();

    toPlanTreeItem *childItem = static_cast<toPlanTreeItem*>(index.internalPointer());
    toPlanTreeItem *parentItem = childItem->parentItem();

    if (parentItem == rootItem)
        return QModelIndex();

    return createIndex(parentItem->row(), 0, parentItem);
}

int toResultPlanModel::rowCount(const QModelIndex &parent) const
{
    toPlanTreeItem *parentItem;
    if (parent.column() > 0)
        return 0;

    if (!parent.isValid())
        parentItem = rootItem;
    else
        parentItem = static_cast<toPlanTreeItem*>(parent.internalPointer());

    return parentItem->childCount();
}

void toResultPlanModel::cleanup()
{
    if (Query)
    {
        disconnect(Query, 0, this, 0);

        Query->stop();
        delete Query;
        Query = NULL;
    }
    stack.clear();
}

QModelIndex toResultPlanModel::rootIndex() const
{
	return createIndex(0, 0, sqlidItem);
}

toResultPlanAbstr::toResultPlanAbstr(QWidget *parent)
	: QWidget(parent)
	, CursorChildSel(NULL)
	, Query(NULL)
	, DisplayChildCombo(false)
	, Explaining(false)
{
    using namespace ToConfiguration;
    planTreeView = new toResultPlanView(this);
    planTreeText = new QPlainTextEdit(this);
    planTreeText->setReadOnly(true);
    planTreeText->setFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(Editor::ConfTextFont).toString()));

    //toExplainTypeButtonSingle::Instance().
    QStackedLayout  *mainLayout = new QStackedLayout;
    mainLayout->setSpacing(0);
    mainLayout->setContentsMargins(0, 0, 0, 0);

    mainLayout->addWidget(planTreeView);
    mainLayout->addWidget(planTreeText);
    mainLayout->setCurrentIndex(0);
    //mainLayout->setStackingMode(QStackedLayout::StackAll);
    setLayout(mainLayout);
}

void toResultPlanAbstr::queryCursorPlan(toQueryParams const& given)
{
    // Identify a plan by SQL ID, child number and cursor address to avoid
    // merging cursors (#41). Without an address, accept any matching cursor. An
    // instance ID selects GV$SQL_PLAN.
    toQueryParams params(given);
    while (params.size() < 3)
        params << QString();
    cursor_instance = params.size() > 3 ? (QString) params.at(3) : QString();
    while (params.size() > 3)
        params.removeLast();
    if (!cursor_instance.isEmpty())
        params << cursor_instance;
    // Prepare the query
    toConnection &c = toConnection::currentConnection(this);
    toEventQuery *Query = new toEventQuery(this
    		, c
			, toOracleCluster::sql(toSQL::string(SQLViewVSQLPlan, c), !cursor_instance.isEmpty())
    		, params
			, toEventQuery::READ_ALL);

    // Allocate the model
	model = new toResultPlanModel(Query, this);
	connect(model.data(), &toResultPlanModel::queryDone, this, &toResultPlanAbstr::queryDone);
	emit planChanged(nullptr);
	planTreeView->setModel(model);
	planTreeView->queryStarted();
	sql_id = params.at(0);
	child_id = params.at(1);
	cursor_address = params.at(2);
	DisplayChildCombo = true;
    // Start the query
    Query->start();
}

void toResultPlanAbstr::queryDone(toEventQuery *q)
{
	// explain query finished resize view columns
	planTreeView->expandAll();
	// the plan's root is a row that holds the plan and says nothing: shown
	// as a blank first line with an arrow above SELECT STATEMENT. The view
	// starts below it.
	if (model && model->rowCount() == 1)
	{
		const QModelIndex root = model->index(0, 0);
		if (model->hasChildren(root) && model->data(root, Qt::DisplayRole).toString().trimmed().isEmpty())
			planTreeView->setRootIndex(root);
	}
	for (int col = 0; col < model->columnCount(); col++)
		planTreeView->resizeColumnToContents(col);

	if (DisplayChildCombo)
	{
		// refresh child_number selection combo
		CursorChildSel = new toResultCombo(planTreeView, "toResultPlan");
		CursorChildSel->setSQL(toOracleCluster::sql(toSQL::string(SQLVSQLChildSel, toConnection::currentConnection(this)), !cursor_instance.isEmpty()));
		CursorChildSel->setSelectedData(child_id);
		connect(CursorChildSel, &toResultCombo::done, this, &toResultPlanAbstr::childComboReady); //Wait for cursor children combo to fill
		try
		{
			toQueryParams children = toQueryParams() << sql_id << cursor_address;
			if (!cursor_instance.isEmpty())
				children << cursor_instance;
			CursorChildSel->refreshWithParams(children);
		}
		TOCATCH;
	}
	// Only the explain's own end lets its session go. Another query of this
	// widget ending meanwhile (a cursor's plan) let it go too early: the
	// explain then read its plan on no session, and TOra ended (SIGSEGV).
	if (Explaining && !explainQuery && (!explainView || q == explainView))
	{
		explainView = nullptr;
		if (!LockedConnection)
			;
		else if (toConnection::currentConnection(this).providerIs("Oracle")
		        && toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::KeepPlansBool).toBool())
			(*LockedConnection)->commit();
		else
			(*LockedConnection)->rollback();
		LockedConnection.clear();
		Explaining = false;
	}

	planTreeView->queryDone();
    // A failed read also emits queryDone to release the session. Never
    // publish its partial rows as a completed graph.
    // An earlier cursor query can finish after a newer model was attached.
    // JSON plans are delivered directly with a null query.
    if (model && planTreeView->model() == model && (!q || sender() == model))
        emit planChanged(model->loadFailed ? nullptr : planTreeView);
}

void toResultPlanAbstr::childComboReady()
{
    QStringList cur_sel = CursorChildSel->itemData(CursorChildSel->currentIndex()).toStringList();
	if (cur_sel.empty())
		return;
    plan_hash = cur_sel.at(2);
    QString SInfo = QString::fromLatin1("V$SQL_PLAN: %1\nChild: %2 SQL_ID: %3")
    	.arg(plan_hash)
		.arg(child_id)
		.arg(sql_id);

	model->setData(model->rootIndex(), SInfo, Qt::DisplayRole);
	planTreeView->setIndexWidget(model->rootIndex().sibling(0,2), CursorChildSel);
	connect(CursorChildSel, &QComboBox::currentIndexChanged, this, &toResultPlanAbstr::childComboChanged);
}

void toResultPlanAbstr::childComboChanged(int NewIndex)
{

}

void toResultPlanAbstr::queryPlanTable(toQueryParams const& params)
{
	toConnection &conn = toConnection::currentConnection(this);
	if (Explaining)
	{
	    // avoid double run of explanation query
#pragma message WARN("TODO: find a way how to disable QAction button")
	    return;
	}

    emit planChanged(nullptr);
    // MySQL: EXPLAIN FORMAT=JSON gives the whole plan as one value, read
	// by explainDone; nothing is written to a table
	if (conn.providerIs("QMYSQL"))
	{
		queryMySqlPlan(params.first(), toToolWidget::currentSchema(this));
		return;
	}
	// PostgreSQL: EXPLAIN (FORMAT JSON), the same way; the statement is
	// planned, not run
	if (conn.providerIs("QPSQL"))
	{
		queryJsonPlan(QString::fromLatin1("EXPLAIN (FORMAT JSON) ") + params.first(), toToolWidget::currentSchema(this));
		return;
	}
#ifndef TO_NO_ORACLE
	if (conn.providerIs("Oracle"))
	{
		{
			// in the schema of the tool it is in: an unqualified name is
			// explained as the worksheet would run it, not in the login's
			QSharedPointer<toConnectionSubLoan> c(new toConnectionSubLoan(conn, toToolWidget::currentSchema(this)));
			this->LockedConnection = c;
		}

    	planId = QString::fromLatin1("TOra ") + QString::number(QDateTime::currentMSecsSinceEpoch()/1000 + QRandomGenerator::global()->generate());

    	QString planTable = ToConfiguration::Oracle::planTable(conn.user());

    	QString explain = QString::fromLatin1("EXPLAIN PLAN SET STATEMENT_ID = '%1' INTO %2 FOR %3")
    	.arg(planId)
    	.arg(planTable)
    	.arg(params.first());

    	explainQuery = new toEventQuery(this, LockedConnection, explain, toQueryParams(), toEventQuery::READ_ALL);
        connect(explainQuery.data(), &toEventQuery::done, this, &toResultPlanAbstr::explainDone);
        auto c2 = connect(explainQuery, &toEventQuery::error, this, &toResultPlanAbstr::queryError);
    	Explaining = true;
    	explainQuery->start();
    }
#endif
}

// MySQL: EXPLAIN FORMAT=JSON <what>, a statement or FOR CONNECTION <id>
void toResultPlanAbstr::queryMySqlPlan(const QString &what, const QString &schema)
{
	queryJsonPlan(QString::fromLatin1("EXPLAIN FORMAT=JSON ") + what, schema);
}

// A statement that gives the plan as one value of JSON, read by explainDone
void toResultPlanAbstr::queryJsonPlan(const QString &explain, const QString &schema)
{
	toConnection &conn = toConnection::currentConnection(this);
	LockedConnection = QSharedPointer<toConnectionSubLoan>(schema.isEmpty() ? new toConnectionSubLoan(conn)
	                                                                         : new toConnectionSubLoan(conn, schema));
	mysqlPlan.clear();
	explainQuery = new toEventQuery(this, LockedConnection, explain, toQueryParams(), toEventQuery::READ_ALL);
	connect(explainQuery.data(), &toEventQuery::dataAvailable, this, &toResultPlanAbstr::explainData);
	connect(explainQuery.data(), &toEventQuery::done, this, &toResultPlanAbstr::explainDone);
	connect(explainQuery.data(), &toEventQuery::error, this, &toResultPlanAbstr::queryError);
	Explaining = true;
	explainQuery->start();
}

// The statement another session runs, by its id: nothing while it runs none
void toResultPlanConnection::query(const QString &, toQueryParams const& params)
{
	bool number = false;
	const qulonglong id = params.isEmpty() ? 0 : QString(params.first()).toULongLong(&number);
	if (!number || Explaining)
		return;
	queryMySqlPlan(QString::fromLatin1("FOR CONNECTION %1").arg(id), QString());
}

void toResultPlanAbstr::explainDone(toEventQuery*q)
{
    // the end of an explain this widget no longer waits for
    if (q != explainQuery)
        return;
    explainData(q);
    disconnect(explainQuery, 0, this, 0);
    explainQuery->stop();
    explainQuery = NULL;
    toConnection &conn = toConnection::currentConnection(this);
    if (conn.providerIs("QMYSQL") || conn.providerIs("QPSQL"))
    {
        const bool pg = conn.providerIs("QPSQL");
        QString error;
        // a session that runs no statement has no plan, and it is no error
        const bool none = mysqlPlan.trimmed().isEmpty();
        const QList<QStringList> rows = none ? QList<QStringList>()
                                        : pg ? toPgPlan::rows(mysqlPlan.toUtf8(), &error)
                                        : toMySqlPlan::rows(mysqlPlan.toUtf8(), &error);
        mysqlPlan.clear();
        model = new toResultPlanModel(nullptr, this);
        if (pg)
        {
            // PostgreSQL's costs: the total, and the startup cost (before
            // the first row) where Oracle's share of CPU stands
            model->Headers[5].name = "Startup cost";
            model->Headers[6].name = "Bytes";
            // the model was made for MySQL's plan, which names column 12
            // Partitions: back to the name of the plan table's column
            model->Headers[12].name = "Startpartition";
        }
        emit planChanged(nullptr);
        planTreeView->setModel(model);
        try
        {
            for (const QStringList &row : rows)
                model->addRow(row);
        }
        catch (const QString &str)
        {
            error = str;
        }
        model->loadFailed = !error.isEmpty();
        if (rows.isEmpty() && !error.isEmpty())
            Utils::toStatusMessage(pg ? tr("The plan PostgreSQL gave could not be read: %1").arg(error)
                                   : tr("The plan MySQL gave could not be read: %1").arg(error));
        emit model->layoutChanged();
        queryDone(nullptr);
        return;
    }
#ifndef TO_NO_ORACLE
    if (conn.providerIs("Oracle"))
    {
    	if (!LockedConnection)
    	{
    		// its session was let go meanwhile: no plan rather than a crash
    		Explaining = false;
    		Utils::toStatusMessage(tr("The plan could not be read: its session was closed. Explain again."));
    		return;
    	}
    	toEventQuery *Query = new toEventQuery(this
    	                                       , LockedConnection
    	                                       // Since EXPLAIN PLAN is always to conn.user() plan_table
    	                                       // and current_schema can be different
    	                                       , toSQL::string(SQLViewPlan, conn).arg(ToConfiguration::Oracle::planTable(conn.user())).arg(planId)
    	                                       , toQueryParams()
    	                                       , toEventQuery::READ_ALL);

    	model = new toResultPlanModel(Query, this);
    	explainView = Query;
    	connect(model.data(), &toResultPlanModel::queryDone, this, &toResultPlanAbstr::queryDone);
        emit planChanged(nullptr);
    	planTreeView->setModel(model);

    	Query->start();
    }
#endif
}

// MySQL's plan: one row, one column of JSON
void toResultPlanAbstr::explainData(toEventQuery *q)
{
    if (q != explainQuery)
        return;
    while (q->hasMore())
        mysqlPlan += (QString)q->readValue();
}

void toResultPlanAbstr::queryError(toEventQuery *q, toConnection::exception  const &str)
{
    // the explain that failed is over: its end, which follows the error,
    // must not read a plan on the session let go below (it then said "its
    // session was closed" over the real error)
    if (q && q == explainQuery)
    {
        disconnect(explainQuery, 0, this, 0);
        explainQuery->stop();
        explainQuery = NULL;
    }
    // the plan shown was of another statement: not left standing as this one's
    emit planChanged(nullptr);
    planTreeView->setModel(nullptr);
    planTreeText->clear();
	try
    {
        if (str.contains(QString::fromLatin1("ORA-02404")))
        {
#ifndef TO_NO_ORACLE
            QString planTable = ToConfiguration::Oracle::planTable(connection().user());

            // if shared plan table does not exist, do not try to create it
            if (toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::SharedPlanBool).toBool())
            {
                Utils::toAskUser(this, QMessageBox::Warning, tr("Plan table doesn't exist"), tr("Specified plan table %1 doesn't exist.").arg(planTable), QStringList() << tr("&OK"));
            }
            else
            {
                int ret = Utils::toAskUser(this, QMessageBox::Warning, tr("Plan table doesn't exist"), tr("Specified plan table %1 doesn't exist.\n"
                                                   "Should TOra try to create it?").arg(planTable), QStringList() << tr("&Yes") << tr("&No"), 0, 1);
                if (ret == 0)
                {
                    Utils::toBusy busy;
                    toConnectionSubLoan conn(connection());
                    toQuery createPlanTable(conn, toSQL::string(toSQL::TOSQL_CREATEPLAN, connection()).arg(planTable), toQueryParams());
                    createPlanTable.eof();
                }
            }
#endif
        }
        else
            // the statement it explains failed as a rule, and its worksheet
            // shows that error: in a window as well it came twice
            Utils::toStatusMessage(str, false, false);
    }
	TOCATCH
	// the session goes back to the pool (rolled back there if it holds anything)
	LockedConnection.clear();
	Explaining = false;
}

void toResultPlanAbstr::queryXPlan(toQueryParams const& params)
{
	toConnectionSubLoan conn(toConnection::currentConnection(this));
	QString SQL("SELECT t.* FROM table(DBMS_XPLAN.DISPLAY_CURSOR(:sql_id<char[10]>, :child_number<int>)) t");

	planTreeText->clear();
	toQuery q(conn, SQL, params);
	while (!q.eof())
		planTreeText->appendPlainText((QString)q.readValue());
}

bool toResultPlanAbstr::canHandle(const toConnection &conn)
{
    return
        conn.providerIs("Oracle") ||
        conn.providerIs("QMYSQL") ||
        conn.providerIs("QPSQL");
}

// Rows follow ViewPlan column order. Parents must precede their children or the
// reader throws a QString.
void toResultPlanModel::addRow(const QStringList &itemData)
{
    QList<QVariant> columnData;
    toPlanTreeItem *itemNew;
    const auto at = [&itemData](int i) { return i < itemData.size() ? itemData.at(i) : QString(); };

    QString id              = at(0);
    QString parentid        = at(1);
    QString operation       = at(2);
    QString options         = at(3);
    QString object          = at(4);
    QString optimizer       = at(5);
    QString cost            = at(6);
    QString iocost          = at(7);
    QString bytes           = at(8);
    QString cardinality     = at(9);
    QString startpartition  = at(10);
    QString endpartition    = at(11);
    QString tempspace       = at(12);
    QString time            = at(13);
    QString accesspred      = at(14);
    QString filterpred      = at(15);

    // a 17th column is shown as it is where the share of CPU stands
    // (PostgreSQL: the startup cost)
    QString cpupct = at(16);
    if (itemData.size() <= 16 && !cost.isEmpty() && !iocost.isEmpty())
    {
        double pct = 100;
        if (cost.toDouble() > 0)
        {
            pct = 100 - (iocost.toDouble() / cost.toDouble() * 100);
        }
        cpupct.setNum(pct, 'f', 2);
    }

    if (!time.isEmpty())
    {
        double seconds = time.toDouble();
        int hours = (int) (seconds / 3600);
        int mins = (int) (( seconds - hours * 3600) / 60);
        int secs = (int) seconds - (hours * 3600 + mins * 60);
        time = QString::asprintf("%d:%02d:%02d", hours, mins, secs);
    }

    columnData
        << operation
        << options
        << object
        << optimizer
        << cost
        << cpupct
        << bytes
        << cardinality
        << time
        << accesspred
        << filterpred
        << tempspace
        << startpartition
        << endpartition
        ;

    if (stack.empty()) // Root item
    {
        sqlidItem->appendChild(itemNew = new toPlanTreeItem(id, columnData, sqlidItem));
    } else { // Child item, pop stack until child's parent is found (assuming "connect by" was used)
        while (!stack.empty() && stack.last()->id() != parentid)
        {
            stack.pop_back();
        }
        if (stack.empty())
            throw QString::fromLatin1("toResultPlan:ViewVSQLPlan returned rows in wrong order");

        stack.last()->appendChild(itemNew = new toPlanTreeItem(id, columnData, stack.last()));
    }
    // set new stack top
    stack.append(itemNew);
}

void toResultPlanModel::receiveData(toEventQuery*Query)
{
    if (this->Query != Query)
        return;

    try
    {
        while (Query->hasMore())
        {
            QStringList itemData;
            for (unsigned i = 0; i < Query->columnCount(); i++)
                itemData << (QString)Query->readValue();
            addRow(itemData);
        }
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
        endFailed(Query);
    }
}

// A read of the plan that failed is over as well: the view waited for its
// end for good (a blank pane, no error said), and an explain kept its
// session and refused every explain after it.
void toResultPlanModel::slotQueryError(toEventQuery *q, toConnection::exception const &str)
{
    if (this->Query != q)
        return;
    Utils::toStatusMessage(str);
    endFailed(q);
}

void toResultPlanModel::endFailed(toEventQuery *q)
{
    loadFailed = true;
    disconnect(q, 0, this, 0);
    q->stop();
    q->deleteLater();
    this->Query = NULL;
    stack.clear();
    emit layoutChanged();
    emit queryDone(q);
}

void toResultPlanModel::slotQueryDone(toEventQuery*q)
{
	emit layoutChanged();
	cleanup();
	emit queryDone(q);
}

// The only instance, see core/tosingleton.h
template class toSingleton<toExplainTypeButton, toSingletonNoDestroy>;
