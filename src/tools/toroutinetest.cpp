// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/toquestion.h"
#include "core/toeditortheme.h"
#include "tools/toroutinetest.h"

#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/toconnectionsub.h"
#include "core/toconnectionsubloan.h"
#include "core/toeventquery.h"
#include "core/toicons.h"
#include "core/toquery.h"
#include "core/tosql.h"
#include "core/utils.h"
#include "debugger/todebugcalldialog.h"
#include "debugger/todebugroutines.h"
#include "debugger/todebugwindow.h"
#include "editor/tosqltext.h"
#include "widgets/toworkspace.h"

#include <QtCore/QSettings>
#include <QtCore/QThread>
#include <QtWidgets/QApplication>
#include <QtWidgets/QLineEdit>
#include <QtGui/QAction>
#include <QtGui/QCloseEvent>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QBoxLayout>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QInputDialog>
#include <QtWidgets/QLabel>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QTableWidget>
#include <QtWidgets/QToolBar>

namespace
{
    enum { ColumnName, ColumnType, ColumnMode, ColumnPass, ColumnValue, ColumnCount };
    enum Pass { PassValue, PassNull, PassDefault };

    class toRoutineTestTool : public toTool
    {
        // no picture: a tool with one gets a button among the tools, and this
        // one is opened for a routine, never by itself
        public:
            toRoutineTestTool()
                : toTool(112, "Routine Test")
            {
            }
            toToolWidget *toolWindow(QWidget *parent, toConnection &connection) override
            {
                return new toRoutineTest(parent, connection);
            }
            void closeWindow(toConnection &) override
            {
            }
            bool canHandle(const toConnection &connection) override
            {
                return connection.providerIs("Oracle");
            }
    };

    toRoutineTestTool RoutineTestTool;

    QString typeOf(const toDebugArgument &argument)
    {
        if (!argument.typeName.isEmpty())
        {
            QStringList parts;
            for (const QString &part : { argument.typeOwner, argument.typeName, argument.typeSubname })
                if (!part.isEmpty())
                    parts << part;
            return parts.join(QLatin1Char('.'));
        }
        return argument.plsType.isEmpty() ? argument.dataType : argument.plsType;
    }

    // a heading over a part of the tab, with what belongs at its right
    QWidget *headed(const QString &title, QWidget *body, const QList<QWidget*> &right, QWidget *parent)
    {
        QWidget *part = new QWidget(parent);
        QVBoxLayout *down = new QVBoxLayout(part);
        down->setContentsMargins(0, 0, 0, 0);
        down->setSpacing(0);
        QWidget *head = new QWidget(part);
        head->setObjectName("routineTestHead");
        QHBoxLayout *across = new QHBoxLayout(head);
        across->setContentsMargins(12, 7, 10, 7);
        QLabel *name = new QLabel(QStringLiteral("<b>%1</b>").arg(title.toHtmlEscaped()), head);
        across->addWidget(name);
        across->addStretch(1);
        for (QWidget *one : right)
        {
            one->setParent(head);
            across->addWidget(one);
        }
        down->addWidget(head);
        down->addWidget(body, 1);
        return part;
    }
}

toRoutineTest::toRoutineTest(QWidget *parent, toConnection &connection)
    : toToolWidget(RoutineTestTool, "debugger.html", parent, connection, "toRoutineTest")
{
    RunAct = new QAction(toIcons::icon("execute"), tr("&Run"), this);
    RunAct->setObjectName("routineTestRun");
    RunAct->setShortcut(Qt::Key_F9);
    RunAct->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    RunAct->setToolTip(tr("Call the routine with the values of the grid, in this tab's own session"));
    connect(RunAct, &QAction::triggered, this, &toRoutineTest::run);
    DebugAct = new QAction(toIcons::icon("todebug"), tr("&Debug"), this);
    DebugAct->setObjectName("routineTestDebug");
    DebugAct->setToolTip(tr("Open the routine in the PL/SQL Debugger, with the values typed here"));
    DebugAct->setVisible(toDebugger::enabled());
    connect(DebugAct, &QAction::triggered, this, &toRoutineTest::debug);
    StopAct = new QAction(toIcons::icon("stop"), tr("&Stop"), this);
    StopAct->setObjectName("routineTestStop");
    StopAct->setToolTip(tr("Stop the run under way"));
    StopAct->setEnabled(false);
    connect(StopAct, &QAction::triggered, this, &toRoutineTest::stop);
    CommitAct = new QAction(toIcons::icon("commit"), tr("Commit"), this);
    CommitAct->setObjectName("routineTestCommit");
    CommitAct->setToolTip(tr("Commit what the runs of this tab changed"));
    connect(CommitAct, &QAction::triggered, this, [this]() { endTransaction(true); });
    RollbackAct = new QAction(toIcons::icon("rollback"), tr("Rollback"), this);
    RollbackAct->setObjectName("routineTestRollback");
    RollbackAct->setToolTip(tr("Undo what the runs of this tab changed"));
    connect(RollbackAct, &QAction::triggered, this, [this]() { endTransaction(false); });
    addActions({ RunAct, DebugAct, StopAct });

    QToolBar *toolbar = Utils::toAllocBar(this, tr("Routine Test"));
    toolbar->setObjectName("routineTestToolbar");
    layout()->addWidget(toolbar);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toolbar->addAction(RunAct);
    toolbar->addAction(DebugAct);
    toolbar->addAction(StopAct);
    toolbar->addWidget(new Utils::toSpacer());
    toolbar->addAction(CommitAct);
    toolbar->addAction(RollbackAct);
    // for a look that draws its own row for a tool
    toolbar->setProperty("barPlan", QStringList { "run", "debug", "stop" });
    const auto part = [](QAction *action, const char *role, const char *icon, const QString &name, const char *kind)
    {
        action->setProperty("barRole", role);
        action->setProperty("barIcon", icon);
        action->setProperty("barName", name);
        action->setProperty("barKind", kind);
    };
    part(RunAct, "run", "run", tr("Run"), "primary");
    part(DebugAct, "debug", "bug", tr("Debug"), "outlined");
    part(StopAct, "stop", "stop", QString(), "plain");
    CommitAct->setProperty("barRole", "commit");
    RollbackAct->setProperty("barRole", "rollback");

    // which routine, and which of its overloads
    QWidget *named = new QWidget(this);
    named->setObjectName("routineTestNamed");
    QHBoxLayout *across = new QHBoxLayout(named);
    across->setContentsMargins(14, 8, 12, 8);
    Name = new QLabel(named);
    Name->setObjectName("routineTestName");
    Name->setTextFormat(Qt::RichText);
    Name->setTextInteractionFlags(Qt::TextSelectableByMouse);
    across->addWidget(Name);
    across->addStretch(1);
    OverloadLabel = new QLabel(tr("Overload"), named);
    across->addWidget(OverloadLabel);
    Overloads = new QComboBox(named);
    Overloads->setObjectName("routineTestOverload");
    Overloads->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    connect(Overloads, &QComboBox::activated, this, [this](int index)
    {
        if (index == Overload)
            return;
        const int chosen = index;
        remember();     // this overload's values and script, for when it is chosen again
        showOverload(chosen);
        // remember() noted the overload left as the one to open with
        if (const toDebugRoutine *called = routine())
            QSettings().setValue(QStringLiteral("Debugger/Calls/%1/overload").arg(toDebugCallDialog::routineText(*called)), Overload);
    });
    across->addWidget(Overloads);
    layout()->addWidget(named);

    QSplitter *rows = new QSplitter(Qt::Vertical, this);
    rows->setObjectName("routineTestRows");
    layout()->addWidget(rows);
    QSplitter *upper = new QSplitter(Qt::Horizontal, rows), *lower = new QSplitter(Qt::Horizontal, rows);

    // the values to call it with
    QWidget *given = new QWidget;
    QVBoxLayout *givenDown = new QVBoxLayout(given);
    givenDown->setContentsMargins(0, 0, 0, 0);
    givenDown->setSpacing(0);
    Grid = new QTableWidget(0, ColumnCount, given);
    Grid->setObjectName("routineTestParameters");
    Grid->setHorizontalHeaderLabels({ tr("Parameter"), tr("Type"), tr("Mode"), tr("Pass"), tr("Value") });
    Grid->horizontalHeader()->setSectionResizeMode(ColumnValue, QHeaderView::Stretch);
    Grid->verticalHeader()->hide();
    Grid->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(Grid, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *) { if (!Remaking) remake(); });
    givenDown->addWidget(Grid, 1);
    Hint = new QLabel(tr("Default leaves the parameter out of the call. NULL passes a null."), given);
    Hint->setObjectName("routineTestHint");
    Hint->setWordWrap(true);
    Hint->setContentsMargins(12, 6, 12, 6);
    Hint->setEnabled(false);
    givenDown->addWidget(Hint);
    Reset = new QPushButton(tr("Reset values"));
    Reset->setObjectName("routineTestReset");
    Reset->setFlat(true);
    Reset->setToolTip(tr("Empty every value and leave the parameters that have a default to it. A script edited by hand stays."));
    connect(Reset, &QPushButton::clicked, this, [this]()
    {
        // the values go; a script written by hand is not a value
        const QString written = Edited ? Script->text() : QString();
        QSettings settings;
        settings.beginGroup(settingsGroup());
        settings.remove(QString());
        if (Edited)
            settings.setValue(QStringLiteral("block"), written);
        settings.endGroup();
        showOverload(Overload);
    });
    upper->addWidget(headed(tr("Parameters"), given, { Reset }, upper));

    // the block that calls it
    Script = new toSqlText(nullptr);
    Script->setObjectName("routineTestScript");
    Script->setReadOnly(true);
    connect(Script, &QsciScintilla::textChanged, this, [this]()
    {
        if (Remaking || Script->isReadOnly())
            return;
        Edited = true;
        ScriptState->setText(tr("Edited: run as you wrote it"));
    });
    ScriptState = new QLabel;
    ScriptState->setObjectName("routineTestScriptState");
    ScriptState->setEnabled(false);
    EditScript = new QPushButton(tr("Edit script"));
    EditScript->setObjectName("routineTestEditScript");
    EditScript->setFlat(true);
    connect(EditScript, &QPushButton::clicked, this, [this]()
    {
        if (Script->isReadOnly())
        {
            // theirs from here on: the grid's values still go to its bind variables
            Script->setReadOnly(false);
            Script->setFocus();
            EditScript->setText(tr("Restore generated"));
            EditScript->setToolTip(tr("Replace the script with the one made from the routine's parameters"));
            ScriptState->setText(tr("Editable"));
            return;
        }
        if (Edited && toQuestion::ask(this, QMessageBox::Question, tr("Restore generated"),
                                      tr("Replace the script as you changed it with the one made from the parameters?"),
                                      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel, toQuestion::Destroys) != QMessageBox::Yes)
            return;
        Edited = false;
        Script->setReadOnly(true);
        EditScript->setText(tr("Edit script"));
        EditScript->setToolTip(QString());
        remake();
    });
    upper->addWidget(headed(tr("Test script"), Script, { ScriptState, EditScript }, upper));

    // what it gave back
    Results = new QTableWidget(0, 3);
    Results->setObjectName("routineTestResults");
    Results->setHorizontalHeaderLabels({ tr("Result"), tr("Type"), tr("Value") });
    Results->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    Results->verticalHeader()->hide();
    Results->setEditTriggers(QAbstractItemView::NoEditTriggers);
    RunCount = new QLabel;
    RunCount->setObjectName("routineTestRunCount");
    RunCount->setEnabled(false);
    lower->addWidget(headed(tr("Return and OUT values"), Results, { RunCount }, lower));

    // what it wrote
    QWidget *wrote = new QWidget;
    QVBoxLayout *wroteDown = new QVBoxLayout(wrote);
    wroteDown->setContentsMargins(0, 0, 0, 0);
    wroteDown->setSpacing(0);
    Said = new QLabel(wrote);
    Said->setObjectName("routineTestSaid");
    Said->setWordWrap(true);
    Said->setTextInteractionFlags(Qt::TextSelectableByMouse);
    Said->setContentsMargins(12, 8, 12, 4);
    wroteDown->addWidget(Said);
    Out = new QPlainTextEdit(wrote);
    Out->setObjectName("routineTestOutput");
    Out->setReadOnly(true);
    Out->setFont(toEditorTheme::fixedFont());
    Out->setLineWrapMode(QPlainTextEdit::NoWrap);
    Out->setFrameShape(QFrame::NoFrame);
    wroteDown->addWidget(Out, 1);
    QPushButton *clear = new QPushButton(tr("Clear"));
    clear->setObjectName("routineTestClear");
    clear->setFlat(true);
    connect(clear, &QPushButton::clicked, Out, &QPlainTextEdit::clear);
    lower->addWidget(headed(tr("DBMS Output"), wrote, { clear }, lower));

    rows->setStretchFactor(0, 59);
    rows->setStretchFactor(1, 41);
    upper->setStretchFactor(0, 46);
    upper->setStretchFactor(1, 54);
    lower->setStretchFactor(0, 46);
    lower->setStretchFactor(1, 54);

    Foot = new QLabel(this);
    Foot->setObjectName("routineTestFoot");
    Foot->setContentsMargins(14, 5, 14, 5);
    layout()->addWidget(Foot);

    setRoutine(QString(), QString(), QString());
    busy(false);
}

toRoutineTest::~toRoutineTest()
{
    delete Query;
}

toRoutineTest *toRoutineTest::open(toConnection &connection, const QString &owner, const QString &package, const QString &name)
{
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        if (toRoutineTest *test = qobject_cast<toRoutineTest*>(tool))
            if (&test->connection() == &connection && test->Owner == owner && test->Package == package && test->Routine == name)
            {
                toWorkSpaceSingle::Instance().setCurrentTool(test);
                return test;
            }
    // a new tool is made for the connection current in the main window
    if (&toConnectionRegistrySing::Instance().currentConnection() != &connection)
    {
        Utils::toStatusMessage(tr("Make %1 the current connection first").arg(connection.description(false)));
        return nullptr;
    }
    toRoutineTest *test = qobject_cast<toRoutineTest*>(RoutineTestTool.createWindow());
    if (!test)
        return nullptr;
    test->setRoutine(owner, package, name);
    toWorkSpaceSingle::Instance().setCurrentTool(test);
    return test;
}

void toRoutineTest::choose(toConnection &connection, const QString &owner, const QString &package)
{
    QWidget *over = &toWorkSpaceSingle::Instance();
    toEventQuery *query = nullptr;
    try
    {
        query = new toEventQuery(over, connection,
                                 QStringLiteral("SELECT DISTINCT procedure_name FROM sys.all_procedures\n"
                                                " WHERE owner = :owner<char[200]> AND object_name = :name<char[200]>\n"
                                                "   AND procedure_name IS NOT NULL ORDER BY 1"),
                                 toQueryParams() << toQValue(owner) << toQValue(package), toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        Utils::toStatusMessage(why);
        return;
    }
    auto names = std::make_shared<QStringList>();
    connect(query, &toEventQuery::dataAvailable, over, [names](toEventQuery *from)
    {
        try
        {
            while (from->hasMore())
                names->append(from->readValue().displayData());
        }
        catch (...)
        {
        }
    });
    connect(query, &toEventQuery::error, over, [query](toEventQuery *, const toConnection::exception &why)
    {
        query->deleteLater();
        Utils::toStatusMessage(QString(why));
    });
    QPointer<toConnection> target(&connection);
    connect(query, &toEventQuery::done, over, [query, names, target, owner, package, over]()
    {
        query->deleteLater();
        if (!target)
            return;
        if (names->isEmpty())
        {
            Utils::toStatusMessage(tr("%1.%2 has no procedure or function to call").arg(owner, package), false, false);
            return;
        }
        bool chosen = false;
        const QString name = QInputDialog::getItem(over, tr("Test a Routine"), tr("Routine of %1.%2").arg(owner, package), *names, 0, false, &chosen);
        if (chosen && !name.isEmpty() && target)
            open(*target, owner, package, name);
    });
    query->start();
}

QString toRoutineTest::routineText() const
{
    return Package.isEmpty() ? Owner + QLatin1Char('.') + Routine : Owner + QLatin1Char('.') + Package + QLatin1Char('.') + Routine;
}

void toRoutineTest::setRoutine(const QString &owner, const QString &package, const QString &name)
{
    Owner = owner;
    Package = package;
    Routine = name;
    Routines.clear();
    Overloads->clear();
    OverloadLabel->hide();
    Overloads->hide();
    Grid->setRowCount(0);
    Results->setRowCount(0);
    if (name.isEmpty())
    {
        Name->setText(tr("No routine chosen"));
        say(tr("Choose Test on a procedure or function: in the connections at the left, or in the Schema Browser's list of code."));
        toToolWidget::setCaption(tr("Test"));
        busy(false);
        return;
    }
    const QString lead = Package.isEmpty() ? Owner + QLatin1Char('.') : Owner + QLatin1Char('.') + Package + QLatin1Char('.');
    Name->setText(QStringLiteral("<span style='font-size:15px'>%1<b>%2</b></span>").arg(lead.toHtmlEscaped(), Routine.toHtmlEscaped()));
    toToolWidget::setCaption(tr("Test - %1").arg(Routine));
    say(tr("Reading the parameters of %1...").arg(routineText()));

    // the parameters, read in the background
    At = Reading;
    busy(true);
    auto found = std::make_shared<QList<QStringList>>();
    try
    {
        Query = new toEventQuery(this, connection(), toDebugRoutinesSql(connection()),
                                 toQueryParams() << toQValue(Owner) << toQValue(Routine) << toQValue(Package), toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        At = Idle;
        busy(false);
        say(why, true);
        return;
    }
    toEventQuery *query = Query;
    connect(query, &toEventQuery::dataAvailable, this, [found](toEventQuery *from)
    {
        try
        {
            while (from->hasMore())
            {
                QStringList row;
                for (int i = 0; i < 10; ++i)
                {
                    const toQValue value = from->readValue();
                    row << (value.isNull() ? QString() : value.displayData());
                }
                found->append(row);
            }
        }
        catch (...)
        {
        }
    });
    connect(query, &toEventQuery::error, this, [this, query](toEventQuery *, const toConnection::exception &why)
    {
        if (query != Query)
            return;
        query->deleteLater();
        Query = nullptr;
        At = Idle;
        busy(false);
        say(tr("The parameters could not be read: %1").arg(QString(why)), true);
    });
    connect(query, &toEventQuery::done, this, [this, query, found]()
    {
        if (query != Query)
            return;
        query->deleteLater();
        Query = nullptr;
        At = Idle;
        Routines = toDebugRoutinesOf(*found, Owner, Package, Routine);
        for (int i = 0; i < Routines.size(); ++i)
        {
            QStringList parameters;
            for (const toDebugArgument &argument : std::as_const(Routines.at(i).arguments))
                if (argument.position > 0 && !argument.name.isEmpty())
                    parameters << argument.name.toLower();
            Overloads->addItem(QStringLiteral("%1 · %2").arg(i + 1).arg(parameters.isEmpty() ? tr("no parameters") : parameters.join(QStringLiteral(", "))));
        }
        // chosen only where there is a choice
        OverloadLabel->setVisible(Routines.size() > 1);
        Overloads->setVisible(Routines.size() > 1);
        const int last = QSettings().value(QStringLiteral("Debugger/Calls/%1/overload").arg(toDebugCallDialog::routineText(Routines.first()))).toInt();
        say(tr("Ready to run."));
        showOverload(last >= 0 && last < Routines.size() ? last : 0);
        Overloads->setCurrentIndex(Overload);
        busy(false);
    });
    query->start();
}

const toDebugRoutine *toRoutineTest::routine() const
{
    return Overload >= 0 && Overload < Routines.size() ? &Routines.at(Overload) : nullptr;
}

QString toRoutineTest::settingsGroup() const
{
    const toDebugRoutine *called = routine();
    return called ? QStringLiteral("Debugger/Calls/%1/%2").arg(toDebugCallDialog::routineText(*called)).arg(Overload) : QStringLiteral("Debugger/Calls/none");
}

void toRoutineTest::showOverload(int index)
{
    if (index < 0 || index >= Routines.size())
        return;
    Overload = index;
    const toDebugRoutine &called = Routines.at(index);
    QSettings settings;
    settings.beginGroup(settingsGroup());
    Remaking = true;
    Grid->setRowCount(0);
    Results->setRowCount(0);
    const auto fixed = [](const QString &text)
    {
        QTableWidgetItem *item = new QTableWidgetItem(text);
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        return item;
    };
    const auto result = [&](const QString &name, const QString &type, const QString &bind)
    {
        const int row = Results->rowCount();
        Results->insertRow(row);
        QTableWidgetItem *item = fixed(name);
        item->setData(Qt::UserRole, bind);
        Results->setItem(row, 0, item);
        Results->setItem(row, 1, fixed(type));
        Results->setItem(row, 2, fixed(QStringLiteral("\u2014")));
    };
    for (const toDebugArgument &argument : called.arguments)
    {
        if (argument.position == 0)
        {
            result(tr("Return value"), typeOf(argument), toDebugResultBind());
            continue;
        }
        if (argument.name.isEmpty())
            continue;
        const int row = Grid->rowCount();
        Grid->insertRow(row);
        QTableWidgetItem *name = fixed(argument.name.toLower());
        name->setData(Qt::UserRole, argument.position);
        name->setData(Qt::UserRole + 1, argument.name);
        Grid->setItem(row, ColumnName, name);
        Grid->setItem(row, ColumnType, fixed(typeOf(argument)));
        Grid->setItem(row, ColumnMode, fixed(argument.inOut));
        const toDebugPassing passing = toDebugPassingOf(argument);
        const bool out = argument.inOut == QLatin1String("OUT");
        const bool typed = !out && !passing.fromText.isEmpty();
        QTableWidgetItem *value = new QTableWidgetItem;
        if (typed)
        {
            QComboBox *pass = new QComboBox(Grid);
            pass->addItem(tr("Value"), PassValue);
            pass->addItem(tr("NULL"), PassNull);
            if (argument.defaulted)
                pass->addItem(tr("Default"), PassDefault);
            // as it was left; a parameter with a default starts left to it
            int wanted = settings.value(QStringLiteral("pass/") + argument.name, -1).toInt();
            if (wanted < 0)
                wanted = argument.defaulted && settings.value(QStringLiteral("default/") + argument.name, true).toBool() ? PassDefault : PassValue;
            pass->setCurrentIndex(qMax(0, pass->findData(wanted)));
            connect(pass, &QComboBox::activated, this, [this]() { if (!Remaking) remake(); });
            Grid->setCellWidget(row, ColumnPass, pass);
            Grid->setItem(row, ColumnPass, fixed(QString()));
            value->setText(settings.value(QStringLiteral("value/") + argument.name).toString());
            value->setToolTip(tr("Numbers as written; dates and timestamps as YYYY-MM-DD HH24:MI:SS; BOOLEAN as TRUE or FALSE; RAW in hex"));
        }
        else
        {
            Grid->setItem(row, ColumnPass, fixed(QString()));
            value->setFlags(value->flags() & ~Qt::ItemIsEditable);
            value->setText(out ? tr("Returned after the run") : tr("Set in the script"));
            value->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        }
        Grid->setItem(row, ColumnValue, value);
        if (argument.inOut != QLatin1String("IN") && !passing.toText.isEmpty())
            result(argument.name.toLower(), typeOf(argument), toDebugOutBind(argument.position));
    }
    Grid->resizeColumnsToContents();
    Grid->horizontalHeader()->setSectionResizeMode(ColumnValue, QHeaderView::Stretch);
    Results->resizeColumnsToContents();
    Results->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    Hint->setVisible(Grid->rowCount() > 0);
    const QString block = settings.value(QStringLiteral("block")).toString();
    Remaking = false;
    Edited = !block.isEmpty();
    Script->setReadOnly(!Edited);
    EditScript->setText(Edited ? tr("Restore generated") : tr("Edit script"));
    if (Edited)
    {
        Remaking = true;
        Script->setText(block);
        Remaking = false;
        ScriptState->setText(tr("Edited: run as you wrote it"));
    }
    else
        remake();
    RunCount->clear();
}

QStringList toRoutineTest::omitted() const
{
    QStringList names;
    for (int row = 0; row < Grid->rowCount(); ++row)
        if (QComboBox *pass = qobject_cast<QComboBox*>(Grid->cellWidget(row, ColumnPass)); pass && pass->currentData().toInt() == PassDefault)
            names << Grid->item(row, ColumnName)->data(Qt::UserRole + 1).toString();
    return names;
}

void toRoutineTest::remake()
{
    // a value is typed only where one is passed
    for (int row = 0; row < Grid->rowCount(); ++row)
        if (QComboBox *pass = qobject_cast<QComboBox*>(Grid->cellWidget(row, ColumnPass)))
        {
            QTableWidgetItem *value = Grid->item(row, ColumnValue);
            const bool typed = pass->currentData().toInt() == PassValue;
            const Qt::ItemFlags wanted = typed ? value->flags() | Qt::ItemIsEditable | Qt::ItemIsEnabled
                                         : value->flags() & ~(Qt::ItemIsEditable | Qt::ItemIsEnabled);
            if (value->flags() != wanted)
            {
                Remaking = true;
                value->setFlags(wanted);
                Remaking = false;
            }
        }
    const toDebugRoutine *called = routine();
    if (Edited || !called)
        return;
    Remaking = true;
    Script->setText(toDebugCallBlock(*called, omitted()));
    Remaking = false;
    ScriptState->setText(tr("Generated"));
}

void toRoutineTest::remember() const
{
    const toDebugRoutine *called = routine();
    if (!called)
        return;
    // a value still being typed is the value meant
    for (QLineEdit *typing : Grid->viewport()->findChildren<QLineEdit*>())
        if (typing->isVisible())
            // the view enters an editor's text only when the event loop runs next
            if (QTableWidgetItem *cell = Grid->itemAt(typing->geometry().center()))
                cell->setText(typing->text());
    QSettings settings;
    settings.setValue(QStringLiteral("Debugger/Calls/%1/overload").arg(toDebugCallDialog::routineText(*called)), Overload);
    settings.beginGroup(settingsGroup());
    settings.remove(QString());
    for (int row = 0; row < Grid->rowCount(); ++row)
    {
        QComboBox *pass = qobject_cast<QComboBox*>(Grid->cellWidget(row, ColumnPass));
        if (!pass)
            continue;
        // also as the debugger's own question reads them: an empty value is its NULL
        const QString name = Grid->item(row, ColumnName)->data(Qt::UserRole + 1).toString();
        const int how = pass->currentData().toInt();
        settings.setValue(QStringLiteral("pass/") + name, how);
        settings.setValue(QStringLiteral("value/") + name, how == PassValue ? Grid->item(row, ColumnValue)->text() : QString());
        if (pass->findData(PassDefault) >= 0)
            settings.setValue(QStringLiteral("default/") + name, how == PassDefault);
    }
    if (Edited)
        settings.setValue(QStringLiteral("block"), Script->text());
}

void toRoutineTest::say(const QString &text, bool bad)
{
    // The database layer appends the statement it sent; the script is on
    // screen already, so the line keeps the error and the tip the rest.
    QString shown = text;
    if (bad)
        for (const char *cut : {"\nerror at SQL position", "\nlast SQL statement"})
        {
            const int at = shown.indexOf(QLatin1String(cut));
            if (at > 0)
                shown.truncate(at);
        }
    shown = shown.trimmed();
    Said->setToolTip(shown == text.trimmed() ? QString() : text.trimmed());
    Said->setText(bad ? QStringLiteral("<span style='color:#e5484d'>%1</span>").arg(shown.toHtmlEscaped().replace(QLatin1Char('\n'), QLatin1String("<br>")))
                  : shown.toHtmlEscaped());
}

void toRoutineTest::busy(bool running)
{
    const bool known = routine() != nullptr;
    RunAct->setEnabled(!running && known);
    DebugAct->setEnabled(!running && known);
    StopAct->setEnabled(running && At != Reading);
    CommitAct->setEnabled(!running && Session);
    RollbackAct->setEnabled(!running && Session);
    Grid->setEnabled(!running);
    Overloads->setEnabled(!running);
    Reset->setEnabled(!running && known);
    EditScript->setEnabled(!running && known);
    Foot->setText(!Session ? tr("This tab takes a session of its own at the first run. Auto commit is off for it.")
                  : Dirty ? tr("Own session of this tab \u00b7 changes of its runs are not committed: Commit or Rollback here")
                  : tr("Own session of this tab \u00b7 auto commit off \u00b7 nothing waits to be committed"));
}

void toRoutineTest::run()
{
    if (At != Idle || !routine())
        return;
    remember();
    if (!Session)
    {
        try
        {
            Session = QSharedPointer<toConnectionSubLoan>(new toConnectionSubLoan(connection()));
            // a package may keep what a run set: nobody else gets this session after the tab
            (*Session)->setAltered();
        }
        catch (const QString &why)
        {
            Session.clear();
            say(tr("No session for the test: %1").arg(why), true);
            return;
        }
    }
    Stopping = false;
    CallError.clear();
    for (int row = 0; row < Results->rowCount(); ++row)
        Results->item(row, 2)->setText(QStringLiteral("\u2014"));
    say(tr("Running..."));
    next(Enabling);
}

void toRoutineTest::stop()
{
    if (At == Idle || At == Reading)
        return;
    Stopping = true;
    say(tr("Stopping..."));
    try
    {
        if (At == Calling && Session)
            (*Session)->cancel();
        else if (Query)
            Query->stop();
    }
    catch (...)
    {
    }
}

void toRoutineTest::next(Step step)
{
    At = step;
    busy(true);
    QString sql;
    toQueryParams params;
    QList<toDebugBindRef> binds;
    if (step == Enabling)
        sql = QStringLiteral("BEGIN SYS.DBMS_OUTPUT.ENABLE(NULL); END;");
    else if (step == Calling)
    {
        sql = Script->text();
        binds = toDebugBinds(sql);
        // the values of the grid by the name of the bind they go to
        QMap<QString, QString> values;
        for (int row = 0; row < Grid->rowCount(); ++row)
            if (QComboBox *pass = qobject_cast<QComboBox*>(Grid->cellWidget(row, ColumnPass)); pass && pass->currentData().toInt() == PassValue)
                if (const QString text = Grid->item(row, ColumnValue)->text(); !text.isEmpty())
                    values.insert(toDebugInBind(Grid->item(row, ColumnName)->data(Qt::UserRole).toInt()), text);
        for (const toDebugBindRef &bind : std::as_const(binds))
            if (bind.in)
                params << (values.contains(bind.name) ? toQValue(values.value(bind.name)) : toQValue());
    }
    else if (step == Output)
        sql = toSQL::string("toDebugDbms:Output", connection());
    else
        sql = toSQL::string("toDebugDbms:Transaction", connection());

    if (step == Calling)
    {
        // What a block gives back through its binds is read from the query
        // itself, which the background query does not do for a block: the
        // call has a thread of its own, and the session with it while it runs
        const QSharedPointer<toConnectionSubLoan> loan = Session;
        const QPointer<toRoutineTest> self(this);
        int outs = 0;
        for (const toDebugBindRef &bind : std::as_const(binds))
            outs += bind.out ? 1 : 0;
        const quint64 serial = ++CallSerial;
        QThread *worker = QThread::create([loan, self, sql, params, outs, serial, binds]()
        {
            QString error;
            QList<QPair<bool, QString>> values;
            try
            {
                toQuery query(*loan, sql, params);
                for (int i = 0; i < outs; ++i)
                {
                    const toQValue value = query.readValue();
                    values << qMakePair(value.isNull(), value.isNull() ? QString() : value.displayData());
                }
                if (outs == 0)
                    query.eof();
            }
            catch (const QString &why)
            {
                error = why.isEmpty() ? QStringLiteral("error") : why;
            }
            catch (const std::exception &why)
            {
                error = QString::fromLocal8Bit(why.what());
            }
            catch (...)
            {
                error = QStringLiteral("error");
            }
            QMetaObject::invokeMethod(qApp, [self, serial, error, values, binds]()
            {
                if (self && self->CallSerial == serial && self->At == Calling)
                    self->called(error, values, binds);
            }, Qt::QueuedConnection);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        return;
    }
    try
    {
        Query = new toEventQuery(this, Session, sql, params, toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        finish(why);
        return;
    }
    toEventQuery *query = Query;
    auto got = std::make_shared<QList<toQValue>>();
    connect(query, &toEventQuery::dataAvailable, this, [got](toEventQuery *from)
    {
        try
        {
            while (from->hasMore())
                got->append(from->readValue());
        }
        catch (...)
        {
        }
    });
    const auto over = [this, query, got, step, binds](const QString &error)
    {
        if (query != Query)
            return;
        query->deleteLater();
        Query = nullptr;
        if (step == Enabling)
        {
            if (!error.isEmpty() || Stopping)
                finish(error.isEmpty() ? tr("Stopped before the call.") : error);
            else
            {
                Took.start();
                next(Calling);
            }
            return;
        }
        if (step == Output)
        {
            QStringList lines;
            for (const toQValue &line : std::as_const(*got))
                lines << (line.isNull() ? QString() : line.displayData());
            if (!lines.isEmpty())
                Out->appendPlainText(lines.join(QLatin1Char('\n')));
            next(Asking);
            return;
        }
        // whether a transaction is open now; when that cannot be told, one may be
        Dirty = !error.isEmpty() || got->isEmpty() || !got->first().isNull();
        finish(QString());
    };
    connect(query, &toEventQuery::error, this, [over](toEventQuery *, const toConnection::exception &why)
    {
        const QString text(why);
        over(text.isEmpty() ? QStringLiteral("error") : text);
    });
    connect(query, &toEventQuery::done, this, [over]() { over(QString()); });
    query->start();
}

void toRoutineTest::called(const QString &error, const QList<QPair<bool, QString>> &values, const QList<toDebugBindRef> &binds)
{
    TookMs = Took.elapsed();
    // a stopped call ends as a finished one may: it is not a success
    CallError = Stopping ? tr("Stopped. What the routine did up to there is not undone: Rollback does that.") : error;
    if (CallError.isEmpty())
    {
        int at = 0;
        for (const toDebugBindRef &bind : binds)
        {
            if (!bind.out || at >= values.size())
                continue;
            const QPair<bool, QString> value = values.at(at++);
            const QString text = value.first ? tr("NULL") : value.second;
            bool shown = false;
            for (int row = 0; row < Results->rowCount(); ++row)
                if (Results->item(row, 0)->data(Qt::UserRole).toString() == bind.name)
                {
                    Results->item(row, 2)->setText(text);
                    shown = true;
                }
            // a bind the user wrote into the script themselves
            if (!shown)
            {
                const int row = Results->rowCount();
                Results->insertRow(row);
                QTableWidgetItem *name = new QTableWidgetItem(QLatin1Char(':') + bind.name);
                name->setData(Qt::UserRole, bind.name);
                Results->setItem(row, 0, name);
                Results->setItem(row, 1, new QTableWidgetItem);
                Results->setItem(row, 2, new QTableWidgetItem(text));
            }
        }
    }
    // a session the server closed has nothing more to tell
    if (Session && (*Session)->isBroken())
    {
        finish(CallError.isEmpty() ? tr("The session of this tab was closed by the server.") : CallError);
        return;
    }
    next(Output);
}

void toRoutineTest::finish(const QString &error)
{
    At = Idle;
    const QString wrong = !error.isEmpty() ? error : CallError;
    if (wrong.isEmpty())
    {
        Runs++;
        RunCount->setText(tr("Run %1").arg(Runs));
        say(tr("\u2713 Run %1 completed \u00b7 %L2 ms").arg(Runs).arg(TookMs));
    }
    else
    {
        // it may have changed something before it failed
        if (Session && error.isEmpty())
            RunCount->setText(tr("Failed"));
        say(wrong, true);
    }
    // a session the server closed is not kept
    if (Session && (*Session)->isBroken())
    {
        Session.clear();
        Dirty = false;
    }
    busy(false);
}

void toRoutineTest::endTransaction(bool commit)
{
    if (At != Idle || !Session)
        return;
    try
    {
        if (commit)
            (*Session)->commit();
        else
            (*Session)->rollback();
        Dirty = false;
        say(commit ? tr("Committed.") : tr("Rolled back."));
    }
    catch (const QString &why)
    {
        say(tr("%1 failed: %2").arg(commit ? tr("Commit") : tr("Rollback"), why), true);
    }
    busy(false);
}

void toRoutineTest::debug()
{
    const toDebugRoutine *called = routine();
    if (!called || At != Idle)
        return;
    // the debugger's own question starts from the values typed here
    remember();
    toDebugger *debugger = toDebugger::of(connection());
    if (!debugger)
        return;
    bool function = false;
    for (const toDebugArgument &argument : called->arguments)
        function = function || argument.position == 0;
    if (Package.isEmpty())
        debugger->debug({ Owner, Routine, function ? QStringLiteral("FUNCTION") : QStringLiteral("PROCEDURE") }, QString());
    else
        debugger->debug({ Owner, Package, QStringLiteral("PACKAGE BODY") }, Routine);
    toWorkSpaceSingle::Instance().setCurrentTool(debugger);
}

void toRoutineTest::closeEvent(QCloseEvent *event)
{
    if (!mayClose())
    {
        event->ignore();
        return;
    }
    remember();     // a script written here is there again when the routine is tested next
    delete Query;
    Session.clear();
    toToolWidget::closeEvent(event);
}

bool toRoutineTest::mayClose()
{
    if (At != Idle && At != Reading)
    {
        Utils::toStatusMessage(tr("A run of %1 is under way: stop it before closing its tab").arg(routineText()));
        return false;
    }
    if (Session && Dirty)
    {
        QMessageBox ask(QMessageBox::Question, tr("Test - %1").arg(Routine),
                        tr("The runs of %1 in this tab changed data that is not committed.").arg(routineText()), QMessageBox::NoButton, this);
        ask.setObjectName("routineTestCloseQuestion");
        QPushButton *commit = ask.addButton(tr("Commit"), QMessageBox::AcceptRole);
        QPushButton *undo = ask.addButton(tr("Roll Back"), QMessageBox::DestructiveRole);
        ask.addButton(QMessageBox::Cancel);
        ask.setDefaultButton(QMessageBox::Cancel);
        ask.exec();
        if (ask.clickedButton() != commit && ask.clickedButton() != undo)
            return false;
        endTransaction(ask.clickedButton() == commit);
        if (Dirty)
            return false;
    }
    return true;
}
