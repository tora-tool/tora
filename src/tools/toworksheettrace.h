// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "core/tosqltrace.h"
#include <QElapsedTimer>
#include <QWidget>
#include <memory>
#include <functional>

class toWorksheet;
class toConnectionSubLoan;
class QComboBox;
class QCheckBox;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QToolButton;
class QTreeView;
class QTreeWidget;
class QTimer;
struct TraceRun;

class toWorksheetTrace final : public QWidget
{
    Q_OBJECT
public:
    explicit toWorksheetTrace(toWorksheet &sheet);
    ~toWorksheetTrace() override;
    QAction *pageAction;
    void connectionChanged();
    bool holds() const;
    bool busy() const;
    bool blocksCommand() const;
    bool recording() const;
    bool closeAfterStop();
    void retireKeptSession();
    bool closingTab() const { return closing; }
    void updateStop();
    QToolButton *createToolbarStop(QWidget *parent);

signals:
    void stopOnToolbar(bool visible);

private:
    enum class State { Ready, Starting, Recording, Pending, Stopping, Reading, Unconfirmed, Local, Checking, Committing, RollingBack };
    State state = State::Ready;
    toWorksheet &sheet;
    std::shared_ptr<TraceRun> run;
    QWeakPointer<toConnectionSubLoan> kept;
    quint64 generation = 0;
    bool closing = false;
    State closeFrom = State::Recording;
    void finishClose();
    void closeWhenFree();
    void deliver(quint64 serial);
    QElapsedTimer elapsed;
    QTimer *timer;
    QAction *stop;
    QFrame *statusStrip;
    QToolButton *bannerStop;
    QLabel *identity, *status, *summary, *recordingHint;
    QWidget *options, *reportPane;
    QCheckBox *waits, *binds;
    QComboBox *plans;
    QPushButton *start, *open, *copy, *newTab;
    QTreeView *statements, *operations;
    QTreeWidget *calls, *events, *other;
    QPlainTextEdit *sql;
    toSqlTrace::Report report;
    toSqlTrace::StopSource cancel;

    void showEvent(QShowEvent *) override;
    void hideEvent(QHideEvent *) override;
    void showPage();
    void transition(State next, const QString &message);
    void begin();
    bool occupied() const;
    void requestStop();
    void tick();
    void dispatch();
    void complete();
    void release();
    friend class toSmokeTest;
    // One-shot database call injected by the close test on this worker.
    std::function<void()> beforeTraceCall;
    void loadFile();
    void readLocalFile(const QString &file);
    void showReport(toSqlTrace::Report result);
    void selectStatement();
};
