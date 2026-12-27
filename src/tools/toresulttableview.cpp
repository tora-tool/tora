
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

#include "core/tolook.h"
#include "core/toxlsxwriter.h"
#include "tools/toresultstoreexport.h"
#include "widgets/toresultstoremodel.h"
#include "widgets/toresultmodeledit.h"
#include "core/toglobalevent.h"
#include "core/toicons.h"
#include "tools/toresulttableview.h"
#include "core/tocolumnfit.h"
#include <QtWidgets/QStyledItemDelegate>
#include <limits>
#include <QMouseEvent>

#include "widgets/toresultmodel.h"
#include "widgets/totableview.h"
#include "core/toeventquery.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toconnection.h"
#include "editor/tomodeleditor.h"
#include "core/tomainwindow.h"
#include "widgets/toresultlistformat.h"
#include "core/tolistviewformatter.h"
#include "core/tolistviewformatterfactory.h"
#include "core/tolistviewformatteridentifier.h"
#include "widgets/toworkingwidget.h"
#include "core/toglobalconfiguration.h"
#include "core/todatabaseconfig.h"
#include "core/tocontextmenu.h"

#include <QtCore/QLocale>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QVBoxLayout>
#include <algorithm>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QLabel>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QDialog>
#include <QtCore/QSize>
#include <QtCore/QTimer>
#include <QtCore/QtDebug>
#include <QtCore/QMimeData>
#include <QFontDatabase>
#include <QtGui/QClipboard>
#include <QtGui/QFont>
#include <QtGui/QFontMetrics>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QScrollBar>
#include <QVBoxLayout>
#include <QProgressDialog>

QMap<QString, toResultTableView*> toResultTableView::Registry;

// A row is one line high: of a value of several lines the first is shown, with a mark that
// there is more. The value itself, and what is copied, exported or edited, stays whole.
class toResultOneLine : public QStyledItemDelegate
{
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QString displayText(const QVariant &value, const QLocale &locale) const override
        {
            const QString text = QStyledItemDelegate::displayText(value, locale);
            qsizetype end = 0;
            // Qt has turned line ends into line separators by now
            while (end < text.size() && text.at(end) != QChar('\n') && text.at(end) != QChar('\r')
                    && text.at(end) != QChar::LineSeparator && text.at(end) != QChar::ParagraphSeparator)
                ++end;
            if (end == text.size())
                return text;
            return text.left(end) + QChar(0x2026);
        }
        // A line editor takes 32767 characters unless told otherwise and cuts
        // the rest, of the text it is given and of one pasted into it: the
        // value would be written shorter than it is.
        void setEditorData(QWidget *editor, const QModelIndex &index) const override
        {
            if (QLineEdit *line = qobject_cast<QLineEdit*>(editor))
                line->setMaxLength(std::numeric_limits<int>::max());
            QStyledItemDelegate::setEditorData(editor, index);
        }
        // A cell the user emptied in place is NULL where the column takes one: an
        // empty text there is seldom what was meant, and a date or a number
        // cannot hold it. A column that refuses NULL keeps the empty text.
        void setModelData(QWidget *editor, QAbstractItemModel *model, const QModelIndex &index) const override
        {
            const QLineEdit *line = qobject_cast<QLineEdit*>(editor);
            const toResultModelEdit *rows = qobject_cast<toResultModelEdit*>(model);
            // entered and left: nothing was typed, so nothing is written (the
            // editor's empty text would replace a NULL otherwise)
            if (line && rows && !line->isModified())
                return;
            if (line && rows && line->text().isEmpty() && index.column() < rows->headers().size()
                    && rows->headers().at(index.column()).nullAllowed)
            {
                const QVariant held = model->data(index, Qt::UserRole);
                if (held.isValid() && !held.isNull())     // NULL already: nothing changes
                    model->setData(index, QVariant(), Qt::EditRole);
                return;
            }
            QStyledItemDelegate::setModelData(editor, model, index);
        }
};

toResultTableView::toResultTableView(QWidget * parent)
    : QTableView(parent)
    , toResult()
    , toEditWidget()
    , Model(NULL)
{
    toEditWidget::FlagSet.Save = true;
    toEditWidget::FlagSet.Copy = true;
    toEditWidget::FlagSet.Search = true;
    toEditWidget::FlagSet.SelectAll = true;

    setObjectName("toResultTableView");
    setup(true, false, false);
    Registry.insert(Utils::ptr2str(this).c_str(), this);
}

toResultTableView::toResultTableView(bool readable,
                                     bool numberColumn,
                                     QWidget *parent,
                                     const char *name,
                                     bool editable)
    : QTableView(parent)
    , toResult()
    , toEditWidget()
    , Model(NULL)
{
    toEditWidget::FlagSet.Save = true;
    toEditWidget::FlagSet.Copy = true;
    toEditWidget::FlagSet.Search = true;
    toEditWidget::FlagSet.SelectAll = true;

    if (name)
        setObjectName(name);
    setup(readable, numberColumn, editable);

    Registry.insert(Utils::ptr2str(this).c_str(), this);
}

void toResultTableView::setup(bool readable, bool numberColumn, bool editable)
{
    ReadAll         = false;
    Filter          = NULL;
    VisibleColumns  = 0;
    ReadableColumns = readable;
    NumberColumn    = numberColumn;
    ColumnsResized  = false;
    Ready           = false;
    Finished        = false;

    Working = new toWorkingWidget(this);
    connect(Working, &toWorkingWidget::stop, this, [this]()
    {
        // asked before the stop, which ends the statement
        const bool waiting = Working->isVisible();
        slotStop();
        emit stoppedByUser(waiting);
    });
    Working->hide(); // hide by default

    displayAct   = new QAction(tr("&Display in editor..."), this);
    refreshAct   = new QAction(tr("&Refresh"), this);
    leftAct      = new QAction(tr("&Left"), this);
    centerAct    = new QAction(tr("&Center"), this);
    rightAct     = new QAction(tr("&Right"), this);
    copyAct      = new QAction(tr("&Copy"), this);
    copyFormatAct = new QAction(tr("Copy &As..."), this);
    copyTransAct = new QAction(tr("Copy &transposed"), this);
    selectAllAct = new QAction(tr("Select &all"), this);
    exportAct    = new QAction(toIcons::icon("filesave"), tr("E&xport dataset..."), this);
    singleAct    = new QAction(tr("&Single record viewer..."), this);
    findAct      = new QAction(toIcons::icon("search"), tr("&Find data..."), this);
    calculateAct = new QAction(tr("Calc&ulate selected cells"), this);
    sizeContentsAct = new QAction(tr("To &contents"), this);
    sizeHeadersAct = new QAction(tr("To &headings"), this);
    resetColumnsAct = new QAction(tr("Reset colum&ns"), this);
    rowCountAct  = new QAction(tr("C&ount Rows"), this);
    sendAct      = new QAction(tr("Send to the assistan&t"), this);
    sendAct->setToolTip(tr("Put the selected cells, or the row of the cursor, with their headings into the field of the assistant's chat"));
    readAllAct   = new QAction(tr("&Read All"), this);
    // Each action does its work however it is triggered: from the menu on the
    // right mouse button, a key, or the assistant. It went only through that
    // menu's triggered, and the menu exists only while it is open, so
    // triggered otherwise (Read All for the assistant) it did nothing.
    for (QAction *action : { displayAct, refreshAct, leftAct, centerAct, rightAct, copyAct, copyFormatAct, selectAllAct,
                             exportAct, singleAct, findAct, calculateAct, sizeContentsAct, sizeHeadersAct, resetColumnsAct,
                             rowCountAct, sendAct, readAllAct })
        connect(action, &QAction::triggered, this, [this, action]() { slotMenuCallback(action); });

    setSelectionBehavior(QAbstractItemView::SelectItems);
    setSelectionMode(QAbstractItemView::ContiguousSelection);
    setAlternatingRowColors(true);

    Views::setCompactTableRows(*this);
    setWordWrap(false);
    setItemDelegate(new toResultOneLine(this));

    connect(horizontalHeader(),
            &QHeaderView::sectionResized,
            this,
            &toResultTableView::slotColumnWasResized);
    connect(this,
            &QAbstractItemView::doubleClicked,
            this,
            &toResultTableView::slotHandleDoubleClick);

    // A click on the number of a row selects the row, with Shift the rows
    // from the one clicked before (the selection of a grid is one block).

    setDragEnabled(true);
    setDropIndicatorShown(true);

    // this is my dirty hack to prevent fetchMore being called on the
    // model during a horizontal scroll.
    // this would be one great way to fix it, but as of this time it's
    // prioritized low and not scheduled for a fix:
    // https://bugreports.qt-project.org/browse/QTBUG-9988
    disconnect(QTableView::horizontalScrollBar(),
               &QScrollBar::valueChanged,
               this,
               &toResultTableView::horizontalScrollbarValueChanged);
}


toResultTableView::~toResultTableView()
{
    // Nothing is told that the model goes: what listens is, as a rule, the
    // widget around this one, which is being destroyed itself (the Data tab,
    // the worksheet) and would work on its parts already gone
    blockSignals(true);
    // nor does this view hear the model end: a read still under way says
    // "done" as it is destroyed, and the handler went to the filter, which
    // belongs to the tool around and is gone by now (closing a Schema
    // Browser while one of its lists was being read ended the program)
    // (that one signal only: the view's own base class listens to the model too)
    if (Model)
        disconnect(Model, &toResultModel::done, this, &toResultTableView::slotHandleDone);
    Filter = NULL;
    if (Model && running())
        Model->stop();
    freeModel();
    Registry.remove(Utils::ptr2str(this).c_str());
}

void toResultTableView::query(const QString &sql, toQueryParams const& param)
{
    setSqlAndParams(sql, param);

    TLOG(7, toDecorator, __HERE__) << "Query from toResultTableView::query :" << sql << std::endl;
    try
    {
        if (Model && running())
            Model->stop();
        freeModel();

        readAllAct->setEnabled(true);
        Ready = false;
        Finished = false;
        Working->setText(tr("Please wait..."));
        Working->hide();

        // sets visible true but won't show if parent is hidden
        QTimer::singleShot(300, Working, &toWorkingWidget::forceShow);

        toEventQuery *query = new toEventQuery(this
                                               , connection()
                                               , sql
                                               , param
                                               , toEventQuery::READ_FIRST
                                               //, Statistics
                                              );

        query->setKept();
        if (OneStatement)
            query->setOneStatement();
        toResultModel *model = allocModel(query);
        setModel(model);

        connect(Model.data(), &toResultModel::done, this, &toResultTableView::slotHandleDone);
        connect(Model.data(), &QAbstractItemModel::modelReset, this, &toResultTableView::slotHandleReset);
        connect(Model.data(),
                &toResultModel::firstResult,
                this,
                &toResultTableView::slotHandleFirst);
        setSortingEnabled(true);
        // rows stand as they were read: no arrow until a heading is clicked
        // (Qt puts one on the first column, the row numbers)
        horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
        query->start();
    }
    catch (const toConnection::exception &str)
    {
        emit firstResult(toResult::sql(), str, true);
        emit done();
        slotHandleDone();
        // an owner that takes the errors says them itself (as for errors that come later)
        if (!ErrorsToOwner)
            Utils::toStatusMessage(str, false, true);
    }
    catch (const QString &str)
    {
        emit firstResult(toResult::sql(), str, true);
        emit done();
        slotHandleDone();
        // an owner that takes the errors says them itself (as for errors that come later)
        if (!ErrorsToOwner)
            Utils::toStatusMessage(str, false, true);
    }

    verticalHeader()->setVisible(false);

    horizontalHeader()->setHighlightSections(false);

    // when a new model is created the column sizes are lost
    ColumnsResized = false;
}

void toResultTableView::querySub(QSharedPointer<toConnectionSubLoan> con, const QString &sql, toQueryParams const& param)
{
    setSqlAndParams(sql, param);

    TLOG(7, toDecorator, __HERE__) << "Query from toResultTableView::querySub :" << sql << std::endl;
    try
    {
        if (Model && running())
            Model->stop();
        freeModel();

        readAllAct->setEnabled(true);
        Ready = false;
        Finished = false;
        Working->setText(tr("Please wait..."));
        Working->hide();

        // sets visible true but won't show if parent is hidden
        QTimer t(this);
        t.singleShot(300, Working, &toWorkingWidget::forceShow);

        toEventQuery *query = new toEventQuery(this
                                               , con
                                               , sql
                                               , param
                                               , toEventQuery::READ_FIRST
                                               //, Statistics
                                              );

        query->setKept();
        if (OneStatement)
            query->setOneStatement();
        toResultModel *model = allocModel(query);
        setModel(model);

        connect(Model.data(), &toResultModel::done, this, &toResultTableView::slotHandleDone);
        connect(Model.data(), &QAbstractItemModel::modelReset, this, &toResultTableView::slotHandleReset);
        connect(Model.data(),
                &toResultModel::firstResult,
                this,
                &toResultTableView::slotHandleFirst);
        setSortingEnabled(true);
        // rows stand as they were read: no arrow until a heading is clicked
        // (Qt puts one on the first column, the row numbers)
        horizontalHeader()->setSortIndicator(-1, Qt::AscendingOrder);
        query->start();
    }
    catch (const toConnection::exception &str)
    {
        emit firstResult(toResult::sql(), str, true);
        emit done();
        slotHandleDone();
        // an owner that takes the errors says them itself (as for errors that come later)
        if (!ErrorsToOwner)
            Utils::toStatusMessage(str, false, true);
    }
    catch (const QString &str)
    {
        emit firstResult(toResult::sql(), str, true);
        emit done();
        slotHandleDone();
        // an owner that takes the errors says them itself (as for errors that come later)
        if (!ErrorsToOwner)
            Utils::toStatusMessage(str, false, true);
    }

    verticalHeader()->setVisible(false);

    horizontalHeader()->setHighlightSections(false);

    // when a new model is created the column sizes are lost
    ColumnsResized = false;
}

toResultModel* toResultTableView::allocModel(toEventQuery *query)
{
    toResultModel *retval = new toResultModel(query, this, ReadableColumns);
    retval->setReportErrors(!ErrorsToOwner);
    retval->setInitialRows(visibleRows());
    return retval;
}

void toResultTableView::freeModel()
{
    if (Model)
    {
        // what the model says as it goes is about an earlier statement
        toResultModel *old = Model;
        Model = NULL;
        delete old;
        emit modelChanged(NULL);
    }
    Duration.clear();
    showFetchLine();
}

void toResultTableView::setFetchLine(bool shown)
{
    FetchLineWanted = shown;
    showFetchLine();
}

namespace
{
    QString rowsOf(qint64 rows)
    {
        return Utils::toRows(rows);
    }

    QString fetchLineOf(const toResultModel::FetchInfo &fetch, qint64 shown, const QString &duration)
    {
        // Flow says the same in a line of short parts
        if (toLook::theme() == toLook::Theme::Flow && fetch.state == toEventQuery::Fetch::Complete && shown >= fetch.received)
            return duration.isEmpty() ? QObject::tr("%1 · all rows read").arg(rowsOf(fetch.received))
                                      : QObject::tr("%1 · %2 · all rows read").arg(rowsOf(fetch.received), duration);
        switch (fetch.state)
        {
            case toEventQuery::Fetch::Reading:
                return QObject::tr("%1 shown; %L2 received, still reading").arg(rowsOf(shown)).arg(fetch.received);
            case toEventQuery::Fetch::Complete:
                return shown < fetch.received
                       ? QObject::tr("%1; %L2 shown").arg(rowsOf(fetch.received)).arg(shown)
                       : rowsOf(fetch.received);
            case toEventQuery::Fetch::Stopped:
                // at a limit the text says what was kept and what to do
                // (a statement that may have written ends by Cancel and Undo,
                // whose text says what became of it)
                return fetch.text.isEmpty()
                       ? QObject::tr("Stopped: %1 received; not complete. The statement was canceled.").arg(rowsOf(fetch.received))
                       : fetch.text;
            case toEventQuery::Fetch::Failed:
                return QObject::tr("Failed after %1: %2").arg(rowsOf(fetch.received)).arg(fetch.text.section('\n', 0, 0));
            case toEventQuery::Fetch::Paused:
            case toEventQuery::Fetch::Partial:
                return fetch.text;
            case toEventQuery::Fetch::Skipping:
                return QObject::tr("Skipping: %1 kept; %L2 read and not kept. Stop pauses the skipping; the statement "
                                   "keeps running.").arg(rowsOf(fetch.received)).arg(fetch.skipped);
            case toEventQuery::Fetch::None:
                break;
        }
        return QString();
    }
}

bool toResultTableView::fetchOffersRead() const
{
    return Model && Model->fetchInfo().offersRead;
}

qint64 toResultTableView::fetchSkipped() const
{
    return Model ? Model->fetchInfo().skipped : 0;
}

bool toResultTableView::fetchUndone() const
{
    return Model && Model->fetchInfo().undone;
}

void toResultTableView::changeEvent(QEvent *event)
{
    super::changeEvent(event);
    if (event->type() == QEvent::StyleChange && FetchLine)
        showFetchLine();
}

void toResultTableView::setDuration(const QString &text)
{
    Duration = text;
    showFetchLine();
}

void toResultTableView::setWaitingRequest(const QString &text)
{
    RequestText = text;
    showFetchLine();
}

toEventQuery::Fetch toResultTableView::fetchState() const
{
    return Model ? Model->fetchInfo().state : toEventQuery::Fetch::None;
}

QString toResultTableView::fetchLineText() const
{
    return FetchLine && !FetchLine->isHidden() ? FetchText->text() : QString();
}

void toResultTableView::showFetchLine()
{
    QString text = FetchLineWanted && Model ? fetchLineOf(Model->fetchInfo(), Model->rowCount(), Duration) : QString();
    // Flow gives the line to rows read into memory too (no store behind them)
    const bool inMemory = text.isEmpty() && FetchLineWanted && Model && toLook::theme() == toLook::Theme::Flow
                          && Model->fetchInfo().state == toEventQuery::Fetch::None && Model->hasResult()
                          && Model->columnCount() > 1;
    if (inMemory)
    {
        const QString rows = rowsOf(Model->rowCount());
        const bool more = Model->canFetchMore(QModelIndex());
        text = Duration.isEmpty()
               ? (more ? tr("%1 · more rows as you scroll").arg(rows) : tr("%1 · all rows read").arg(rows))
               : (more ? tr("%1 · %2 · more rows as you scroll").arg(rows, Duration)
                       : tr("%1 · %2 · all rows read").arg(rows, Duration));
    }
    if (text.isEmpty() && !FetchLine)
        return;
    if (!FetchLine)
    {
        FetchLine = new QWidget(this);
        FetchLine->setObjectName("resultFetchLine");
        // its buttons grow with a font or style change after it was placed
        FetchLine->installEventFilter(this);
        FetchLine->setAutoFillBackground(true);
        FetchLine->setBackgroundRole(QPalette::Window);
        // the text on the whole width; the choices of a paused statement
        // and a request that waits for its end on lines below it
        auto *lines = new QVBoxLayout(FetchLine);
        lines->setContentsMargins(4, 1, 4, 1);
        lines->setSpacing(4);
        auto *layout = new QHBoxLayout;
        lines->addLayout(layout);
        FetchChoices = new QBoxLayout(QBoxLayout::LeftToRight);
        FetchChoices->setSpacing(6);
        lines->addLayout(FetchChoices);
        auto *request = new QHBoxLayout;
        lines->addLayout(request);
        FetchText = new QLabel(FetchLine);
        FetchText->setObjectName("resultFetchText");
        FetchText->setTextFormat(Qt::PlainText);
        FetchText->setWordWrap(true);
        layout->addWidget(FetchText, 1);
        FetchRead = new QPushButton(tr("Read Remaining Rows"), FetchLine);
        FetchRead->setObjectName("resultFetchRead");
        FetchRead->setToolTip(tr("Go on reading the rows into the result, past the disk space for one result"));
        FetchUndo = new QPushButton(tr("Cancel and Undo"), FetchLine);
        FetchUndo->setObjectName("resultFetchUndo");
        FetchUndo->setToolTip(tr("Cancel the statement and undo what it changed; earlier work in the transaction is kept"));
        FetchSkip = new QPushButton(FetchLine);
        FetchSkip->setObjectName("resultFetchSkip");
        FetchSkip->setToolTip(tr("Let the statement run to its end, keeping its changes; the rows still to come are read "
                                 "and not kept, so the result stays incomplete"));
        FetchRequest = new QLabel(FetchLine);
        FetchRequest->setObjectName("resultFetchRequest");
        FetchRequest->setTextFormat(Qt::PlainText);
        FetchRequestCancel = new QPushButton(tr("Cancel"), FetchLine);
        FetchRequestCancel->setObjectName("resultFetchRequestCancel");
        FetchRequestCancel->setToolTip(tr("Do not run what waits for the end of the statement"));
        connect(FetchRequestCancel, &QPushButton::clicked, this, &toResultTableView::requestCanceled);
        FetchChoices->addWidget(FetchRead, 0, Qt::AlignLeft);
        FetchChoices->addWidget(FetchSkip, 0, Qt::AlignLeft);
        FetchChoices->addWidget(FetchUndo, 0, Qt::AlignLeft);
        FetchChoices->addStretch(1);
        FetchClose = new QPushButton(tr("Close Result"), FetchLine);
        FetchClose->setObjectName("resultFetchClose");
        FetchClose->setToolTip(tr("Stop reading if rows still come, empty the grid and let go of the rows TOra keeps"));
        connect(FetchClose, &QPushButton::clicked, this, [this]()
        {
            if (!Model)
                return;
            // a statement that still runs is stopped as Stop stops it
            Model->stop();
            freeModel();
            emit resultClosed();
        });
        request->addWidget(FetchRequest, 1);
        request->addWidget(FetchRequestCancel);
        // in Flow the rows can be exported from here (the grid's menu has it too)
        FetchExport = new QPushButton(tr("Export..."), FetchLine);
        FetchExport->setObjectName("resultFetchExport");
        FetchExport->setToolTip(tr("Export the rows of this result to a file"));
        connect(FetchExport, &QPushButton::clicked, exportAct, &QAction::trigger);
        layout->addWidget(FetchExport, 0, Qt::AlignTop);
        layout->addWidget(FetchClose, 0, Qt::AlignTop);
        connect(FetchSkip, &QPushButton::clicked, this, [this]()
        {
            if (Model)
                Model->choose(toEventQuery::Choice::KeepAndSkip);
        });
        connect(FetchRead, &QPushButton::clicked, this, [this]()
        {
            if (Model)
                Model->choose(toEventQuery::Choice::ReadRemaining);
        });
        connect(FetchUndo, &QPushButton::clicked, this, [this]()
        {
            if (Model)
                Model->choose(toEventQuery::Choice::CancelAndUndo);
        });
    }
    const bool paused = !text.isEmpty() && Model->fetchInfo().state == toEventQuery::Fetch::Paused;
    FetchRead->setVisible(paused && Model->fetchInfo().offersRead);
    const QString skip = paused && Model->fetchInfo().skipped > 0 ? tr("Continue Skipping")
                       : tr("Keep Changes, Skip Remaining Rows");
    if (QString(FetchSkip->text()).replace('\n', ' ') != skip)   // not undoing the break made to fit
        FetchSkip->setText(skip);
    FetchSkip->setVisible(paused);
    FetchUndo->setVisible(paused);
    // a choice that waits, or rows being skipped, come first
    // Close Result lets go of what the store keeps; rows in memory go with the next statement
    FetchClose->setVisible(!text.isEmpty() && !paused && !inMemory && Model->fetchInfo().state != toEventQuery::Fetch::Skipping);
    const toEventQuery::Fetch state = Model ? Model->fetchInfo().state : toEventQuery::Fetch::None;
    FetchExport->setVisible(!text.isEmpty() && toLook::theme() == toLook::Theme::Flow && Model->rowCount() > 0
                            && (inMemory || state == toEventQuery::Fetch::Complete || state == toEventQuery::Fetch::Stopped
                                || state == toEventQuery::Fetch::Partial));
    const bool requestShown = !text.isEmpty() && !RequestText.isEmpty();
    const bool requestChange = FetchRequest->text() != RequestText || FetchRequest->isHidden() == requestShown;
    FetchRequest->setText(RequestText);
    FetchRequest->setVisible(requestShown);
    FetchRequestCancel->setVisible(requestShown);
    const bool change = FetchLine->isHidden() != text.isEmpty() || FetchText->text() != text || requestChange;
    FetchText->setText(text);
    FetchText->setToolTip(text);
    FetchLine->setVisible(!text.isEmpty());
    if (change)
        updateGeometries();
    else
        placeFetchLine();
}

// QTableView sets the viewport's margins for its headers; the line takes
// room under the rows on top of that
void toResultTableView::updateGeometries()
{
    super::updateGeometries();
    // QTableView sets the bottom margin to 0 each time it lays out, also
    // from the resize our own margin causes: the line's room is put back on
    // every call, measured only on the outermost one
    if (!PlacingFetchLine)
    {
        PlacingFetchLine = true;
        if (FetchLine && !FetchLine->isHidden())
        {
            // buttons just shown or hidden: the line's height for its width
            // is measured anew, not taken from before
            FetchLine->layout()->invalidate();
            arrangeFetchChoices(viewport()->geometry().right() + 1 - frameWidth());
        }
        FetchBottom = FetchLine && !FetchLine->isHidden() ? fetchLineHeight() : 0;
        PlacingFetchLine = false;
    }
    const QMargins margins = viewportMargins();
    if (margins.bottom() != FetchBottom)
        setViewportMargins(margins.left(), margins.top(), margins.right(), FetchBottom);
    placeFetchLine();
}

void toResultTableView::placeFetchLine()
{
    if (!FetchLine || FetchLine->isHidden())
        return;
    const QRect port = viewport()->geometry();
    FetchLine->setGeometry(frameWidth(), port.bottom() + 1, port.right() + 1 - frameWidth(), fetchLineHeight());
    FetchLine->raise();
}

// a long text wraps: as high as it needs at the grid's width
// side by side while they fit the line, else one under the other: no
// choice is cut or hidden
void toResultTableView::arrangeFetchChoices(int width)
{
    if (!FetchChoices)
        return;
    int needed = 0, shown = 0;
    for (QPushButton *button : { FetchRead, FetchSkip, FetchUndo })
    {
        const QString whole = QString(button->text()).replace('\n', ' ');
        if (button->text() != whole)
            button->setText(whole);
        if (!button->isHidden())
        {
            needed += button->sizeHint().width();
            ++shown;
        }
    }
    const QMargins margins = FetchLine->layout()->contentsMargins();
    needed += FetchChoices->spacing() * std::max(0, shown - 1) + margins.left() + margins.right();
    const auto direction = needed > width ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    if (FetchChoices->direction() != direction)
        FetchChoices->setDirection(direction);
    // one under the other and still wider than the line (a narrow grid, a
    // large font): the text goes over two lines rather than being cut
    const int room = width - margins.left() - margins.right();
    if (direction == QBoxLayout::TopToBottom)
        for (QPushButton *button : { FetchRead, FetchSkip, FetchUndo })
        {
            const QString whole = button->text();
            if (button->isHidden() || button->sizeHint().width() <= room)
                continue;
            int at = -1;
            for (int i = whole.indexOf(' '); i >= 0; i = whole.indexOf(' ', i + 1))
                if (at < 0 || qAbs(i - whole.size() / 2) < qAbs(at - whole.size() / 2))
                    at = i;
            if (at > 0)
            {
                QString broken = whole;
                broken[at] = '\n';
                button->setText(broken);
            }
        }
}

bool toResultTableView::eventFilter(QObject *watched, QEvent *event)
{
    // the line's own layout asks for room: measure it again, but only when
    // its height changed (placing it invalidates its layout again)
    if (watched == FetchLine && event->type() == QEvent::LayoutRequest && !FetchLine->isHidden() && !PlacingFetchLine
            && fetchLineHeight() != FetchBottom)
        QMetaObject::invokeMethod(this, [this] { updateGeometries(); }, Qt::QueuedConnection);
    return super::eventFilter(watched, event);
}

int toResultTableView::fetchLineHeight() const
{
    const int width = viewport()->geometry().right() + 1 - frameWidth();
    if (width > 0 && FetchLine->hasHeightForWidth())
        return FetchLine->heightForWidth(width);
    return FetchLine->sizeHint().height();
}

int toResultTableView::visibleRows() const
{
    // TODO this is ugly hack and needs some validation
    //this->visibleRegion();
    int h = sizeHintForRow(0);
    QAbstractItemDelegate *d = itemDelegate();
    QSize s = d->sizeHint(QStyleOptionViewItem(), QModelIndex());
    int hh = height();
    int hhh = s.height();
    int rows = hh / s.height() + 1;
    if (rows < toConfigurationNewSingle::Instance().option(ToConfiguration::Database::InitialFetchInt).toInt())
        return toConfigurationNewSingle::Instance().option(ToConfiguration::Database::InitialFetchInt).toInt();
    return rows;
}

void toResultTableView::clearData()
{
    // Note that destroying data model effectively "clears" QTableView
    if (Model && running())
        Model->stop();
    freeModel();
} // clearData

void toResultTableView::applyFilter()
{
    if (!Model)
        return;
    // the rows hidden belong to the view, not to the model: without a filter
    // a new list shows all its rows, not those another list left hidden
    if (!Filter)
    {
        for (int row = 0; row < Model->rowCount(); row++)
            if (isRowHidden(row))
                showRow(row);
        return;
    }

    Filter->startingQuery();

    setUpdatesEnabled(false);
    for (int row = 0; row < Model->rowCount(); row++)
    {
        if (!Filter->check(Model, row))
            hideRow(row);
        else
            showRow(row);
    }
    setUpdatesEnabled(true);
}


/* Controls height of all table views in TOra. Will use standart Qt function to
   calculate a row height and will control that it is not larger than a predefined
   size. Note: this height is only used in QTableView when resizeRowsToContents
   is called. */
int toResultTableView::sizeHintForRow(int row) const
{
    int s;

    s = QTableView::sizeHintForRow(row);
    if (s > 60) s = 60; // TODO: This should probably be moved to configuration file
    return s;
} // sizeHintForRow

/* Controls width of all table views in TOra. Will use standard Qt function to
   calculate a columns width and will control that it is not larger than a predefined
   size. Note: this height is only used in QTableView when resizeColumnsToContents
   is called. Column width is also adjusted when calculating width of column headers! */
int toResultTableView::sizeHintForColumn(int col) const
{
    // a grid of few columns may say that its text is to show whole
    const int MAX_WIDTH(FitWidth > 0 ? FitWidth : property("wideColumns").toBool() ? 520 : 200);

    int s = QTableView::sizeHintForColumn(col);

	// max columns width (for all but last one)
    s = (std::min)(s, MAX_WIDTH);

    return s;
} // sizeHintForColumn

void toResultTableView::resizeColumnsToContents()
{
    const int floor = property("wideColumns").toBool() ? 520 : 200;
    QList<int> wanted;
    for (int column = 0; model() && column < model()->columnCount(); ++column)
        if (!isColumnHidden(column))
            wanted << std::max(QTableView::sizeHintForColumn(column), horizontalHeader()->sectionSizeHint(column));
    FitWidth = toColumnCut(wanted, viewport()->width(), floor, std::max(floor, 800));
    QTableView::resizeColumnsToContents();
    FitWidth = 0;
}

void toResultTableView::paintEvent(QPaintEvent *event)
{
    if (!Ready)
    {
        Working->setGeometry(this->viewport()->frameGeometry());
        Working->show();
        event->ignore();
    }
    else
    {
        Working->hide();
        QTableView::paintEvent(event);
    }
}


// More rows are read as the user scrolls to the end. A page taller than the rows read so far has no
// scroll bar to move, and the rest would never come: it is read until the page is full.
void toResultTableView::fillPage()
{
    if (!Model || !isVisible() || verticalScrollBar()->maximum() > 0 || Model->rowCount() == 0)
        return;
    const toEventQuery::Fetch fetch = Model->fetchInfo().state;
    if (fetch != toEventQuery::Fetch::None && fetch != toEventQuery::Fetch::Reading)
        return;
    if (Model->canFetchMore(QModelIndex()))
        Model->fetchMore(QModelIndex());
}

void toResultTableView::showEvent(QShowEvent *event)
{
    QTableView::showEvent(event);
    // (rows that came while the page was behind another tab)
    QTimer::singleShot(0, this, &toResultTableView::fillPage);
}

void toResultTableView::resizeEvent(QResizeEvent *event)
{
    if (ReadableColumns && VisibleColumns == 1)
        setColumnWidth(1, viewport()->width());
    QTableView::resizeEvent(event);
    placeFetchLine();
    QTimer::singleShot(0, this, &toResultTableView::fillPage);

    if (!Ready)
    {
        Working->setGeometry(this->viewport()->frameGeometry());
        Working->repaint();
    } else {
//        // https://centaurialpha.github.io/resize-qheaderview-to-contents-and-interactive
//        auto header = horizontalHeader();
//        for (int c = 0; c < header->count(); c++)
//        {
//            header->setSectionResizeMode(c, QHeaderView::ResizeToContents);
//            int width = header->sectionSize(c);
//            header->setSectionResizeMode(c, QHeaderView::Interactive);
//            header->resizeSection(c, width);
//        }
    }
}


void toResultTableView::keyPressEvent(QKeyEvent * event)
{
    if (event->matches(QKeySequence::Copy))
    {
        editCopy();
        return;
    }
    QTableView::keyPressEvent(event);
}


void toResultTableView::slotApplyColumnRules()
{
    // TODO: call after every model reset
    // connect(Model, SIGNAL(modelReset()), this, SLOT(slotApplyColumnRules()));
    if (!NumberColumn)
        hideColumn(0);

    if (ReadableColumns)
    {
        VisibleColumns = 0;
        // loop through columns and hide anything starting with a ' '
        for (int col = 1; col < model()->columnCount(); col++)
        {
            if (model()->headerData(
                        col,
                        Qt::Horizontal,
                        Qt::DisplayRole).toString().startsWith(" "))
            {
                hideColumn(col);
            } else {
                VisibleColumns++;
                showColumn(col);
            }
        }
    }

    // hiding columns sends signal sectionResized
    ColumnsResized = false;

    slotResizeColumnsToContents();
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::MultiLineResultsBool).toBool())
        resizeRowsToContents();

    if (ReadableColumns && VisibleColumns == 1)
        setColumnWidth(1, viewport()->width());
}

void toResultTableView::focusInEvent(QFocusEvent *e)
{
    super::focusInEvent(e);
    toEditWidget::gotFocus();
}

void toResultTableView::focusOutEvent(QFocusEvent *e)
{
    super::focusOutEvent(e);
    toEditWidget::lostFocus();
}

// The menu on the right mouse button, in the order of Toad's grid: looking
// at a value and a row, getting the rows out, copying, finding and counting,
// then how the grid looks.
void toResultTableView::contextMenuEvent(QContextMenuEvent *e)
{
    QMenu *popup = new QMenu(this);

    // Handle parent widget's context menu fields
    toContextMenuHandler::traverse(this, popup);

    const bool cell = currentIndex().isValid();
    const bool rows = model() && model()->rowCount() > 0;
    displayAct->setEnabled(cell);
    singleAct->setEnabled(rows);
    exportAct->setEnabled(rows);
    copyAct->setEnabled(cell);
    copyFormatAct->setEnabled(rows);
    findAct->setEnabled(rows);
    calculateAct->setEnabled(selectionModel() && selectionModel()->selectedIndexes().size() > 1);

    popup->addAction(displayAct);
    popup->addAction(singleAct);
    popup->addSeparator();

    popup->addAction(exportAct);
    popup->addSeparator();

    popup->addAction(copyAct);
    popup->addAction(copyFormatAct);
    popup->addAction(selectAllAct);
    sendAct->setEnabled(cell);
    popup->addAction(sendAct);
    popup->addSeparator();

    popup->addAction(findAct);
    popup->addAction(rowCountAct);
    popup->addAction(readAllAct);
    popup->addAction(refreshAct);
    popup->addSeparator();

    QMenu *just = new QMenu(tr("A&lignment"), popup);
    just->addAction(leftAct);
    just->addAction(centerAct);
    just->addAction(rightAct);
    just->setEnabled(cell);
    popup->addAction(just->menuAction());
    QMenu *size = new QMenu(tr("Si&ze columns"), popup);
    size->addAction(sizeContentsAct);
    size->addAction(sizeHeadersAct);
    popup->addAction(size->menuAction());
    popup->addAction(resetColumnsAct);
    popup->addSeparator();

    popup->addAction(calculateAct);

    // the actions are connected to slotMenuCallback themselves (constructor)

    // Display and "run" the menu
    e->accept();
    popup->exec(e->globalPos());
    delete popup;
}

// One row as a form: each column with its value, and the way to the next row and the one before
void toResultTableView::showSingleRecord()
{
    if (!model() || model()->rowCount() == 0)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Single record"));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QLabel *where = new QLabel(&dialog);
    layout->addWidget(where);
    QTableWidget *form = new QTableWidget(&dialog);
    form->setColumnCount(2);
    form->setHorizontalHeaderLabels({ tr("Column"), tr("Value") });
    form->horizontalHeader()->setStretchLastSection(true);
    form->verticalHeader()->hide();
    form->setEditTriggers(QAbstractItemView::NoEditTriggers);
    form->setAlternatingRowColors(true);
    form->setWordWrap(true);
    layout->addWidget(form);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QPushButton *previous = buttons->addButton(tr("&Previous"), QDialogButtonBox::ActionRole);
    QPushButton *next = buttons->addButton(tr("&Next"), QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    int row = currentIndex().isValid() ? currentIndex().row() : 0;
    const int firstColumn = NumberColumn ? 1 : 0;
    const auto show = [&]()
    {
        const int columns = model()->columnCount();
        form->setRowCount(0);
        for (int column = firstColumn; column < columns; ++column)
        {
            if (isColumnHidden(column))
                continue;
            const int line = form->rowCount();
            form->insertRow(line);
            form->setItem(line, 0, new QTableWidgetItem(model()->headerData(column, Qt::Horizontal).toString()));
            form->setItem(line, 1, new QTableWidgetItem(model()->data(model()->index(row, column), Qt::DisplayRole).toString()));
        }
        form->resizeColumnToContents(0);
        form->resizeRowsToContents();
        where->setText(tr("Row %1 of %2 loaded").arg(row + 1).arg(model()->rowCount()));
        previous->setEnabled(row > 0);
        next->setEnabled(row + 1 < model()->rowCount());
        // the grid follows
        setCurrentIndex(model()->index(row, currentIndex().isValid() ? currentIndex().column() : firstColumn));
    };
    connect(previous, &QPushButton::clicked, &dialog, [&]() { --row; show(); });
    connect(next, &QPushButton::clicked, &dialog, [&]() { ++row; show(); });
    show();
    dialog.resize(560, 520);
    dialog.exec();
}

// Look for a text in the rows that are loaded, from the current cell on, and go to the cell that has it
void toResultTableView::findData()
{
    if (!model() || model()->rowCount() == 0)
        return;
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Find data"));
    QVBoxLayout *layout = new QVBoxLayout(&dialog);
    QLineEdit *text = new QLineEdit(&dialog);
    text->setPlaceholderText(tr("Text to look for in the rows that are loaded"));
    layout->addWidget(text);
    QCheckBox *matchCase = new QCheckBox(tr("Match &case"), &dialog);
    QCheckBox *wholeCell = new QCheckBox(tr("&Whole cell"), &dialog);
    layout->addWidget(matchCase);
    layout->addWidget(wholeCell);
    QLabel *said = new QLabel(&dialog);
    layout->addWidget(said);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    QPushButton *next = buttons->addButton(tr("Find &next"), QDialogButtonBox::ActionRole);
    QPushButton *previous = buttons->addButton(tr("Find &previous"), QDialogButtonBox::ActionRole);
    next->setDefault(true);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    const auto look = [&](int step)
    {
        const QString wanted = text->text();
        if (wanted.isEmpty())
            return;
        const int rows = model()->rowCount(), columns = model()->columnCount();
        const int firstColumn = NumberColumn ? 1 : 0;
        const qint64 cells = qint64(rows) * columns;
        qint64 at = currentIndex().isValid() ? qint64(currentIndex().row()) * columns + currentIndex().column() : (step > 0 ? -1 : cells);
        const Qt::CaseSensitivity sensitivity = matchCase->isChecked() ? Qt::CaseSensitive : Qt::CaseInsensitive;
        for (qint64 tried = 0; tried < cells; ++tried)
        {
            at = (at + step + cells) % cells;
            const int row = int(at / columns), column = int(at % columns);
            if (column < firstColumn || isColumnHidden(column))
                continue;
            const QString value = model()->data(model()->index(row, column), Qt::DisplayRole).toString();
            if (wholeCell->isChecked() ? value.compare(wanted, sensitivity) == 0 : value.contains(wanted, sensitivity))
            {
                const QModelIndex found = model()->index(row, column);
                setCurrentIndex(found);
                scrollTo(found, QAbstractItemView::PositionAtCenter);
                said->setText(tr("Found in row %1, column %2.").arg(row + 1).arg(model()->headerData(column, Qt::Horizontal).toString()));
                return;
            }
        }
        said->setText(model()->canFetchMore(QModelIndex()) ? tr("Not found in the rows that are loaded. \"Read All\" loads the rest.") : tr("Not found."));
    };
    connect(next, &QPushButton::clicked, &dialog, [&]() { look(1); });
    connect(previous, &QPushButton::clicked, &dialog, [&]() { look(-1); });
    connect(text, &QLineEdit::returnPressed, &dialog, [&]() { look(1); });
    dialog.resize(420, dialog.sizeHint().height());
    dialog.exec();
}

void toResultTableView::mousePressEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->pos());
    NumberPress = event->button() == Qt::LeftButton && NumberColumn && index.isValid() && index.column() == 0
                  && model() && model()->columnCount() >= 2;
    if (!NumberPress)
    {
        QTableView::mousePressEvent(event);
        return;
    }
    setFocus(Qt::MouseFocusReason);
    selectRowByNumber(index, event->modifiers());
    selectionModel()->setCurrentIndex(index, QItemSelectionModel::NoUpdate);
    event->accept();
}

void toResultTableView::mouseMoveEvent(QMouseEvent *event)
{
    if (NumberPress)
        event->accept();
    else
        QTableView::mouseMoveEvent(event);
}

void toResultTableView::mouseReleaseEvent(QMouseEvent *event)
{
    if (NumberPress && event->button() == Qt::LeftButton)
    {
        NumberPress = false;
        event->accept();
        return;
    }
    QTableView::mouseReleaseEvent(event);
}

void toResultTableView::selectRowByNumber(const QModelIndex &index)
{
    selectRowByNumber(index, QApplication::keyboardModifiers());
}

void toResultTableView::selectRowByNumber(const QModelIndex &index, Qt::KeyboardModifiers keys)
{
    if (!NumberColumn || !index.isValid() || index.column() != 0 || !model() || model()->columnCount() < 2)
        return;
    // Ctrl and Shift: the rows from the number last pressed to this one are
    // added to the rows selected (Shift alone selects them and no others)
    if ((keys & Qt::ControlModifier) && (keys & Qt::ShiftModifier) && RowAnchor >= 0 && RowAnchor < model()->rowCount())
    {
        const int first = qMin(RowAnchor, index.row()), last = qMax(RowAnchor, index.row());
        selectionModel()->select(QItemSelection(model()->index(first, 0), model()->index(last, model()->columnCount() - 1)),
                                 QItemSelectionModel::Select);
        return;
    }
    // Ctrl: this row is added to the rows selected, or taken out of them
    if (keys & Qt::ControlModifier)
    {
        const bool was = selectionModel()->isSelected(model()->index(index.row(), 1));
        selectionModel()->select(QItemSelection(model()->index(index.row(), 0), model()->index(index.row(), model()->columnCount() - 1)),
                                 was ? QItemSelectionModel::Deselect : QItemSelectionModel::Select);
        RowAnchor = index.row();
        return;
    }
    const bool extend = (keys & Qt::ShiftModifier) && RowAnchor >= 0 && RowAnchor < model()->rowCount();
    if (!extend)
        RowAnchor = index.row();
    const int first = qMin(RowAnchor, index.row()), last = qMax(RowAnchor, index.row());
    selectionModel()->select(QItemSelection(model()->index(first, 0), model()->index(last, model()->columnCount() - 1)),
                             QItemSelectionModel::ClearAndSelect);
}

// Count, sum, average, smallest and largest of the cells that are selected
void toResultTableView::calculateSelected()
{
    const QModelIndexList selected = selectionModel() ? selectionModel()->selectedIndexes() : QModelIndexList();
    int cells = 0, empty = 0, numbers = 0;
    long double sum = 0, least = 0, most = 0;
    for (const QModelIndex &index : selected)
    {
        if (NumberColumn && index.column() == 0)
            continue;
        ++cells;
        const QVariant value = model()->data(index, Qt::EditRole);
        const QString shown = value.toString().trimmed();
        if (value.isNull() || shown.isEmpty())
        {
            ++empty;
            continue;
        }
        bool ok = false;
        const double number = shown.toDouble(&ok);
        if (!ok)
            continue;
        if (numbers == 0 || number < least)
            least = number;
        if (numbers == 0 || number > most)
            most = number;
        sum += number;
        ++numbers;
    }
    const QLocale locale;
    QString text = tr("<table cellpadding=\"3\"><tr><td>Cells:</td><td align=\"right\">%1</td></tr>"
                      "<tr><td>Empty:</td><td align=\"right\">%2</td></tr><tr><td>Numbers:</td><td align=\"right\">%3</td></tr>")
                   .arg(locale.toString(cells), locale.toString(empty), locale.toString(numbers));
    if (numbers > 0)
        text += tr("<tr><td>Sum:</td><td align=\"right\">%1</td></tr><tr><td>Average:</td><td align=\"right\">%2</td></tr>"
                   "<tr><td>Smallest:</td><td align=\"right\">%3</td></tr><tr><td>Largest:</td><td align=\"right\">%4</td></tr>")
                .arg(locale.toString(double(sum), 'g', 15), locale.toString(double(sum / numbers), 'g', 15),
                     locale.toString(double(least), 'g', 15), locale.toString(double(most), 'g', 15));
    text += "</table>";
    QMessageBox box(QMessageBox::NoIcon, tr("Selected cells"), text, QMessageBox::Ok, this);
    box.setTextFormat(Qt::RichText);
    box.exec();
}

void toResultTableView::slotMenuCallback(QAction *action)
{
    // What needs no cell first: without this the whole menu did nothing
    // unless a cell had been clicked before.
    if (action == exportAct)
    {
        editSave(false);
        return;
    }
    if (action == singleAct)
    {
        showSingleRecord();
        return;
    }
    if (action == findAct)
    {
        findData();
        return;
    }
    if (action == calculateAct)
    {
        calculateSelected();
        return;
    }
    if (action == sendAct)
    {
        sendToAssistant();
        return;
    }
    if (action == sizeContentsAct)
    {
        horizontalHeader()->setProperty("widthsChosen", QVariant());
        resizeColumnsToContents();
        return;
    }
    if (action == sizeHeadersAct)
    {
        // the user's choice of widths, as a dragged one: to be left alone
        horizontalHeader()->setProperty("widthsChosen", true);
        // as wide as its heading, with some room
        for (int column = 0; column < model()->columnCount(); ++column)
            setColumnWidth(column, fontMetrics().horizontalAdvance(model()->headerData(column, Qt::Horizontal).toString()) + 24);
        return;
    }
    if (action == resetColumnsAct)
    {
        // every column back: shown, in the order of the query, as wide as what is in it
        QHeaderView *header = horizontalHeader();
        for (int column = 0; column < model()->columnCount(); ++column)
        {
            setColumnHidden(column, false);
            header->moveSection(header->visualIndex(column), column);
        }
        resizeColumnsToContents();
        return;
    }
    if (action == selectAllAct)
    {
        editSelectAll();
        return;
    }
    if (action == refreshAct)
    {
        refresh();
        return;
    }
    if (action == readAllAct || action == rowCountAct)
    {
        Model->readAll();
        if (action == rowCountAct)
        {
            // the count of the whole result: read to its end first
            if (!Finished && !fetchAllForExport())
                return;
            const int count = Model->rowCount();
            TOMessageBox::information(this, tr("Row Count"), count == 1 ? tr("1 row.") : tr("%1 rows.").arg(count));
        }
        return;
    }
    if (action == copyFormatAct)
    {
        copyOrExport(false);
        return;
    }

    QModelIndex index = currentIndex();
    if (!index.isValid())
        return;

    if (action == displayAct)
    {
        QVariant data = model()->data(index, Qt::EditRole);
        toModelEditor *ed = new toModelEditor(this, model(), index);
        ed->setAttribute(Qt::WA_DeleteOnClose); // freed when closed, not with the grid
        ed->exec();
    }
    else if (action == leftAct)
        Model->setAlignment(index.column(), Qt::AlignLeft);
    else if (action == rightAct)
        Model->setAlignment(index.column(), Qt::AlignRight);
    else if (action == centerAct)
        Model->setAlignment(index.column(), Qt::AlignHCenter);
    else if (action == copyAct)
        editCopy();

}


// The selected cells - else the row of the cursor - with the headings of
// their columns, as a table in text, into the field of the assistant's chat.
void toResultTableView::sendToAssistant()
{
    const QAbstractItemModel *shown = model();
    if (!shown || !selectionModel())
        return;
    QModelIndexList cells = selectionModel()->selectedIndexes();
    if (cells.size() <= 1 && currentIndex().isValid())
    {
        cells.clear();
        for (int column = 0; column < shown->columnCount(); ++column)
            if (!isColumnHidden(column))
                cells << shown->index(currentIndex().row(), column);
    }
    QList<int> rows, columns;
    for (const QModelIndex &index : std::as_const(cells))
    {
        if (!rows.contains(index.row()))
            rows << index.row();
        // the first column is the number of the row
        if (index.column() > 0 && !columns.contains(index.column()) && !isColumnHidden(index.column()))
            columns << index.column();
    }
    std::sort(rows.begin(), rows.end());
    std::sort(columns.begin(), columns.end());
    if (rows.isEmpty() || columns.isEmpty())
        return;
    const int Most = 200;
    const auto cellText = [](QString text)
    {
        return text.replace('|', "\\|").replace('\n', ' ');
    };
    QStringList lines, heads, rule;
    for (int column : std::as_const(columns))
    {
        heads << cellText(shown->headerData(column, Qt::Horizontal).toString());
        rule << "---";
    }
    lines << "| " + heads.join(" | ") + " |" << "| " + rule.join(" | ") + " |";
    for (int i = 0; i < rows.size() && i < Most; ++i)
    {
        QStringList values;
        for (int column : std::as_const(columns))
            values << cellText(shown->index(rows.at(i), column).data(Qt::DisplayRole).toString());
        lines << "| " + values.join(" | ") + " |";
    }
    if (rows.size() > Most)
        lines << tr("(the first %1 of %2 rows)").arg(Most).arg(rows.size());
    toGlobalEventSingle::Instance().sendToAssistant(lines.join("\n") + "\n");
}

void toResultTableView::slotHandleDone(void)
{
    // a model being replaced ends with the statement it belonged to
    // (called directly too, where sender() is whatever signal started the caller)
    if (toResultModel *from = qobject_cast<toResultModel*>(sender()); from && from != Model.data())
        return;
    // a stopped kept result still has rows in its store to read
    readAllAct->setEnabled(Model && Model->canFetchMore(QModelIndex()));

    applyFilter();
    Ready = true;
    Finished = true;
    Working->hide();
    emit done();

	auto h = fontMetrics().height();
	auto n = fontMetrics().capHeight();
	auto a = fontMetrics().ascent();

	auto f = fontInfo().family();
	auto p1 = fontInfo().pixelSize();
	auto p2 = fontInfo().pointSize();

	auto f1 = QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont);
	auto f1_fa = f1.family();
	auto f1_p1 = f1.pixelSize();
	auto f1_p2 = f1.pointSize();

	auto d = verticalHeader()->defaultSectionSize();

	//QFont font("Segoe UI");
	//font.setPointSize(9);
	//setFont(font);
	int x = p2;
}


void toResultTableView::slotHandleReset(void)
{
    if (ReadAll)
        Model->readAll();
}


void toResultTableView::slotHandleFirst(const toConnection::exception &res,
                                        bool error)
{
    Ready = true;
    Working->hide();
    emit firstResult(sql(), res, error);

    if (!error)
        slotApplyColumnRules();
}


void toResultTableView::slotHandleDoubleClick(const QModelIndex &index)
{
    toModelEditor *ed = new toModelEditor(this, model(), index);
    ed->setAttribute(Qt::WA_DeleteOnClose); // freed when closed, not with the grid
    ed->exec();
}


void toResultTableView::selectionChanged(const QItemSelection &selected,
        const QItemSelection &deselected)
{
    QTableView::selectionChanged(selected, deselected);
    emit selectionChanged();
}


bool toResultTableView::running(void)
{
    if (!Model)
        return false;
    // a kept result whose reading has ended has rows left only in its
    // store: nothing runs on the session; one that waits for a choice or
    // skips holds it
    const toEventQuery::Fetch fetch = Model->fetchInfo().state;
    if (fetch == toEventQuery::Fetch::Paused || fetch == toEventQuery::Fetch::Skipping)
        return true;
    if (fetch != toEventQuery::Fetch::None && fetch != toEventQuery::Fetch::Reading)
        return false;
    QModelIndex index = currentIndex();
    return Model->canFetchMore(index);
}

void toResultTableView::setFilter(toViewFilter *filter)
{
    // Do not delete the filter, it's parent widget's responsibility
    Filter = filter;
}


void toResultTableView::setModel(toResultModel *model)
{
//     if(running())
//         throw tr("Cannot change model while query is running.");
    Model = QPointer<toResultModel>(model);
    QTableView::setModel(model);
    if (model)
    {
        connect(model, &toResultModel::fetchChanged, this, &toResultTableView::showFetchLine);
        connect(model, &toResultModel::fetchChanged, this, [this, model]()
        {
            // a result being replaced ends its reading as it goes: that is
            // not the end of the statement that replaced it
            if (model != Model.data())
                return;
            const toEventQuery::Fetch state = model->fetchInfo().state;
            emit fetchStateChanged();
            if (state == toEventQuery::Fetch::Paused)
                emit fetchPaused();
            else if (state == toEventQuery::Fetch::Skipping)
                emit fetchSkipping();
            else if (state != toEventQuery::Fetch::None && state != toEventQuery::Fetch::Reading)
                emit fetchEnded();
        });
        connect(model, &QAbstractItemModel::rowsInserted, this, &toResultTableView::showFetchLine);
        connect(model, &toResultModel::done, this, &toResultTableView::showFetchLine);
        connect(model, &QAbstractItemModel::rowsInserted, this, [this]() { QTimer::singleShot(0, this, &toResultTableView::fillPage); });
    }
    showFetchLine();
    // After data model is set we need to connect to it's signal dataChanged. This signal
    // will be emitted after sorting on column and we need to resize Row's again then
    // because height of rows do not "move" together with their rows when sorting.
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::MultiLineResultsBool).toBool())
        connect(model,
                &QAbstractItemModel::dataChanged,
                this,
                &QTableView::resizeRowsToContents);
    emit modelChanged(model);
}

void toResultTableView::setModel(QAbstractItemModel *model)
{
    Q_ASSERT_X(qobject_cast<toResultModel*>(model), qPrintable(__QHERE__), "Invaid QAbstractItemModel subclass");
    QTableView::setModel(model);
}

bool toResultTableView::isRowSelected(QModelIndex index)
{
    QModelIndexList sel = selectedIndexes();
    for (QModelIndexList::iterator it = sel.begin(); it != sel.end(); it++)
    {
        if ((*it).row() == index.row())
            return true;
    }

    return false;
}


QModelIndex toResultTableView::selectedIndex(int col)
{
    // should only have one anyhow. just take first.
    QModelIndexList sel = selectedIndexes();
    if (sel.size() < 1)
        return QModelIndex();
    return model()->index(sel[0].row(), col);
}


bool toResultTableView::fetchAllForExport()
{
    bool whole = true;
    QProgressDialog progress("Fetching All Data...", "Abort", 0, 2, parentWidget());
    progress.setWindowModality(Qt::WindowModal);
    progress.show();

    // prevent scrolling in table view
    this->clearSelection();
    this->setEnabled(false);

    while (!Finished)
    {
        qApp->processEvents();

        if (progress.wasCanceled())
        {
            whole = false;
            break;
        }
        if (Model->canFetchMore(currentIndex()))
            Model->fetchMore(currentIndex());
        progress.setValue(progress.value() == 0 ? 1 : 0);
    }

    this->setEnabled(true);
    progress.setValue(2);
    // the reading ended, but at an error: what is there is not all of it
    if (Model && !Model->failure().isEmpty())
        whole = false;
    return whole;
}

QString toResultTableView::exportAsText(toExportSettings settings, bool *whole, QString *why)
{
    if (whole)
        *whole = true;
    if (why)
        why->clear();
    if (settings.requireSelection())
        settings.selected = selectedIndexes();

    // All rows were asked for. Stopped before the last one was read, the
    // rows read so far are not that: nothing is made of them. (They went
    // into the file as if they were the result, with no word about it.)
    if (settings.rowsExport == toExportSettings::RowsAll && !fetchAllForExport())
    {
        if (whole)
            *whole = false;
        if (why && Model && !Model->failure().isEmpty())
            *why = tr("Not all rows could be read (%1)").arg(Model->failure().simplified());
        return QString();
    }

    std::unique_ptr<toListViewFormatter> pFormatter(toListViewFormatterFactory::Instance().CreateObject(settings.type));
    // Owner and Table are defined in the sub-class toResultTableViewEdit
    exportObject(settings.owner, settings.objectName);
    for (int column = 1; column < model()->columnCount(); column++)
        if (isColumnHidden(column))
            settings.hiddenColumns.append(column);
    const QString text = pFormatter->getFormattedString(settings, model());
    if (!settings.notWritten.isEmpty())
    {
        if (whole)
            *whole = false;
        if (why)
            *why = tr("A value cannot be written in this format (%1)").arg(settings.notWritten);
        return QString();
    }
    return text;
}

QString toResultTableView::exportWorkbook(const QString &file, toExportSettings settings, QString *notes)
{
    // the choice of rows and columns, as exportAsText() takes it: the
    // selection before a full fetch clears it
    if (settings.requireSelection())
        settings.selected = selectedIndexes();
    if (settings.rowsExport == toExportSettings::RowsAll && !fetchAllForExport())
        return Model && !Model->failure().isEmpty()
               ? tr("Not all rows could be read (%1): no file was written.").arg(Model->failure().simplified())
               : tr("Export stopped before all rows were read: no file was written.");
    // what the grid hides (the keys of the Data tab) is left out, as exportAsText() does
    for (int column = 1; column < model()->columnCount(); column++)
        if (isColumnHidden(column))
            settings.hiddenColumns.append(column);
    return toXlsxWriter::write(file, settings, model(), QString(), notes);
}

toResultStorePtr toResultTableView::exportStore(const toExportSettings &settings) const
{
    if (settings.rowsExport != toExportSettings::RowsAll || !Model || Filter)
        return nullptr;
    // the Data tab's model, with its pending changes, is what is written
    if (dynamic_cast<const toResultModelEdit *>(Model.data()))
        return nullptr;
    // a sort once: the grid's order is no longer the store's, even after
    // more rows came
    if (Model->reordered() || Model->fetchInfo().state == toEventQuery::Fetch::None)
        return nullptr;
    return Model->keptStore();
}

bool toResultTableView::exportFromStore(toExportSettings settings, int destination, const QString &file, const toResultStorePtr &chosen)
{
    using toResultStoreExport::Kind;
    const Kind kind = destination != toResultListFormat::TypeExport ? Kind::Clipboard
                      : settings.type == toListViewFormatterIdentifier::XLSX_BOOK ? Kind::Workbook : Kind::File;
    const QString nothing = kind == Kind::Clipboard ? tr("nothing was copied") : tr("no file was written");
    if (!chosen || exportStore(settings) != chosen)
    {
        Utils::toStatusMessage(tr("The grid shows another result than when the export was chosen: %1.").arg(nothing));
        return false;
    }

    // the grid as it is now: its columns, the columns chosen and hidden
    if (settings.requireSelection())
        settings.selected = selectedIndexes();
    exportObject(settings.owner, settings.objectName);
    for (int column = 1; column < model()->columnCount(); column++)
        if (isColumnHidden(column))
            settings.hiddenColumns.append(column);
    const toResultModel::HeaderList headers = Model->headers();

    // Still being read: wait for the end, with Cancel. The grid or its
    // result may go meanwhile: nothing of either is touched after that.
    QPointer<toResultTableView> self(this);
    QPointer<toResultModel> model(Model);
    if (model->fetchInfo().state == toEventQuery::Fetch::Reading)
    {
        QProgressDialog progress(tr("Waiting for the rest of the rows..."), tr("Cancel"), 0, 0, Utils::toQMainWindow());
        progress.setWindowTitle(tr("Export"));
        progress.setObjectName(QStringLiteral("storeExportWait"));
        progress.setWindowModality(Qt::WindowModal);
        progress.setMinimumDuration(0);
        progress.show();
        while (self && model && self->Model == model && model->fetchInfo().state == toEventQuery::Fetch::Reading)
        {
            if (progress.wasCanceled())
            {
                Utils::toStatusMessage(tr("Export canceled while the rows were being read: %1.").arg(nothing), false, false);
                return false;
            }
            progress.setLabelText(tr("Waiting for the rest of the rows: %L1 read").arg(model->fetchInfo().received));
            qApp->processEvents(QEventLoop::AllEvents, 50);
        }
        // Cancel pressed in the same moment the last row came
        if (progress.wasCanceled())
        {
            Utils::toStatusMessage(tr("Export canceled while the rows were being read: %1.").arg(nothing), false, false);
            return false;
        }
        if (!self)
            return false;
        if (!model || Model != model)
        {
            Utils::toStatusMessage(tr("The result was closed before all its rows were read: %1.").arg(nothing), false, false);
            return false;
        }
    }

    const toResultModel::FetchInfo info = model->fetchInfo();
    QString refused;
    switch (info.state)
    {
        case toEventQuery::Fetch::Complete:
            break;
        case toEventQuery::Fetch::Paused:
            refused = tr("The reading of this result is paused: answer its question first");
            break;
        case toEventQuery::Fetch::Skipping:
            refused = tr("This result is not complete: its remaining rows are being skipped");
            break;
        case toEventQuery::Fetch::Stopped:
            refused = info.text.isEmpty()
                      ? tr("This result is not complete: reading was stopped after %1. Run the statement again to export all rows").arg(rowsOf(info.received))
                      : tr("This result is not complete. %1 A result larger than the limits can be written by the server itself: "
                           "COPY (your query) TO STDOUT, with psql's \\copy").arg(info.text.trimmed());
            break;
        default:
            refused = tr("This result is not complete (%1)").arg(model->failure().isEmpty() ? info.text.simplified() : model->failure().simplified());
            break;
    }
    if (refused.isEmpty())
        refused = toResultStoreModel::usable(model->keptStore(), int(headers.size()) - 1);
    if (!refused.isEmpty())
    {
        Utils::toStatusMessage(tr("%1: %2.").arg(refused, nothing));
        return false;
    }

    toResultStoreExport::Job job(settings);
    job.store = model->keptStore();
    job.headers = headers;
    job.kind = kind;
    job.file = file;
    const toResultStoreExport::Result result = toResultStoreExport::run(job);
    if (!result.done)
    {
        Utils::toStatusMessage(result.problem.endsWith(QLatin1Char('.')) ? result.problem : tr("%1: %2.").arg(result.problem, nothing));
        return false;
    }
    if (kind == Kind::Clipboard)
    {
        qApp->clipboard()->setText(result.text);
        Utils::toStatusMessage(tr("%1 copied").arg(rowsOf(job.store->rows())), false, false);
        return true;
    }
    if (!result.notes.isEmpty())
        Utils::toStatusMessage(tr("Exported %1 to %2. %3").arg(rowsOf(job.store->rows())).arg(file, result.notes));
    else
        Utils::toStatusMessage(tr("Exported %1 to %2").arg(rowsOf(job.store->rows())).arg(file), false, false);
    return true;
}

// ---------------------------------------- overrides toEditWidget

bool toResultTableView::editSave(bool askfile)
{
    return copyOrExport(true);
}

// "Copy As" and "Export" are one dialog: each opens it set to its own
// destination, and the destination can be changed there
bool toResultTableView::copyOrExport(bool toFile)
{
    try
    {
        // The dialog is a child of the grid: the grid may go while it is
        // open, taking the dialog with it. It is gone before anything below
        // runs an event loop.
        QPointer<toResultTableView> self(this);
        QPointer<toResultListFormat> exp = new toResultListFormat(this, toFile ? toResultListFormat::TypeExport : toResultListFormat::TypeCopy);
        const bool accepted = exp->exec();
        if (!self || !exp)
            return false;
        if (!accepted)
        {
            delete exp.data();
            return false;
        }
        toExportSettings settings = exp->exportSettings();
        const int destination = exp->destination();
        delete exp.data();
        const toResultStorePtr store = exportStore(settings);
        const bool fromStore = bool(store);

        if (destination != toResultListFormat::TypeExport)
        {
            if (fromStore)
                return exportFromStore(settings, destination, QString(), store);
            bool whole = true;
            QString why;
            const QString text = exportAsText(settings, &whole, &why);
            if (!whole)
            {
                Utils::toStatusMessage(!why.isEmpty() ? tr("%1: nothing was copied.").arg(why)
                                   : tr("Copy stopped before all rows were read: nothing was copied."));
                return false;
            }
            qApp->clipboard()->setText(text);
            return true;
        }

        QString filename = Utils::toSaveFilename(QString(), settings.extension, this);
        if (!self || filename.isEmpty())
            return false;

        // a workbook is not a text: it is written to its file as it is made
        if (settings.type == toListViewFormatterIdentifier::XLSX_BOOK)
        {
            filename = Utils::toExportFilename(filename, QStringLiteral(".xlsx"), this);
            if (!self || filename.isEmpty())
                return false;
            if (fromStore)
                return exportFromStore(settings, destination, filename, store);
            QString notes;
            const QString problem = exportWorkbook(filename, settings, &notes);
            if (!problem.isEmpty())
                Utils::toStatusMessage(problem);
            else if (!notes.isEmpty())
                // what was changed to fit is never left unsaid
                Utils::toStatusMessage(tr("Exported to %1. %2").arg(filename, notes));
            else
                Utils::toStatusMessage(tr("Exported to %1").arg(filename), false, false);
            return problem.isEmpty();
        }
        if (fromStore)
            return exportFromStore(settings, destination, filename, store);
        bool whole = true;
        QString why;
        const QString text = exportAsText(settings, &whole, &why);
        if (!whole)
        {
            Utils::toStatusMessage(!why.isEmpty() ? tr("%1: no file was written.").arg(why)
                                   : tr("Export stopped before all rows were read: no file was written."));
            return false;
        }
        // the XML spreadsheet says that it is UTF-8, whatever encoding files are saved in
        if (settings.type == toListViewFormatterIdentifier::XLSX)
            return Utils::toWriteFile(filename, text.toUtf8());
        return Utils::toWriteFile(filename, text);
    }
    TOCATCH;

    return false;
}

void toResultTableView::editCopy()
{
    QClipboard *clip = qApp->clipboard();
    QMimeData *md = new QMimeData();
    // if there's a selection, then export as text to clipboard
    QModelIndexList sel = selectedIndexes();
    if (sel.size() > 1)
    {
        toExportSettings settings = toResultListFormat::plaintextCopySettings();
        settings.selected = sel;
        md->setText(exportAsText(settings));
        md->setData("application/x-tora", QByteArray(Utils::ptr2str(this).c_str())); // store pointer to self in clipboard see tobindvar.cpp insertFromMimeData
#ifdef Q_OS_WIN32
        std::unique_ptr<toListViewFormatter> pFormatter(toListViewFormatterFactory::Instance().CreateObject(toListViewFormatterIdentifier::XLSX));
        md->setData("XML Spreadsheet", pFormatter->getFormattedString(settings, model()).toUtf8());
#endif
        clip->setMimeData(md, QClipboard::Clipboard);
    }
    else
    {
        QModelIndex index = currentIndex();
        QVariant data = model()->data(index, Qt::EditRole);
        if (data.canConvert<QString>())
            clip->setText(data.toString());
    }
}


void toResultTableView::editSelectAll()
{
    selectAll();
}

bool toResultTableView::handleSearching(QString const& search, QString const& replace, Search::SearchFlags flags)
{
    #pragma message WARN("TODO: implement search in toResultTableView")
    throw __QHERE__;
}

void toResultTableView::slotResizeColumnsToContents()
{
    if (!ColumnsResized)
        resizeColumnsToContents();
}


void toResultTableView::slotColumnWasResized(int, int, int)
{
    ColumnsResized = true;
    // After resizing columns it could happen that different amount of vertical
    // space is required to display all information therefore we resize Rows.
    if (toConfigurationNewSingle::Instance().option(ToConfiguration::Global::MultiLineResultsBool).toBool())
        resizeRowsToContents();
}


void toResultTableView::refresh()
{
    // todo. save column sizes. horizontalHeader()->restoreState(st);
    // didn't work.
    toResult::refresh();
}

bool toResultTableView::queryFromCache(const QString &owner, const QString &objectType)
{
    if (Model && running())
        Model->stop();
    freeModel();
    //TODO: Pass pri keys

    toResultModel* model = new toResultModel(owner, objectType, this, ReadableColumns);
    setModel(model);

    this->sortByColumn(0, Qt::AscendingOrder);
    setSortingEnabled(true);

    // when a new model is created the column sizes are lost
    slotApplyColumnRules();
    // as a list read from the database (slotHandleDone): the name filter
    // decides which rows show. Without this the rows another list had
    // hidden stayed hidden, the chosen one among them, and it was read as
    // nothing chosen (a Schema Browser tab stayed empty).
    applyFilter();
    Ready = true;
    return true;
}

// ---------------------------------------- iterator

#if 1 // toInvalid, toAnalyze, toSession need this
/**
 * Create an iterator starting at 0 on a view
 *
 */
toTableViewIterator::toTableViewIterator(toResultTableView *view)
{
    _row  = 0;
    _view = view;
    updateIndex();
}


/**
 * Create a copy of other
 *
 */
toTableViewIterator::toTableViewIterator(toTableViewIterator &other)
{
    _row  = other._row;
    _view = other._view;
    updateIndex();
}


void toTableViewIterator::updateIndex(void)
{
    if (_view && _view->model() && _row < _view->model()->rowCount())
        _index = _view->model()->index(_row, 1); // skip numbercolumn
    else
        _index = QModelIndex();
}


/**
 * Get a QModelIndex for this row. May be invalid if you've gone
 * too far. Check with QModelIndex.isValid()
 *
 */
QModelIndex toTableViewIterator::operator*() const
{
    return _index;
}


/**
 * Increment by one
 *
 */
toTableViewIterator& toTableViewIterator::operator++()
{
    _row++;
    updateIndex();
    return *this;
}


/**
 * Postfix operator
 *
 */
const toTableViewIterator toTableViewIterator::operator++(int)
{
    toTableViewIterator tmp(*this);
    ++(*this);
    updateIndex();
    return tmp;
}


/**
 * Go forward by n
 *
 */
toTableViewIterator& toTableViewIterator::operator+=(int n)
{
    _row += n;
    updateIndex();
    return *this;
}


/**
 * Decrement by one
 *
 */
toTableViewIterator& toTableViewIterator::operator--()
{
    _row--;
    updateIndex();
    return *this;
}


/**
 * Postfix operator
 *
 */
const toTableViewIterator toTableViewIterator::operator--(int)
{
    toTableViewIterator tmp(*this);
    --(*this);
    updateIndex();
    return tmp;
}


/**
 * Go back by n
 *
 */
toTableViewIterator& toTableViewIterator::operator-=(int n)
{
    _row -= n;
    updateIndex();
    return *this;
}


/**
 * Make a copy of it and return a reference
 *
 */
toTableViewIterator& toTableViewIterator::operator=(const toTableViewIterator & it)
{
    _row  = it._row;
    _view = it._view;
    updateIndex();
    return *this;
}
#endif
