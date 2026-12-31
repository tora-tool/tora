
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

#include "core/toqvalue.h"
#include "core/tosql.h"
#include "core/toresult.h"
#include "core/utils.h"
#include "core/toconnection.h"
#include "widgets/toresultmodel.h"
#include "core/toeditwidget.h"

#include <QtCore/QAbstractTableModel>
#include <QHeaderView>
#include <QItemDelegate>
#include <QLabel>
#include <QtCore/QList>
#include <QMenu>
#include <QtCore/QModelIndex>
#include <QtCore/QObject>
#include <QPushButton>
#include <QTableView>

#include <functional>

class toResultStats;
class toViewFilter;
class toTableViewIterator;
class toWorkingWidget;
class toExportSettings;
class toSearchReplace;

class toResultTableView : public QTableView, public toResult, public toEditWidget
{
    Q_OBJECT;
    typedef QTableView super;

    public:
        /** Errors of its queries go to the owner (firstResult), which shows
         *  them, and to the status bar; not to TOra's window of warnings */
        void setErrorsToOwner(bool owner)
        {
            ErrorsToOwner = owner;
        }
        /** From now on a statement is not run where the server sees more
         *  than one in it (toEventQuery::setOneStatement) */
        void setOneStatement(bool one)
        {
            OneStatement = one;
        }
    protected:
        bool ErrorsToOwner = false;
        bool OneStatement = false;
    public:
        /** A line under the rows tells how the background reading of a
         * kept result stands (the SQL Editor's grid). */
        void setFetchLine(bool shown);
        /** The text of that line; empty while it is hidden. */
        QString fetchLineText() const;
        /** How long the statement took, as its caller words it: shown on
         * that line in Flow; cleared with the result. */
        void setDuration(const QString &text);
        // how a result read in the background stands (None for any other)
        toEventQuery::Fetch fetchState() const;
    private:
        class QWidget *FetchLine = nullptr;
        class QLabel *FetchText = nullptr;
        class QPushButton *FetchRead = nullptr;    // the choices of a paused fetch
        class QPushButton *FetchUndo = nullptr;
        class QPushButton *FetchSkip = nullptr;
        class QLabel *FetchRequest = nullptr;
        class QPushButton *FetchClose = nullptr;
        class QPushButton *FetchRequestCancel = nullptr;
        class QPushButton *FetchExport = nullptr;
        // the choices go on a line of their own, side by side or stacked
        class QBoxLayout *FetchChoices = nullptr;
        void arrangeFetchChoices(int width);
        QString RequestText;
        QString Duration;
        bool FetchLineWanted = false;
        bool PlacingFetchLine = false;
        int FetchBottom = 0;
        void showFetchLine();
        void fillPage();
        void placeFetchLine();
        int fetchLineHeight() const;
    protected:
        // the line under the rows is worded by the look
        void changeEvent(QEvent *event) override;
        bool eventFilter(QObject *watched, QEvent *event) override;
        void updateGeometries() override;
    public:

        typedef toTableViewIterator iterator;


        /**
         * Creates a new tableview.
         *
         * @param readable use readable headers
         * @param numberColumn display vertical header
         * @param parent qobject parent
         * @param name sets objectName property
         * @param editable data is editable. you must setModel() with something
         * able to modify data.
         */
        toResultTableView(bool readable,
                          bool numberColumn,
                          QWidget *parent,
                          const char *name = 0,
                          bool editable = false);
        /*! \brief Constructor provided for Qt designer. See setup()
        */
        toResultTableView(QWidget * parent = 0);
        virtual ~toResultTableView(void);

        /**
         * Reimplemented to create query and new model
         */
        void query(const QString &sql, toQueryParams const& param) override;

        // the session is taken by value: the old result's end, told while it
        // is let go here, may make its owner let go of the session it holds
        void querySub(QSharedPointer<toConnectionSubLoan> con, const QString &sql, toQueryParams const& param);

        /** Refresh of the grid's menu is the owner's to carry out: it knows
         * the session the rows came from, and whether what gave them may run
         * again (may; without it, always). */
        void setOwnerRefresh(std::function<void()> refresh, std::function<bool()> may = {})
        {
            OwnerRefresh = std::move(refresh);
            OwnerMayRefresh = std::move(may);
        }

        /** Clear result widget */
        void clearData() override;

        /**
         * override parent to return toResultModel pointer
         */
        toResultModel* model(void) const { return Model; }

        /**
         * True if query is running
         */
        bool running(void);


        /**
         * Enable or disable vertical header
         */
        void setNumberColumn(bool b)
        {
            NumberColumn = b;
            verticalHeader()->setVisible(b);
        }

        /**
         * True by default
         */
        bool canHandle(const toConnection &) override
        {
            return true;
        }

        /**
         * apply Filter to row visibility
         */
        void applyFilter(void);

        /**
         * Sets the model for the view to present.
         *
         * Must be set before query()
         */
        virtual void setModel(toResultModel *model);
        void setModel(QAbstractItemModel *model) override;

        /**
         * Should view read all data.
         */
        virtual void setReadAll(bool b)
        {
            ReadAll = b;
        }

        /**
         * Convenience function to determine if the row indicated by index
         * is selected. Disregards column information.
         */
        virtual bool isRowSelected(QModelIndex index);

        /**
         * Convenience function to return the first selected index. Useful
         * for tableviews that can only have one selected row.
         *
         * @param col returns an index with column col
         */
        virtual QModelIndex selectedIndex(int col = 1);

        /**
         * Export list as a string.
         */
        /** @param whole set to false when "All" was asked for and the user
         *  stopped the reading of the rows: what comes back is then not
         *  the result, and is not to be written anywhere. */
        // whole: false when the rows could not all be read, or a value could
        // not be written as it is; why: then which (empty for a stop)
        QString exportAsText(toExportSettings settings, bool *whole = nullptr, QString *why = nullptr);
        /** The rows and columns the settings ask for as an Excel workbook
         * (toXlsxWriter), without the columns the grid hides.
         * @return empty, or why it could not be written
         * @param notes set to what was changed to fit a sheet (toXlsxWriter::write) */
        QString exportWorkbook(const QString &file, toExportSettings settings, QString *notes = nullptr);
        /**
         * The dialog of "Copy As" and "Export": one dialog, opened set to the
         * clipboard or to a file; the user may change the destination there.
         * @return whether the data went out */
        bool copyOrExport(bool toFile);
        /**
         * The table the rows are of, for an export as SQL. Known where one
         * table is shown (toResultTableViewEdit); otherwise left as it is.
         */
        virtual void exportObject(QString &, QString &) const {}
        // ----- overrides toEditWidget
        /**
         * Perform a save on this widget.
         *
         * @param askfile Ask filename even if default filename is available.
         */
        bool editSave(bool askfile) override;

        /**
         * Perform copy.
         */
        void editCopy(void) override;

        /**
         * Select all contents.
         */
	void editSelectAll(void) override;

        // These methods do not make any sense for readonly "editor" like data table display
	bool editOpen(const QString&) override { return false; }
	void editUndo() override {}
	void editRedo() override {}
	void editCut()  override {}
	void editPaste() override {}
	void editReadAll() override {}
	QString editText() override { return ""; }

	bool handleSearching(QString const& search, QString const& replace, Search::SearchFlags flags) override;

        /** Fill in result from the cache rather than executing actual query on database.
         */
        bool queryFromCache(const QString &owner, const QString &type);

        static QMap<QString, toResultTableView*> Registry;

    public slots:
        /**
         * Set a filter to this list.
         *
         * @param filter The new filter or NULL if no filter is to be used.
         */
        void setFilter(toViewFilter *filter);

        /**
         * Resizes all columns based on the size hints of the delegate
         * used to render each item in the columns.
         *
         * overridden from parent
         */
        void slotResizeColumnsToContents(void);

        /**
         * Connected to horizontal header so we know when a column was
         * resized. Prevents resizeColumnsToContents from further
         * modifying column widths.
         */
        void slotColumnWasResized(int, int, int);

        /**
         * Overrides toResult to keep column sizes and declare a slot
         */
        void refresh(void) override;

        /**
         * Stop running query.
         */
        void slotStop(void)
        {
            if (Model)
                Model->stop();
        }
    public:
        /** The user's choice for a fetch that waits on the line. */
        void chooseFetch(toEventQuery::Choice choice)
        {
            if (Model)
                Model->choose(choice);
        }
        /** Whether Read Remaining Rows is offered now. */
        bool fetchOffersRead() const;
        /** Rows read and not kept so far. */
        qint64 fetchSkipped() const;
        /** The reading ended by Cancel and Undo, and the undo was confirmed. */
        bool fetchUndone() const;
        /** The statement may have changed data: Stop ends its reading with
         * Cancel and Undo. */
        void setFetchMayWrite()
        {
            if (Model)
                Model->setMayWrite();
        }
        /** A request that waits for the end of the fetch (Commit or
         * Rollback), shown on the line with Cancel; empty: none. */
        void setWaitingRequest(const QString &text);
    public slots:

    signals:

        /**
         * The user stopped the statement with the Stop button shown over
         * the grid while it waits. slotStop() itself is also called to clear
         * the way for the next statement, which is no cancel by the user.
         * @param waiting whether the statement still ran when it was pressed
         */
        void stoppedByUser(bool waiting);

        /** The background reading of a kept result ended: its statement is
         * over, though the grid may not have read all its rows. */
        void fetchEnded(void);
        /** The reading of the current kept result changed state: told
         * before fetchPaused, fetchSkipping and fetchEnded. */
        void fetchStateChanged(void);
        // the reading waits for the user's choice on the line under the rows
        void fetchPaused(void);
        /** The remaining rows are read and dropped; Stop pauses that. */
        void fetchSkipping(void);
        /** Cancel was pressed beside the request shown on the line. */
        void requestCanceled(void);
        /** Close Result was pressed: the grid is empty, the rows let go. */
        void resultClosed(void);

        /**
         * Emitted when table's selection changes
         */
        void selectionChanged(void);

        /**
         * Emitted when the first result is available.
         *
         * @param sql SQL that was run.
         * @param res String describing result.
         * @param error Error has occurred.
         */
        void firstResult(const QString &sql,
                         const toConnection::exception &res,
                         bool error);

        /**
         * Emitted when query is finished.
         */
        void done(void);

        /**
         * Inform upstream controller about the new Model
         */
        void modelChanged(toResultModel*);

    protected slots:
        void slotMenuCallback(QAction *action);
        void slotHandleDone(void);
        void slotHandleReset(void);
        void slotHandleFirst(const toConnection::exception &res,
                             bool error);
        virtual void slotHandleDoubleClick(const QModelIndex &);
        // override parent
        void selectionChanged(const QItemSelection &selected,
			      const QItemSelection &deselected) override;

        // apply column rules, numbercolumn, readable columns
    public slots:
        virtual void slotApplyColumnRules(void);

    protected:
        //! \reimp
        void focusInEvent(QFocusEvent *e) override;

        //! \reimp
        void focusOutEvent(QFocusEvent *e) override;

        void contextMenuEvent(QContextMenuEvent *e) override;
    public:
        /** The whole row of a cell in the column of row numbers is selected
         * (a click there); with Shift held, the rows from the last one so chosen. */
        void selectRowByNumber(const QModelIndex &index);
        void selectRowByNumber(const QModelIndex &index, Qt::KeyboardModifiers keys);
    private:
        int RowAnchor = -1;
    protected:
        bool NumberPress = false;

        /*! \brief Common setup function called from constructors
        */
        void setup(bool readable, bool numberColumn, bool editable);

        /**
         * overridden from parent.
         *
         * Controls maximum size (height) of a given row.
         */
        int sizeHintForRow(int row) const override;

        /**
         * overridden from parent.
         *
         * Controls a maximum size (width) of a given column.
         */
        int sizeHintForColumn(int col) const override;

        /**
         * Fits the columns to what is in them: each takes its whole width while
         * the grid has room; where it has not, only the widest are cut, to a
         * common width that lets the rest fit, never under the old fixed one.
         */
        void resizeColumnsToContents();

        // the common width resizeColumnsToContents cuts to while it runs (0: the fixed one)
        mutable int FitWidth = 0;

        /**
         * overrides parent to overlay working working message until model
         * is ready
         */
        void paintEvent(QPaintEvent *event) override;

        /**
         * Overrides QWidget to resize columns when applicable.
         */
        void resizeEvent(QResizeEvent *event) override;
        void showEvent(QShowEvent *event) override;

        /*! Catch special keyboard shortcuts.
            Copy, etc.
        */
        void keyPressEvent(QKeyEvent * event) override;
        // A press on a row's number selects rows; the grid's own handling
        // (one block of cells: Ctrl there extends like Shift) is left out
        void mousePressEvent(QMouseEvent *event) override;
        void mouseMoveEvent(QMouseEvent *event) override;
        void mouseReleaseEvent(QMouseEvent *event) override;

        virtual toResultModel* allocModel(toEventQuery *);
        void freeModel();

        /*! A guessed amount of "visible" rows used as initial fetch size in the model
         *
         *  QAbstractItemView call canFetchMore/fetchMore only when scroll bar moves. This should satisfy that
         *  the first chunk of rows received from toEventQueryWorker will exceed number of visible rows in the view
         */
        int visibleRows() const;

        // pointer to model
        QPointer<toResultModel> Model;

        // if all records should be read
        bool ReadAll;

        // if column headers should be modified to be readable
        bool ReadableColumns;

        // number of visible columns
        int VisibleColumns;

        // if vertical header should be displayed
        bool NumberColumn;

        // if user resized columns
        bool ColumnsResized;

        // filter object if set
        toViewFilter *Filter;

        // superimposed until model is ready
        toWorkingWidget *Working;

        // set true when model has signaled
        bool Ready;

        // set true when model has finished.
        // helps work around determining when query.eof has been reached.
        bool Finished;

        /** Reads the rest of the rows, for an export of all of them, behind a
         * window that can stop it. */
        /** @return false when the user stopped it before the last row was read */
        bool fetchAllForExport();

        /** All rows of a kept result the grid shows unchanged (in the order
         * received, none filtered, not editable): the store an export of
         * all rows reads instead of the grid's model. Null otherwise. */
        toResultStorePtr exportStore(const toExportSettings &settings) const;
        /** An export of all rows from the store: waits for the reading to
         * end (pulling nothing into the grid), then writes. False when
         * nothing was written; the status line says why. The store is the
         * one chosen with the format: another result shown since is not
         * written in its place. */
        bool exportFromStore(toExportSettings settings, int destination, const QString &file, const toResultStorePtr &chosen);

        std::function<void()> OwnerRefresh;
        std::function<bool()> OwnerMayRefresh;

        /**
         * context menu items. may be null
         */
        QAction *displayAct;
        QAction *refreshAct;
        QAction *leftAct;
        QAction *rightAct;
        QAction *centerAct;
        QAction *copyAct;
        QAction *copyFormatAct;
        QAction *copyTransAct;
        QAction *selectAllAct;
        QAction *exportAct;
        QAction *rowCountAct;
        QAction *readAllAct;
        // as the grid of Toad has them
        QAction *singleAct, *findAct, *calculateAct, *sizeContentsAct, *sizeHeadersAct, *resetColumnsAct;

        void showSingleRecord();
        void findData();
        void sendToAssistant();
        QAction *sendAct;

    public:
        /** Count, sum, average, smallest and largest of the selected cells. */
        void calculateSelected();
};


#if 1 // toInvalid, toAnalyze, toSession need this
/**
 * A simple iterator to walk the rows of a QTableView.
 *
 */
class toTableViewIterator
{
    public:
        /**
         * Create an iterator starting at 0 on a view
         */
        toTableViewIterator(toResultTableView *view);

        /**
         * Create a copy of other
         */
        toTableViewIterator(toTableViewIterator &other);

        /**
         * Get a QModelIndex for this row. May be invalid if you've gone
         * too far, use QModelIndex.isValid()
         */
        QModelIndex operator*() const;

        /**
         * Increment by one
         */
        toTableViewIterator& operator++();

        /**
         * Postfix operator
         */
        const toTableViewIterator operator++(int);

        /**
         * Go forward by n
         */
        toTableViewIterator& operator+=(int n);

        /**
         * Decrement by one
         */
        toTableViewIterator& operator--();

        /**
         * Postfix operator
         */
        const toTableViewIterator operator--(int);

        /**
         * Go back by n
         */
        toTableViewIterator& operator-=(int n);

        /**
         * Make a copy of it and return a reference
         */
        toTableViewIterator& operator=(const toTableViewIterator &it);
    private:
        int                         _row;
        QPointer<toResultTableView> _view;
        QModelIndex                 _index;

        friend class toTableViewIteratorItem;

        // update _index
        void updateIndex(void);

};
#endif

/**
 * Baseclass for filters to apply to the view to hide out rows that
 * you don't want.
 *
 */
class toViewFilter
{

    public:
        toViewFilter()
        {
        }

        virtual ~toViewFilter()
        {
        }

        virtual void startingQuery(void)
        {
        }

        /**
         *  This function can inspect the item to be added and decide if
         *  it is valid for adding or not.
         *
         * @param model toResultModel for fetching data.
         * @param row to inspect.
         * @return If false is returned the item isn't added.
         */
        virtual bool check(const toResultModel *model, const int row) = 0;

        /**
         * Create a copy of this filter.
         *
         * @return A newly created copy of this filter.
         */
        virtual toViewFilter *clone(void) = 0;

};
