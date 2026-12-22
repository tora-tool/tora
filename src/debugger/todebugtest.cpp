// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toeditortheme.h"
#include "debugger/todebugtest.h"

#include "core/toconnection.h"
#include "debugger/todebugenginedbmsdebug.h"
#include "debugger/todebugenginejdwp.h"
#include "debugger/todebugsession.h"
#include "debugger/todebugsettings.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

toDebugTestDialog::toDebugTestDialog(toConnection &connection, QWidget *parent)
    : QDialog(parent)
    , m_connection(connection)
{
    setObjectName(QStringLiteral("toDebugTestDialog"));
    setWindowTitle(tr("Test Debugging: %1").arg(connection.description(false)));
    auto *layout = new QVBoxLayout(this);
    auto *about = new QLabel(tr("The debugger works best when the database can open a network connection back to this computer (JDWP). "
                                "Where it cannot, TOra debugs with DBMS_DEBUG, which needs no such connection but cannot pause running code."),
                             this);
    about->setWordWrap(true);
    layout->addWidget(about);

    const toDebugEngineJdwp::Callback callback = toDebugSettings::callback(connection);
    auto *form = new QFormLayout;
    m_host = new QLineEdit(callback.host, this);
    m_host->setObjectName(QStringLiteral("debugTestHost"));
    m_host->setPlaceholderText(tr("the address the database sees this computer as"));
    m_host->setToolTip(tr("The address or name of this computer as the database server reaches it. Leave empty unless a VPN, a tunnel or "
                          "address translation is in between."));
    form->addRow(tr("Address the database connects to:"), m_host);
    auto *ports = new QHBoxLayout;
    m_firstPort = new QSpinBox(this);
    m_firstPort->setObjectName(QStringLiteral("debugTestFirstPort"));
    m_lastPort = new QSpinBox(this);
    m_lastPort->setObjectName(QStringLiteral("debugTestLastPort"));
    for (QSpinBox *port : {m_firstPort, m_lastPort})
    {
        port->setRange(0, 65535);
        port->setSpecialValueText(tr("any free"));
    }
    m_firstPort->setValue(callback.firstPort);
    m_lastPort->setValue(callback.lastPort);
    m_firstPort->setToolTip(tr("The port TOra listens on for the database. A range lets several debug sessions run at once; a firewall "
                               "needs to let exactly these in."));
    m_lastPort->setToolTip(m_firstPort->toolTip());
    ports->addWidget(m_firstPort);
    ports->addWidget(new QLabel(tr("to"), this));
    ports->addWidget(m_lastPort);
    ports->addStretch(1);
    form->addRow(tr("Ports:"), ports);
    m_own = new QCheckBox(tr("For this connection only (others use Preferences, PL/SQL Debugger)"), this);
    m_own->setObjectName(QStringLiteral("debugTestOwn"));
    m_own->setChecked(toDebugSettings::hasOwnCallback(connection));
    form->addRow(QString(), m_own);
    layout->addLayout(form);

    m_result = new QPlainTextEdit(this);
    m_result->setObjectName(QStringLiteral("debugTestResult"));
    m_result->setReadOnly(true);
    m_result->setFont(toEditorTheme::fixedFont());
    m_result->setMinimumSize(640, 280);
    layout->addWidget(m_result, 1);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_test = buttons->addButton(tr("Test"), QDialogButtonBox::ActionRole);
    m_test->setObjectName(QStringLiteral("debugTestRun"));
    m_test->setDefault(true);
    layout->addWidget(buttons);
    connect(m_test, &QPushButton::clicked, this, &toDebugTestDialog::test);
    connect(buttons, &QDialogButtonBox::rejected, this, [this] {
        save();
        accept();
    });

    // A connection a firewall drops without an answer leaves the database
    // waiting: that is said, and the test ended
    m_slow = new QTimer(this);
    m_slow->setSingleShot(true);
    m_slow->setInterval(30000);
    connect(m_slow, &QTimer::timeout, this, [this] {
        if (!m_probe)
            return;
        say(tr("    No answer after 30 seconds: the database is still trying to connect. A firewall on this computer or on the way "
               "is most likely holding the connection back without refusing it. Ending the attempt...\n    %1")
                .arg(toDebugEngineJdwp::firewallHint()));
        m_probe->stop();
    });

    const QString fallback = toDebugSettings::fallback(connection);
    if (!fallback.isEmpty())
        say(tr("This connection debugs with DBMS_DEBUG, because the database could not connect back the last time:\n    %1\n"
               "A test that passes makes it use JDWP again.\n")
                .arg(fallback));
}

toDebugTestDialog::~toDebugTestDialog()
{
    delete m_probe;
}

void toDebugTestDialog::say(const QString &line)
{
    m_result->appendPlainText(line);
}

void toDebugTestDialog::save()
{
    toDebugEngineJdwp::Callback callback;
    callback.host = m_host->text().trimmed();
    callback.firstPort = quint16(m_firstPort->value());
    callback.lastPort = quint16(qMax(m_firstPort->value(), m_lastPort->value()));
    if (m_own->isChecked())
        toDebugSettings::setOwnCallback(m_connection, true, callback);
    else
    {
        toDebugSettings::setOwnCallback(m_connection, false);
        toDebugSettings::setCallback(callback);
    }
}

void toDebugTestDialog::test()
{
    if (m_probe)
        return;
    save();
    m_result->clear();
    m_jdwpWorks = m_dbmsWorks = false;
    m_test->setEnabled(false);
    probe(true);
}

void toDebugTestDialog::probe(bool jdwp)
{
    const toDebugEngineJdwp::Callback callback = toDebugSettings::callback(m_connection);
    if (jdwp)
    {
        say(tr("JDWP: the database connects to %1, port %2")
                .arg(callback.host.isEmpty() ? tr("this computer as it sees it") : callback.host,
                     callback.firstPort == 0 ? tr("any free")
                                             : callback.firstPort == callback.lastPort ? QString::number(callback.firstPort)
                                                                                       : tr("%1 to %2").arg(callback.firstPort).arg(callback.lastPort)));
        m_probe = new toDebugSession(new toDebugEngineJdwp(m_connection, callback), this);
    }
    else
    {
        say(tr("DBMS_DEBUG: two sessions of this connection"));
        m_probe = new toDebugSession(new toDebugEngineDbmsDebug(m_connection), this);
    }
    connect(m_probe, &toDebugSession::finished, this, [this, jdwp](const toDebugOutcome &outcome) {
        // Not from inside the session's own signal
        QTimer::singleShot(0, this, [this, jdwp, outcome] { probed(jdwp, outcome); });
    });
    toDebugCall nothing;
    nothing.text = QStringLiteral("begin\n  null;\nend;");
    QString why;
    if (!m_probe->start(nothing, &why))
    {
        toDebugOutcome outcome;
        outcome.kind = toDebugOutcome::EngineLost;
        outcome.error = why;
        QTimer::singleShot(0, this, [this, jdwp, outcome] { probed(jdwp, outcome); });
        return;
    }
    m_slow->start();
}

void toDebugTestDialog::probed(bool jdwp, const toDebugOutcome &outcome)
{
    m_slow->stop();
    delete m_probe;
    m_probe = nullptr;
    const bool works = outcome.kind == toDebugOutcome::Completed;
    if (works)
        say(tr("    works."));
    else
    {
        QString error = outcome.error.trimmed();
        if (error.isEmpty())
            error = outcome.kind == toDebugOutcome::Stopped ? tr("the attempt was ended") : tr("no answer");
        say(tr("    does not work: %1").arg(error.replace(QLatin1Char('\n'), QLatin1String("\n    "))));
        if (!outcome.hint.isEmpty())
            say(QStringLiteral("    ") + QString(outcome.hint).replace(QLatin1Char('\n'), QLatin1String("\n    ")));
    }
    if (jdwp)
    {
        m_jdwpWorks = works;
        // What the debugger does from now on when it may choose
        toDebugSettings::setFallback(m_connection, works ? QString() : outcome.error.trimmed().isEmpty() ? tr("the database could not connect back to TOra") : outcome.error.trimmed().section(QLatin1Char('\n'), 0, 0).trimmed());
        say(QString());
        probe(false);
        return;
    }
    m_dbmsWorks = works;
    say(QString());
    const toDebugSettings::Engine engine = toDebugSettings::engine();
    if (m_jdwpWorks && engine != toDebugSettings::DbmsDebug)
        say(tr("The debugger uses JDWP for this connection."));
    else if (m_dbmsWorks && engine != toDebugSettings::Jdwp)
        say(m_jdwpWorks ? tr("The debugger uses DBMS_DEBUG for this connection, as set in Preferences, PL/SQL Debugger.")
                        : tr("The debugger uses DBMS_DEBUG for this connection: stepping, breakpoints and values work; running code cannot be paused."));
    else if (m_jdwpWorks || m_dbmsWorks)
        say(tr("The engine set in Preferences, PL/SQL Debugger does not work for this connection; the other one does. \"JDWP, or DBMS_DEBUG where the database cannot connect back\" there uses it."));
    else
        say(tr("Neither engine works for this connection: see above for what is missing."));
    m_test->setEnabled(true);
}
