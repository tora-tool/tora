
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

#ifndef TORESULTTABLEDATA_H
#define TORESULTTABLEDATA_H

#include <memory>
#include <QtCore/QSharedPointer>
#include <QAbstractItemView>
#include <functional>

class QCheckBox;
class toConnectionSubLoan;

#include "widgets/toresultmodeledit.h"
#include "core/utils.h"
#include "core/toqueryremarks.h"
#include "core/tosqlliteral.h"
#include "ui_toresulttabledataui.h"

#include <QWidget>
#include <QtCore/QMap>

class QAction;
class QCloseEvent;
class toResultDataSingle;
class toResultRecord;
class QProgressBar;
class toResultTableViewEdit;
//class toResultModel;
//class toResultModelEdit;

class toResultTableData
    : public QWidget
    , public Ui::toResultTableDataUI
    , public toResult
{
        Q_OBJECT;

    public:
        /** A refused Post is said in the status line only, without a window (for a Post the assistant makes) */
        /** What the server remarked on the last Post (warnings). */
        toQueryRemarks postRemarks() const
        {
            return PostRemarks;
        }
        void setQuiet(bool quiet)
        {
            Quiet = quiet;
        }

        /** The table shown, with its owner: what tells one Data tab from another */
        QString shownTable() const
        {
            return Owner + QLatin1Char('.') + Table;
        }
        QString shownOwner() const
        {
            return Owner;
        }
        QString shownName() const
        {
            return Table;
        }

        toResultTableData(QWidget *parent = 0, const char *name = 0, toWFlags f = {});

        /**
         * Reimplemented from toResult. First parameter is ignored.
         */
        virtual void query(const QString &, toQueryParams const& params);

        /** Clear result widget */
        virtual void clearData();

        /**
         * Reimplemented from toResult. Can handle all connections.
         */
        virtual bool canHandle(const toConnection &)
        {
            return true;
        }

        /**
         * Post what is edited and not posted yet: before another table is
         * shown, the rows are read again or sorted. False if the database
         * refused a row; then the user stays where the edits are.
         */
        bool maybeSave(void);

        /** Whether rows were posted here that are not committed yet */
        bool hasUncommitted() const;
        /** The tables they were posted to: another one may be on screen by now */
        QString postedTo() const;
        /** Whether Commit has something to do: rows posted and not
         * committed, or a row still in edit (Commit posts it first) */
        bool hasPending() const;
        /** Whether the user is typing into a row, in the grid or in the
         * single record view: nothing but the user moves the cursor then */
        bool beingEdited() const;
        /** Commit, or roll back, what was posted. As in Toad: posting writes
         * a row in this tab's session, where only this tab sees it; these
         * end the transaction. After a rollback the rows are read again. */
        void commitPosted();
        void rollbackPosted();
        /** Add an empty row, after what is in edit was posted */
        void newRecord();
        /** Copy the row the cursor is in, after what is in edit was posted */
        void duplicateRecord();
        // the last Commit here was refused, or its answer never came
        bool commitRefused() const { return CommitRefused; }
        /** Put back what is edited and not posted: the changes go, the rows are read again */
        void cancelEdit(const QString &because = QString());
        /** Before the tool, the connection or TOra is closed: post what is
         * edited, then ask about what is posted and not committed - commit,
         * roll back, or stay. False to stay. */
        bool mayClose();

    signals:
        /**
         * Emitted when changes are saved. (used to call FLUSH PRIVILEGES - MySQL only?)
         */
        void changesSaved(void);
        /** There are, or are no more, posted rows that wait for a commit */
        void uncommittedChanged(bool uncommitted);

    protected:
        virtual void closeEvent(QCloseEvent *);
        void showEvent(QShowEvent *) override;

    protected slots:
        void navigate(QAction *);
        void changeFilter(bool);
        void removeFilter(bool);
        void setModel(toResultModel*);

    public slots:
        void singleRecordForm(bool display);
        void updateForm(void);
        /** What is being typed into a cell, of the grid or of the single
         * record view, goes into its row and the cell's editor closes. Run
         * before anything that moves, adds, deletes, posts or reads rows:
         * what the Data tab knows of changes is the model's. */
        void endEdit();
        /** The single record view on the row the grid's cursor is on */
        void showRecord();
        void recordFollows();
        void save(void);
        void refreshWarn(void);

    private:
        // generate filtername
        QString filterName();

        bool commitChanges();
        bool postChanges();

        // The session that holds what was posted and is not committed: made
        // with the first post, given back with the commit or rollback. While
        // it is there the rows are read through it, so that the grid shows
        // what was posted.
        QSharedPointer<toConnectionSubLoan> Session;
        void endSession();
        QStringList PostedTo;
        void showUncommitted();
        // posting when the cursor leaves a row that was edited, as Toad does
        void rowLeft(const QModelIndex &current, const QModelIndex &previous);
        void postLeft(const QPersistentModelIndex &left);
        bool somethingToPost();
        bool postBeforeNew();
        bool Posting = false;
        // a statement of a Post runs and the window is kept alive meanwhile: nothing else of the tab starts
        bool PostRuns = false;
        bool Quiet = false;
        // what the server remarked on the statements of the post that runs
        // or ran last: warnings of values it changed to store them
        toQueryRemarks PostRemarks;
        // the last Commit was refused, or its answer never came
        bool CommitRefused = false;
        QAction *commitAct, *rollbackAct;

        // read the rows now, whatever Auto Refresh says
        void reload();
        static void watchRowKeys(toResultTableData *tab);
        void applyReadOnly();

        void commitUpdate(toConnectionSubLoan &conn, const toQueryAbstr::Row &row, unsigned int &updated);

        bool hasRowKey(const toQueryAbstr::Row &row) const;
        void keyIsExact() const;
        // The row is read by its key and locked for the write that follows.
        // Thrown: no row or more than one has the key, or the row differs.
        // @param opaque columns that held a long value when the row was read: not compared
        // what is done to a row once it is found: a copy only reads it, and takes no lock
        enum class Touch { Change, Delete, Copy };
        // @param written the columns a change writes
        QString lockedAsRead(toConnectionSubLoan &conn, const toQueryAbstr::Row &row, const QSet<int> &opaque, Touch touch,
                             const QSet<int> &written = QSet<int>());
        // Rows this tab added in its open transaction, by table and key: nobody else has seen them
        QSet<QString> AddedOpen;
        QString addedName(const QList<toQValue> &key) const;
        void keyDoubts(QStringList &doubted, QStringList &rounded) const;
        bool keyHeld(toConnectionSubLoan &conn, const QList<toQValue> &key, const QList<toQValue> &self = QList<toQValue>());
        // the condition that finds a row by the hidden copy of its key
        QString byKey(toConnectionSubLoan &conn, const QList<toQValue> &key);
        // One row of the table, read by its key in the Post's session as the
        // grid reads its rows. Nothing: no row, or more than one, has that key.
        std::shared_ptr<toQueryAbstr::Row> readByKey(toConnectionSubLoan &conn, const QString &byKey);

        // (after: where the database returns it, the key the row has after the change)
        unsigned commitUpdate(toConnectionSubLoan &conn, const toQueryAbstr::Row &asRead, const QSet<int> &opaque,
                              const QList<toResultModelEdit::ChangeSet> &cells, QList<toQValue> &after);

        /** What a step of a Post does. A write that has waited PostWaitSeconds
         *  is canceled: no database limits that wait by itself. A look takes
         *  locks or counts, and brings no data (the row before it is written,
         *  the key before it is given): the server is told how long to wait
         *  where it has a limit for it, and the statement is canceled a little
         *  after that, for the locks no server limits (a locked table). A read
         *  brings a row and waits for no lock: it takes as long as its data
         *  and is given up only after PostReadSeconds.
         *  A statement that was asked to stop has PostStopSeconds to do so:
         *  a server may look for the request only every few seconds, and
         *  over a slow line the request itself takes time. After that the
         *  session is given up, and what it had posted goes with it. */
        enum class Step { Write, Look, Read };
        /** Runs a statement of a Post; one that passes the time of its kind is canceled and thrown
         *  @param doing the words of the status line while it runs, where they are not the usual ones */
        unsigned postStep(std::function<unsigned(toConnectionSubLoan &)> work, Step kind = Step::Write, const QString &doing = QString());
        static int postWait(Step kind);
        QString declaredType(toConnectionSubLoan &conn, const QString &column);
        QString typedLiteral(toConnectionSubLoan &conn, int column, toQValue const &value, toSqlLiteral::Use use);
        /** @param answer what the statement returns: the values of its rows, or of its out binds */
        /** @param point a place the smoke test can hold the statement at, in its thread */
        unsigned postBounded(const QString &sql, QList<toQValue> *answer = nullptr, const char *point = nullptr, Step kind = Step::Write);
        static const int PostWaitSeconds = 5;
        static const int PostReadSeconds = 60;
        static const int PostStopSeconds = 15;
        /** @param key the hidden key of the new row as the database gave it (from place 1); empty where it is not known
         *  @param source a row copied from one the table holds: that row's key (from place 1), and the database copies it */
        unsigned commitAdd(toConnectionSubLoan &conn, toResultModelEdit::ChangeSet &change, QList<toQValue> &key,
                           const QList<toQValue> &source);
        unsigned commitDelete(toConnectionSubLoan &conn, const toQueryAbstr::Row &asRead, const QSet<int> &opaque);

        toResultModelEdit* Model;

        // toolbar actions
        QAction *filterAct;
        QAction *removeAct;
        QAction *refreshAct;
        QAction *addAct;
        QAction *saveAct;
        QAction *discardAct;
        QAction *deleteAct;
        QAction *duplicateAct;
        QAction *firstAct;
        QAction *previousAct;
        QAction *nextAct;
        QAction *lastAct;
        QAction *singleAct;
        QAction *exportAct;
        QAction *stopAct;
        QAction *sumAct;

        // the switches at the end of the toolbar
        QCheckBox *sortByKey, *sortDescending, *readOnly, *autoRefresh, *changeMark;

        // the single record view: the grid's row on its side, and where it stands
        QWidget *RecordPane;
        toResultRecord *Record;
        QProgressBar *Position;
        // What the view showed last. When the rows of the same table are read
        // again it is found by its key, never by its place; if it is not
        // there, the view shows no row and says so.
        struct Shown
        {
            // How the row is known: by its key; not yet (a new row gets its
            // key from the database); by its place alone (a table or view
            // without a key); or not at all (a part of its key is NULL).
            enum Kind { Keyed, New, NoKey, NullKey };
            bool row = false;
            QString owner, table;
            QList<toQValue> key;    // Keyed: the key
            int among = 0;          // rows that had been read when it was shown
            Kind kind = Keyed;
            int place = -1;         // where it stood among the rows
        };
        Shown Last;
        // Keys that a post of the tab's open transaction changed: the key a
        // row has now, and the one it had at the last commit, which is its
        // key again when the transaction is rolled back.
        struct Rekeyed
        {
            QString owner, table;
            QList<toQValue> now, committed;
        };
        QList<Rekeyed> KeysPosted;
        // the transaction was rolled back: the row shown is known by its committed key
        void keysBack();
        // looking for it as the rows come, as far as they had been read before
        bool Seeking = false;
        void noteShown();
        void seek();
        void showPosition();
        // in the grid, the cell shown in the view and no other
        void selectShown();

        // how cells are edited when the table is not read only
        QAbstractItemView::EditTriggers EditTriggers;

        // Auto Refresh is off and the rows of the table have not been asked for
        bool Waiting;
        // the rows are read because the user asked
        bool Forced;

        // Owner of table.
        QString Owner;

        // Table name
        QString Table;

        // SQL select statement
        QString SQL;

        // ---------------------------------------- filter settings

        // Use filter for all tables.
        bool AllFilter;

        // Columns of the key that do not tell one row from every other as they are read, and why
        QMap<QString, QString> KeyDoubt;
        // the declared types of the table's columns, by name in small letters, as read for the Post that runs
        QHash<QString, QString> Declared;
        bool DeclaredRead = false;

        // Filter selection criteria
        QMap<QString, QString> Criteria;

        // Filter retrieve order
        QMap<QString, QString> Order;

        // Current filter name in map
        QString FilterName;
};


#endif
