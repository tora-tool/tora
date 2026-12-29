// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "core/torowsmessage.h"
#include "core/toeditortheme.h"
#include "debugger/todebugwindow.h"
#include <QtCore/QJsonObject>
#include <QtCore/QJsonArray>
#include "core/toquestion.h"

#include "assistant/toassistantsession.h"
#include "core/toconnection.h"
#include "core/toconnectionregistry.h"
#include "core/toconnectionsubloan.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"
#include "core/toglobalevent.h"
#include "core/toicons.h"
#include "core/toquery.h"
#include "core/tosql.h"
#include "core/totool.h"
#include "widgets/toworkspace.h"
#include "core/utils.h"
#include "debugger/todebugcalldialog.h"
#include "debugger/todebugenginedbmsdebug.h"
#include "debugger/todebugenginejdwp.h"
#include "debugger/todebugsettings.h"
#include "debugger/todebugtest.h"
#include <QComboBox>
#include <QFormLayout>
#include <QSpinBox>
#include "debugger/todebugroutines.h"
#include "debugger/todebugscope.h"
#include "debugger/todebugsession.h"
#include "editor/todebugtext.h"

#include "core/tolog.h"
#include "debugger/todebuglog.h"
#include <QApplication>
#include <QSignalBlocker>
#include <QCheckBox>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QHBoxLayout>
#include <QSettings>
#include "core/tosettingtab.h"
#include <QCloseEvent>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QToolBar>
#include <QTreeWidget>
#include <QToolTip>
#include <QHelpEvent>
#include <QVBoxLayout>
#include <QtCore/QPointer>
#include <QtCore/QSettings>
#include <QtCore/QThread>

#include <QtWidgets/QPushButton>

#include <memory>

namespace
{
class toDebuggerTool : public toTool
{
    const char *iconName() override
    {
        return "todebug";
    }

public:
    toDebuggerTool()
        : toTool(110, "PL/SQL Debugger")
    {
    }
    const char *menuItem() override
    {
        return "PL/SQL Debugger";
    }
    toToolWidget *toolWindow(QWidget *parent, toConnection &connection) override
    {
        return new toDebugger(parent, connection);
    }
    void closeWindow(toConnection &) override
    {
    }
    bool canHandle(const toConnection &connection) override
    {
        return connection.providerIs("Oracle");
    }
    bool switchedOff() const override
    {
        return !toDebugger::enabled();
    }
    QWidget *configurationTab(QWidget *parent) override;
};

toDebuggerTool DebuggerTool;

// ---- Preferences, PL/SQL Debugger ----

namespace
{
const QString BreakOnExceptionsKey = QStringLiteral("Debugger/BreakOnExceptions");
const QString IgnoredErrorsKey = QStringLiteral("Debugger/IgnoredErrors");

QString oraText(int error)
{
    return QStringLiteral("ORA-%1").arg(error, 5, 10, QLatin1Char('0'));
}

/** "ORA-01403", "1403", "-1403", "01403" -> 1403; 0 if it is none */
int oraNumber(const QString &text)
{
    QString digits = text.trimmed().toUpper();
    if (digits.startsWith(QLatin1String("ORA-")))
        digits = digits.mid(4);
    if (digits.startsWith(QLatin1Char('-')))
        digits = digits.mid(1);
    bool ok = false;
    const int number = digits.toInt(&ok);
    return ok && number > 0 && number < 100000 ? number : 0;
}
}

bool breakOnExceptionsSetting()
{
    return QSettings().value(BreakOnExceptionsKey, true).toBool();
}

QList<int> ignoredErrorsSetting()
{
    QList<int> errors;
    for (const QString &text : QSettings().value(IgnoredErrorsKey).toStringList())
        if (const int number = oraNumber(text))
            errors.append(number);
    return errors;
}

class toDebuggerSetting : public QWidget, public toSettingTab
{
public:
    explicit toDebuggerSetting(QWidget *parent)
        : QWidget(parent)
        , toSettingTab("debugger.html")
    {
        setObjectName(QStringLiteral("toDebuggerSetting"));
        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        m_engine = new QComboBox(this);
        m_engine->setObjectName(QStringLiteral("debuggerEngineChoice"));
        m_engine->addItem(tr("DBMS_DEBUG"), int(toDebugSettings::DbmsDebug));
        m_engine->addItem(tr("JDWP, or DBMS_DEBUG where the database cannot connect back"), int(toDebugSettings::Automatic));
        m_engine->addItem(tr("JDWP only"), int(toDebugSettings::Jdwp));
        m_engine->setCurrentIndex(m_engine->findData(int(toDebugSettings::engine())));
        form->addRow(tr("Engine:"), m_engine);
        const toDebugEngineJdwp::Callback callback = toDebugSettings::callback();
        m_host = new QLineEdit(callback.host, this);
        m_host->setObjectName(QStringLiteral("debuggerCallbackHost"));
        m_host->setPlaceholderText(tr("the address the database sees this computer as"));
        m_host->setToolTip(tr("JDWP: the address or name of this computer as the database server reaches it. Leave empty unless a VPN, a "
                              "tunnel or address translation is in between. Test Debugging in the debugger sets one for a single connection."));
        m_host->setMinimumWidth(m_host->fontMetrics().horizontalAdvance(m_host->placeholderText()) + 24);
        form->addRow(tr("Address the database connects to:"), m_host);
        auto *ports = new QHBoxLayout;
        m_firstPort = new QSpinBox(this);
        m_firstPort->setObjectName(QStringLiteral("debuggerCallbackFirstPort"));
        m_lastPort = new QSpinBox(this);
        m_lastPort->setObjectName(QStringLiteral("debuggerCallbackLastPort"));
        for (QSpinBox *port : {m_firstPort, m_lastPort})
        {
            port->setRange(0, 65535);
            port->setSpecialValueText(tr("any free"));
            // (a spin box is sized for its numbers, not for these words)
            port->setMinimumWidth(port->fontMetrics().horizontalAdvance(tr("any free")) + 56);
            port->setToolTip(tr("JDWP: the port TOra listens on for the database. A range lets several debug sessions run at once; a "
                                "firewall needs to let exactly these in."));
        }
        m_firstPort->setValue(callback.firstPort);
        m_lastPort->setValue(callback.lastPort);
        ports->addWidget(m_firstPort);
        ports->addWidget(new QLabel(tr("to"), this));
        ports->addWidget(m_lastPort);
        ports->addStretch(1);
        form->addRow(tr("Ports:"), ports);
        layout->addLayout(form);
        m_break = new QCheckBox(tr("Break on exceptions"), this);
        m_break->setObjectName(QStringLiteral("debuggerBreakOnExceptions"));
        m_break->setToolTip(tr("Halt on the line that raises an exception, handled or not, while its values can still be read (as Toad)"));
        m_break->setChecked(breakOnExceptionsSetting());
        layout->addWidget(m_break);
        layout->addWidget(new QLabel(tr("Errors that never halt (the run goes on without showing them):"), this));
        m_ignored = new QListWidget(this);
        m_ignored->setObjectName(QStringLiteral("debuggerIgnoredErrors"));
        for (int error : ignoredErrorsSetting())
            m_ignored->addItem(oraText(error));
        layout->addWidget(m_ignored, 1);
        auto *row = new QHBoxLayout;
        m_number = new QLineEdit(this);
        m_number->setObjectName(QStringLiteral("debuggerIgnoredNumber"));
        m_number->setPlaceholderText(tr("ORA number, as 1476"));
        auto *add = new QPushButton(tr("Add"), this);
        auto *notFound = new QPushButton(tr("Add NO_DATA_FOUND (ORA-01403)"), this);
        notFound->setObjectName(QStringLiteral("debuggerIgnoreNoDataFound"));
        auto *remove = new QPushButton(tr("Remove"), this);
        row->addWidget(m_number, 1);
        row->addWidget(add);
        row->addWidget(notFound);
        row->addWidget(remove);
        layout->addLayout(row);
        auto *note = new QLabel(tr("Each error that goes on still takes a round trip to the database: a loop raising thousands of them runs slower under the debugger."), this);
        note->setWordWrap(true);
        layout->addWidget(note);
        QStringList keys;
        for (const toDebugger::Key &key : toDebugger::keys())
            keys.append(QStringLiteral("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>").arg(key.key.toString(QKeySequence::NativeText).toHtmlEscaped(), key.does.toHtmlEscaped()));
        auto *keyList = new QLabel(tr("Keys in the debugger window (they act only while the keyboard is in it; in the SQL editors F4, F5 and F8 "
                                      "keep their own meaning):")
                                       + QStringLiteral("<table>") + keys.join(QString()) + QStringLiteral("</table>"),
                                   this);
        keyList->setObjectName(QStringLiteral("debuggerKeys"));
        keyList->setTextFormat(Qt::RichText);
        keyList->setWordWrap(true);
        layout->addWidget(keyList);
        connect(add, &QPushButton::clicked, this, [this] {
            if (addError(oraNumber(m_number->text())))
                m_number->clear();
        });
        connect(m_number, &QLineEdit::returnPressed, add, &QPushButton::click);
        connect(notFound, &QPushButton::clicked, this, [this] { addError(1403); });
        connect(remove, &QPushButton::clicked, this, [this] { delete m_ignored->currentItem(); });
        connect(m_break, &QCheckBox::toggled, this, [this](bool on) { m_ignored->setEnabled(on); });
        m_ignored->setEnabled(m_break->isChecked());
    }

    void saveSetting() override
    {
        QSettings settings;
        settings.setValue(BreakOnExceptionsKey, m_break->isChecked());
        QStringList errors;
        for (int row = 0; row < m_ignored->count(); ++row)
            errors.append(QString::number(oraNumber(m_ignored->item(row)->text())));
        settings.setValue(IgnoredErrorsKey, errors);
        toDebugSettings::setEngine(toDebugSettings::Engine(m_engine->currentData().toInt()));
        toDebugEngineJdwp::Callback callback;
        callback.host = m_host->text().trimmed();
        callback.firstPort = quint16(m_firstPort->value());
        callback.lastPort = quint16(qMax(m_firstPort->value(), m_lastPort->value()));
        toDebugSettings::setCallback(callback);
    }

private:
    bool addError(int number)
    {
        if (!number)
            return false;
        if (m_ignored->findItems(oraText(number), Qt::MatchExactly).isEmpty())
            m_ignored->addItem(oraText(number));
        return true;
    }

    QComboBox *m_engine = nullptr;
    QLineEdit *m_host = nullptr;
    QSpinBox *m_firstPort = nullptr;
    QSpinBox *m_lastPort = nullptr;
    QCheckBox *m_break = nullptr;
    QListWidget *m_ignored = nullptr;
    QLineEdit *m_number = nullptr;
};

QWidget *toDebuggerTool::configurationTab(QWidget *parent)
{
    if (!toDebugger::enabled())
        return nullptr;  // switched off: no page either
    return new toDebuggerSetting(parent);
}

toSQL SQLSource("toDebugger:Source",
                "SELECT text FROM sys.all_source\n"
                " WHERE owner = :owner<char[200]> AND name = :name<char[200]> AND type = :type<char[40]>\n"
                " ORDER BY line",
                "PL/SQL Debugger: the source of a unit");

toSQL SQLPackageRoutines("toDebugger:PackageRoutines",
                         "SELECT DISTINCT procedure_name FROM sys.all_procedures\n"
                         " WHERE owner = :owner<char[200]> AND object_name = :name<char[200]> AND procedure_name IS NOT NULL\n"
                         " ORDER BY 1",
                         "PL/SQL Debugger: the routines of a package one may call");

toSQL SQLWithoutDebug("toDebugger:WithoutDebug",
                      "SELECT type FROM sys.all_plsql_object_settings\n"
                      " WHERE owner = :owner<char[200]> AND name = :name<char[200]>\n"
                      "   AND type IN ('PROCEDURE', 'FUNCTION', 'PACKAGE', 'PACKAGE BODY', 'TYPE BODY', 'TRIGGER')\n"
                      "   AND plsql_debug <> 'TRUE'",
                      "PL/SQL Debugger: the parts of a unit compiled without debug information");

toSQL SQLDependents("toDebugger:Dependents",
                    "SELECT owner || '.' || name || ' (' || LOWER(type) || ')' FROM sys.all_dependencies\n"
                    " WHERE referenced_owner = :owner<char[200]> AND referenced_name = :name<char[200]>\n"
                    "   AND NOT (owner = :owner2<char[200]> AND name = :name2<char[200]>)\n"
                    " ORDER BY 1\n"
                    " FETCH FIRST 11 ROWS ONLY",
                    "PL/SQL Debugger: what depends on a unit compiled for debugging");

QString keyOf(const toDebugUnit &unit)
{
    return unit.owner + QLatin1Char('.') + unit.name + QLatin1Char('.') + unit.type;
}

QString titleOf(const toDebugUnit &unit)
{
    if (unit.name.isEmpty())
        return toDebugger::tr("Anonymous block");
    QString title = unit.text();
    if (unit.type.endsWith(QLatin1String(" BODY")))
        title += toDebugger::tr(" body");
    return title;
}

/** Runs work on a thread of its own and done in the context's thread
 * after it, unless the context is gone by then. work may throw a QString.
 */
template <typename T>
void inBackground(QObject *context, std::function<T()> work, std::function<void(const T &, const QString &)> done)
{
    auto result = std::make_shared<T>();
    auto problem = std::make_shared<QString>();
    QThread *thread = QThread::create([work, result, problem] {
        try
        {
            *result = work();
        }
        catch (const QString &text)
        {
            *problem = text;
        }
        catch (const std::exception &error)
        {
            *problem = QString::fromLocal8Bit(error.what());
        }
    });
    QObject::connect(thread, &QThread::finished, context, [done, result, problem] { done(*result, *problem); });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

QStringList rows(toConnection &connection, const toSQL &sql, const toQueryParams &params)
{
    toConnectionSubLoan loan(connection);
    toQuery query(loan, sql, params);
    QStringList result;
    while (!query.eof())
    {
        const toQValue value = query.readValue();
        result.append(value.isNull() ? QString() : value.displayData());
    }
    return result;
}

/** The ALTER that compiles the unit with debug information */
QString compileForDebug(const toDebugUnit &unit)
{
    QString type = unit.type;
    QString body;
    if (type.startsWith(QLatin1String("PACKAGE")))
        type = QStringLiteral("PACKAGE");  // the specification and the body: variables are in both
    else if (type.endsWith(QLatin1String(" BODY")))
    {
        type.chop(5);
        body = QStringLiteral(" BODY");
    }
    return QStringLiteral("ALTER %1 %2.%3 COMPILE DEBUG%4").arg(type, toDebugSqlName(unit.owner), toDebugSqlName(unit.name), body);
}
}

namespace
{
toSQL SQLBlockSchema("toDebugger:BlockSchema",
                     "SELECT SYS_CONTEXT('USERENV', 'CURRENT_SCHEMA') FROM sys.dual",
                     "PL/SQL Debugger: the schema of the login, where a block's names are looked up");

toSQL SQLBlockObject("toDebugger:BlockObject",
                     "SELECT object_type FROM sys.all_objects\n"
                     " WHERE owner = :owner<char[200]> AND object_name = :name<char[200]>\n"
                     "   AND object_type IN ('PROCEDURE', 'FUNCTION', 'PACKAGE')",
                     "PL/SQL Debugger: a routine or package a block may call");

toSQL SQLBlockSynonym("toDebugger:BlockSynonym",
                      "SELECT table_owner, table_name FROM sys.all_synonyms\n"
                      " WHERE owner = :owner<char[200]> AND synonym_name = :name<char[200]> AND db_link IS NULL",
                      "PL/SQL Debugger: what a synonym a block calls through names");

toSQL SQLBlockMember("toDebugger:BlockMember",
                     "SELECT COUNT(*) FROM sys.all_procedures\n"
                     " WHERE owner = :owner<char[200]> AND object_name = :name<char[200]> AND procedure_name = :member<char[200]>",
                     "PL/SQL Debugger: whether a package has a routine of that name");

toSQL SQLBlockDebug("toDebugger:BlockDebug",
                    "SELECT plsql_debug FROM sys.all_plsql_object_settings\n"
                    " WHERE owner = :owner<char[200]> AND name = :name<char[200]> AND type = :type<char[40]>",
                    "PL/SQL Debugger: whether the unit that runs was compiled with debug information");

toSQL SQLBlockMaintained("toDebugger:BlockMaintained",
                         "SELECT oracle_maintained FROM sys.all_users WHERE username = :owner<char[200]>",
                         "PL/SQL Debugger: whether a schema is one of Oracle's own");

/** A stored routine a block calls */
struct BlockRoutine
{
    toDebugUnit unit;  // PROCEDURE, FUNCTION or PACKAGE BODY: what runs
    QString member;    // the package's routine
    QString shown;     // owner.name or owner.package.routine
    bool ready = false;       // compiled with debug information: seen so in the dictionary
    bool maintained = false;  // in one of Oracle's own schemas: never offered for compiling
    QList<int> lines;         // its header lines
    QString note;             // why it has none
};

struct BlockPlan
{
    QList<BlockRoutine> routines;
    bool complete = true;  // the grammar took the whole block
};

BlockPlan planOf(toConnection &connection, const toDebugCall &call)
{
    BlockPlan plan;
    const QList<QStringList> called = toDebugCalledNames(call.source, &plan.complete);
    if (called.isEmpty())
        return plan;
    const QString schema = call.schema.isEmpty() ? rows(connection, SQLBlockSchema, toQueryParams()).value(0) : call.schema;
    auto typeOf = [&](const QString &owner, const QString &name) {
        return rows(connection, SQLBlockObject, toQueryParams() << toQValue(owner) << toQValue(name)).value(0);
    };
    // As the database resolves a name: an object of the schema, its private synonym, a public synonym
    auto find = [&](const QString &owner, const QString &name, QString *foundOwner, QString *foundName) {
        QString type = typeOf(owner, name);
        if (!type.isEmpty())
        {
            *foundOwner = owner;
            *foundName = name;
            return type;
        }
        for (const QString &holder : {owner, QStringLiteral("PUBLIC")})
        {
            const QStringList target = rows(connection, SQLBlockSynonym, toQueryParams() << toQValue(holder) << toQValue(name));
            if (target.size() == 2)
            {
                type = typeOf(target.at(0), target.at(1));
                if (!type.isEmpty())
                {
                    *foundOwner = target.at(0);
                    *foundName = target.at(1);
                }
                return type;
            }
        }
        return QString();
    };
    auto hasMember = [&](const QString &owner, const QString &package, const QString &member) {
        return rows(connection, SQLBlockMember, toQueryParams() << toQValue(owner) << toQValue(package) << toQValue(member)).value(0) != QLatin1String("0");
    };
    for (const QStringList &parts : called)
    {
        BlockRoutine routine;
        QString owner, name;
        if (parts.size() == 1)
        {
            const QString type = find(schema, parts.at(0), &owner, &name);
            if (type != QLatin1String("PROCEDURE") && type != QLatin1String("FUNCTION"))
                continue;
            routine.unit = {owner, name, type};
        }
        else if (parts.size() == 2)
        {
            const QString type = find(schema, parts.at(0), &owner, &name);
            if (type == QLatin1String("PACKAGE") && hasMember(owner, name, parts.at(1)))
            {
                routine.unit = {owner, name, QStringLiteral("PACKAGE BODY")};
                routine.member = parts.at(1);
            }
            else if (type.isEmpty())
            {
                // schema.routine
                const QString standalone = typeOf(parts.at(0), parts.at(1));
                if (standalone != QLatin1String("PROCEDURE") && standalone != QLatin1String("FUNCTION"))
                    continue;
                routine.unit = {parts.at(0), parts.at(1), standalone};
            }
            else
                continue;
        }
        else if (parts.size() == 3)
        {
            const QString type = find(parts.at(0), parts.at(1), &owner, &name);
            if (type != QLatin1String("PACKAGE") || !hasMember(owner, name, parts.at(2)))
                continue;
            routine.unit = {owner, name, QStringLiteral("PACKAGE BODY")};
            routine.member = parts.at(2);
        }
        else
            continue;
        bool seen = false;
        for (const BlockRoutine &known : std::as_const(plan.routines))
            seen = seen || (known.unit == routine.unit && known.member == routine.member);
        if (seen)
            continue;
        routine.shown = routine.unit.owner + QLatin1Char('.') + routine.unit.name + (routine.member.isEmpty() ? QString() : QLatin1Char('.') + routine.member);
        // A positive answer only: no row, or debug information in the specification alone, is none
        routine.ready = rows(connection, SQLBlockDebug, toQueryParams() << toQValue(routine.unit.owner) << toQValue(routine.unit.name) << toQValue(routine.unit.type))
                        == QStringList{QStringLiteral("TRUE")};
        routine.maintained = rows(connection, SQLBlockMaintained, toQueryParams() << toQValue(routine.unit.owner)) == QStringList{QStringLiteral("Y")};
        if (routine.member.isEmpty())
            routine.lines = {1};
        else
        {
            const QStringList source = rows(connection, SQLSource, toQueryParams() << toQValue(routine.unit.owner) << toQValue(routine.unit.name) << toQValue(routine.unit.type));
            routine.lines = toDebugRoutineHeaders(source.join(QString()), routine.member);
            if (routine.lines.isEmpty())
                routine.note = source.isEmpty() ? toDebugger::tr("its package body cannot be read") : toDebugger::tr("its header was not found in the package body");
        }
        plan.routines.append(routine);
    }
    return plan;
}
}

bool toDebugger::enabled()
{
    return toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DebuggerEnabledBool).toBool();
}

bool toDebugger::breakOnExceptions()
{
    return breakOnExceptionsSetting();
}

QList<int> toDebugger::ignoredErrors()
{
    return ignoredErrorsSetting();
}

toDebugger *toDebugger::of(toConnection &connection)
{
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
    {
        auto *each = qobject_cast<toDebugger *>(tool);
        if (each && &each->connection() == &connection)
            return each;
    }
    if (&toConnectionRegistrySing::Instance().currentConnection() != &connection)
    {
        Utils::toStatusMessage(tr("Make %1 the current connection first").arg(connection.description(false)));
        return nullptr;
    }
    return qobject_cast<toDebugger *>(DebuggerTool.createWindow());
}

toDebugger::toDebugger(QWidget *parent, toConnection &connection)
    : toToolWidget(DebuggerTool, "debugger.html", parent, connection, "toDebugger")
{
    toDebugRegisterTypes();
    makeActions();

    QToolBar *toolbar = Utils::toAllocBar(this, tr("PL/SQL Debugger"));
    toolbar->setObjectName(QStringLiteral("debuggerToolbar"));
    layout()->addWidget(toolbar);
    toolbar->addAction(m_runAct);
    toolbar->addSeparator();
    toolbar->addAction(m_stepIntoAct);
    toolbar->addAction(m_stepOverAct);
    toolbar->addAction(m_stepOutAct);
    toolbar->addAction(m_runToCursorAct);
    toolbar->addAction(m_resumeAct);
    toolbar->addAction(m_pauseAct);
    toolbar->addAction(m_stopAct);
    toolbar->addSeparator();
    toolbar->addAction(m_breakpointAct);
    toolbar->addAction(m_watchAct);
    toolbar->addAction(m_breakExceptionsAct);
    toolbar->addSeparator();
    toolbar->addAction(m_commitAct);
    toolbar->addAction(m_rollbackAct);
    toolbar->addSeparator();
    toolbar->addAction(m_testAct);
    toolbar->addWidget(new Utils::toSpacer());

    auto *splitter = new QSplitter(Qt::Vertical, this);
    splitter->setObjectName(QStringLiteral("debuggerSplitter"));
    layout()->addWidget(splitter);

    m_editors = new QTabWidget(splitter);
    m_editors->setObjectName(QStringLiteral("debuggerSources"));
    m_editors->setTabsClosable(true);
    connect(m_editors, &QTabWidget::tabCloseRequested, this, [this](int index) {
        auto *editor = qobject_cast<toDebugText *>(m_editors->widget(index));
        for (auto at = m_editorOf.begin(); at != m_editorOf.end(); ++at)
            if (at.value() == editor)
            {
                m_editorOf.erase(at);
                break;
            }
        if (m_current == editor)
            m_current = nullptr;
        m_editors->removeTab(index);
        delete editor;
    });

    m_panes = new QTabWidget(splitter);
    m_panes->setObjectName(QStringLiteral("debuggerPanes"));

    m_stack = new QTreeWidget(m_panes);
    m_stack->setObjectName(QStringLiteral("debuggerStack"));
    m_stack->setHeaderLabels({tr("Routine"), tr("Line"), tr("Unit")});
    m_stack->setRootIsDecorated(false);
    connect(m_stack, &QTreeWidget::itemSelectionChanged, this, &toDebugger::frameChosen);
    m_panes->addTab(m_stack, tr("Stack"));

    m_variables = new QTreeWidget(m_panes);
    m_variables->setObjectName(QStringLiteral("debuggerVariables"));
    m_variables->setHeaderLabels({tr("Name"), tr("Value"), tr("Type")});
    m_variables->setToolTip(tr("Double-click a value to change it"));
    connect(m_variables, &QTreeWidget::itemExpanded, this, &toDebugger::variableExpanded);
    connect(m_variables, &QTreeWidget::itemDoubleClicked, this, &toDebugger::variableActivated);
    m_panes->addTab(m_variables, tr("Variables"));

    m_watches = new QTreeWidget(m_panes);
    m_watches->setObjectName(QStringLiteral("debuggerWatches"));
    m_watches->setHeaderLabels({tr("Name"), tr("Value"), tr("Type")});
    m_watches->setRootIsDecorated(false);
    m_watches->setToolTip(tr("Names read at each halt, in the frame chosen in the Stack. Delete removes the one chosen."));
    auto *removeWatch = new QAction(tr("Remove Watch"), m_watches);
    removeWatch->setObjectName(QStringLiteral("debuggerRemoveWatch"));
    removeWatch->setShortcut(QKeySequence::Delete);
    removeWatch->setShortcutContext(Qt::WidgetShortcut);
    connect(removeWatch, &QAction::triggered, this, [this] { delete m_watches->currentItem(); });
    m_watches->addAction(removeWatch);
    m_watches->setContextMenuPolicy(Qt::ActionsContextMenu);
    m_panes->addTab(m_watches, tr("Watches"));

    auto *breakpointPage = new QWidget(m_panes);
    auto *breakpointLayout = new QVBoxLayout(breakpointPage);
    breakpointLayout->setContentsMargins(0, 0, 0, 0);
    m_breakpoints = new QTreeWidget(breakpointPage);
    m_breakpoints->setObjectName(QStringLiteral("debuggerBreakpoints"));
    m_breakpoints->setHeaderLabels({tr("Unit"), tr("Line"), tr("State")});
    m_breakpoints->setRootIsDecorated(false);
    m_breakpoints->setToolTip(tr("Untick a breakpoint to switch it off; double-click shows its line"));
    connect(m_breakpoints, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item, int column) {
        if (column == 0 && m_session)
            m_session->enableBreakpoint(item->data(0, Qt::UserRole).toInt(), item->checkState(0) == Qt::Checked);
        markBreakpoints();
    });
    connect(m_breakpoints, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *item) {
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
            if (breakpoint.id == item->data(0, Qt::UserRole).toInt() && breakpoint.error == 0)
                loadSource(breakpoint.unit, [this, breakpoint] {
                    if (toDebugText *editor = editorFor(breakpoint.unit, true))
                    {
                        editor->setCursorPosition(breakpoint.line - 1, 0);
                        editor->ensureLineVisible(breakpoint.line - 1);
                    }
                });
    });
    auto *removeBreakpoint = new QAction(tr("Remove Breakpoint"), m_breakpoints);
    removeBreakpoint->setObjectName(QStringLiteral("debuggerRemoveBreakpoint"));
    removeBreakpoint->setShortcut(QKeySequence::Delete);
    removeBreakpoint->setShortcutContext(Qt::WidgetShortcut);
    connect(removeBreakpoint, &QAction::triggered, this, [this] {
        if (QTreeWidgetItem *item = m_breakpoints->currentItem(); item && m_session)
        {
            m_session->clearBreakpoint(item->data(0, Qt::UserRole).toInt());
            m_temporary.remove(item->data(0, Qt::UserRole).toInt());
            fillBreakpointList();
            markBreakpoints();
        }
    });
    m_breakpoints->addAction(removeBreakpoint);
    m_breakpoints->setContextMenuPolicy(Qt::ActionsContextMenu);
    breakpointLayout->addWidget(m_breakpoints, 1);
    auto *errorRow = new QHBoxLayout;
    auto *onError = new QPushButton(tr("Break on ORA-..."), breakpointPage);
    onError->setObjectName(QStringLiteral("debuggerErrorBreakpoint"));
    onError->setToolTip(tr("Halt wherever this error is raised, also with Break on exceptions off"));
    connect(onError, &QPushButton::clicked, this, [this] { addErrorBreakpoint(); });
    auto *errorNote = new QLabel(tr("Two user-defined exceptions mapped to the same number (PRAGMA EXCEPTION_INIT) cannot be told apart."), breakpointPage);
    errorNote->setWordWrap(true);
    onError->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);  // its text whole beside the note
    errorRow->addWidget(onError);
    errorRow->addWidget(errorNote, 1);
    breakpointLayout->addLayout(errorRow);
    m_panes->addTab(breakpointPage, tr("Breakpoints"));

    m_output = new QPlainTextEdit(m_panes);
    m_output->setObjectName(QStringLiteral("debuggerOutput"));
    m_output->setReadOnly(true);
    m_output->setFont(toEditorTheme::fixedFont());
    m_panes->addTab(m_output, tr("Output"));

    // The debugger's own lines of the log, where the run is watched: the
    // Logging panel holds them too, among the program's other lines
    auto *logPage = new QWidget(m_panes);
    auto *logLayout = new QVBoxLayout(logPage);
    logLayout->setContentsMargins(0, 0, 0, 0);
    logLayout->setSpacing(2);
    m_logOn = new QCheckBox(tr("Log the PL/SQL debugger"), logPage);
    m_logOn->setObjectName(QStringLiteral("debuggerLogHere"));
    m_logOn->setToolTip(tr("Records every request, reply and change of state of the PL/SQL debugger, with the time and the thread. "
                           "Off by default; the choice is kept."));
    m_logOn->setChecked(toDebugLog::enabled());
    m_log = new QPlainTextEdit(logPage);
    m_log->setObjectName(QStringLiteral("debuggerLogLines"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(toLog::Limit);
    m_log->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_log->setFont(toEditorTheme::fixedFont());
    logLayout->addWidget(m_logOn);
    logLayout->addWidget(m_log, 1);
    m_panes->addTab(logPage, tr("Log"));
    const auto ours = [](const QString &line) { return line.contains(QLatin1String("] debugger ")); };
    {
        QStringList before;
        for (const QString &line : toLog::instance().lines())
            if (ours(line))
                before << line;
        m_log->setPlainText(before.join(QLatin1Char('\n')));
    }
    // the lines come from any thread, and are added in this one
    connect(&toLog::instance(), &toLog::lineAdded, m_log, [this, ours](const QString &line)
    {
        if (ours(line))
            m_log->appendPlainText(line);
    }, Qt::QueuedConnection);
    connect(m_logOn, &QCheckBox::toggled, this, [this](bool on)
    {
        toDebugLog::setEnabled(on);
        QSettings().setValue(QStringLiteral("Debugger/Log"), on);
        // the Logging panel has the same switch
        for (QWidget *top : QApplication::topLevelWidgets())
            for (QCheckBox *other : top->findChildren<QCheckBox*>(QStringLiteral("debuggerLog")))
                if (other->isChecked() != on)
                {
                    const QSignalBlocker quiet(other);
                    other->setChecked(on);
                }
    });
    // switched in the Logging panel meanwhile: this one shows what holds
    connect(m_panes, &QTabWidget::currentChanged, this, [this]()
    {
        const QSignalBlocker quiet(m_logOn);
        m_logOn->setChecked(toDebugLog::enabled());
    });

    auto *statusLine = new QWidget(this);
    auto *statusLayout = new QHBoxLayout(statusLine);
    statusLayout->setContentsMargins(4, 2, 4, 2);
    m_status = new QLabel(statusLine);
    m_status->setObjectName(QStringLiteral("debuggerStatus"));
    m_status->setWordWrap(false);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_status->setMinimumWidth(1);  // a long line is cut, not widening the window
    m_engine = new QLabel(statusLine);
    m_engine->setObjectName(QStringLiteral("debuggerEngine"));
    statusLayout->addWidget(m_status, 1);
    statusLayout->addWidget(m_engine);
    layout()->addWidget(statusLine);

    QSettings settings;
    splitter->restoreState(settings.value(QStringLiteral("Debugger/splitter")).toByteArray());
    connect(splitter, &QSplitter::splitterMoved, this, [splitter] { QSettings().setValue(QStringLiteral("Debugger/splitter"), splitter->saveState()); });

    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &toDebugger::tick);

    makeSession();
    // The breakpoints of the last debugger window of this connection (Toad
    // keeps them for the program's run)
    restoreBreakpoints(keptBreakpoints().value(this->connection().description(false)));
    setStatus(tr("Open a routine to debug: Debug in the PL/SQL Editor or the Schema Browser, or on a PL/SQL block in the SQL Editor (F11)."));
    updateActions();
}

toDebugger::~toDebugger()
{
    if (m_session)
    {
        QList<toDebugBreakpoint> kept;
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
            if (!m_temporary.contains(breakpoint.id))
                kept.append(breakpoint);
        keptBreakpoints().insert(connection().description(false), kept);
    }
    delete m_session;
}

QHash<QString, QList<toDebugBreakpoint>> &toDebugger::keptBreakpoints()
{
    static QHash<QString, QList<toDebugBreakpoint>> kept;
    return kept;
}

void toDebugger::restoreBreakpoints(const QList<toDebugBreakpoint> &kept)
{
    for (const toDebugBreakpoint &breakpoint : kept)
    {
        const int id = breakpoint.error > 0 ? m_session->setErrorBreakpoint(breakpoint.error)
                                            : m_session->setBreakpoint(breakpoint.unit, breakpoint.line, breakpoint.hitCount);
        if (!breakpoint.enabled)
            m_session->enableBreakpoint(id, false);
    }
    fillBreakpointList();
    markBreakpoints();
}

namespace
{
QString callbackText(const toDebugEngineJdwp::Callback &callback)
{
    return QStringLiteral("%1:%2-%3").arg(callback.host).arg(callback.firstPort).arg(callback.lastPort);
}
}

// Follow Toad debugger shortcuts where possible. Use Shift+F5 for Stop and
// Shift+F11 for Pause to avoid conflicts.
QList<toDebugger::Key> toDebugger::keys()
{
    return {
        {"debuggerRun", tr("Run the routine, asking for its parameters"), QKeySequence(Qt::Key_F11)},
        {"debuggerStepInto", tr("Step into"), QKeySequence(Qt::Key_F7)},
        {"debuggerStepOver", tr("Step over"), QKeySequence(Qt::Key_F8)},
        {"debuggerStepOut", tr("Step out"), QKeySequence(Qt::SHIFT | Qt::Key_F8)},
        {"debuggerRunToCursor", tr("Run to the cursor"), QKeySequence(Qt::Key_F4)},
        {"debuggerResume", tr("Resume a halted run"), QKeySequence(Qt::Key_F9)},
        {"debuggerPause", tr("Pause running code (JDWP)"), QKeySequence(Qt::SHIFT | Qt::Key_F11)},
        {"debuggerStop", tr("Stop the run"), QKeySequence(Qt::SHIFT | Qt::Key_F5)},
        {"debuggerBreakpoint", tr("Set or clear a breakpoint on the line"), QKeySequence(Qt::Key_F5)},
        {"debuggerWatch", tr("Add a watch"), QKeySequence(Qt::CTRL | Qt::Key_F5)},
        {"debuggerBreakExceptions", tr("Break on exceptions, on or off"), QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_X)},
    };
}

void toDebugger::makeActions()
{
    const QList<Key> known = keys();
    // The key is the one keys() lists for the action. All of them act only
    // while the keyboard is in this window (Qt::WidgetWithChildrenShortcut):
    // F4, F5 and F8 are Describe and Execute in the SQL editors.
    auto make = [this, known](const char *icon, const QString &text, const char *name, const std::function<void()> &slot) {
        auto *action = new QAction(icon ? toIcons::icon(icon) : QIcon(), text, this);
        action->setObjectName(QLatin1String(name));
        QKeySequence key;
        for (const Key &each : known)
            if (qstrcmp(each.action, name) == 0)
                key = each.key;
        if (!key.isEmpty())
        {
            action->setShortcut(key);
            action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
            action->setToolTip(QStringLiteral("%1 (%2)").arg(QString(text).remove(QLatin1Char('&')), key.toString(QKeySequence::NativeText)));
        }
        connect(action, &QAction::triggered, this, slot);
        addAction(action);
        return action;
    };
    auto step = [this](bool (toDebugSession::*request)(QString *)) -> std::function<void()> {
        return [this, request] {
            QString why;
            if (m_session && !(m_session->*request)(&why))
                setStatus(why);
            clearCurrentLine();
            updateActions();
        };
    };
    m_runAct = make("execute", tr("&Run..."), "debuggerRun", [this] { run(); });
    m_stepIntoAct = make("stepinto", tr("Step &Into"), "debuggerStepInto", step(&toDebugSession::stepInto));
    m_stepOverAct = make("stepover", tr("Step &Over"), "debuggerStepOver", step(&toDebugSession::stepOver));
    m_stepOutAct = make("returnfrom", tr("Step O&ut"), "debuggerStepOut", step(&toDebugSession::stepOut));
    m_runToCursorAct = make("executestep", tr("Run to &Cursor"), "debuggerRunToCursor", [this] { runToCursor(); });
    m_resumeAct = make("executeall", tr("Re&sume"), "debuggerResume", step(&toDebugSession::resume));
    m_stopAct = make("stop", tr("S&top"), "debuggerStop", [this] { stopRun(); });
    m_breakpointAct = make("togglebreak", tr("Toggle &Breakpoint"), "debuggerBreakpoint", [this] { toggleBreakpointAtCursor(); });
    m_watchAct = make("addwatch", tr("Add &Watch..."), "debuggerWatch", [this] { addWatch(); });
    m_commitAct = make("commit", tr("Commit"), "debuggerCommit", [this] {
        QString why;
        if (m_session && !m_session->commit(&why))
            setStatus(why);
        updateActions();
    });
    m_rollbackAct = make("rollback", tr("Rollback"), "debuggerRollback", [this] {
        QString why;
        if (m_session && !m_session->rollback(&why))
            setStatus(why);
        updateActions();
    });
    m_pauseAct = make("pause", tr("&Pause"), "debuggerPause", [this] { pauseRun(); });
    m_pauseAct->setToolTip(tr("Halt the running code at its next line (Shift+F11). Code that waits in a SQL statement halts when the statement is done."));
    m_breakExceptionsAct = make(nullptr, tr("Break on &Exceptions"), "debuggerBreakExceptions", [this] {
        QSettings().setValue(BreakOnExceptionsKey, m_breakExceptionsAct->isChecked());
        const toDebugSession::State state = m_session ? m_session->state() : toDebugSession::Idle;
        const bool running = state != toDebugSession::Idle && state != toDebugSession::Dead;
        setStatus(m_breakExceptionsAct->isChecked()
                      ? (running ? tr("Break on exceptions is on, from the next run.") : tr("Break on exceptions is on."))
                      : (running ? tr("Break on exceptions is off, from the next run.") : tr("Break on exceptions is off.")));
    });
    m_breakExceptionsAct->setCheckable(true);
    m_breakExceptionsAct->setChecked(breakOnExceptionsSetting());
    m_breakExceptionsAct->setToolTip(tr("Halt on the line that raises an exception, handled or not (Ctrl+Alt+X). A change applies from the next run; "
                                        "the errors that never halt are in Preferences, PL/SQL Debugger."));
    m_testAct = make("connect", tr("Test Debugging..."), "debuggerTest", [this] { testDebugging(); });
    m_testAct->setToolTip(tr("Test whether the database can debug this connection, say what is missing, and set where it connects back to"));
    m_commitAct->setToolTip(tr("Commit what the debug runs changed in the debugged session"));
    m_rollbackAct->setToolTip(tr("Roll back what the debug runs changed in the debugged session"));
    m_runAct->setToolTip(tr("Run the routine under the debugger, asking for its parameters (F11)"));
    m_stopAct->setToolTip(tr("End the debug run (Shift+F5). What it changed stays uncommitted in the debugged session."));

}

// The engine in use, and why: also asked at each run, since the reason can
// change while the session stays (DBMS_DEBUG by fallback, then DBMS_DEBUG
// set in Preferences: the label still said the database cannot connect back)
void toDebugger::showEngine()
{
    if (m_jdwp)
    {
        m_engine->setText(tr("Engine: JDWP"));
        m_engine->setToolTip(tr("JDWP: the database connects back to TOra for the debug run. It needs DEBUG CONNECT SESSION and a network "
                                "access control entry for 'jdwp'; Test Debugging says what is missing."));
        return;
    }
    const QString fallback = toDebugSettings::engine() == toDebugSettings::Automatic ? toDebugSettings::fallback(connection()) : QString();
    m_engine->setText(!fallback.isEmpty() ? tr("Engine: DBMS_DEBUG (the database cannot connect back)")
                      : m_dbmsChosen && toDebugSettings::engine() == toDebugSettings::Automatic ? tr("Engine: DBMS_DEBUG (chosen after a lost debug connection)")
                                                                                                : tr("Engine: DBMS_DEBUG"));
    m_engine->setToolTip(fallback.isEmpty()
                             ? tr("DBMS_DEBUG: the database's own debugging package, run over two sessions of this connection. It needs DEBUG "
                                  "CONNECT SESSION.")
                             : tr("DBMS_DEBUG is used because the database could not connect back to TOra for JDWP:\n%1\nTest Debugging "
                                  "says what is missing; a test that passes makes the debugger use JDWP again.")
                                   .arg(fallback));
}

void toDebugger::makeSession()
{
    m_jdwp = toDebugSettings::usesJdwp(connection()) && !(m_dbmsChosen && toDebugSettings::engine() == toDebugSettings::Automatic);
    m_callback = callbackText(toDebugSettings::callback(connection()));
    if (m_jdwp)
        m_session = new toDebugSession(new toDebugEngineJdwp(connection(), toDebugSettings::callback(connection())), this);
    else
        m_session = new toDebugSession(new toDebugEngineDbmsDebug(connection()), this);
    showEngine();
    connect(m_session, &toDebugSession::stateChanged, this, [this](toDebugSession::State state, toDebugSession::State) {
        if (state == toDebugSession::Running || state == toDebugSession::Starting || state == toDebugSession::Stopping)
            m_tick.start();
        else
            m_tick.stop();
        if (state == toDebugSession::Dead)
            setStatus(tr("The debugged session did not answer and was given up. Run starts a new one."));
        updateActions();
    });
    connect(m_session, &toDebugSession::refused, this, [this](const QString &request, const QString &why) {
        setStatus(tr("%1: %2").arg(request, why));
    });
    connect(m_session, &toDebugSession::stopped, this, &toDebugger::halted);
    connect(m_session, &toDebugSession::finished, this, &toDebugger::ended);
    connect(m_session, &toDebugSession::stack, this, &toDebugger::showStack);
    connect(m_session, &toDebugSession::variables, this, &toDebugger::showVariables);
    connect(m_session, &toDebugSession::children, this, &toDebugger::showChildren);
    connect(m_session, &toDebugSession::evaluated, this, &toDebugger::showEvaluated);
    connect(m_session, &toDebugSession::valueSet, this, &toDebugger::showValueSet);
    connect(m_session, &toDebugSession::requestFailed, this, [this](const QString &request, const QString &why) {
        if (!m_hoverName.isEmpty())
        {
            // A word under the mouse that is not a name the code knows: no tooltip, no message
            m_hoverName.clear();
            readDone();
            return;
        }
        setStatus(tr("%1 failed: %2").arg(request, why));
        readDone();
    });
    connect(m_session, &toDebugSession::output, this, [this](const QStringList &lines) {
        for (const QString &line : lines)
            m_output->appendPlainText(line);
    });
    connect(m_session, &toDebugSession::handled, this, [this](const QString &error, const toDebugUnit &unit, int line) {
        // Said with the next halt or end, and kept in Output
        m_handled = tr("%1 handled at line %2").arg(error).arg(line);
        if (!(unit == m_unit) && !unit.name.isEmpty())
            m_handled = tr("%1 handled at line %2 of %3").arg(error).arg(line).arg(titleOf(unit));
        m_output->appendPlainText(QStringLiteral("--- ") + m_handled);
    });
    connect(m_session, &toDebugSession::transactionEnded, this, [this](bool commit, const QString &error) {
        if (error.isEmpty())
        {
            m_uncommitted = false;
            setStatus(commit ? tr("Committed in the debugged session.") : tr("Rolled back in the debugged session."));
        }
        else
            setStatus(tr("%1 failed: %2").arg(commit ? tr("Commit") : tr("Rollback"), error));
        updateActions();
        if (m_closeAfter)
        {
            m_closeAfter = false;
            if (error.isEmpty())
                // through the workspace, which takes the tab away with the window
                QTimer::singleShot(0, this, [this] { toWorkSpaceSingle::Instance().closeToolWidget(this); });
        }
    });
    connect(m_session, &toDebugSession::runningSql, this, [this](const QString &what) { setStatus(what); });
    connect(m_session, &toDebugSession::breakpointSet, this, [this](int, int) {
        fillBreakpointList();
        markBreakpoints();
    });
    connect(m_session, &toDebugSession::breakpointFailed, this, [this](int id, const QString &why) {
        if (m_temporary.contains(id))
        {
            // Said even when the run halts elsewhere
            const toDebugEntry entry = m_temporary.value(id);
            m_output->appendPlainText(tr("--- The entry point %1 (line %2) could not be set: %3").arg(entry.routine).arg(entry.line).arg(why));
            setStatus(tr("The entry point %1 could not be set: %2").arg(entry.routine, why));
            return;
        }
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
            if (breakpoint.id == id)
                setStatus(tr("Breakpoint at %1 line %2: %3").arg(titleOf(breakpoint.unit)).arg(breakpoint.line).arg(why));
        fillBreakpointList();
    });
}

void toDebugger::updateActions()
{
    const toDebugSession::State state = m_session ? m_session->state() : toDebugSession::Dead;
    const bool free = m_session && m_session->busyWith().isEmpty();
    const bool paused = state == toDebugSession::Paused && free;
    m_runAct->setEnabled(!m_launching && (state == toDebugSession::Idle || state == toDebugSession::Dead));
    for (QAction *action : {m_stepIntoAct, m_stepOverAct, m_stepOutAct, m_runToCursorAct, m_resumeAct})
        action->setEnabled(paused);
    // The run itself is the request in progress: Pause is not held back by it
    m_pauseAct->setEnabled(state == toDebugSession::Running && m_session->canPause());
    m_pauseAct->setVisible(m_session && m_session->canPause());
    // Preferences may have changed it
    if (m_breakExceptionsAct->isChecked() != breakOnExceptionsSetting())
    {
        const QSignalBlocker quiet(m_breakExceptionsAct);
        m_breakExceptionsAct->setChecked(breakOnExceptionsSetting());
    }
    m_testAct->setEnabled(!m_launching && (state == toDebugSession::Idle || state == toDebugSession::Dead));
    m_stopAct->setEnabled(state == toDebugSession::Starting || state == toDebugSession::Running || state == toDebugSession::Paused
                          || state == toDebugSession::Stopping);
    m_breakpointAct->setEnabled(m_session != nullptr);
    m_commitAct->setEnabled(state == toDebugSession::Idle && free && m_uncommitted);
    m_rollbackAct->setEnabled(state == toDebugSession::Idle && free && m_uncommitted);
}

void toDebugger::setStatus(const QString &text)
{
    // One line: the whole text is in the tooltip (and errors in the Output tab)
    m_lastStatus = text;
    const QString line = text.section(QLatin1Char('\n'), 0, 0).trimmed();
    m_status->setText(line);
    m_status->setToolTip(line == text.trimmed() ? QString() : text.trimmed());
}

void toDebugger::tick()
{
    if (!m_session)
        return;
    const int seconds = m_session->busySeconds();
    switch (m_session->state())
    {
    case toDebugSession::Starting:
    case toDebugSession::Running:
        // Two seconds without an answer: the target is most likely in SQL,
        // where no engine can halt it (docs/DEBUGGER-PLAN.md, "Long-running SQL")
        m_status->setText(seconds < 2 ? tr("Waiting for the database... (%1 s)").arg(seconds)
                                      : tr("Running SQL in the debugged session (%1 s)").arg(seconds));
        break;
    case toDebugSession::Stopping:
        m_status->setText(tr("Stopping... (%1 s)").arg(seconds));
        break;
    default:
        break;
    }
}

void toDebugger::pauseRun()
{
    QString why;
    if (m_session && !m_session->pause(&why))
        setStatus(why);
    else
        setStatus(tr("Pausing at the next line..."));
    updateActions();
}

void toDebugger::remakeSession()
{
    QList<toDebugBreakpoint> kept;
    if (m_session)
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
            if (!m_temporary.contains(breakpoint.id))
                kept.append(breakpoint);
    const bool armed = !m_temporary.isEmpty();
    m_temporary.clear();
    delete m_session;
    m_session = nullptr;
    makeSession();
    restoreBreakpoints(kept);
    // A block's run started again on the other engine halts where it would have
    if (armed)
        armEntries();
    updateActions();
}

void toDebugger::testDebugging()
{
    if (m_session && m_session->state() != toDebugSession::Idle && m_session->state() != toDebugSession::Dead)
        return;
    toDebugTestDialog dialog(connection(), this);
    toQuestion::exec(&dialog);
    m_dbmsChosen = false;
    // What the test found, or a changed address, is used from the next run on
    if (!m_session || m_session->state() == toDebugSession::Idle || m_session->state() == toDebugSession::Dead)
        if (!m_uncommitted)
            remakeSession();
}

bool toDebugger::sessionOutdated() const
{
    if (!m_session || m_session->state() != toDebugSession::Idle || m_uncommitted)
        return false;
    const bool jdwp = toDebugSettings::usesJdwp(connection()) && !(m_dbmsChosen && toDebugSettings::engine() == toDebugSettings::Automatic);
    return jdwp != m_jdwp || (jdwp && m_callback != callbackText(toDebugSettings::callback(connection())));
}

bool toDebugger::start(const toDebugCall &call, QString *why)
{
    if (!m_session || m_session->state() == toDebugSession::Dead || sessionOutdated())
        remakeSession();
    else
        showEngine();
    m_lastCall = call;
    QString refused;
    m_outputNoted = false;
    const bool started = m_session->start(call, &refused);
    if (!started)
        setStatus(refused);
    else
        setStatus(tr("Waiting for the database... (0 s)"));
    if (why)
        *why = refused;
    m_tick.start();
    updateActions();
    return started;
}

void toDebugger::fallBack(const toDebugOutcome &outcome)
{
    QString error = outcome.error.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed();
    if (error.isEmpty())
        error = tr("the database could not connect back to TOra");
    toDebugSettings::setFallback(connection(), error);
    m_output->appendPlainText(tr("--- The database could not connect back to TOra for JDWP: %1").arg(outcome.error.trimmed()));
    if (!outcome.hint.isEmpty())
        m_output->appendPlainText(outcome.hint);
    m_output->appendPlainText(tr("--- The run goes on with DBMS_DEBUG. Test Debugging tests the connection again."));
    remakeSession();
    QString why;
    if (start(m_lastCall, &why))
        setStatus(tr("The database could not connect back to TOra (%1): running with DBMS_DEBUG. Test Debugging says what is missing.")
                      .arg(error.section(QLatin1Char(':'), 0, 0)));
}

void toDebugger::stopRun()
{
    if (!m_session)
        return;
    if (m_session->state() == toDebugSession::Running && m_session->busySeconds() >= 2)
    {
        QMessageBox question(QMessageBox::Question, tr("Stop"),
                             tr("The debugged session is running a SQL statement. Stop cancels that statement and ends the debug run. "
                                "What the run changed so far stays uncommitted in the debugged session."),
                             QMessageBox::NoButton, this);
        QPushButton *stop = question.addButton(tr("Stop"), QMessageBox::AcceptRole);
        question.addButton(tr("Keep Waiting"), QMessageBox::RejectRole);
        question.exec();
        if (question.clickedButton() != stop)
            return;
    }
    m_session->stop();
    m_tick.start();
    updateActions();
}

void toDebugger::slotWindowActivated(toToolWidget *)
{
}

void toDebugger::closeEvent(QCloseEvent *event)
{
    // Own boxes with names (the smoke test answers them), never the system's
    // (macOS): the buttons say what they do
    auto ask = [this](const char *name, const QString &text) {
        auto *box = new QMessageBox(QMessageBox::Question, tr("Close the PL/SQL Debugger"), text, QMessageBox::NoButton, this);
        box->setObjectName(QLatin1String(name));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
        box->setOptions(QMessageBox::Option::DontUseNativeDialog);
#endif
        return box;
    };
    if (m_session && m_session->state() != toDebugSession::Idle && m_session->state() != toDebugSession::Dead)
    {
        std::unique_ptr<QMessageBox> box(ask("debuggerCloseRunning", tr("A debug run is not over. Closing ends it, and what it changed is rolled back.")));
        QPushButton *close = box->addButton(tr("End the Run and Close"), QMessageBox::AcceptRole);
        toQuestion::destroys(close);
        box->addButton(QMessageBox::Cancel);
        box->setDefaultButton(QMessageBox::Cancel);
        box->exec();
        if (box->clickedButton() != close)
        {
            event->ignore();
            return;
        }
    }
    else if (m_session && m_uncommitted)
    {
        std::unique_ptr<QMessageBox> box(ask("debuggerCloseUncommitted", tr("The debug runs made changes in the debugged session that are not committed. Commit them, or roll them back, before closing?")));
        QPushButton *commit = box->addButton(tr("Commit"), QMessageBox::AcceptRole);
        QPushButton *rollback = box->addButton(tr("Roll Back"), QMessageBox::DestructiveRole);
        box->addButton(QMessageBox::Cancel);
        box->setDefaultButton(QMessageBox::Cancel);
        box->exec();
        if (box->clickedButton() == commit)
        {
            // Closed when the commit is done
            QString why;
            if (m_session->commit(&why))
                m_closeAfter = true;
            else
                setStatus(why);
            event->ignore();
            return;
        }
        if (box->clickedButton() != rollback)
        {
            event->ignore();
            return;
        }
        // Rolled back by the close (the engine's shutdown)
    }
    toToolWidget::closeEvent(event);
}

void toDebugger::readDependents(QObject *context, toConnection &connection, const toDebugUnit &unit, std::function<void(const QStringList &)> then)
{
    toConnection *on = &connection;
    // taken here, before the thread exists: the work borrows later
    const toConnectionUse use = toConnectionUse::ifOpen(connection);
    if (!use.held())
        return;
    inBackground<QStringList>(
        context, [on, use, unit] {
            toTestBarrier::at("debugger.background"); return rows(*on, SQLDependents, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name) << toQValue(unit.owner) << toQValue(unit.name)); },
        [then](const QStringList &dependents, const QString &) { then(dependents); });
}

bool toDebugger::askCompileForDebug(QWidget *parent, toConnection &connection, const toDebugUnit &unit, bool editorText, const QStringList &dependents)
{
    if (const toAssistantPermissions permissions = toAssistantPermissions::of(connection); permissions.production())
    {
        if (QMessageBox::warning(parent, tr("Compile for debugging"),
                                 (permissions.known ? tr("%1 is a connection marked Production. Compiling changes the stored unit for everybody who uses it. Go on?")
                                                    : tr("The type of %1 is not set, so TOra treats it as Production. Compiling changes the stored unit for everybody who uses it. Go on?"))
                                     .arg(connection.description(false)),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
            return false;
    }
    QString named = dependents.mid(0, 10).join(QStringLiteral(", "));
    if (dependents.size() > 10)
        named += tr(" and more");
    const QString what = editorText ? tr("The text in the editor is not the one compiled in the database, so the lines the debugger shows would not match the code that runs.")
                                    : tr("%1 was not compiled with debug information: the debugger cannot halt in it or read its variables.").arg(titleOf(unit));
    QMessageBox question(QMessageBox::Warning, tr("Compile for debugging"),
                         what + QStringLiteral("\n\n")
                             + tr("Compiling %1 with debug information changes the stored unit:\n"
                                  "- every session using it loses the state it holds (package variables, open cursors): "
                                  "its next call fails once with ORA-04068;\n"
                                  "- units that depend on it are invalidated and compile again at their next use%2;\n"
                                  "- the compile waits while another session runs the unit, and others wait for it.\n\n"
                                  "On a database other people work on, do this only where that is acceptable.")
                                 .arg(titleOf(unit), named.isEmpty() ? QString() : tr(" (%1)").arg(named)),
                         QMessageBox::Ok | QMessageBox::Cancel, parent);
    question.button(QMessageBox::Ok)->setText(tr("Compile with Debug Information and Continue"));
    question.setDefaultButton(QMessageBox::Cancel);
    question.setObjectName(QStringLiteral("debuggerCompileQuestion"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
    // Qt's own box everywhere: macOS's dialog cannot be answered by the
    // smoke test, and shows the list of consequences less clearly
    question.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
    return question.exec() == QMessageBox::Ok;
}

void toDebugger::debug(const toDebugUnit &unit, const QString &routine, int line, bool checkDebugInfo)
{
    if (m_launching)
    {
        setStatus(tr("Another debug run is being prepared: answer or cancel it first."));
        return;
    }
    m_blockMode = false;
    m_unit = unit;
    m_routine = routine;
    m_routineGiven = !routine.isEmpty();
    if (checkDebugInfo)
    {
        // Compiled with debug information? Asked off this thread, and the
        // compile, if the user wants it, too
        toConnection *connection = &this->connection();
        const toConnectionUse use = toConnectionUse::ifOpen(*connection);
        if (!use.held())
            return;
        // Held while it asks and compiles; a run may go on meanwhile
        m_launching = true;
        const int launch = ++m_launch;
        updateActions();
        inBackground<QStringList>(
            this,
            [connection, use, unit] {
                toTestBarrier::at("debugger.background");
                QStringList found = rows(*connection, SQLWithoutDebug, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name));
                if (!found.isEmpty())
                {
                    // What depends on it, for the question: after a line that marks the start
                    found.append(QString());
                    found += rows(*connection, SQLDependents, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name) << toQValue(unit.owner) << toQValue(unit.name));
                }
                return found;
            },
            [this, unit, routine, line, connection, use, launch](const QStringList &found, const QString &problem) {
                if (!launchCurrent(launch))
                    return;
                if (!problem.isEmpty() || found.isEmpty())
                {
                    endLaunch();
                    debug(unit, routine, line, false);
                    return;
                }
                const QStringList dependents = found.mid(found.indexOf(QString()) + 1);
                if (!askCompileForDebug(this, *connection, unit, false, dependents))
                {
                    endLaunch();
                    debug(unit, routine, line, false);
                    setStatus(tr("%1 has no debug information: the debugger cannot halt in it or read its variables.").arg(titleOf(unit)));
                    return;
                }
                setStatus(tr("Compiling %1 with debug information...").arg(titleOf(unit)));
                inBackground<QString>(
                    this,
                    [connection, use, unit] {
                        toConnectionSubLoan loan(*connection);
                        toQuery query(loan, compileForDebug(unit), toQueryParams());
                        query.eof();
                        // Oracle's notice on a compile that left errors
                        return toRemarksMessage(query.remarks());
                    },
                    [this, unit, routine, line, launch](const QString &remarked, const QString &problem) {
                        if (!launchCurrent(launch))
                            return;
                        endLaunch();
                        debug(unit, routine, line, false);
                        if (!problem.isEmpty())
                            setStatus(tr("The compile failed: %1").arg(problem));
                        else if (remarked.contains(QLatin1String("ORA-24344")))
                            setStatus(tr("%1 compiled with errors: fix them in the PL/SQL Editor first.").arg(titleOf(unit)));
                        else if (!remarked.isEmpty())
                            setStatus(tr("%1 compiled for debugging. %2").arg(titleOf(unit), remarked));
                        else
                            setStatus(tr("%1 compiled with debug information. Set breakpoints in the margin, then Run (F11).").arg(titleOf(unit)));
                    });
            });
        return;
    }
    // A package's breakpoints go in its body: opened with the specification, and shown
    if (unit.type == QLatin1String("PACKAGE"))
    {
        const toDebugUnit body{unit.owner, unit.name, QStringLiteral("PACKAGE BODY")};
        loadSource(unit, [this, body] { loadSource(body, [this, body] { editorFor(body, true); }); });
        setStatus(tr("%1: set breakpoints in the margin, then Run (F11).").arg(titleOf(unit)));
        updateActions();
        return;
    }
    loadSource(unit, [this, unit, line] {
        if (toDebugText *editor = editorFor(unit, true))
            if (line > 0)
            {
                editor->setCursorPosition(line - 1, 0);
                editor->ensureLineVisible(line - 1);
            }
    });
    setStatus(tr("%1: set breakpoints in the margin, then Run (F11).").arg(titleOf(unit)));
    updateActions();
}

bool toDebugger::beginLaunch()
{
    if (m_launching)
    {
        setStatus(tr("Another debug run is being prepared: answer or cancel it first."));
        return false;
    }
    if (m_session && m_session->state() != toDebugSession::Idle && m_session->state() != toDebugSession::Dead)
    {
        setStatus(tr("A debug run is not over: Stop it first."));
        return false;
    }
    m_launching = true;
    ++m_launch;
    updateActions();
    return true;
}

void toDebugger::endLaunch()
{
    m_launching = false;
    updateActions();
}

bool toDebugger::debugBlock(const toDebugCall &call)
{
    if (!beginLaunch())
        return false;
    m_blockMode = true;
    m_blockCall = call;
    m_unit = toDebugUnit();
    m_routine.clear();
    m_entries.clear();
    loadSource(toDebugUnit(), [this] { editorFor(toDebugUnit(), true); });
    setStatus(tr("Looking up the stored routines the block calls..."));
    planBlock(call, m_launch, false);
    return true;
}

void toDebugger::planBlock(const toDebugCall &call, int launch, bool asked)
{
    toConnection *connection = &this->connection();
    const toConnectionUse use = toConnectionUse::ifOpen(*connection);
    if (!use.held())
    {
        endLaunch();
        return;
    }
    inBackground<BlockPlan>(
        this,
        [connection, use, call] {
            toTestBarrier::at("debugger.background");
            const BlockPlan plan = planOf(*connection, call);
            // (a test changes a unit here, between the check and the run)
            toTestBarrier::at("debugger.blockplanned");
            return plan;
        },
        [this, call, launch, asked](const BlockPlan &plan, const QString &problem) {
            if (!launchCurrent(launch))
                return;
            if (!problem.isEmpty())
            {
                // Nothing runs: the user sees why and may try again
                endLaunch();
                m_output->appendPlainText(tr("--- The routines the block calls could not be looked up: %1").arg(problem));
                setStatus(tr("The routines the block calls could not be looked up: %1").arg(problem));
                return;
            }
            QList<toDebugUnit> compile;
            QStringList named;
            for (const BlockRoutine &routine : plan.routines)
                if (!routine.ready && !routine.maintained)
                {
                    toDebugUnit unit = routine.unit;
                    if (unit.type == QLatin1String("PACKAGE BODY"))
                        unit.type = QStringLiteral("PACKAGE");
                    if (!compile.contains(unit))
                    {
                        compile.append(unit);
                        named.append(titleOf(unit));
                    }
                }
            if (!asked && !compile.isEmpty())
            {
                const toAssistantPermissions permissions = toAssistantPermissions::of(this->connection());
                if (permissions.production()
                    && QMessageBox::warning(this, tr("Compile for debugging"),
                                            (permissions.known ? tr("%1 is a connection marked Production. Compiling changes the stored units for everybody who uses them. Go on?")
                                                               : tr("The type of %1 is not set, so TOra treats it as Production. Compiling changes the stored units for everybody who uses them. Go on?"))
                                                .arg(this->connection().description(false)),
                                            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes)
                {
                    planBlock(call, launch, true);
                    return;
                }
                QMessageBox question(QMessageBox::Warning, tr("Compile for debugging"),
                                     tr("The block calls units compiled without debug information: the run cannot halt in them or read their variables.\n\n%1\n\n"
                                        "Compiling them with debug information changes the stored units:\n"
                                        "- every session using one loses the state it holds (package variables, open cursors): "
                                        "its next call fails once with ORA-04068;\n"
                                        "- units that depend on them are invalidated and compile again at their next use;\n"
                                        "- the compile waits while another session runs the unit, and others wait for it.\n\n"
                                        "Units the block calls only through other units are not listed. "
                                        "On a database other people work on, compile only where that is acceptable.")
                                         .arg(named.join(QLatin1Char('\n'))),
                                     QMessageBox::NoButton, this);
                question.setObjectName(QStringLiteral("debuggerBlockCompileQuestion"));
                QPushButton *yes = question.addButton(tr("Compile with Debug Information and Continue"), QMessageBox::AcceptRole);
                QPushButton *without = question.addButton(tr("Run Without Compiling"), QMessageBox::NoRole);
                question.addButton(QMessageBox::Cancel);
                question.setDefaultButton(QMessageBox::Cancel);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
                question.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
                question.exec();
                if (question.clickedButton() == without)
                {
                    planBlock(call, launch, true);
                    return;
                }
                if (question.clickedButton() != yes)
                {
                    endLaunch();
                    setStatus(tr("The block was not run."));
                    return;
                }
                setStatus(tr("Compiling with debug information: %1...").arg(named.join(QStringLiteral(", "))));
                toConnection *on = &this->connection();
                const toConnectionUse use = toConnectionUse::ifOpen(*on);
                if (!use.held())
                {
                    endLaunch();
                    return;
                }
                inBackground<QStringList>(
                    this,
                    [on, use, compile] {
                        QStringList failed;
                        for (const toDebugUnit &unit : compile)
                        {
                            try
                            {
                                toConnectionSubLoan loan(*on);
                                toQuery query(loan, compileForDebug(unit), toQueryParams());
                                query.eof();
                            }
                            catch (const QString &error)
                            {
                                failed.append(tr("%1: %2").arg(titleOf(unit), error.trimmed().section(QLatin1Char('\n'), 0, 0)));
                            }
                        }
                        return failed;
                    },
                    [this, call, launch](const QStringList &failed, const QString &) {
                        if (!launchCurrent(launch))
                            return;
                        for (const QString &line : failed)
                            m_output->appendPlainText(tr("--- Not compiled with debug information: %1").arg(line));
                        planBlock(call, launch, true);
                    });
                return;
            }

            // Where the run halts: the header lines of the routines seen with debug information now
            QList<toDebugEntry> entries;
            QStringList without;
            for (const BlockRoutine &routine : plan.routines)
            {
                if (!routine.ready)
                {
                    without.append(tr("%1 has no debug information").arg(routine.shown));
                    continue;
                }
                if (routine.lines.isEmpty())
                {
                    without.append(tr("%1: %2").arg(routine.shown, routine.note));
                    continue;
                }
                for (int line : routine.lines)
                    entries.append({routine.unit, line, routine.shown});
            }
            for (const QString &line : std::as_const(without))
                m_output->appendPlainText(QStringLiteral("--- ") + line + QLatin1Char('.'));
            if (entries.isEmpty())
            {
                const QString why = plan.routines.isEmpty() ? tr("The block calls no stored routine that TOra can find.")
                                                            : tr("No stored routine the block calls can halt: %1.").arg(without.join(QStringLiteral("; ")));
                QMessageBox question(QMessageBox::Question, tr("Debug the Block"),
                                     why + QStringLiteral("\n\n")
                                         + tr("Run Anyway runs the whole block to its end, with what it changes, once; its output and bind values are shown."),
                                     QMessageBox::NoButton, this);
                question.setObjectName(QStringLiteral("debuggerNothingHalts"));
                QPushButton *anyway = question.addButton(tr("Run Anyway"), QMessageBox::AcceptRole);
                question.addButton(QMessageBox::Cancel);
                question.setDefaultButton(QMessageBox::Cancel);
#if QT_VERSION >= QT_VERSION_CHECK(6, 6, 0)
                question.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
                question.exec();
                if (question.clickedButton() != anyway)
                {
                    endLaunch();
                    setStatus(tr("The block was not run."));
                    return;
                }
            }
            startBlock(call, entries);
        });
}

void toDebugger::startBlock(const toDebugCall &given, const QList<toDebugEntry> &entries)
{
    // From here the session holds the run, and refuses another itself
    endLaunch();
    m_blockCall = given;
    if (!m_session || m_session->state() == toDebugSession::Dead || sessionOutdated())
        remakeSession();
    disarmEntries();
    m_entries = entries;
    armEntries();
    m_haltedThisRun = false;
    m_resultNames.clear();
    QStringList where;
    for (const toDebugEntry &entry : entries)
        where.append(tr("%1 (line %2)").arg(entry.routine).arg(entry.line));
    m_output->appendPlainText(entries.isEmpty() ? tr("--- Debug run of the block from the SQL Editor; nothing to halt on")
                                                : tr("--- Debug run of the block from the SQL Editor; halts on entry to %1").arg(where.join(QStringLiteral(", "))));
    m_frames.clear();
    m_stack->clear();
    m_variables->clear();
    m_valueItems.clear();
    toDebugCall call = given;
    call.breakOnExceptions = breakOnExceptions();
    call.ignoredErrors = ignoredErrors();
    if (!start(call))
        disarmEntries();
}

void toDebugger::armEntries()
{
    if (!m_session)
        return;
    for (const toDebugEntry &entry : std::as_const(m_entries))
    {
        // One of the user's own on that line that halts at its first hit does
        // the entry's work and stays as it is; a disabled one, or one that
        // waits for a later hit, gets a temporary one beside it
        bool taken = false;
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
            taken = taken || (breakpoint.unit == entry.unit && breakpoint.line == entry.line && breakpoint.error <= 0 && breakpoint.enabled
                              && breakpoint.hitCount <= 1);
        if (!taken)
            m_temporary.insert(m_session->setBreakpoint(entry.unit, entry.line), entry);
    }
}

void toDebugger::disarmEntries()
{
    if (m_session)
        for (auto at = m_temporary.cbegin(); at != m_temporary.cend(); ++at)
            m_session->clearBreakpoint(at.key());
    m_temporary.clear();
}

void toDebugger::run()
{
    if (m_blockMode)
    {
        debugBlock(m_blockCall);
        return;
    }
    if (m_unit.name.isEmpty())
    {
        setStatus(tr("Open a routine to debug first: Debug in the PL/SQL Editor or the Schema Browser, or on a PL/SQL block in the SQL Editor."));
        return;
    }
    // A new session, with the breakpoints the user had set: after one was
    // given up, and when Preferences now name the other engine
    if (!m_session || m_session->state() == toDebugSession::Dead || sessionOutdated())
        remakeSession();
    if (!beginLaunch())
        return;
    const int launch = m_launch;
    setStatus(tr("Reading the parameters of %1...").arg(m_routine.isEmpty() ? titleOf(m_unit) : m_routine));
    const toDebugUnit unit = m_unit;
    QPointer<toDebugger> self(this);
    toConnection *connection = &this->connection();
    const bool packaged = unit.type.startsWith(QLatin1String("PACKAGE"));
    // Run in the window asks which routine of a package to call (Toad), the
    // one the cursor is in offered first, else the last one called; a routine
    // named by Debug in the editor or the browser is called at once
    QString offered;
    if (packaged && !m_routineGiven)
    {
        offered = routineAtCursor();
        if (offered.isEmpty())
            offered = m_routine;
        m_routine.clear();
    }
    m_routineGiven = false;
    const QString wanted = m_routine;
    // The package's routines when none was named, else the routine's overloads
    inBackground<QPair<QStringList, QList<toDebugRoutine>>>(
        this,
        [connection, unit, wanted, packaged] {
            QPair<QStringList, QList<toDebugRoutine>> found;
            if (packaged)
                found.first = rows(*connection, SQLPackageRoutines, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name));
            // A routine the package does not offer (one nested in another) is not called
            if (!packaged || found.first.contains(wanted))
            {
                toConnectionSubLoan loan(*connection);
                found.second = toDebugRoutines(loan, unit.owner, packaged ? unit.name : QString(), packaged ? wanted : unit.name);
            }
            return found;
        },
        [this, unit, packaged, offered, launch](const QPair<QStringList, QList<toDebugRoutine>> &found, const QString &problem) {
            if (!launchCurrent(launch))
                return;
            // the questions below are modal; the run starts, or nothing does
            endLaunch();
            if (!problem.isEmpty())
            {
                setStatus(tr("The parameters could not be read: %1").arg(problem));
                return;
            }
            if (packaged && !found.first.contains(m_routine))
                m_routine.clear();
            if (packaged && m_routine.isEmpty())
            {
                if (found.first.isEmpty())
                {
                    setStatus(tr("%1 has no routine to call.").arg(titleOf(unit)));
                    return;
                }
                QInputDialog chooser(this);
                chooser.setObjectName(QStringLiteral("debuggerRoutineChooser"));
                chooser.setWindowTitle(tr("Debug %1").arg(unit.text()));
                chooser.setLabelText(tr("Routine of %1 to call:").arg(unit.text()));
                chooser.setComboBoxItems(found.first);
                chooser.setComboBoxEditable(false);
                chooser.setTextValue(found.first.contains(offered) ? offered : found.first.first());
                if (chooser.exec() != QDialog::Accepted)
                {
                    setStatus(QString());
                    return;
                }
                m_routine = chooser.textValue();
                m_routineGiven = true;
                run();
                return;
            }
            toDebugCallDialog dialog(found.second, this);
            if (dialog.exec() != QDialog::Accepted)
            {
                setStatus(QString());
                return;
            }
            m_resultNames = dialog.resultNames();
            m_output->appendPlainText(tr("--- Debug run of %1").arg(toDebugCallDialog::routineText(found.second.value(0))));
            m_frames.clear();
            m_stack->clear();
            m_variables->clear();
            m_valueItems.clear();
            QString why;
            toDebugCall call = dialog.call();
            call.breakOnExceptions = breakOnExceptions();
            call.ignoredErrors = ignoredErrors();
            start(call, &why);
        });
}

toDebugText *toDebugger::editorFor(const toDebugUnit &unit, bool show)
{
    toDebugText *editor = m_editorOf.value(keyOf(unit));
    if (editor && show)
        m_editors->setCurrentWidget(editor);
    return editor;
}

void toDebugger::loadSource(const toDebugUnit &unit, std::function<void()> then)
{
    if (unit.name.isEmpty() && m_blockMode && !m_blockCall.source.isEmpty())
    {
        // The block of the SQL Editor: its text comes with the call
        toDebugText *editor = m_editorOf.value(keyOf(unit));
        if (!editor)
        {
            editor = new toDebugText(m_editors);
            editor->setObjectName(QStringLiteral("debuggerBlockSource"));
            editor->setReadOnly(true);
            editor->setProperty("debugUnit", QVariant::fromValue(unit));
            connect(editor, &toDebugText::breakpointClicked, this, [this, unit](int line) { editorClicked(unit, line); });
            editor->viewport()->installEventFilter(this);
            m_editorOf.insert(keyOf(unit), editor);
            m_editors->addTab(editor, tr("Block"));
        }
        if (editor->text() != m_blockCall.source)
        {
            editor->setReadOnly(false);
            editor->setText(m_blockCall.source);
            editor->setReadOnly(true);
        }
        if (then)
            then();
        return;
    }
    if (unit.name.isEmpty() || unit.type.isEmpty())
    {
        if (then)
            then();
        return;
    }
    if (m_editorOf.contains(keyOf(unit)))
    {
        if (then)
            then();
        return;
    }
    toConnection *connection = &this->connection();
    inBackground<QStringList>(
        this, [connection, unit] { return rows(*connection, SQLSource, toQueryParams() << toQValue(unit.owner) << toQValue(unit.name) << toQValue(unit.type)); },
        [this, unit, then](const QStringList &lines, const QString &problem) {
            if (!m_editorOf.contains(keyOf(unit)))
            {
                auto *editor = new toDebugText(m_editors);
                editor->setObjectName(QStringLiteral("debuggerSource"));
                editor->setText(problem.isEmpty() ? lines.join(QString()) : tr("-- The source could not be read: %1").arg(problem));
                editor->setReadOnly(true);
                editor->setProperty("debugUnit", QVariant::fromValue(unit));
                connect(editor, &toDebugText::breakpointClicked, this, [this, unit](int line) { editorClicked(unit, line); });
                editor->viewport()->installEventFilter(this);
                m_editorOf.insert(keyOf(unit), editor);
                m_editors->addTab(editor, titleOf(unit));
                markBreakpoints();
            }
            if (then)
                then();
        });
}

void toDebugger::clearCurrentLine()
{
    if (m_current)
        m_current->setCurrentDebugLine(-1);
    m_current = nullptr;
}

void toDebugger::showLine(const toDebugUnit &unit, int line)
{
    loadSource(unit, [this, unit, line] {
        clearCurrentLine();
        if (toDebugText *editor = editorFor(unit, true))
        {
            editor->setCurrentDebugLine(line - 1);
            editor->ensureLineVisible(line - 1);
            m_current = editor;
        }
    });
}

void toDebugger::editorClicked(const toDebugUnit &unit, int line)
{
    if (!m_session)
        return;
    if (unit.name.isEmpty())
    {
        setStatus(tr("Breakpoints go in the stored routines the block calls; it halts on entry to them."));
        return;
    }
    for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
        if (breakpoint.unit == unit && breakpoint.line == line)
        {
            m_session->clearBreakpoint(breakpoint.id);
            fillBreakpointList();
            markBreakpoints();
            return;
        }
    m_session->setBreakpoint(unit, line);
    fillBreakpointList();
    markBreakpoints();
}

void toDebugger::toggleBreakpointAtCursor()
{
    auto *editor = qobject_cast<toDebugText *>(m_editors->currentWidget());
    if (!editor)
        return;
    int line = 0, column = 0;
    editor->getCursorPosition(&line, &column);
    editorClicked(editor->property("debugUnit").value<toDebugUnit>(), line + 1);
}

QString toDebugger::routineAtCursor() const
{
    // The routine of the package the cursor of the source in front is in
    auto *editor = qobject_cast<toDebugText *>(m_editors->currentWidget());
    if (!editor)
        return QString();
    const toDebugUnit unit = editor->property("debugUnit").value<toDebugUnit>();
    if (unit.owner != m_unit.owner || unit.name != m_unit.name)
        return QString();
    int line = 0, column = 0;
    editor->getCursorPosition(&line, &column);
    const QString routine = toDebugScopeAt(editor->text(), line + 1).routine;
    return routine.isEmpty() ? QString() : toDebugNormalName(routine);
}

void toDebugger::runToCursor()
{
    auto *editor = qobject_cast<toDebugText *>(m_editors->currentWidget());
    if (!editor || !m_session)
        return;
    int line = 0, column = 0;
    editor->getCursorPosition(&line, &column);
    QString why;
    if (!m_session->runTo(editor->property("debugUnit").value<toDebugUnit>(), line + 1, &why))
        setStatus(why);
    clearCurrentLine();
    updateActions();
}

namespace
{
    // the rows of a tree as text, those under an open row with them
    QJsonArray rowsOf(const QTreeWidget *tree, const QTreeWidgetItem *under, int depth, int &left)
    {
        QJsonArray rows;
        const int count = under ? under->childCount() : tree->topLevelItemCount();
        for (int i = 0; i < count && left > 0; ++i)
        {
            const QTreeWidgetItem *item = under ? under->child(i) : tree->topLevelItem(i);
            QJsonObject row;
            for (int column = 0; column < tree->columnCount(); ++column)
                if (!item->text(column).isEmpty())
                    row.insert(tree->headerItem()->text(column).toLower(), item->text(column));
            --left;
            if (item->childCount() > 0 && item->isExpanded() && depth < 4)
                row.insert("parts", rowsOf(tree, item, depth + 1, left));
            else if (item->childCount() > 0)
                row.insert("has_parts", true);
            rows << row;
        }
        return rows;
    }
}

QJsonObject toDebugger::state() const
{
    QJsonObject said { { "status", m_status ? m_status->text() : QString() }, { "engine", m_engine ? m_engine->text() : QString() } };
    const toDebugSession::State now = m_session ? m_session->state() : toDebugSession::Dead;
    said.insert("run", now == toDebugSession::Paused ? "halted" : now == toDebugSession::Idle ? "no run" : now == toDebugSession::Dead ? "no session" : "running");
    if (!m_frames.isEmpty() && now == toDebugSession::Paused)
    {
        const toDebugFrame &at = m_frames.at(qBound(0, m_frame, int(m_frames.size()) - 1));
        said.insert("unit", at.unit.name.isEmpty() ? QString("the anonymous block") : at.unit.text());
        if (!at.unit.type.isEmpty())
            said.insert("unit_type", at.unit.type);
        said.insert("line", at.line);
    }
    int left = 300;
    said.insert("stack", rowsOf(m_stack, nullptr, 0, left));
    said.insert("variables", rowsOf(m_variables, nullptr, 0, left));
    said.insert("watches", rowsOf(m_watches, nullptr, 0, left));
    if (left <= 0)
        said.insert("note", "more rows than are given here");
    QJsonArray breakpoints;
    if (m_session)
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
        {
            QJsonObject each { { "on", breakpoint.enabled } };
            if (breakpoint.error > 0)
                each.insert("on_error", oraText(breakpoint.error));
            else
            {
                each.insert("unit", breakpoint.unit.text());
                each.insert("unit_type", breakpoint.unit.type);
                each.insert("line", breakpoint.line);
            }
            if (m_temporary.contains(breakpoint.id))
                each.insert("halt_on_entry_of_this_run", m_temporary.value(breakpoint.id).routine);
            breakpoints << each;
        }
    said.insert("breakpoints", breakpoints);
    const QString output = m_output ? m_output->toPlainText() : QString();
    said.insert("output", output.size() > 8000 ? QString("... ") + output.right(8000) : output);
    // the debugger's log, when the user has it on: the Log tab's last lines
    if (toDebugLog::enabled() && m_log)
    {
        // enough to see what the engine did last; the whole of it is on the screen
        QStringList lines = m_log->toPlainText().split('\n', Qt::SkipEmptyParts).mid(0);
        if (lines.size() > 20)
            lines = lines.mid(lines.size() - 20);
        for (QString &line : lines)
            if (line.size() > 160)
                line = line.left(160) + QString::fromUtf8("\u2026");
        said.insert("log", QJsonArray::fromStringList(lines));
    }
    else
        said.insert("log", "off: the user switches it on in the Log tab");
    if (m_uncommitted)
        said.insert("uncommitted", "the last run left changes that are not committed in the debugged session: Commit and Rollback there are the user's");
    return said;
}

QString toDebugger::breakpointAt(toDebugUnit unit, int line, bool on)
{
    if (!m_session)
        return "the debugger has no session";
    if (line < 1)
        return "give the line, counted from 1";
    if (unit.type.isEmpty())
    {
        // by the sources that are loaded: the unit's body before its specification
        QList<toDebugUnit> known;
        for (auto at = m_editorOf.cbegin(); at != m_editorOf.cend(); ++at)
        {
            const toDebugUnit loaded = at.value()->property("debugUnit").value<toDebugUnit>();
            if (loaded.name.compare(unit.name, Qt::CaseInsensitive) == 0
                    && (unit.owner.isEmpty() || loaded.owner.compare(unit.owner, Qt::CaseInsensitive) == 0))
                known << loaded;
        }
        for (const toDebugUnit &each : std::as_const(known))
            if (unit.type.isEmpty() || each.type.endsWith("BODY"))
                unit = each;
        if (unit.type.isEmpty())
            return QString("the source of %1 is not loaded here: give its type too (PROCEDURE, FUNCTION, PACKAGE BODY, TYPE BODY, TRIGGER)").arg(unit.text());
    }
    if (unit.owner.isEmpty())
        unit.owner = connection().user().toUpper();
    for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
        if (breakpoint.error == 0 && breakpoint.line == line && breakpoint.unit.type == unit.type
                && breakpoint.unit.name.compare(unit.name, Qt::CaseInsensitive) == 0
                && breakpoint.unit.owner.compare(unit.owner, Qt::CaseInsensitive) == 0)
        {
            if (on)
            {
                m_session->enableBreakpoint(breakpoint.id, true);
                fillBreakpointList();
                markBreakpoints();
                return QString();
            }
            m_session->clearBreakpoint(breakpoint.id);
            m_temporary.remove(breakpoint.id);
            fillBreakpointList();
            markBreakpoints();
            return QString();
        }
    if (!on)
        return QString("there is no breakpoint at %1 line %2").arg(unit.text()).arg(line);
    m_session->setBreakpoint(unit, line);
    return QString();
}

int toDebugger::entryHalts(bool on)
{
    if (m_session)
        for (auto at = m_temporary.cbegin(); at != m_temporary.cend(); ++at)
            m_session->enableBreakpoint(at.key(), on);
    fillBreakpointList();
    markBreakpoints();
    return int(m_temporary.size());
}

void toDebugger::markBreakpoints()
{
    QMap<QString, QPair<QList<int>, QList<int>>> marks;
    if (m_session)
        for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
        {
            if (m_temporary.contains(breakpoint.id))
                continue;
            auto &lines = marks[keyOf(breakpoint.unit)];
            (breakpoint.enabled ? lines.first : lines.second).append(breakpoint.line);
        }
    for (auto at = m_editorOf.cbegin(); at != m_editorOf.cend(); ++at)
        at.value()->setBreakpointLines(marks.value(at.key()).first, marks.value(at.key()).second);
}

void toDebugger::fillBreakpointList()
{
    QSignalBlocker quiet(m_breakpoints);
    m_breakpoints->clear();
    if (!m_session)
        return;
    for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
    {
        // the halts on entry to what a run calls are listed too: they can be switched off or removed
        const bool entry = m_temporary.contains(breakpoint.id);
        auto *item = breakpoint.error > 0 ? new QTreeWidgetItem(m_breakpoints, {tr("Break on %1").arg(oraText(breakpoint.error)), QString(), QString()})
                                          : new QTreeWidgetItem(m_breakpoints, {titleOf(breakpoint.unit), QString::number(breakpoint.line), QString()});
        item->setData(0, Qt::UserRole, breakpoint.id);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(0, breakpoint.enabled ? Qt::Checked : Qt::Unchecked);
        item->setText(2, entry ? (breakpoint.enabled ? tr("on entry, this run") : tr("on entry, off")) : breakpoint.enabled ? tr("on") : tr("off"));
        if (entry)
            item->setToolTip(2, tr("The run halts each time it enters %1. Untick it, or remove it, to let the run go on.").arg(m_temporary.value(breakpoint.id).routine));
    }
    m_breakpoints->resizeColumnToContents(0);
    m_breakpoints->resizeColumnToContents(1);
}

void toDebugger::addErrorBreakpoint()
{
    if (!m_session)
        return;
    QInputDialog ask(this);
    ask.setObjectName(QStringLiteral("debuggerErrorBreakpointNumber"));
    ask.setWindowTitle(tr("Break on an Error"));
    ask.setLabelText(tr("Halt wherever this error is raised (an ORA number, as 1476 or ORA-01476):"));
    if (ask.exec() != QDialog::Accepted)
        return;
    const int number = oraNumber(ask.textValue());
    if (!number)
    {
        setStatus(tr("\"%1\" is not an ORA number.").arg(ask.textValue()));
        return;
    }
    for (const toDebugBreakpoint &breakpoint : m_session->breakpoints())
        if (breakpoint.error == number)
            return;
    m_session->setErrorBreakpoint(number);
    fillBreakpointList();
}

void toDebugger::addWatch()
{
    QString name;
    if (auto *editor = qobject_cast<toDebugText *>(m_editors->currentWidget()))
        name = editor->hasSelectedText() ? editor->selectedText() : editor->wordAtPosition(editor->SendScintilla(QsciScintillaBase::SCI_GETCURRENTPOS));
    bool given = false;
    name = QInputDialog::getText(this, tr("Add Watch"), tr("Name to read at each halt (a variable, parameter, record field or package.variable):"), QLineEdit::Normal, name.trimmed(), &given);
    if (!given || name.trimmed().isEmpty())
        return;
    auto *item = new QTreeWidgetItem(m_watches, {name.trimmed(), QString(), QString()});
    item->setData(0, Qt::UserRole, name.trimmed());
    m_panes->setCurrentWidget(m_watches);
    if (m_session && m_session->state() == toDebugSession::Paused && m_session->busyWith().isEmpty())
        readAfterHalt();
}

void toDebugger::halted(const toDebugStop &stop)
{
    m_tick.stop();
    m_haltedThisRun = true;
    QString why;
    switch (stop.reason)
    {
    case toDebugStop::Breakpoint:
        why = m_temporary.contains(stop.breakpoint) ? tr("On entry to %1").arg(m_temporary.value(stop.breakpoint).routine) : tr("At a breakpoint");
        break;
    case toDebugStop::Exception:
        // (a message of several lines, as ORA-00001's with its details, in one)
        why = tr("Exception: %1").arg(QString(stop.exception).replace(QLatin1Char('\n'), QLatin1String("; ")));
        break;
    case toDebugStop::Pause:
        why = tr("Paused");
        break;
    case toDebugStop::Step:
        why = tr("Halted");
        break;
    }
    const QString at = tr("%1 in %2, line %3").arg(why, stop.unit.name.isEmpty() ? tr("the anonymous block") : titleOf(stop.unit)).arg(stop.line);
    setStatus(m_handled.isEmpty() ? at : m_handled + QStringLiteral("; ") + at);
    m_handled.clear();
    // On 26ai, JDWP cannot read DBMS_OUTPUT at a breakpoint. Explain this once
    // per run in the output pane.
    if (m_jdwp && !m_outputNoted)
    {
        m_outputNoted = true;
        m_output->appendPlainText(tr("--- DBMS_OUTPUT of this run is shown when it ends: the database gives a JDWP debugger no way to it at a halt. "
                                     "With the engine DBMS_DEBUG (Preferences, PL/SQL Debugger) it is shown at each halt."));
    }
    showLine(stop.unit, stop.line);
    m_frame = 0;
    // Nothing of the last halt stays on show while this one's values are read
    m_stack->clear();
    m_variables->clear();
    m_valueItems.clear();
    for (int index = 0; index < m_watches->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem *item = m_watches->topLevelItem(index);
        qDeleteAll(item->takeChildren());
        item->setText(1, QString());
        item->setText(2, QString());
    }
    readAfterHalt();
    updateActions();
}

void toDebugger::readAfterHalt()
{
    // One request at a time: each read is sent when the one before is answered
    m_reads.clear();
    m_reads.append([this] { return m_session->requestStack(); });
    m_reads.append([this] { return m_session->requestVariables(m_frame); });
    for (int index = 0; index < m_watches->topLevelItemCount(); ++index)
    {
        const QString name = m_watches->topLevelItem(index)->data(0, Qt::UserRole).toString();
        m_reads.append([this, name] { return m_session->evaluate(m_frame, name); });
    }
    if (m_readingNow.isEmpty())
        nextRead();
}

void toDebugger::nextRead()
{
    m_readingNow.clear();
    while (!m_reads.isEmpty() && m_session && m_session->state() == toDebugSession::Paused)
    {
        const std::function<bool()> read = m_reads.takeFirst();
        if (read())
        {
            m_readingNow = m_session->busyWith();
            break;
        }
    }
    updateActions();
}

void toDebugger::readDone()
{
    if (!m_readingNow.isEmpty())
        nextRead();
    else
        updateActions();
}

void toDebugger::showStack(const QList<toDebugFrame> &frames)
{
    m_frames = frames;
    QSignalBlocker quiet(m_stack);
    m_stack->clear();
    for (const toDebugFrame &frame : frames)
    {
        auto *item = new QTreeWidgetItem(m_stack, {frame.routine.isEmpty() ? titleOf(frame.unit) : frame.routine, QString::number(frame.line),
                                                   frame.unit.name.isEmpty() ? tr("anonymous block") : titleOf(frame.unit)});
        item->setData(0, Qt::UserRole, frame.index);
        if (!frame.hasSource)
            item->setToolTip(0, tr("No source: wrapped, or compiled without debug information"));
        if (frame.index == m_frame)
            item->setSelected(true);
    }
    readDone();
}

namespace
{
// The whole value of a row of the Variables or Watches, as the engine gave it
const int WholeValue = Qt::UserRole + 4;

// A value in its row: one line whatever it holds (as Toad), a line break
// drawn as a mark, and the whole of it in the tooltip, above what the
// engine notes about it
void showValue(QTreeWidgetItem *item, const toDebugValue &value, const QString &hint)
{
    const QString whole = value.isNull ? QStringLiteral("NULL") : value.text;
    QString line = whole;
    line.replace(QLatin1String("\r\n"), QLatin1String("\n")).replace(QLatin1Char('\r'), QLatin1Char('\n'));
    const bool lines = line.contains(QLatin1Char('\n'));
    line.replace(QLatin1Char('\n'), QChar(0x21B5));
    item->setText(1, line);
    item->setData(1, WholeValue, whole);
    QStringList tip;
    if (lines)
    {
        // A tooltip of a thousand lines covers the screen
        QStringList shown = whole.left(4000).split(QLatin1Char('\n'));
        if (shown.size() > 30 || whole.size() > 4000)
        {
            shown = shown.mid(0, 30);
            shown.append(QString(QChar(0x2026)));
        }
        tip.append(shown.join(QLatin1Char('\n')));
    }
    if (!value.note.isEmpty())
        tip.append(value.note);
    else if (!hint.isEmpty())
        tip.append(hint);
    item->setToolTip(1, tip.join(QLatin1Char('\n')));
    item->setToolTip(2, value.note);
}
}

QTreeWidgetItem *toDebugger::valueItem(const toDebugValue &value, QTreeWidgetItem *into, QTreeWidget *tree)
{
    auto *item = into ? new QTreeWidgetItem(into) : new QTreeWidgetItem(tree);
    item->setText(0, value.name);
    showValue(item, value, value.changeable ? tr("Double-click to change") : QString());
    item->setText(2, value.type);
    item->setData(0, Qt::UserRole + 1, value.id);
    item->setData(0, Qt::UserRole + 2, value.changeable);
    if (value.isNull || !value.available)
    {
        QFont font = item->font(1);
        font.setItalic(true);
        item->setFont(1, font);
        item->setForeground(1, tree->palette().color(QPalette::Disabled, QPalette::Text));
    }
    if (value.hasChildren)
    {
        item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
        item->setData(0, Qt::UserRole + 3, true);  // its children are not read yet
    }
    m_valueItems.insert(value.id, item);
    return item;
}

void toDebugger::showVariables(int frame, const QList<toDebugValue> &values)
{
    if (frame == m_frame)
    {
        m_variables->clear();
        m_valueItems.clear();
        for (const toDebugValue &value : values)
            valueItem(value, nullptr, m_variables);
        m_variables->resizeColumnToContents(0);
        m_variables->resizeColumnToContents(1);
    }
    readDone();
}

void toDebugger::showChildren(qint64 variable, const QList<toDebugValue> &values)
{
    if (QTreeWidgetItem *item = m_valueItems.value(variable))
    {
        qDeleteAll(item->takeChildren());
        item->setData(0, Qt::UserRole + 3, false);
        for (const toDebugValue &value : values)
            valueItem(value, item, item->treeWidget());
        if (values.isEmpty())
            item->setChildIndicatorPolicy(QTreeWidgetItem::DontShowIndicator);
    }
    readDone();
}

void toDebugger::showEvaluated(int, const QString &name, const toDebugValue &value)
{
    if (!m_hoverName.isEmpty() && name == m_hoverName)
    {
        m_hoverName.clear();
        if (value.available)
            QToolTip::showText(m_hoverAt, QStringLiteral("%1 = %2").arg(name, value.isNull ? QStringLiteral("NULL") : value.text)
                                              + (value.note.isEmpty() ? QString() : QLatin1Char('\n') + value.note), m_editors);
        readDone();
        return;
    }
    for (int index = 0; index < m_watches->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem *item = m_watches->topLevelItem(index);
        if (item->data(0, Qt::UserRole).toString() != name)
            continue;
        qDeleteAll(item->takeChildren());
        showValue(item, value, QString());
        item->setText(2, value.type);
        item->setData(0, Qt::UserRole + 1, value.id);
        item->setData(0, Qt::UserRole + 2, value.changeable);
        if (!value.available)
            item->setToolTip(1, value.text);
        if (value.hasChildren)
        {
            item->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            item->setData(0, Qt::UserRole + 3, true);
            m_watches->setRootIsDecorated(true);
        }
        m_valueItems.insert(value.id, item);
    }
    readDone();
}

void toDebugger::showValueSet(qint64 variable, const toDebugValue &value)
{
    if (QTreeWidgetItem *item = m_valueItems.value(variable))
        showValue(item, value, item->data(0, Qt::UserRole + 2).toBool() ? tr("Double-click to change") : QString());
    readDone();
}

void toDebugger::frameChosen()
{
    const QList<QTreeWidgetItem *> chosen = m_stack->selectedItems();
    if (chosen.isEmpty())
        return;
    const int frame = chosen.first()->data(0, Qt::UserRole).toInt();
    for (const toDebugFrame &each : std::as_const(m_frames))
        if (each.index == frame && !each.unit.name.isEmpty())
            loadSource(each.unit, [this, each] {
                if (toDebugText *editor = editorFor(each.unit, true))
                {
                    editor->setCursorPosition(each.line - 1, 0);
                    editor->ensureLineVisible(each.line - 1);
                }
            });
    if (frame == m_frame)
        return;
    m_frame = frame;
    m_reads.clear();
    m_reads.append([this] { return m_session->requestVariables(m_frame); });
    for (int index = 0; index < m_watches->topLevelItemCount(); ++index)
    {
        const QString name = m_watches->topLevelItem(index)->data(0, Qt::UserRole).toString();
        m_reads.append([this, name] { return m_session->evaluate(m_frame, name); });
    }
    if (m_readingNow.isEmpty())
        nextRead();
}

void toDebugger::variableExpanded(QTreeWidgetItem *item)
{
    if (!item->data(0, Qt::UserRole + 3).toBool() || !m_session)
        return;
    const qint64 id = item->data(0, Qt::UserRole + 1).toLongLong();
    m_reads.append([this, id] { return m_session->requestChildren(id); });
    if (m_readingNow.isEmpty())
        nextRead();
}

void toDebugger::variableActivated(QTreeWidgetItem *item, int)
{
    if (!item->data(0, Qt::UserRole + 2).toBool() || !m_session || m_session->state() != toDebugSession::Paused)
        return;
    bool given = false;
    const QString whole = item->data(1, WholeValue).toString();
    const QString text = QInputDialog::getText(this, tr("Change Value"), tr("New value of %1 (as PL/SQL writes a literal: 'text', 12.5, TRUE, NULL):").arg(item->text(0)),
                                               QLineEdit::Normal, whole == QLatin1String("NULL") ? QString() : whole, &given);
    if (!given)
        return;
    const qint64 id = item->data(0, Qt::UserRole + 1).toLongLong();
    m_reads.append([this, id, text] { return m_session->setValue(id, text); });
    if (m_readingNow.isEmpty())
        nextRead();
}

void toDebugger::ended(const toDebugOutcome &outcome)
{
    m_tick.stop();
    m_reads.clear();
    m_readingNow.clear();
    clearCurrentLine();
    // Nothing of the last halt stays on show as if the run were still there
    m_frames.clear();
    m_stack->clear();
    m_variables->clear();
    m_valueItems.clear();
    for (int index = 0; index < m_watches->topLevelItemCount(); ++index)
    {
        QTreeWidgetItem *item = m_watches->topLevelItem(index);
        qDeleteAll(item->takeChildren());
        item->setText(1, QString());
        item->setText(2, QString());
    }
    m_uncommitted = outcome.uncommitted;
    // Started again by itself only when the call was never sent: code that
    // may have run, in part or whole, is run again by the user alone
    if (outcome.kind == toDebugOutcome::EngineLost && outcome.callbackFailed && !outcome.callRan && m_jdwp
        && toDebugSettings::engine() == toDebugSettings::Automatic)
    {
        // The call has not run. Not from inside the session's own signal:
        // the session is replaced
        setStatus(tr("The database could not connect back to TOra: starting the run with DBMS_DEBUG..."));
        QPointer<toDebugger> self(this);
        QTimer::singleShot(0, this, [self, outcome] {
            if (self)
                self->fallBack(outcome);
        });
        return;
    }
    QString said;
    switch (outcome.kind)
    {
    case toDebugOutcome::Completed:
        said = tr("The run completed.");
        break;
    case toDebugOutcome::Failed:
    {
        // The error whole in the Output tab, where it can be copied; one line here
        const QString error = outcome.error.trimmed();
        const QString code = error.section(QLatin1Char('\n'), 0, 0).section(QLatin1Char(':'), 0, 0).trimmed();
        said = outcome.line > 0 ? tr("The run ended with %1 at line %2.").arg(code).arg(outcome.line) : tr("The run ended with %1.").arg(code);
        m_output->appendPlainText(QStringLiteral("--- ") + said);
        m_output->appendPlainText(error);
        m_panes->setCurrentWidget(m_output);
        if (!outcome.unit.name.isEmpty() && outcome.line > 0)
            showLine(outcome.unit, outcome.line);
        break;
    }
    case toDebugOutcome::Stopped:
        said = tr("Stopped by the user.");
        break;
    case toDebugOutcome::EngineLost:
        said = tr("The debugger lost its connection: %1").arg(outcome.error);
        break;
    case toDebugOutcome::Abandoned:
        said = tr("The debugged session did not answer and was given up.");
        break;
    }
    if (!outcome.hint.isEmpty())
        said += QLatin1Char(' ') + outcome.hint;
    // A block's run that never halted says where it was to: a call not taken, or a
    // unit that lost its debug information. Never run again for it
    if (m_blockMode && !m_entries.isEmpty() && !m_haltedThisRun && (outcome.kind == toDebugOutcome::Completed || outcome.kind == toDebugOutcome::Failed))
    {
        QStringList where;
        for (const toDebugEntry &entry : std::as_const(m_entries))
            where.append(tr("%1 (line %2)").arg(entry.routine).arg(entry.line));
        const QString missed = tr("The block ran without stopping. Expected entry points: %1.").arg(where.join(QStringLiteral(", ")));
        m_output->appendPlainText(QStringLiteral("--- ") + missed);
        said = missed + QLatin1Char(' ') + said;
    }
    disarmEntries();
    if (m_uncommitted)
        said += QLatin1Char(' ') + tr("The debugged session holds uncommitted changes: Commit or Rollback.");
    if (outcome.kind != toDebugOutcome::Failed)
        m_output->appendPlainText(QStringLiteral("--- ") + said);
    if (!m_handled.isEmpty())
        said = m_handled + QStringLiteral("; ") + said;
    m_handled.clear();
    for (const toDebugResult &result : outcome.results)
        m_output->appendPlainText(QStringLiteral("    %1 = %2").arg(m_resultNames.value(result.name, result.name), result.isNull ? QStringLiteral("NULL") : result.text));
    if (outcome.kind == toDebugOutcome::Completed && !outcome.results.isEmpty())
        m_panes->setCurrentWidget(m_output);
    setStatus(said);
    updateActions();
    if (outcome.kind == toDebugOutcome::EngineLost && outcome.callRan && m_jdwp)
    {
        QPointer<toDebugger> self(this);
        QTimer::singleShot(0, this, [self, outcome] {
            if (self)
                self->lostWhileRunning(outcome);
        });
    }
}

void toDebugger::lostWhileRunning(const toDebugOutcome &outcome)
{
    const bool offer = toDebugSettings::engine() == toDebugSettings::Automatic;
    QMessageBox question(QMessageBox::Warning, tr("PL/SQL Debugger"),
                         tr("The debug connection to the database was lost while the routine was running:\n%1\n\n"
                            "The routine may have run in part or to its end. %2\n\n"
                            "Nothing is run again by itself.%3")
                             .arg(outcome.error.trimmed(),
                                  outcome.uncommitted ? tr("What it changed is still uncommitted in the debugged session: Commit or Rollback.")
                                                      : tr("The debugged session was closed: what the routine had changed and not committed itself is rolled back."),
                                  offer ? tr(" DBMS_DEBUG needs no connection back from the database, and is then used in this window until Test Debugging is run.")
                                        : QString()),
                         QMessageBox::NoButton, this);
    question.setObjectName(QStringLiteral("debuggerLostQuestion"));
    QPushButton *again = offer ? question.addButton(tr("Run Again with DBMS_DEBUG"), QMessageBox::AcceptRole) : nullptr;
    question.addButton(QMessageBox::Close);
    question.setDefaultButton(QMessageBox::Close);
    question.exec();
    if (!again || question.clickedButton() != again)
        return;
    if (!m_session || (m_session->state() != toDebugSession::Idle && m_session->state() != toDebugSession::Dead) || m_uncommitted)
    {
        setStatus(tr("Commit or roll back what the run changed first, then Run."));
        return;
    }
    m_dbmsChosen = true;
    remakeSession();
    start(m_lastCall);
}

bool toDebugger::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::ToolTip)
        return toToolWidget::eventFilter(watched, event);
    auto *editor = qobject_cast<toDebugText *>(watched->parent());
    auto *help = static_cast<QHelpEvent *>(event);
    if (!editor || !m_session || m_session->state() != toDebugSession::Paused)
        return false;
    // The name under the mouse, with what is joined to it by dots (pkg.variable, record.field)
    const long position = editor->SendScintilla(QsciScintillaBase::SCI_POSITIONFROMPOINTCLOSE, help->pos().x(), help->pos().y());
    if (position < 0)
    {
        QToolTip::hideText();
        return true;
    }
    int line = 0, index = 0;
    editor->lineIndexFromPosition(int(position), &line, &index);
    const QString text = editor->text(line);
    auto isName = [](QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_') || c == QLatin1Char('$') || c == QLatin1Char('#') || c == QLatin1Char('.'); };
    // index counts bytes of UTF-8: near enough for names, which are ASCII as a rule
    int start = qMin(index, int(text.size()));
    int end = start;
    while (start > 0 && isName(text.at(start - 1)))
        --start;
    while (end < text.size() && isName(text.at(end)))
        ++end;
    const QString name = text.mid(start, end - start).trimmed();
    if (name.isEmpty() || !name.at(0).isLetter())
    {
        QToolTip::hideText();
        return true;
    }
    // A value the Variables tab already holds is shown at once
    for (int item = 0; item < m_variables->topLevelItemCount(); ++item)
        if (m_variables->topLevelItem(item)->text(0).compare(name, Qt::CaseInsensitive) == 0)
        {
            QToolTip::showText(help->globalPos(), QStringLiteral("%1 = %2").arg(name, m_variables->topLevelItem(item)->data(1, WholeValue).toString()), editor);
            return true;
        }
    // Else read, if the engine is free: one request at a time
    if (m_session->busyWith().isEmpty() && m_readingNow.isEmpty() && name.compare(m_hoverName, Qt::CaseInsensitive) != 0)
    {
        m_hoverName = name;
        m_hoverAt = help->globalPos();
        m_reads.append([this, name] { return m_session->evaluate(m_frame, name); });
        nextRead();
    }
    return true;
}
