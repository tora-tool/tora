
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

#pragma once

#include "core/tosingleton.h"

#include "widgets/topushbutton.h"
#include "core/toresult.h"

#include <QTreeView>

// Complete types for the signatures moc generates code for
Q_MOC_INCLUDE("core/toeventquery.h")

class QPlainTextEdit;
class toEventQuery;
class toResultCombo;
class toWorkingWidget;

/** This widget displays the execution plan of a statement
 */
class toResultPlanView : public QTreeView
{
	typedef QTreeView super;
	Q_OBJECT
public:
	explicit toResultPlanView(QWidget *parent = NULL);

	enum ExplainTypeEnum
	{
		Explain   = 10,
		XPLAN = 20,
	};
	Q_ENUM(ExplainTypeEnum)

	bool Ready;
	toWorkingWidget* Working;

public slots:
	void queryStarted();
	void queryDone();
signals:
	void cancelQueryRequeted();
protected:
	void showEvent(QShowEvent * event) override;
	void hideEvent(QHideEvent * event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
};

/**
 * Subclass toToggleButton and iterate over values of HighlighterTypeEnum
 */
class toExplainTypeButton : public toToggleButton
{
        Q_OBJECT;
    public:
        toExplainTypeButton(QWidget *parent, const char *name = 0);
        toExplainTypeButton();
};

class toPlanTreeItem
{
public:
    explicit toPlanTreeItem(const QString& id, const QVariantList& data, toPlanTreeItem *parentItem = 0);
    ~toPlanTreeItem();

    void appendChild(toPlanTreeItem *child);

    toPlanTreeItem *child(int row);
    int childCount() const;
    int columnCount() const;
    QVariant data(int column) const;
    int row() const;
    toPlanTreeItem *parentItem();

    QString id() const;

    QVariantList & childData();
private:
	QString m_id;
    QList<toPlanTreeItem*> m_childItems;
    toPlanTreeItem *m_parentItem;
    QVariantList m_itemData;
};

class toResultPlanModel : public QAbstractItemModel
{
	Q_OBJECT
	friend class toResultPlanAbstr;
public:
	toResultPlanModel(toEventQuery *query, QObject *parent = 0);
	virtual ~toResultPlanModel();

	virtual QVariant data(const QModelIndex &index, int role) const override;
	virtual bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
	virtual QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

	virtual Qt::ItemFlags flags(const QModelIndex &index) const override;
	virtual QModelIndex index(int row, int column,
			const QModelIndex &parent = QModelIndex()) const override;
	virtual QModelIndex parent(const QModelIndex &index) const override;
	virtual int rowCount(const QModelIndex &parent = QModelIndex()) const override;
	virtual int columnCount(const QModelIndex &parent = QModelIndex()) const override;

	QModelIndex rootIndex() const;
	/** One row of the plan, in the columns of toResultPlan:ViewPlan, after its parent */
	void addRow(const QStringList &row);

signals:
	/**
	 * Emitted when query is finished.
	 */
	 void queryDone(toEventQuery*);

	 private slots:
	 void receiveData(toEventQuery*);
	 void slotQueryDone(toEventQuery*);
	void slotQueryError(toEventQuery*, toConnection::exception const &);
private:
	void endFailed(toEventQuery*);
    bool loadFailed = false;

	 protected:
	 void cleanup();
	 toEventQuery *Query;
	 toPlanTreeItem *rootItem, *sqlidItem;
	 QList<toPlanTreeItem*> stack;

	 struct HeaderDesc
	 {
		 QString           name;        /* column name */
		 Qt::Alignment     align;       /* alignment */
	 };

	 typedef QList<HeaderDesc> HeaderList;
	 HeaderList Headers;
	 bool HeadersRead;
};

class toResultPlanAbstr : public QWidget, public toResult
{
	// Note: it this class also subclasses toResult, then QTabWidget will NOT show it
	Q_OBJECT
	//Q_ENUMS(ExplainTypeEnum);
public:
	explicit toResultPlanAbstr(QWidget *parent = 0);

	void queryCursorPlan(toQueryParams const& params);
	void queryPlanTable(toQueryParams const& params);
	void queryXPlan(toQueryParams const& params);
	void queryMySqlPlan(const QString &what, const QString &schema);
	void queryJsonPlan(const QString &explain, const QString &schema);

	virtual bool canHandle(const toConnection &) override;

signals:
    void planChanged(QTreeView *tree);

protected:
	// a line in place of the plan; an empty one brings the plan back
	void say(const QString &text);

	private slots:
	void queryDone(toEventQuery*);
	void explainDone(toEventQuery*);
	void explainData(toEventQuery*);
	void queryError(toEventQuery*, toConnection::exception  const &);

	void childComboReady();
	void childComboChanged(int NewIndex);
	private:
	QPointer<toResultPlanModel> model;
	toResultPlanView *planTreeView;
	QPlainTextEdit *planTreeText;
	// used to cursor explain
	toResultCombo *CursorChildSel;
	toEventQuery *Query;
	// query parameters
	QString sql_id, child_id, cursor_address, cursor_instance, plan_hash;
	// used for sequence explain plan for, select * from plan_table
	QSharedPointer<toConnectionSubLoan> LockedConnection;
	bool DisplayChildCombo;
	QString planId;
	QPointer<toEventQuery> explainQuery;
	// the query that reads the plan of the explain in progress: only its end
	// ends the explain (a cursor's plan read meanwhile is another query)
	QPointer<toEventQuery> explainView;
	QString mysqlPlan;  // MySQL's plan as JSON, read as it comes
protected:
	bool Explaining;
};

class toResultPlanCursor : public toResultPlanAbstr
{
	Q_OBJECT
public:
	explicit toResultPlanCursor(QWidget *parent = 0) {};
	void query(const QString &sql, toQueryParams const& params) override
	{
		queryCursorPlan(params);
	}
};

class toResultPlanExplain : public toResultPlanAbstr
{
	Q_OBJECT
public:
	explicit toResultPlanExplain(QWidget *parent = 0) {};
	void query(const QString &sql, toQueryParams const& params) override
	{
		queryPlanTable(params);
	}
};

// MySQL: the plan of the statement a session runs, EXPLAIN FOR CONNECTION;
// the session's id is the first parameter
class toResultPlanConnection : public toResultPlanAbstr
{
	Q_OBJECT
public:
	explicit toResultPlanConnection(QWidget *parent = 0) : toResultPlanAbstr(parent) {};
	void query(const QString &sql, toQueryParams const& params) override;
};

class toResultPlanSaved : public toResultPlanAbstr
{
	Q_OBJECT
public:
	explicit toResultPlanSaved(QWidget *parent = 0) {};
	void query(const QString &sql, toQueryParams const& params) override
	{

	}
};

// this one will be usually parented by QStatusBar
typedef toSingleton<toExplainTypeButton, toSingletonNoDestroy> toExplainTypeButtonSingle;

