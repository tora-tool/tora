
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

#include "tools/toprofiler.h"
#include "core/toicons.h"
#include "core/utils.h"
#include "core/totool.h"
#include "core/tochangeconnection.h"
#include "core/toconnection.h"
#include "widgets/toresultitem.h"
#include "core/tosql.h"
#include "editor/tosqltext.h"

#include <QComboBox>
#include <QLabel>
#include <QtGui/QPixmap>
#include <QVBoxLayout>
#include <QSpinBox>
#include <QSplitter>
#include <QTabWidget>
#include <QStyledItemDelegate>
#include <QToolBar>
#include <QLineEdit>

#include "toresultlong.h"

static toSQL SQLProfilerRuns("toProfiler:ProfilerRuns",
                             "create table plsql_profiler_runs\n"
                             "(\n"
                             "  runid           number primary key,\n"
                             "  related_run     number,\n"
                             "  run_owner       varchar2(32),\n"
                             "  run_date        date,\n"
                             "  run_comment     varchar2(2047),\n"
                             "  run_total_time  number,\n"
                             "  run_system_info varchar2(2047),\n"
                             "  run_comment1    varchar2(2047),\n"
                             "  spare1          varchar2(256)\n"
                             ")",
                             "Create table plsql_profiler_runs");

static toSQL SQLProfilerUnits("toProfiler:ProfilerUnits",
                              "create table plsql_profiler_units\n"
                              "(\n"
                              "  runid              number references plsql_profiler_runs,\n"
                              "  unit_number        number,\n"
                              "  unit_type          varchar2(32),\n"
                              "  unit_owner         varchar2(32),\n"
                              "  unit_name          varchar2(32),\n"
                              "  unit_timestamp     date,\n"
                              "  total_time         number DEFAULT 0 NOT NULL,\n"
                              "  spare1             number,\n"
                              "  spare2             number,\n"
                              "  primary key (runid, unit_number)\n"
                              ")",
                              "Create table plsql_profiler_unites");

static toSQL SQLProfilerData("toProfiler:ProfilerData",
                             "create table plsql_profiler_data\n"
                             "(\n"
                             "  runid           number,\n"
                             "  unit_number     number,\n"
                             "  line#           number not null,\n"
                             "  total_occur     number,\n"
                             "  total_time      number,\n"
                             "  min_time        number,\n"
                             "  max_time        number,\n"
                             "  spare1          number,\n"
                             "  spare2          number,\n"
                             "  spare3          number,\n"
                             "  spare4          number,\n"
                             "  primary key (runid, unit_number, line#),\n"
                             "  foreign key (runid, unit_number) references plsql_profiler_units\n"
                             ")",
                             "Create table plsql_profiler_data");

static toSQL SQLProfilerNumber("toProfiler:ProfilerNumber",
                               "create sequence plsql_profiler_runnumber start with 1 nocache",
                               "Create sequence plsql_profiler_runnumber");

static toSQL SQLProfilerDetect("toProfiler:ProfilerDetect",
                               "select count(1)\n"
                               "  from plsql_profiler_data a,\n"
                               "       plsql_profiler_units b,\n"
                               "       plsql_profiler_runs c\n"
                               " where a.runid = null and b.runid = null and c.runid = null",
                               "Detect if profiler tables seems to exist");

static toSQL SQLListUnits("toProfiler:ListUnits",
                          "SELECT unit_owner \"Owner\",\n"
                          "       unit_name \"Name\",\n"
                          "       total_time \"Total time\",\n"
                          "       unit_timestamp \"Changed\",\n"
                          "       unit_type \" \",\n"
                          "       runid \" \",\n"
                          "       unit_number \" \"\n"
                          "  FROM plsql_profiler_units\n"
                          " WHERE runid = :run<char[101]>\n"
                          "   AND unit_owner != '<anonymous>'\n"
                          " ORDER BY total_time DESC",
                          "Get information of available units for a run, same columns and binds");

static toSQL SQLListSource("toProfiler:ListSource",
                           "SELECT *\n"
                           "  FROM (SELECT a.line \"#\",\n"
                           "               NVL(b.total_occur,0) \"Count\",\n"
                           "               b.total_time \"Total\",\n"
                           "               b.max_time \"Max\",\n"
                           "               b.min_time \"Min\",\n"
                           "               TRANSLATE(a.text,'A'||CHR(10),'A') \"Source\"\n"
                           "          FROM all_source a,\n"
                           "               plsql_profiler_data b\n"
                           "         WHERE a.owner = :owner<char[101]>\n"
                           "           AND a.name = :name<char[101]>\n"
                           "           AND a.type = :typ<char[101]>\n"
                           "           AND b.runid = :run<char[101]>\n"
                           "           AND b.unit_number = :unit<char[101]>\n"
                           "           AND a.line = b.line#\n"
                           "        UNION\n"
                           "        SELECT a.line,\n"
                           "               0,\n"
                           "               0,\n"
                           "               0,\n"
                           "               0,\n"
                           "               TRANSLATE(a.text,'A'||CHR(10),'A')\n"
                           "          FROM all_source a\n"
                           "         WHERE a.owner = :owner<char[101]>\n"
                           "           AND a.name = :name<char[101]>\n"
                           "           AND a.type = :typ<char[101]>\n"
                           "           AND not exists (select 'X'\n"
                           "                             from plsql_profiler_data b\n"
                           "                            where b.runid = :run<char[101]>\n"
                           "                              and b.unit_number = :unit<char[101]>\n"
                           "                              and a.line = b.line#)\n"
                           "       )\n"
                           " ORDER BY 1",
                           "Get information about an object with it's statistics data. This one is tricky, must have same binds and columns");

static toSQL SQLRunInfo("toProfiler:RunInfo",
                        "SELECT Related_Run \"Related run\",\n"
                        "       Run_Owner \"Owner\",\n"
                        "       Run_Comment \"Comment\",\n"
                        "       to_char(to_date(trunc(run_total_time/1E9),'SSSSS'),'HH24:MI:SS')||'.'||\n"
                        "       SUBSTR(TO_CHAR(TRUNC(run_total_time/1E7)-TRUNC(run_total_time/1E7,-2),'00'),2) \"Total time\",\n"
                        "       Run_System_Info \"System info\",\n"
                        "       Run_Comment1 \"Extra comment\"\n"
                        "  FROM plsql_profiler_runs\n"
                        " WHERE runid = :run<char[101]>",
                        "Get information about a run, same binds");

static toSQL SQLTotalTime("toProfiler:TotalTime",
                          "SELECT run_total_time\n"
                          "  FROM plsql_profiler_runs\n"
                          " WHERE runid = :run<char[101]>",
                          "Get total time of a run, same binds");

static toSQL SQLListRuns("toProfiler:ListRuns",
                         "SELECT runid,run_owner,run_comment,run_total_time\n"
                         "  FROM plsql_profiler_runs\n"
                         " ORDER BY runid DESC",
                         "Get list of available runs, same columns");

static toSQL SQLStartProfiler("toProfiler:StartProfiler",
                              "DECLARE\n"
                              "  PRAGMA AUTONOMOUS_TRANSACTION;\n"
                              "BEGIN\n"
                              "  DBMS_PROFILER.START_PROFILER(:comment<char[4000],in>,\n"
                              "                               :com2<char[100],in>,\n"
                              "                               :runid<char[4000],out>);\n",
                              "Start profiler run, must have same binds");

static toSQL SQLStopProfiler("toProfiler:StopProfiler",
                             "  DBMS_PROFILER.STOP_PROFILER;\n"
                             "  UPDATE plsql_profiler_units a\n"
                             "     SET total_time = (SELECT SUM(total_time)\n"
                             "                         FROM plsql_profiler_data b\n"
                             "                        WHERE a.runid = b.runid\n"
                             "                          AND a.unit_number = b.unit_number);\n"
                             "  COMMIT;\n"
                             "END;",
                             "Stop profiler run");

class toProfilerTool : public toTool
{
        const char *iconName(void) override
        {
            return "clock";
        }
    public:
        toProfilerTool()
            : toTool(120, "PL/SQL Profiler")
        { }
        const char *menuItem() override
        {
            return "PL/SQL Profiler";
        }
        bool canHandle(const toConnection &conn) override
        {
            return conn.providerIs("Oracle");
        }
        toToolWidget* toolWindow(QWidget *parent, toConnection &connection) override
        {
            return new toProfiler(parent, connection);
        }
        void closeWindow(toConnection &connection) override {};
};

static toProfilerTool ProfilerTool;

static QString FormatTime(double tim)
{
    QString timstr;
    if (tim >= 3600)
        timstr = QString::asprintf("%d:%02d:%02d.%02d",
                       int(tim) / 3600,
                       (int(tim) / 60) % 60,
                       int(tim) % 60,
                       int(tim * 100) % 100);
    else if (tim > 1)
        timstr = QString::asprintf("%d:%02d.%02d",
                       (int(tim) / 60) % 60,
                       int(tim) % 60,
                       int(tim * 100) % 100);
    else if (tim > 0.001)
        timstr = QString::asprintf("%d ms", (int)(tim * 1000));
    else if (tim > 0)
        timstr = QString::asprintf("%d ns", (int)(tim * 1E9));
    else
        timstr = "0";
    return timstr;
}

QString toProfiler::timeText(const QString &nanoseconds)
{
    return FormatTime(nanoseconds.toDouble() / 1E9);
}

// The times of the profiler's tables are nanoseconds: shown as times. (The
// items once drew them so themselves, by methods the lists no longer call.)
class toProfilerTime : public QStyledItemDelegate
{
    public:
        using QStyledItemDelegate::QStyledItemDelegate;
        QString displayText(const QVariant &value, const QLocale &) const override
        {
            return toProfiler::timeText(value.toString());
        }
};

class toProfilerUnits : public toResultLong
{
        double Total;
    public:
        class unitsItem : public toResultViewItem
        {
            public:
                unitsItem(toTreeWidget *parent, toTreeWidgetItem *after, const QString &buf = QString())
                    : toResultViewItem(parent, after, buf)
                { }
                virtual void paintCell(QPainter *p, const QColorGroup &cg,
                                       int column, int width, int alignment)
                {
#if 0                           // disabled - not overriding correct method
                    if (column == 2)
                    {
                        toProfilerUnits *units = dynamic_cast<toProfilerUnits *>(listView());
                        if (!units)
                        {
                            toTreeWidgetItem::paintCell(p, cg, column, width, alignment);
                            return ;
                        }
                        double total = allText(column).toDouble();
                        QString timstr = FormatTime(total / 1E9);
                        double val = total / units->total();

                        p->fillRect(0, 0, int(val * width), height(), QBrush(Qt::blue));
                        p->fillRect(int(val * width), 0, width, height(),
                                    QBrush(isSelected() ? cg.highlight() : cg.base()));

                        QPen pen(isSelected() ? cg.highlightedText() : cg.foreground());
                        p->setPen(pen);
                        p->drawText(0, 0, width, height(), Qt::AlignRight, timstr);
                    }
                    else
                    {
                        toTreeWidgetItem::paintCell(p, cg, column, width, alignment);
                    }
#endif
                }
        };

        virtual toTreeWidgetItem *createItem(toTreeWidgetItem *last, const QString &str)
        {
            return new unitsItem(this, last, str);
        }
        toProfilerUnits(QWidget *parent)
            : toResultLong(true, false, parent)
        {
            setColumnAlignment(3, Qt::AlignRight);
            setItemDelegateForColumn(2, new toProfilerTime(this));   // "Total time"
            setSQL(SQLListUnits);
        }
        double total(void) const
        {
            return Total;
        }
        void setTotal(double total)
        {
            Total = total;
            update();
        }
};

class toProfilerSource : public toResultLong
{
        double TotalOccur;
        double TotalTime;
        double MaxTime;
        double MinTime;
    public:
        class listItem : public toResultViewItem
        {
            public:
                listItem(toTreeWidget *parent, toTreeWidgetItem *after, const QString &buf = QString())
                    : toResultViewItem(parent, after, buf)
                { }
                virtual QString text(int col) const
                {
                    if (col == 2 || col == 3 || col == 4)
                        return FormatTime(allText(col).toDouble() / 1E9);
                    else
                        return toResultViewItem::text(col);
                }

                bool operator<(const toTreeWidgetItem &other)
                {
#if 0                           // todo tree
                    int col = treeWidget()->sortColumn();
                    if (col == 2 || col == 3 || col == 4)
                    {
                        toProfilerSource::listItem *item =
                            dynamic_cast<toProfilerSource::listItem>(&other);
                        if (!i)
                            return toTreeWidgetItem::operator<(other);
                        else
                        {
                            double val_in = allText(col).toDouble();
                            double val_out = item->allText(col).toDouble();
                            return val_in < val_out;
                        }
                    }
                    else
#endif
                        return toTreeWidgetItem::operator<(other);
                }

                virtual void paintCell(QPainter *p, const QColorGroup &cg,
                                       int column, int width, int alignment)
                {
#if 0                           // disabled - not overriding correct class
                    if (column == 1 || column == 2 || column == 3 || column == 4)
                    {
                        toProfilerSource *source = dynamic_cast<toProfilerSource *>(listView());
                        if (!source)
                        {
                            toTreeWidgetItem::paintCell(p, cg, column, width, alignment);
                            return ;
                        }
                        double total = allText(column).toDouble();
                        double val;
                        switch (column)
                        {
                            case 1:
                                val = total / source->TotalOccur;
                                break;
                            case 2:
                                val = total / source->TotalTime;
                                break;
                            case 3:
                                val = total / source->MaxTime;
                                break;
                            case 4:
                                val = total / source->MinTime;
                                break;
                            default:
                                val = 0;
                        }

                        p->fillRect(0, 0, int(val * width), height(), QBrush(Qt::blue));
                        p->fillRect(int(val * width), 0, width, height(),
                                    QBrush(isSelected() ? cg.highlight() : cg.base()));

                        QPen pen(isSelected() ? cg.highlightedText() : cg.foreground());
                        p->setPen(pen);
                        p->drawText(0, 0, width, height(), Qt::AlignRight, text(column));
                    }
                    else
                    {
                        toTreeWidgetItem::paintCell(p, cg, column, width, alignment);
                    }
#endif
                }
        };

        virtual toTreeWidgetItem *createItem(toTreeWidgetItem *last, const QString &str)
        {
            return new listItem(this, last, str);
        }
        void clearTotals(void)
        {
            TotalOccur = TotalTime = MaxTime = MinTime = 0;
        }
        toProfilerSource(QWidget *parent)
            : toResultLong(true, false, parent)
        {
            setColumnAlignment(1, Qt::AlignRight);
            setColumnAlignment(2, Qt::AlignRight);
            setColumnAlignment(3, Qt::AlignRight);
            setColumnAlignment(4, Qt::AlignRight);
            // "Total", "Max", "Min"
            for (int column = 2; column <= 4; ++column)
                setItemDelegateForColumn(column, new toProfilerTime(this));
            clearTotals();
        }
        void calcTotals(void)
        {
            clearTotals();
            for (toTreeWidgetItem *qi = firstChild(); qi; qi = qi->nextSibling())
            {
                toResultViewItem * item = dynamic_cast<toResultViewItem *>(qi);
                if (item)
                {
                    TotalOccur += item->allText(1).toDouble();
                    TotalTime += item->allText(2).toDouble();
                    double t;
                    t = item->allText(3).toDouble();
                    if (t > MaxTime)
                        MaxTime = t;
                    t = item->allText(4).toDouble();
                    if (t > MinTime)
                        MinTime = t;
                }
            }
            update();
        }
        friend class toProfilerSource::listItem;
};

toProfiler::toProfiler(QWidget *parent, toConnection &connection)
    : toToolWidget(ProfilerTool, "toprofiler.html", parent, connection, "toProfiler")
{
    QToolBar *toolbar = Utils::toAllocBar(this, tr("PL/SQL Profiler"));
    layout()->addWidget(toolbar);

    toolbar->addAction(toIcons::icon("refresh"),
                       tr("Refresh list"),
                       this,
                       &toProfiler::refresh);

    toolbar->addSeparator();

    toolbar->addWidget(new QLabel(tr("Repeat run") + " ", toolbar));

    Repeat = new QSpinBox(toolbar);
    Repeat->setValue(5);
    Repeat->setMaximum(1000);
    Repeat->setToolTip(tr("Number of times to run the statement"));
    toolbar->addWidget(Repeat);

    toolbar->addSeparator();

    toolbar->addWidget(new QLabel(tr("Comment") + " ", toolbar));

    Comment = new QLineEdit(toolbar);
    Comment->setText(tr("Unknown"));
    Comment->setToolTip(tr("Comment stored with the profiler run"));
    toolbar->addWidget(Comment);

    toolbar->addSeparator();

#if 0
    Background = new QToolButton(toolbar);
    Background->setToggleButton(true);
    Background->setIconSet(toIcons::icon("background"));
    QToolTip::add
    (Background, tr("Run profiling in background"));

    toolbar->addSeparator();
#endif

    toolbar->addAction(toIcons::icon("execute"),
                       tr("Execute current profiling"),
                       this,
                       &toProfiler::execute);

    toolbar->addWidget(new Utils::toSpacer());

    new toChangeConnection(toolbar);

    Tabs = new QTabWidget(this);
    layout()->addWidget(Tabs);

    Script = new toSqlText(Tabs);
    Tabs->addTab(Script, tr("Script"));

    Result = new QSplitter(Tabs);
    Tabs->addTab(Result, tr("Result"));

    QWidget *box = new QWidget(Result);
    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);
    box->setLayout(vbox);
    Run = new QComboBox(box);
    vbox->addWidget(Run);
    QSplitter *vsplit = new QSplitter(Qt::Vertical, box);
    vbox->addWidget(vsplit);
    Info = new toResultItem(2, vsplit);
    Info->setSQL(SQLRunInfo);
    connect(Run, &QComboBox::activated, this, &toProfiler::changeRun);
    Units = new toProfilerUnits(vsplit);
    Units->setReadAll(true);
    Units->setSelectionMode(toTreeWidget::Single);
    connect(Units, qOverload<>(&toProfilerUnits::selectionChanged), this, &toProfiler::changeObject);
    Lines = new toProfilerSource(Result);
    Lines->setReadAll(true);
    connect(Lines, &toResultLong::done, this, &toProfiler::calcTotals);

    LastUnit = CurrentRun = 0;
//     show();

    try
    {
        toConnectionSubLoan con(connection);
        toQuery query(con, SQLProfilerDetect, toQueryParams());
    }
    catch (const QString &)
    {
        // it names where the objects would go, and Enter does not make them
        int ret = Utils::toAskUser(this, QMessageBox::Warning, tr("Profiler tables do not exist"),
                                   tr("The profiler's tables do not exist for this login.\n\n"
                                      "Create PLSQL_PROFILER_RUNS, PLSQL_PROFILER_UNITS, PLSQL_PROFILER_DATA and the sequence "
                                      "PLSQL_PROFILER_RUNNUMBER in the schema %1?").arg(connection.user().toUpper()),
                                   QStringList() << tr("&Create") << tr("&Don't Create"), 1, 1);
        if (ret == 0)
        {
            Utils::toBusy busy;
            try
            {
                toConnectionSubLoan con(connection);
                toQuery runs(con, SQLProfilerRuns, toQueryParams());     runs.eof();
                toQuery units(con, SQLProfilerUnits, toQueryParams());   units.eof();
                toQuery data(con, SQLProfilerData, toQueryParams());     data.eof();
                toQuery number(con, SQLProfilerNumber, toQueryParams()); number.eof();
            }
            catch (const QString &str)
            {
                Utils::toStatusMessage(str);
                QTimer::singleShot(0, this, &toProfiler::noTables);
                return ;
            }
        }
        else
        {
            QTimer::singleShot(0, this, &toProfiler::noTables);
            return ;
        }
    }

    refresh();
}

void toProfiler::refresh(void)
{
    Run->clear();
    Run->addItem(tr("Select run"));
    try
    {
        toConnectionSubLoan con(connection());
        toQuery query(con, SQLListRuns, toQueryParams());
        int id = 1;
        while (!query.eof())
        {
            QString runid = (QString)query.readValue();
            QString owner = (QString)query.readValue();
            QString comment = (QString)query.readValue();
            double total = query.readValue().toDouble() / 1E9;
            if (!owner.isEmpty())
                owner = QString::fromLatin1("(") + owner + QString::fromLatin1(")");
            QString timstr = QString::fromLatin1(" [") + FormatTime(total) + QString::fromLatin1("]");
            Run->addItem(runid + owner + QString::fromLatin1(": ") + comment + timstr);
            if (runid.toInt() == CurrentRun)
            {
                Run->setCurrentIndex(id);
                changeRun();
            }
            id++;
        }
    }
    TOCATCH
}

void toProfiler::execute(void)
{
    try
    {
        QString exc;
        toConnectionSubLoan con(connection());
        exc = toSQL::string(SQLStartProfiler, connection());
        for (int i = 0; i < Repeat->value(); i++)
        {
            exc += Script->text();
            exc += QString::fromLatin1("\n");
        }
        exc += toSQL::string(SQLStopProfiler, connection());

        toQuery query(con,
                      exc,
                      toQueryParams() << Comment->text() << tr("%1 runs").arg(Repeat->value()));
        CurrentRun = query.readValue().toInt();
        if (CurrentRun > 0)
        {
            Tabs->setCurrentIndex(Tabs->indexOf(Result));
            refresh();
        }
        else
            Utils::toStatusMessage(tr("Something went wrong collecting statistics"));
    }
    TOCATCH
}

void toProfiler::changeRun(void)
{
    QString t = Run->currentText();
    int pos = t.indexOf(QString::fromLatin1("("));
    if (pos < 0)
        pos = t.indexOf(QString::fromLatin1(":"));
    if (pos >= 0)
        CurrentRun = t.mid(0, pos).toInt();
    QString run = QString::number(CurrentRun);
    try
    {
        toQList vals = toQuery::readQuery(connection(), SQLTotalTime, toQueryParams() << run);
        Units->setTotal(Utils::toShift(vals).toDouble());
        Units->refreshWithParams(toQueryParams() << run);
        Info->refreshWithParams(toQueryParams() << run);
    }
    TOCATCH
}

void toProfiler::calcTotals(void)
{
    Lines->calcTotals();
}

void toProfiler::changeObject(void)
{
    toTreeWidgetItem *qi = Units->selectedItem();
    toResultViewItem *item = qi ? dynamic_cast<toResultViewItem *>(qi) : NULL;
    if (item)
    {
        toQueryParams par = toQueryParams()
                            << toQValue(item->allText(0))
                            << toQValue(item->allText(1))
                            << toQValue(item->allText(4))
                            << toQValue(item->allText(5))
                            << toQValue(item->allText(6));
        Lines->clearTotals();
        try
        {
            Lines->query(toSQL::string(SQLListSource, connection()), par);
        }
        TOCATCH
    }
}
