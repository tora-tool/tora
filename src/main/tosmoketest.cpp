// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toquestion.h"
#include "main/tosmoketest.h"
#include "tools/todescribe.h"
#include "tools/toinvalid.h"
#include "docklets/toquerymodel.h"
#include "core/tolook.h"
#include "core/tomainwindow.h"
#include "widgets/toglobalsetting.h"
#include "tools/tostorage.h"
#include "tools/tofilesize.h"
#include "tools/toimportassist.h"
#include "tools/toimportdata.h"
#include "tools/toimportpending.h"
#include "tools/toimportengine.h"
#include "core/topasswordstore.h"
#include "core/tosavedpasswords.h"
#include "core/topolicy.h"
#include "main/toconnectionexport.h"
#include "core/toglobalconfiguration.h"
#include "core/toeditortheme.h"
#include <cmath>
#include <QToolBar>
#include <QProgressDialog>
#include <QTemporaryDir>
#include <QTreeView>
#include <QRadioButton>
#include <QProxyStyle>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QSpinBox>
#include <QtGui/QStandardItemModel>
#include <QtCore/QXmlStreamReader>
#include <QtWidgets/QTreeView>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include "core/toxlsxwriter.h"
#include "main/tometadataindexdialog.h"
#include "widgets/tohelp.h"
#include "widgets/toabout.h"
#include "main/topreferences.h"
#include "main/tonewconnection.h"
#include "core/tofilemenu.h"
#include "core/toeditmenu.h"
#include "widgets/toresultlistformat.h"
#include "core/toconnectionmodel.h"

#include "assistant/toassistantlog.h"
#include "assistant/toassistantlogview.h"
#include "assistant/toassistantgui.h"
#include "assistant/toassistantsession.h"
#include "tools/toresultplan.h"
#include "tools/tosgastatement.h"
#include "tools/tooraclecluster.h"
#include "core/tooraclefacts.h"
#include "core/toconnectionlife.h"
#include <QtCore/QSemaphore>
#include "widgets/toresultcombo.h"
#include "core/toeventquery.h"
#include "core/todbaviews.h"
#include "tools/tosession.h"
#include "connection/tooracleconfiguration.h"
#include "templates/totemplate.h"
#include "widgets/tohelpsetup.h"
#include "widgets/tohelp.h"
#include "widgets/toworkingwidget.h"
#include "assistant/toassistanttools.h"
#include "result/toresulttabledata.h"
#include "tools/toresulttableviewedit.h"
#include "widgets/toresultmodeledit.h"
#include "core/todatabaseconfig.h"
#include "core/toconnectionprovider.h"
#include "core/tobugreport.h"
#include "core/toreleasecheck.h"
#include "core/toupdater.h"
#include "core/toraversion.h"
#include "core/tosql.h"
#include "core/utils.h"
#include "core/toquery.h"
#include "core/tolog.h"
#include "debugger/todebugenginedbmsdebug.h"
#include "debugger/todebugenginejdwp.h"
#include "debugger/todebugsettings.h"
#include "debugger/todebugtest.h"
#include <QWindow>
#include <bit>
#include "debugger/todebuglog.h"
#include "tools/toplsqltext.h"
#include "tools/toplsqleditor.h"
#include "core/tosettingtab.h"
#include "widgets/toresultschema.h"
#include "widgets/torefreshcombo.h"
#include "tools/totuning.h"
#include "tools/toprofiler.h"
#include "tools/totuningfileio.h"
#include <QtGui/QClipboard>
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QTableView>
#include "debugger/todebugsession.h"
#include "debugger/todebugcalldialog.h"
#include <QInputDialog>
#include <QTableWidget>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QFileSystemModel>
#include <QToolButton>
#include <QTimer>
#include "debugger/todebugwindow.h"
#include "editor/todebugtext.h"
#include "debugger/todebugroutines.h"
#include "core/toconnectionsubloan.h"
#include "core/toconnectionsub.h"
#include "core/tolistviewformatter.h"
#include "core/tolistviewformatteridentifier.h"
#include "core/tolistviewformatterfactory.h"
#include "core/toscriptsplit.h"
#include "core/tometadataindex.h"
#include "core/tometadataindexer.h"
#include "editor/tocomplpopup.h"
#include "editor/toworksheettext.h"
#include "core/toconnection.h"
#include "core/totunnel.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionregistry.h"
#include "core/tooracleconst.h"
#include "connection/toqsqlprovider.h"
#include "core/totool.h"
#include "editor/toworksheettext.h"
#include "main/tomessage.h"
#include "core/toxlsxreader.h"
#include "core/tocsvreader.h"
#include "core/toimportcopy.h"
#include "tools/toresultcode.h"
#include "core/toextract.h"
#include "tools/tobrowser.h"
#include "tools/toanalyze.h"
#include "tools/tosecuritytreemodel.h"
#include "tools/tobrowsercodewidget.h"
#include "tools/tobrowserschemawidget.h"
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QTreeWidget>
#include "editor/tosqltext.h"
#include "editor/tomodeleditor.h"
#include "core/todocklet.h"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QtWidgets/QAbstractItemView>
#include "tools/toresulttableindexes.h"
#include "tools/toresulttableview.h"
#include "tools/toresultcols.h"
#include "tools/toworksheet.h"
#include "core/toownlibrary.h"
#include "result/toresultlock.h"
#include "widgets/toworkspace.h"

#include <Qsci/qsciscintilla.h>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QElapsedTimer>
#include <QMainWindow>
#include <QStatusBar>
#include <functional>
#include <thread>
#include <atomic>
#include "dotgraph.h"
#include "graphexporter.h"
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QDialogButtonBox>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#include <csignal>
#endif
#include <QtCore/QEventLoop>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtCore/QRandomGenerator>
#include <QtWidgets/QApplication>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtCore/QDir>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QTableView>

#include <cstdio>
#include <cstdlib>

namespace
{
    QString fromEnvironment(const char *name)
    {
        return QString::fromLocal8Bit(qgetenv(name));
    }
}

namespace
{
    // The end of the test: without the questions of a program that is closed
    // with work open, but not without stopping the tunnel it started.
    [[noreturn]] void leave(int code)
    {
        toTunnelProcess::instance().stop();
        fflush(stdout);
        std::_Exit(code);
    }
}

toSmokeTest::toSmokeTest(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
}

void toSmokeTest::step(const QString &what, bool ok, const QString &detail)
{
    ++m_steps;
    if (!ok)
        ++m_failed;
    printf("%s  %s%s\n", ok ? "ok  " : "FAIL", qPrintable(what), detail.isEmpty() ? "" : qPrintable("  - " + detail.simplified().left(300)));
    // TORA_TEST_SESSIONS: the sessions that exist and those a connection knows of, after each step
    if (qEnvironmentVariableIsSet("TORA_TEST_SESSIONS"))
    {
        int owned = 0;
        for (toConnection *each : toConnectionRegistrySing::Instance().connections())
            owned += each->sessionsLeft();
        for (const QPointer<toConnection> &each : toConnectionRegistrySing::Instance().closedInUse())
            if (each)
                owned += each->sessionsLeft();
        printf("      sessions: %d open, %d owned\n", toConnectionSub::open(), owned);
    }
    fflush(stdout);
}

void toSmokeTest::wait(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

// Waits for what a step is about to read, and no longer: a fixed wait is
// too short on a slow line (a package body of 7,000 lines through a tunnel
// took more than its three seconds) and too long everywhere else.
bool toSmokeTest::waitUntil(const std::function<bool()> &there, int seconds)
{
    QElapsedTimer waited;
    waited.start();
    while (!there())
    {
        if (waited.elapsed() >= qint64(seconds) * 1000)
            return false;
        wait(50);
    }
    return true;
}

// Until the tool runs no statement: its Stop is greyed. Called after the
// time a step gave its statement, so that a slow line gets more and a fast
// one no less.
bool toSmokeTest::waitIdle(toToolWidget *tool, int seconds)
{
    return waitUntil([&]
    {
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, tool))
            if (found.described.text == "Stop execution" && found.action->isEnabled())
                return false;
        return true;
    }, seconds);
}

// A dialog runs a loop of its own, inside whatever the test is waiting in:
// so dialogs are seen to from a timer, which goes on in that loop. One that
// asks or tells something is noted against the step under way and backed
// out of.

// Run Script's question after a failed statement. By its words as well as
// its title: a message box has no title on macOS.
static bool isScriptQuestion(const QWidget *dialog)
{
    if (dialog->windowTitle() == "Direct Execute Error")
        return true;
    const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog);
    return box && box->text().contains("Stop execution ('No' to continue)?");
}

void toSmokeTest::watch()
{
    QWidget *dialog = toQuestion::open();
    // Run Script's progress window is modal to its worksheet while the script
    // runs: no question, and closing it would cancel the script
    if (qobject_cast<QProgressDialog*>(dialog))
        return;
    if (!dialog || dialog->property("smokeSeen").toBool())
        return;
    // the step of the File menu's connection entries looks at what they open itself
    if (m_doing == "File menu: connections")
        return;
    // and the step of the import's cleaned copy, which answers the question about a file that is there
    if (m_doing.startsWith("Import window: cleaned copy"))
        return;
    // as does the step of the debugger's window, which answers its own questions
    if (m_doing.startsWith("PL/SQL Debugger window") || m_doing.startsWith("PL/SQL Debugger keys"))
        return;
    // the import window's question before Commit or Rollback: its step answers it
    if (dialog->objectName() == "importEndQuestion")
        return;
    // and its question before the table is emptied, in the steps that empty it
    if (dialog->objectName() == "importEmptyQuestion" && m_doing == "Import window: failures")
        return;
    // the question about a file that is there: the DB Extraction step answers it
    if (m_doing == "DB Extraction")
        if (const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog); box && box->windowTitle().startsWith("Overwrite file"))
            return;
    // the question of an editor that is closed with text not saved: the
    // ownership step presses its Cancel, then its Discard
    if (m_doing == "Disconnect canceled")
        return;
    // the window the ownership step opens as "a question"
    if (dialog->objectName() == "ownershipQuestion" || dialog->objectName() == "exitWaitQuestion")
        return;
    // the question for substitution variables: its steps answer it
    if (dialog->objectName() == "substitutionDialog")
        return;
    // the browser's filter dialog: its step fills it in
    if (m_doing == "browser filter dialog")
        return;
    // the answer of the connection dialog's Test: its step reads it (on Windows
    // this timer came first and took it away)
    if (m_doing == "Test in the connection dialog")
        if (const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog); box && box->text().startsWith("Connection"))
            return;
    // a step that presses the buttons of its questions itself
    if (m_answersOwn)
        return;
    dialog->setProperty("smokeSeen", true);
    // the step that wants this question open looks at it and answers it itself
    if ((m_doing == "Run Script: the progress window during the error question" || m_doing == "Run Script: the Assistant stays usable")
            && isScriptQuestion(dialog))
        return;
    // the step that changes the destination in the export dialog answers it itself
    if (m_answersFormat && qobject_cast<toResultListFormat*>(dialog))
        return;
    QString says = dialog->windowTitle();
    if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
        says += ": " + box->text();
    if (says.contains("exception", Qt::CaseInsensitive))
    {
        m_thrown = true;
        step(m_doing + ": TOra threw", false, says);
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(1);
    }
    // the offer to build the local index of a database seen for the first time is TOra's way
    // (its question comes after the database has said who it is, which may be
    // during the next steps)
    if (says.contains("Build a local index") || (says.contains("index", Qt::CaseInsensitive) && m_doing == "connect"))
        step("connect: the local index is offered", true, says);
    // a tool that needs tables of its own asks before it makes them; the test says no
    else if (says.contains("tables doesn't exist", Qt::CaseInsensitive) || says.contains("table doesn't exist", Qt::CaseInsensitive))
        step(m_doing + ": asks to create its tables (answered no)", true, says);
    // the assistant's gate, which the step that wants it judges: seen, said no to
    else if (m_doing == "assistant: the Production gate" && dialog->property("assistantGate").toBool())
        m_seen = says;   // macOS gives a message box no title: its text as well
    // the warning of a save that failed, which that step wants
    else if (m_doing == "save to a full disk" && says.contains("write data to file"))
        m_seen = says;
    // the warning of a value that could not be saved, which that step wants
    else if (m_awaited.size() && says.contains(m_awaited))
        m_seen = says;
    else
        step(m_doing + ": a dialog opened", false, says);
    if (QDialog *asked = qobject_cast<QDialog*>(dialog))
        asked->reject();
    else
        dialog->close();
}

// The main window as it is, into the folder TORA_TEST_PICTURES names, if it names one:
// screens with live data for the one who cannot see them otherwise
void toSmokeTest::picture(const QString &name)
{
    const QString folder = QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES"));
    if (!folder.isEmpty() && m_window)
        m_window->grab().save(folder + "/" + name + ".png");
}

bool toSmokeTest::look(const QString &after)
{
    m_doing = after;
    watch();
    if (m_thrown)
        return false;
    // TOra's window of warnings
    for (QWidget *top : QApplication::topLevelWidgets())
        if (toMessage *message = qobject_cast<toMessage*>(top))
            if (message->isVisible())
            {
                // a dictionary view the user may not read (no SELECT_CATALOG_ROLE)
                // is the user's rights, not a fault of TOra: not tested, said why
                const QString text = message->Message->text();
                static const QRegularExpression dictionary("ORA-00942[^\\n]*\\n?[\\s\\S]*\\b(V_?\\$|DBA_|GV_?\\$)", QRegularExpression::CaseInsensitiveOption);
                const bool rights = text.contains("ORA-00942") && dictionary.match(text).hasMatch();
                if (rights)
                    step(after + ": skipped", true, "the user may not read a dictionary view it needs (ORA-00942)");
                else
                    step(after + ": a warning", false, message->Message->text());
                message->Message->clear();
                message->hide();
            }
    return true;
}

// Choose an action of the tool as the user would, by what it says
bool toSmokeTest::trigger(toToolWidget *tool, const QString &text)
{
    for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, tool))
        if (found.described.text.compare(text, Qt::CaseInsensitive) == 0 || found.described.tooltip.compare(text, Qt::CaseInsensitive) == 0)
        {
            if (!found.action->isEnabled())
                return false;
            found.action->trigger();
            return true;
        }
    return false;
}

// After Run Script the SQL Editor shows Script Output: a step that reads the
// grid or the list of messages puts that tab in front first, as a user would.
static void frontTab(toToolWidget *tool, const QString &name)
{
    for (QTabWidget *tabs : tool->findChildren<QTabWidget*>())
        for (int i = 0; i < tabs->count(); i++)
            if (tabs->tabText(i).remove(QChar('&')) == name)
            {
                tabs->setCurrentIndex(i);
                return;
            }
}

bool toSmokeTest::waitForRows(toToolWidget *tool, int seconds, QStringList *firstRow)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < seconds * 1000)
    {
        wait(250);
        if (toQuestion::open())
            return false;
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(tool, 5);
        if (grid.problem.isEmpty() && !grid.rows.isEmpty())
        {
            if (firstRow)
                *firstRow = grid.rows.first();
            return true;
        }
    }
    return false;
}

void toSmokeTest::run()
{
    // "tora --smoke-test mysql" tests against MySQL, with TORA_TEST_MYSQL_*
    m_mysql = QCoreApplication::arguments().contains("mysql");
    // "tora --smoke-test postgres": PostgreSQL, with TORA_TEST_PG_*
    m_pg = QCoreApplication::arguments().contains("postgres");
    m_oracle = !m_mysql && !m_pg;
    const QString prefix = m_mysql ? "TORA_TEST_MYSQL_" : m_pg ? "TORA_TEST_PG_" : "TORA_TEST_";
    const QString user = fromEnvironment(qPrintable(prefix + "USER"));
    const QString password = fromEnvironment(qPrintable(prefix + "PASS"));
    QString dsn = fromEnvironment(qPrintable(prefix + "DSN"));
    if (user.isEmpty() || password.isEmpty() || dsn.isEmpty())
    {
        // no database to test against: skipped, not failed
        printf("SKIP  no login: set %sUSER, %sPASS and %sDSN (host:port/%s)\n", qPrintable(prefix), qPrintable(prefix),
               qPrintable(prefix), m_oracle ? "service" : "database");
        leave(77);
    }
    if (m_oracle && !dsn.startsWith("//"))
        dsn.prepend("//");
    printf("smoke test as %s on %s\n", qPrintable(user), qPrintable(dsn));
    fflush(stdout);

    // a window of an ordinary size, so that what fits in a toolbar does not
    // depend on the size the platform gives a window off screen
    if (m_window)
        m_window->resize(1400, 900);

    // The test's settings are its own, the preferences included: nothing
    // is read from the user's, and nothing written there (main.cpp)
    {
        // (the folder main() made for the run holds both; on macOS the rest
        // sits in a folder named after the organization's domain)
        const QString own = QFileInfo(QSettings().fileName()).absolutePath();
        const QString options = toConfigurationNewSingle::Instance().settingsFileName();
        const QString run = QFileInfo(own).absolutePath();
        step("Settings: the test reads and writes its own, not the user's",
             !own.isEmpty() && options.startsWith(run + '/') && run.startsWith(QDir::tempPath()),
             QString("preferences in %1, the rest in %2").arg(options, own));
    }

    QTimer *watcher = new QTimer(this);
    connect(watcher, &QTimer::timeout, this, &toSmokeTest::watch);
    watcher->start(300);
    m_doing = "connect";

    // a build that carries a tunnel has started it a moment ago: it needs that moment to listen
    if (toTunnelProcess::instance().bundled())
    {
        int waited = 0;
        while (!toTunnelProcess::instance().listening() && waited < 40000)
        {
            wait(500);
            waited += 500;
        }
        step("the bundled tunnel", toTunnelProcess::instance().listening(),
             toTunnelProcess::instance().listening() ? QString("listening after %1 s").arg(waited / 1000.0, 0, 'f', 1)
             : toTunnelProcess::instance().description() + " " + toTunnelProcess::instance().lastOutput().right(300));
    }

    // ---- saved passwords: what is stored reads back
    {
        // some thousand passwords: about one in 120 compresses to a text
        // with the byte 0xff, which was stored as 00 and came back empty
        QRandomGenerator random(20261206);
        int lost = 0;
        QString first;
        for (int n = 0; n < 4000; ++n)
        {
            QString password;
            const int length = 8 + random.bounded(9);
            for (int i = 0; i < length; ++i)
                password += QChar(33 + random.bounded(94));
            // what is stored is the compressed text, byte for byte (a
            // damaged one is recovered on reading, so reading back is not
            // enough of a test)
            const QString stored = Utils::toObfuscate(password);
            if (Utils::toUnobfuscate(stored) != password || stored.mid(1).toLatin1() != qCompress(password.toUtf8()).toHex())
            {
                ++lost;
                if (first.isEmpty())
                    first = password;
            }
        }
        // as earlier versions stored them: "tiger" right, and "uZdV2!43840!"
        // with its byte 0xff as 00
        const QString sound = Utils::toUnobfuscate(QString::fromLatin1("\002" "00000005789c2bc94c4f2d0200065e021c"));
        const QString damaged = Utils::toUnobfuscate(QString::fromLatin1("\002" "0000000c789c2b8d4a0933523431b6303150040016000301"));
#ifdef Q_OS_LINUX
        // A file saved when the disk takes no more (here: a limit on the
        // size of a file, for the moment of the write): the file stays as
        // it was and the user is told
        {
            m_doing = "save to a full disk";
            m_seen.clear();
            QTemporaryDir folder;
            const QString file = folder.filePath("script.sql");
            const QByteArray script("select 1 from dual;");
            const bool first = Utils::toWriteFile(file, script);
            struct rlimit before;
            getrlimit(RLIMIT_FSIZE, &before);
            struct rlimit tiny = before;
            tiny.rlim_cur = 8;
            signal(SIGXFSZ, SIG_IGN);
            setrlimit(RLIMIT_FSIZE, &tiny);
            const bool second = Utils::toWriteFile(file, QByteArray(65536, 'x'));
            setrlimit(RLIMIT_FSIZE, &before);
            signal(SIGXFSZ, SIG_DFL);
            QFile saved(file);
            const QByteArray content = saved.open(QIODevice::ReadOnly) ? saved.readAll() : QByteArray();
            step("Save: a write that fails leaves the file as it was and says so",
                 first && !second && content == script && !m_seen.isEmpty(),
                 QString("first save %1, the failing one reported %2, the file holds %3 bytes, the warning: %4")
                 .arg(first ? "ok" : "failed", second ? "success" : "failure").arg(content.size()).arg(m_seen.isEmpty() ? QString("none") : m_seen));
            m_doing = "connect";
        }
#endif
        // the line ends of the preference, in files of every encoding
        {
            QTemporaryDir folder;
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant endsWas = configuration.option(ToConfiguration::Main::LineEnd), encodingWas = configuration.option(ToConfiguration::Main::Encoding);
            const QString text = QString::fromUtf8("a \xe4\xb8\x8a\nb \xe0\xb4\x8a\r\nc\n");   // U+4E0A, U+0D0A: bytes 0A and 0D in them
            QStringList wrong;
            int tried = 0;
            for (const char *encoding : { "UTF-8", "UTF-16LE", "UTF-16BE", "UTF-16" })
                for (const char *ends : { "Windows", "Linux", "Mac" })
                {
                    configuration.setOption(ToConfiguration::Main::Encoding, QVariant(QString::fromLatin1(encoding)));
                    configuration.setOption(ToConfiguration::Main::LineEnd, QVariant(QString::fromLatin1(ends)));
                    const QString file = folder.filePath(QString("%1-%2.sql").arg(encoding, ends));
                    const bool written = Utils::toWriteFile(file, text);
                    QString back;
                    try
                    {
                        back = Utils::toReadFile(file);
                    }
                    catch (...)
                    {
                        back = "(not read)";
                    }
                    const QString end = QLatin1String(ends) == "Windows" ? "\r\n" : QLatin1String(ends) == "Mac" ? "\r" : "\n";
                    const QString wanted = QString::fromUtf8("a \xe4\xb8\x8a") + end + QString::fromUtf8("b \xe0\xb4\x8a") + end + "c" + end;
                    ++tried;
                    if (!written || back != wanted)
                        wrong << QString("%1 with %2 line ends: %3 characters back, %4 wanted").arg(encoding, ends).arg(back.size()).arg(wanted.size());
                }
            configuration.setOption(ToConfiguration::Main::LineEnd, endsWas);
            configuration.setOption(ToConfiguration::Main::Encoding, encodingWas);
            step("Save: the line ends of the preference are set in the text, whatever the file's encoding",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("%1 files written and read back").arg(tried) : wrong.join(" | "));
        }
        // The file a drawing is laid out from (Query Model, ER diagram, plan
        // drawing): its owner's alone, and none where the folder for
        // temporary files takes none, which ended the program
        {
            DotGraph graph;
            GraphExporter exporter;
            const QString file = exporter.writeDot(&graph);
            const QFileDevice::Permissions rights = QFile::permissions(file);
#ifdef Q_OS_WIN
            // Windows: the folder for temporary files is the user's own by
            // its access list, which these rights do not show, and it is
            // not named by TMPDIR
            const bool own = !file.isEmpty() && QFile::exists(file);
            QFile::remove(file);
            const QString none;
#else
            const bool own = !file.isEmpty() && QFile::exists(file)
                             && !(rights & (QFileDevice::ReadGroup | QFileDevice::ReadOther | QFileDevice::WriteGroup | QFileDevice::WriteOther));
            QFile::remove(file);
            const QByteArray folder = qgetenv("TMPDIR");
            qputenv("TMPDIR", "/tora-smoke-no-such-folder");
            const QString none = exporter.writeDot(&graph);
            if (folder.isEmpty())
                qunsetenv("TMPDIR");
            else
                qputenv("TMPDIR", folder);
#endif
            // root has a file made all the same, in "/" (a package tested in
            // a container): no failure, and not left there
            const bool made = !none.isEmpty() && QFile::exists(none);
            if (made)
                QFile::remove(none);
            step("Drawings: the file for the layout is its owner's alone, and no folder for it gives no file, not the end of TOra",
                 own && (none.isEmpty() || made), QString("%1, rights %2; without a folder: \"%3\"").arg(file).arg(int(rights), 0, 16).arg(none));
        }
        // a number of more digits than the 100 bytes it was printed into
        {
            const int format = toQValue::numberFormat(), decimals = toQValue::numberDecimals();
            toQValue::setNumberFormat(2, 2);
            const QString fixed = toQValue::formatNumber(1.5e120);
            toQValue::setNumberFormat(1, 2);
            const QString scientific = toQValue::formatNumber(1.5);
            toQValue::setNumberFormat(format, decimals);
            step("Number format: 1.5e120 with two decimals is written whole",
                 fixed.size() == 124 && fixed.startsWith("15000") && fixed.endsWith(".00") && scientific == "1.500000E+00",
                 QString("%1 characters: %2...; scientific: %3").arg(fixed.size()).arg(fixed.left(12), scientific));
        }
        step("Saved passwords: each of 4,000 reads back as stored, and those of earlier versions too, the damaged included",
             lost == 0 && sound == "tiger" && damaged == "uZdV2!43840!",
             lost ? QString("%1 came back different, the first a generated one of %2 characters").arg(lost).arg(first.length())
             : sound != "tiger" ? QString("one stored by an earlier version came back different")
             : damaged != "uZdV2!43840!" ? QString("one stored damaged by an earlier version was not recovered") : QString());
#ifndef Q_OS_WIN
        // The file they are saved in is its owner's alone: from the start
        // of TOra (on Linux it is made so), after rights that an earlier
        // version left open, and after QSettings has written it anew
        {
            const QString name = QSettings().fileName();
            const QFileDevice::Permissions owner = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
            const QFileDevice::Permissions others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup
                                                    | QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
            const auto rights = [&name]() { return QString::number(int(QFile::permissions(name)), 16); };
            const auto own = [&]() { return (QFile::permissions(name) & owner) == owner && !(QFile::permissions(name) & others); };
            QStringList said;
#ifdef Q_OS_LINUX
            const bool atStart = QFile::exists(name) && own();
            said << "at the start " + (QFile::exists(name) ? rights() : QString("no file"));
#else
            const bool atStart = true;
#endif
            {
                QSettings settings;
                settings.setValue("smoketest/rights", 1);
                settings.sync();
            }
            QFile::setPermissions(name, owner | QFileDevice::ReadGroup | QFileDevice::ReadOther);
            toConfiguration::protectSettingsFiles();
            const bool narrowed = own();
            said << "after rights for all " + rights();
            {
                QSettings settings;
                settings.remove("smoketest");
                settings.sync();
            }
            const bool kept = own();
            said << "after it was written anew " + rights();
            step("Saved passwords: the file of settings is its owner's alone, from the start, after an earlier version's rights, and when written anew",
                 atStart && narrowed && kept, name + ": " + said.join(", "));
        }
#endif
    }

    // ---- Saved passwords are in the keychain of the system, never in the
    // settings: saved from the connection dialog, read back when the saved
    // connection is chosen, gone with it. By the store the program was
    // given: in memory, or the real keychain with TORA_TEST_KEYCHAIN.
    {
        const QString doingBefore = m_doing;
        m_doing = "saved passwords";
        toPasswordStore &store = toPasswordStore::instance();
        toMemoryPasswordStore *memory = dynamic_cast<toMemoryPasswordStore*>(&store);
        const auto ask = [&](const QString &key)
        {
            toPasswordStore::Outcome got;
            bool answered = false;
            store.read(key, [&](const toPasswordStore::Outcome &outcome) { got = outcome; answered = true; });
            waitUntil([&] { return answered; }, 60);
            return got;
        };
        const auto inSettings = []()
        {
            QSettings settings;
            QStringList found;
            for (const QString &key : settings.allKeys())
                if (key.contains("password", Qt::CaseInsensitive) && key.startsWith("connections/"))
                    found << key;
            return found;
        };
        const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::SavePasswordBool);
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::SavePasswordBool, true);
        {
            QSettings settings;
            settings.remove("connections/history");
        }
        const QString secret = QString::fromUtf8("s3cret \xc3\xa9\xe8\xa1\xa8 \"'");
        QString key, why, provider;
        QStringList said;
        bool saved = false, noneInFile = false, late = false, readBack = false, greyed = true, unused = true, carried = true, forgotten = false;
        if (!toSavedPasswords::possible(&why))
        {
            // truly none (a session without one), or switched off by the
            // administrator of this machine: the box is greyed with the
            // reason, and Save keeps the connection without its password
            toNewConnection dialog(m_window);
            dialog.show();
            wait(200);
            const bool box = !dialog.checkBoxRememberPasswords->isEnabled() && !dialog.checkBoxRememberPasswords->isChecked()
                             && dialog.checkBoxRememberPasswords->toolTip().contains(why);
            dialog.Host->setCurrentText("smoke.example.com");
            dialog.Database->setCurrentText("smokedb");
            dialog.Username->setText("tora_smoke_user");
            dialog.Password->setText(secret);
            dialog.saveConnectionButton->click();
            wait(200);
            const bool kept = QSettings().value("connections/history/0/username").toString() == "tora_smoke_user";
            saved = noneInFile = late = readBack = forgotten = box && kept && inSettings().isEmpty();
            said << "passwords are not saved here (" + why + "): the box greyed " + (box ? "yes" : "no") + ", the connection saved " + (kept ? "yes" : "no")
                 + ", in the settings: " + (inSettings().isEmpty() ? QString("no password") : inSettings().join(", "));
            dialog.reject();
        }
        else
        {
            // typed and saved
            {
                toNewConnection dialog(m_window);
                dialog.show();
                wait(200);
                dialog.Host->setCurrentText("smoke.example.com");
                dialog.Database->setCurrentText("smokedb");
                dialog.Username->setText("tora_smoke_user");
                dialog.Password->setText(secret);
                provider = dialog.Provider->currentText();
                key = toSavedPasswords::key(dialog.Provider->currentText(), dialog.Username->text(), dialog.Host->currentText(),
                                            dialog.Port->value(), dialog.Database->currentText());
                dialog.saveConnectionButton->click();
                wait(200);
                const toPasswordStore::Outcome kept = ask(key);
                saved = kept.ok && kept.password == secret;
                noneInFile = inSettings().isEmpty();
                said << "saved as " + key << (saved ? "in the keychain" : "the keychain says: " + (kept.missing ? QString("no entry") : kept.error))
                     << (noneInFile ? "none in the settings" : "in the settings: " + inSettings().join(", "));
                dialog.reject();
            }
            // chosen again: the password comes from the keychain, later
            {
                toNewConnection dialog(m_window);
                dialog.show();
                wait(200);
                dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                late = dialog.Password->text().isEmpty();
                waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                readBack = dialog.Password->text() == secret && dialog.Username->text() == "tora_smoke_user";
                said << QString("chosen again: the field %1").arg(readBack ? "has it" : "has not got it");
                dialog.reject();
            }
            // "Remember passwords" unticked: no question, the saved password
            // stays and is still read; one typed now is not saved
            {
                bool asked = false;
                QTimer question;
                connect(&question, &QTimer::timeout, this, [&asked]()
                {
                    QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                    if (box && box->windowTitle() == "Saved passwords")
                    {
                        asked = true;
                        box->button(QMessageBox::No)->click();
                    }
                });
                question.start(50);
                bool stillRead = false, stillThere = false;
                {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    dialog.checkBoxRememberPasswords->setChecked(false);
                    dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                    waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                    stillRead = dialog.Password->text() == secret;
                    dialog.Password->setText("typed with the box unticked");
                    dialog.saveConnectionButton->click();
                    wait(300);
                    const toPasswordStore::Outcome kept = ask(key);
                    stillThere = kept.ok && kept.password == secret;
                    dialog.reject();
                }
                bool readLater = false;
                {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    const bool unticked = !dialog.checkBoxRememberPasswords->isChecked();
                    dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                    waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                    readLater = unticked && dialog.Password->text() == secret;
                    // ticked again for the steps that follow
                    dialog.checkBoxRememberPasswords->setChecked(true);
                    dialog.Password->setText(secret);
                    dialog.saveConnectionButton->click();
                    wait(200);
                    dialog.reject();
                }
                question.stop();
                step("Saved passwords: unticking \"Remember passwords\" asks nothing and removes nothing; the saved password is still read, "
                     "and one typed with the box unticked is not saved",
                     !asked && stillRead && stillThere && readLater,
                     QString("asked %1, read with the box unticked %2, the keychain's entry unchanged %3, read by the next dialog %4")
                     .arg(asked ? "yes" : "no", stillRead ? "yes" : "no", stillThere ? "yes" : "no", readLater ? "yes" : "no"));
            }
            if (memory)
            {
                // no keychain: the box greyed with the reason, nothing read; a
                // password an earlier version left in the settings stays
                // there through a rewrite of the list, and no other is added
                memory->unavailable = "no keychain in this test";
                {
                    QSettings settings;
                    settings.setValue("connections/history/0/password", Utils::toObfuscate("left by an earlier version"));
                }
                toNewConnection dialog(m_window);
                dialog.show();
                wait(200);
                greyed = !dialog.checkBoxRememberPasswords->isEnabled() && !dialog.checkBoxRememberPasswords->isChecked()
                         && dialog.checkBoxRememberPasswords->toolTip().contains("no keychain in this test");
                dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                wait(300);
                unused = dialog.Password->text().isEmpty();
                dialog.Password->setText("typed without a keychain");
                dialog.saveConnectionButton->click();
                wait(200);
                const QStringList left = inSettings();
                carried = left.size() == 1 && Utils::toUnobfuscate(QSettings().value(left.first()).toString()) == "left by an earlier version";
                said << QString("without a keychain: box greyed %1, old password unused %2, in the settings after Save: %3")
                        .arg(greyed ? "yes" : "no", unused ? "yes" : "no", left.isEmpty() ? QString("none") : left.join(", "));
                dialog.reject();
                // opened again: it says that one waits, and "Remove them now"
                // takes it out of the settings
                {
                    toNewConnection again(m_window);
                    again.show();
                    wait(200);
                    QLabel *label = again.findChild<QLabel*>("waitingPasswordsLabel");
                    QPushButton *remove = again.findChild<QPushButton*>("removeWaitingPasswords");
                    const bool told = label && remove && label->isVisible() && label->text().startsWith("1 ");
                    if (remove)
                        remove->click();
                    wait(100);
                    const bool removed = inSettings().isEmpty() && remove && !remove->isVisible();
                    carried = carried && told && removed;
                    said << QString("the waiting one named %1, removed by its button %2").arg(told ? "yes" : "no", removed ? "yes" : "no");
                    again.reject();
                }
                memory->unavailable.clear();
                QSettings settings;
                toSavedPasswords::discard(settings);
            }
            // the saved connection deleted: its password leaves the keychain
            {
                toNewConnection dialog(m_window);
                dialog.show();
                wait(200);
                dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                QMetaObject::invokeMethod(&dialog, "historyDelete");
                wait(200);
                const toPasswordStore::Outcome gone = ask(key);
                forgotten = gone.missing && dialog.Previous->model()->rowCount() == 0;
                said << (forgotten ? QString("deleted: gone from the keychain") : QString("deleted: the keychain still has it, or the row stayed"));
                dialog.reject();
            }
            // a profile as 4.0.0-alpha.6 left it: two saved connections with
            // their passwords in the settings, one of them saved damaged by
            // alpha.5. Moved as at the first start: both in the keychain as
            // they were typed, none in the settings, and a second start
            // finds nothing to do
            {
                const QStringList users = QStringList() << "tora_smoke_old1" << "tora_smoke_old2";
                const QStringList stored = QStringList() << Utils::toObfuscate(QString::fromUtf8("tiger Ã©"))
                                           << QString::fromLatin1("\002" "0000000c789c2b8d4a0933523431b6303150040016000301");
                const QStringList typed = QStringList() << QString::fromUtf8("tiger Ã©") << "uZdV2!43840!";
                QStringList keys;
                {
                    QSettings settings;
                    settings.remove("connections/history");
                    for (int i = 0; i < 2; ++i)
                    {
                        const QString group = QString("connections/history/%1/").arg(i);
                        settings.setValue(group + "provider", provider);
                        settings.setValue(group + "host", "smoke.example.com");
                        settings.setValue(group + "port", 5432);
                        settings.setValue(group + "database", "smokedb");
                        settings.setValue(group + "username", users[i]);
                        settings.setValue(group + "password", stored[i]);
                        keys << toSavedPasswords::key(provider, users[i], "smoke.example.com", 5432, "smokedb");
                    }
                    settings.sync();
                }
                const auto move = [&]()
                {
                    QSettings settings;
                    toSavedPasswords::Moved result;
                    bool over = false;
                    toSavedPasswords::migrate(settings, [&](const toSavedPasswords::Moved &moved) { result = moved; over = true; });
                    waitUntil([&] { return over; }, 120);
                    settings.sync();
                    return result;
                };
                int waitingBefore = 0;
                {
                    QSettings settings;
                    waitingBefore = toSavedPasswords::waiting(settings);
                }
                const toSavedPasswords::Moved first = move();
                const toPasswordStore::Outcome one = ask(keys[0]), two = ask(keys[1]);
                const bool inKeychain = one.ok && one.password == typed[0] && two.ok && two.password == typed[1];
                const QStringList leftInFile = inSettings();
                const bool rowsKept = QSettings().value("connections/history/1/username").toString() == users[1];
                const toSavedPasswords::Moved second = move();
                // and the dialog reads the moved one when its row is chosen
                bool usable = false;
                {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                    waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                    usable = typed.contains(dialog.Password->text());
                    dialog.reject();
                }
                for (const QString &each : keys)
                {
                    bool removed = false;
                    store.remove(each, [&](const toPasswordStore::Outcome &) { removed = true; });
                    waitUntil([&] { return removed; }, 60);
                }
                {
                    QSettings settings;
                    settings.remove("connections/history");
                }
                step("Saved passwords: those a 4.0.0-alpha.6 profile holds are moved into the keychain, the one saved damaged repaired, "
                     "none left in the settings, a second start moves nothing",
                     waitingBefore == 2 && first.moved == 2 && first.left == 0 && inKeychain && leftInFile.isEmpty() && rowsKept
                     && second.moved == 0 && second.left == 0 && usable,
                     QString("waiting %1, moved %2, left %3 %4, in the keychain as typed %5, in the settings after: %6, the saved connections kept %7, "
                             "again: moved %8, the dialog reads one %9")
                     .arg(waitingBefore).arg(first.moved).arg(first.left).arg(first.problem, inKeychain ? "yes" : "no",
                             leftInFile.isEmpty() ? QString("none") : leftInFile.join(", "), rowsKept ? "yes" : "no")
                     .arg(second.moved).arg(usable ? "yes" : "no"));
            }
            // export and import: the file holds no password without a primary
            // password; with one, the passwords come back from it, a wrong
            // one is asked for again, and none given leaves them out
            {
                const QList<toConnectionOptions> two = QList<toConnectionOptions>()
                        << toConnectionOptions("PostgreSQL", "smoke.example.com", "smokedb", "tora_smoke_a", QString(), "s", "#00ff00", 5432, QSet<QString>())
                        << toConnectionOptions("MySQL", "smoke.example.com", "smokedb", "tora_smoke_b", QString(), QString(), QString(), 3306, QSet<QString>());
                const QStringList secrets = QStringList() << secret << "the other one";
                QStringList keys;
                for (int i = 0; i < two.size(); ++i)
                {
                    keys << toSavedPasswords::key(two[i].provider, two[i].username, two[i].host, two[i].port, two[i].database);
                    bool written = false;
                    store.write(keys[i], secrets[i], [&](const toPasswordStore::Outcome &) { written = true; });
                    waitUntil([&] { return written; }, 60);
                }
                QTemporaryDir folder;
                const QString plainFile = folder.filePath("plain.json"), sealedFile = folder.filePath("sealed.json");
                const auto content = [](const QString &name)
                {
                    QFile file(name);
                    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
                };
                QString saidPlain, saidSealed, saidBack;
                const bool wrotePlain = toConnectionExport::write(plainFile, two, QString(), &saidPlain).isEmpty();
                const bool wroteSealed = toConnectionExport::write(sealedFile, two, "primary of the smoke test", &saidSealed).isEmpty();
                const QByteArray plain = content(plainFile), sealedText = content(sealedFile);
                const bool noSecret = !plain.contains("passwords") && !plain.contains("the other one") && plain.contains("tora_smoke_a")
                                      && !sealedText.contains("the other one") && !sealedText.contains("s3cret") && sealedText.contains("\"passwords\"");
#ifdef Q_OS_WIN
                // rights there are the folder's access list, not these bits
                const bool owners = true;
#else
                const bool owners = QFile::permissions(sealedFile) == (QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser);
#endif
                // read back: a wrong primary password first, then the right one
                QList<toConnectionOptions> back, without, fromPlain;
                int asked = 0;
                bool askedAgain = false;
                const bool readSealed = toConnectionExport::read(sealedFile, [&](bool again)
                {
                    ++asked;
                    askedAgain = askedAgain || again;
                    return asked == 1 ? QString("not the one") : QString("primary of the smoke test");
                }, &back, &saidBack).isEmpty();
                const bool came = readSealed && asked == 2 && askedAgain && back.size() == 2 && back[0].password == secrets[0] && back[1].password == secrets[1]
                                  && back[0].username == "tora_smoke_a" && back[0].schema == "s" && back[0].color == "#00ff00" && back[1].port == 3306;
                const bool skipped = toConnectionExport::read(sealedFile, [](bool) { return QString(); }, &without, nullptr).isEmpty()
                                     && without.size() == 2 && without[0].password.isEmpty() && without[1].password.isEmpty();
                const bool plainBack = toConnectionExport::read(plainFile, [&](bool) { ++asked; return QString("x"); }, &fromPlain, nullptr).isEmpty()
                                       && fromPlain.size() == 2 && fromPlain[0].password.isEmpty() && asked == 2;
                // a host changed in the file: refused whole
                QByteArray changed = sealedText;
                changed.replace("smoke.example.com", "smoke.example.org");
                const QString changedFile = folder.filePath("changed.json");
                {
                    QFile file(changedFile);
                    if (file.open(QIODevice::WriteOnly))
                        file.write(changed);
                }
                QList<toConnectionOptions> none;
                const QString refusal = toConnectionExport::read(changedFile, [](bool) { return QString("primary of the smoke test"); }, &none, nullptr);
                const bool noticed = !refusal.isEmpty() && none.isEmpty();
                // the dialog: Export stays off until the two passwords match
                bool dialogOk = false;
                {
                    toConnectionExport dialog(two, m_window);
                    QCheckBox *include = dialog.findChild<QCheckBox*>("includePasswords");
                    QLineEdit *first = dialog.findChild<QLineEdit*>("primaryPassword"), *again = dialog.findChild<QLineEdit*>("primaryPasswordAgain");
                    QDialogButtonBox *buttons = dialog.findChild<QDialogButtonBox*>();
                    if (include && first && again && buttons)
                    {
                        QPushButton *ok = buttons->button(QDialogButtonBox::Ok);
                        const bool atFirst = include->isEnabled() && !include->isChecked() && ok->isEnabled() && !first->isEnabled();
                        include->setChecked(true);
                        const bool empty = !ok->isEnabled();
                        first->setText("one");
                        again->setText("two");
                        const bool differ = !ok->isEnabled();
                        again->setText("one");
                        dialogOk = atFirst && empty && differ && ok->isEnabled();
                    }
                }
                for (const QString &each : keys)
                {
                    bool removed = false;
                    store.remove(each, [&](const toPasswordStore::Outcome &) { removed = true; });
                    waitUntil([&] { return removed; }, 60);
                }
                step("Saved connections: exported without passwords unless a primary password is given, imported with them, "
                     "a wrong primary password asked for again, a changed file refused",
                     wrotePlain && wroteSealed && noSecret && owners && came && skipped && plainBack && noticed && dialogOk,
                     QString("written %1/%2 (%3 | %4), no password readable in either %5, the file with passwords its owner's alone %6, "
                             "read back with passwords %7 (asked %8 times; %9), without a primary password none %10, the plain file none %11, "
                             "changed file: %12, the dialog %13")
                     .arg(wrotePlain ? "yes" : "no", wroteSealed ? "yes" : "no", saidPlain.section('/', -1), saidSealed.section('/', -1), noSecret ? "yes" : "no",
                          owners ? "yes" : "no", came ? "yes" : "no").arg(asked).arg(saidBack, skipped ? "yes" : "no", plainBack ? "yes" : "no",
                                  noticed ? "refused" : "taken", dialogOk ? "ok" : "wrong"));
            }
            // File > Import Connections and Export Connections: what the
            // dialog's buttons open, over the main window, and the settings
            // of the dialog that is never shown stay as they were
            {
                toFileMenu &menu = toFileMenuSingle::Instance();
                const auto opens = [this](QAction *action, QString *over)
                {
                    QString opened;
                    QTimer look;
                    look.setInterval(20);
                    connect(&look, &QTimer::timeout, this, [&]()
                    {
                        QWidget *dialog = toQuestion::open();
                        if (!dialog || dialog->property("smokeSeen").toBool())
                            return;
                        dialog->setProperty("smokeSeen", true);   // this step's own: not for watch()
                        opened = dialog->metaObject()->className();
                        if (const QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
                            opened += ": " + box->text();
                        *over = dialog->parentWidget() ? QString(dialog->parentWidget()->window()->metaObject()->className()) : QString("nothing");
                        if (QDialog *asked = qobject_cast<QDialog*>(dialog))
                            asked->reject();
                        else
                            dialog->close();
                    });
                    look.start();
                    action->trigger();
                    look.stop();
                    return opened;
                };
                QSettings settings;
                settings.setValue("connections/geometry", QByteArray("as the dialog left it"));
                const auto savedNow = [&settings]()
                {
                    settings.beginGroup("connections/history");
                    const int count = settings.childGroups().size();
                    settings.endGroup();
                    return count;
                };
                const int savedBefore = savedNow();
                const QString doingBefore = m_doing;
                m_doing = "File menu: connections";
                QString overImport, overExport;
                const bool there = menu.actions().contains(menu.importConnAct) && menu.actions().contains(menu.exportConnAct)
                                   && menu.importConnAct->isEnabled() && menu.exportConnAct->isEnabled();
                const QString import = there ? opens(menu.importConnAct, &overImport) : QString();
                const QString exported = there ? opens(menu.exportConnAct, &overExport) : QString();
                m_doing = doingBefore;
                settings.sync();
                const bool untouched = settings.value("connections/geometry").toByteArray() == "as the dialog left it" && savedNow() == savedBefore;
                settings.remove("connections/geometry");
                step("File menu: Import Connections and Export Connections open what the connection dialog's buttons do, over the main window",
                     there && import == "toConnectionImport" && overImport == "toMain"
                     && (exported == "toConnectionExport" || exported.contains("no saved connections")) && overExport == "toMain" && untouched,
                     QString("in the menu and enabled %1; Import opened %2 over %3; Export opened %4 over %5; saved connections and the dialog's settings as before %6")
                     .arg(there ? "yes" : "no", import.isEmpty() ? "nothing" : import, overImport, exported.isEmpty() ? "nothing" : exported, overExport,
                          untouched ? "yes" : "no"));
            }
            // the administrator's policy: the box greyed with who decided,
            // Save keeps the connection and no password anywhere, and
            // choosing the row asks the keychain for nothing
            {
                QTemporaryDir folder;
                QFile policy(folder.filePath("policy.conf"));
                if (policy.open(QIODevice::WriteOnly))
                    policy.write("DisablePasswordSaving=true\n");
                policy.close();
                toPolicy::readFromForTests(policy.fileName());
                bool box = false, kept = false, nowhere = false, notRead = false;
                {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    box = !dialog.checkBoxRememberPasswords->isEnabled() && !dialog.checkBoxRememberPasswords->isChecked()
                          && dialog.checkBoxRememberPasswords->toolTip().contains("administrator");
                    dialog.Host->setCurrentText("smoke.example.com");
                    dialog.Database->setCurrentText("smokedb");
                    dialog.Username->setText("tora_smoke_user");
                    dialog.Password->setText(secret);
                    dialog.saveConnectionButton->click();
                    wait(200);
                    kept = QSettings().value("connections/history/0/username").toString() == "tora_smoke_user";
                    nowhere = inSettings().isEmpty() && ask(key).missing;
                    dialog.reject();
                }
                {
                    // an entry is there all the same (as from before the policy)
                    bool written = false;
                    store.write(key, secret, [&](const toPasswordStore::Outcome &) { written = true; });
                    waitUntil([&] { return written; }, 60);
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(0, 1));
                    wait(500);
                    notRead = dialog.Password->text().isEmpty() && dialog.Username->text() == "tora_smoke_user";
                    dialog.reject();
                    bool removed = false;
                    store.remove(key, [&](const toPasswordStore::Outcome &) { removed = true; });
                    waitUntil([&] { return removed; }, 60);
                }
                toPolicy::readFromForTests(QString());
                step("Saved passwords: switched off by the administrator's policy, the box says so, nothing is saved and nothing read",
                     box && kept && nowhere && notRead,
                     QString("box greyed with the reason %1, the connection saved %2, no password in the settings or the keychain %3, "
                             "the saved one not read %4").arg(box ? "yes" : "no", kept ? "yes" : "no", nowhere ? "yes" : "no", notRead ? "yes" : "no"));
            }
        }
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::SavePasswordBool, before);
        {
            QSettings settings;
            settings.remove("connections/history");
        }
        step("Saved passwords: kept in the keychain and not in the settings, read when the saved connection is chosen, "
             "not saved without a keychain, gone with the saved connection",
             saved && noneInFile && late && readBack && greyed && unused && carried && forgotten, said.join("; "));
        m_doing = doingBefore;
    }

    // ---- connect, as the New Connection dialog does for the Instant Client
    try
    {
        // MySQL: host:port/database, as the New Connection dialog takes them apart
        const QString host = dsn.section('/', 0, 0).section(':', 0, 0), database = dsn.section('/', 1);
        const int port = dsn.section('/', 0, 0).section(':', 1).toInt();
        const toConnectionOptions options = m_mysql
            ? toConnectionOptions(QString::fromLatin1(QT_MYSQL_DRIVER), host, database, user, password, QString(), QString(), port ? port : 3306, QSet<QString>())
            : m_pg
            ? toConnectionOptions(QString::fromLatin1("QPSQL"), host, database, user, password, QString(), QString(), port ? port : 5432, QSet<QString>())
            : toConnectionOptions(QString::fromLatin1(ORACLE_PROVIDER), QString(), dsn, user, password, QString(), QString(), 0, QSet<QString>());
        m_connection = new toConnection(options);
        toConnectionRegistrySing::Instance().addConnection(m_connection);
        step("connect", true, m_connection->version());
        // Which Oracle client was loaded, and from where. With
        // TORA_TEST_ORACLE_CLIENT_IN the run is one of a way to find the
        // client (PATH, ORACLE_HOME, Preferences): it has to be the one there
        if (!m_mysql && !m_pg)
        {
            const QString library = QDir::toNativeSeparators(toConnectionProviderRegistrySing::Instance().loaded("Oracle").value("LIBPATH").toString());
            const QString wanted = QDir::toNativeSeparators(QString::fromLocal8Bit(qgetenv("TORA_TEST_ORACLE_CLIENT_IN")));
            step("Oracle client: the one loaded", !library.isEmpty() && (wanted.isEmpty() || library.startsWith(wanted, Qt::CaseInsensitive)),
                 QString("%1, version %2%3").arg(library, toBugReport::oracleClientVersion(library),
                                                 wanted.isEmpty() ? QString() : QString("; wanted one in %1").arg(wanted)));
        }
    }
    catch (const QString &problem)
    {
        step("connect", false, problem);
    }
    catch (...)
    {
        step("connect", false, "an exception");
    }
    if (!m_connection)
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        leave(1);
    }

    // TORA_SMOKE_ONLY=look: what a new user sees, and nothing else: the main
    // window of a new profile with a connection and a SQL Editor that has
    // run a query, as a picture in the folder TORA_TEST_PICTURES names
    // what a new profile looks like, and the ways back and forth
    lookTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("look"))
    {
        lookPictures();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    // PostgreSQL's sslmode: a choice among the options of the connection
    // dialog, which reaches libpq
    if (m_pg)
    {
        m_doing = "sslmode";
        bool offered = false, chosen = false;
        QString shown;
        {
            toNewConnection dialog(m_window);
            dialog.Provider->setCurrentIndex(dialog.Provider->findText(PGSQL_PROVIDER));
            QComboBox *mode = dialog.OptionGroup->findChild<QComboBox*>("option_sslmode");
            QStringList boxes;
            for (const auto all = dialog.OptionGroup->findChildren<QCheckBox*>(); const QCheckBox *box : all)
                boxes << box->text();
            if (mode)
            {
                QStringList values;
                for (int i = 0; i < mode->count(); ++i)
                    values << mode->itemText(i);
                shown = values.join(",") + ", shown " + mode->currentText();
                // the default is no option at all: a connection saved before is the same one still
                offered = values == QStringList({ "disable", "prefer", "require", "verify-full" }) && mode->currentText() == "prefer"
                          && dialog.chosenOptions().isEmpty() && boxes.isEmpty();
                mode->setCurrentText("require");
                chosen = dialog.chosenOptions() == QStringList("sslmode=require");
            }
            if (!boxes.isEmpty())
                shown += "; boxes " + boxes.join(",");
        }
        const QString host = dsn.section('/', 0, 0).section(':', 0, 0), database = dsn.section('/', 1);
        const int port = dsn.section('/', 0, 0).section(':', 1).toInt();
        // "t"/"f": whether the session made with that mode is encrypted; else why there is none
        const auto encrypted = [&](const QString &mode) -> QString
        {
            try
            {
                // (ended through the registry, as every connection is)
                struct Tried
                {
                    toConnection *connection;
                    ~Tried()
                    {
                        toConnectionRegistry::discard(connection);
                    }
                } other{new toConnection(toConnectionOptions(QString::fromLatin1("QPSQL"), host, database, user, password, QString(), QString(),
                                                             port ? port : 5432, QSet<QString>({ "TEST", "sslmode=" + mode })))};
                toConnectionSubLoan session(*other.connection);
                toQuery query(session, "select case when ssl then 't' else 'f' end from pg_stat_ssl where pid = pg_backend_pid()", toQueryParams());
                return query.readValue().displayData();
            }
            catch (const QString &problem)
            {
                return problem.simplified().left(120);
            }
        };
        const QString off = encrypted("disable"), required = encrypted("require");
        // a server without SSL refuses "require"; one with it encrypts
        step("PostgreSQL: sslmode is a choice of the connection dialog (prefer by default) and reaches the server login",
             offered && chosen && off == "f" && (required == "t" || (required.contains("SSL", Qt::CaseInsensitive) && !qEnvironmentVariableIsSet("TORA_TEST_PG_SSL"))),
             QString("offered %1; chosen as an option %2; disable: encrypted %3; require: %4").arg(shown.isEmpty() ? "nothing" : shown, chosen ? "yes" : "no", off, required));
    }

    // Test in the connection dialog, for the login that is open: it makes a
    // session of its own, says so, and leaves the open connection alone
    {
        m_doing = "Test in the connection dialog";
        const QString address = QString(dsn).remove(QRegularExpression("^//"));
        const QString host = address.section('/', 0, 0).section(':', 0, 0), database = address.section('/', 1);
        const int port = address.section('/', 0, 0).section(':', 1).toInt();
        QString answer;
        QTimer boxes;
        connect(&boxes, &QTimer::timeout, this, [&answer]()
        {
            // only the dialog's own answer: another box (the offer of a local index)
            // is the watcher's
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                    box && (box->windowTitle().startsWith("Connection") || box->text().startsWith("Connection")))   // macOS: no title
            {
                answer = box->text();
                box->accept();
            }
        });
        boxes.start(50);
        const qsizetype before = toConnectionRegistrySing::Instance().connections().size();
        bool filled = false;
        {
            toNewConnection dialog(m_window);
            dialog.show();
            wait(200);
            const int entry = dialog.Provider->findData(m_connection->provider());
            if (entry >= 0 && !host.isEmpty() && !database.isEmpty())
            {
                dialog.Provider->setCurrentIndex(entry);
                wait(100);
                dialog.Host->setCurrentText(host);
                if (port)
                    dialog.Port->setValue(port);
                dialog.Database->setCurrentText(database);
                dialog.Username->setText(user);
                dialog.Password->setText(password);
                filled = true;
                dialog.testConnectionButton->click();
                wait(300);
            }
            dialog.reject();
        }
        boxes.stop();
        const QList<toConnection*> open = toConnectionRegistrySing::Instance().connections();
        const bool kept = open.size() == before && open.contains(m_connection);
        // a login given as a TNS alias cannot be typed into the form this way
        step("Connection dialog: Test of the login that is open succeeds and leaves the open connection open",
             kept && (!filled || answer == "Connection succeeded"),
             filled ? QString("answer \"%1\", the open connection %2").arg(answer, kept ? "still there" : "GONE")
                    : QString("not tried: the login is not host:port/database"));
        if (!kept)
        {
            printf("%d of %d steps failed\n", m_failed, m_steps);
            leave(1);
        }
    }

    // The Logging docklet. Experimental builds: it shows where the Oracle
    // client was looked for (TLOG channel 5), whichever database is tested.
    // Every build: the PL/SQL debugger's log, which is off until switched on
    // there.
    if (toDocklet *logging = toDocklet::docklet(QStringLiteral("Logging")))
    {
        logging->show();
        wait(1000);
        // It can be docked under the tools as well as at a side, and comes
        // back to the side it was at
        if (QMainWindow *window = m_window)
        {
            // from a side, whatever the layout had
            const Qt::DockWidgetArea before = window->dockWidgetArea(logging) == Qt::LeftDockWidgetArea ? Qt::LeftDockWidgetArea : Qt::RightDockWidgetArea;
            window->addDockWidget(before, logging);
            wait(300);
            const bool allowed = logging->isAreaAllowed(Qt::BottomDockWidgetArea);
            window->addDockWidget(Qt::BottomDockWidgetArea, logging);
            wait(300);
            const Qt::DockWidgetArea under = window->dockWidgetArea(logging);
            const QSize there = logging->size();
            const bool wide = there.width() > there.height();
            window->addDockWidget(before, logging);
            wait(300);
            // ... and by hand: dragged by its title to the lower edge of
            // the tools
            QString dragged;
            bool draggedThere = false;
            {
                const auto mouse = [logging](QEvent::Type type, const QPoint &global, Qt::MouseButtons held) {
                    QMouseEvent event(type, logging->mapFromGlobal(global), global,
                                      type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton, held, Qt::NoModifier);
                    QApplication::sendEvent(logging, &event);
                    QCoreApplication::processEvents();
                };
                const QRect tools = window->centralWidget()->rect();
                const QPoint from = logging->mapToGlobal(QPoint(logging->width() / 2, 8));
                const QPoint to = window->centralWidget()->mapToGlobal(QPoint(tools.center().x(), tools.bottom() - 20));
                mouse(QEvent::MouseButtonPress, from, Qt::LeftButton);
                for (int i = 1; i <= 20; i++)
                {
                    mouse(QEvent::MouseMove, from + (to - from) * i / 20, Qt::LeftButton);
                    wait(30);
                }
                wait(300);
                mouse(QEvent::MouseButtonRelease, to, Qt::NoButton);
                wait(500);
                draggedThere = window->dockWidgetArea(logging) == Qt::BottomDockWidgetArea && !logging->isFloating();
                dragged = QString("after a drag by its title to the lower edge: area %1, floating %2")
                          .arg(int(window->dockWidgetArea(logging))).arg(logging->isFloating());
                logging->setFloating(false);
                window->addDockWidget(before, logging);
                wait(300);
            }
            step("Logging docklet: it can be docked under the tools",
                 allowed && under == Qt::BottomDockWidgetArea && wide && draggedThere && window->dockWidgetArea(logging) == before,
                 dragged + QString("; bottom allowed %1, area there %2, %3 by %4, back at area %5 (was %6)")
                 .arg(allowed).arg(int(under)).arg(there.width()).arg(there.height())
                 .arg(int(window->dockWidgetArea(logging))).arg(int(before)));
        }
#ifdef Q_OS_WIN
        // Windows: the OpenSSL in the process is TOra's own, loaded at the
        // start by full path, whatever a client's folder holds
        {
            const QString folder = QDir::toNativeSeparators(QCoreApplication::applicationDirPath());
            const QString crypto = toLoadedLibraryPath("libcrypto-3-x64.dll"), ssl = toLoadedLibraryPath("libssl-3-x64.dll");
            const QStringList said = toOwnLibrariesLog();
            step("Windows: the OpenSSL libraries in the process are those of TOra's own folder, loaded at the start",
                 crypto.startsWith(folder, Qt::CaseInsensitive) && ssl.startsWith(folder, Qt::CaseInsensitive)
                 && said.size() == 2 && said.value(0).contains(": loaded ") && said.value(1).contains(": loaded "),
                 QString("in the process: %1, %2; MySQL client of the Preferences folder: %3; at the start: %4")
                     .arg(crypto, ssl, qEnvironmentVariableIsSet("TORA_TEST_MYSQL_HOME_PREFERENCE") ? toLoadedLibraryPath("libmysql.dll") : QString("none set"),
                          said.join(" / ")));
        }
#endif
        const QPlainTextEdit *text = logging->findChild<QPlainTextEdit *>();
#ifdef TORA_EXPERIMENTAL
        const QStringList lines = text ? text->toPlainText().split('\n', Qt::SkipEmptyParts) : QStringList();
        const QStringList searched = lines.filter(QRegularExpression(QStringLiteral("^(searching|found|skipping) ")));
        step("Logging docklet: where the Oracle client was looked for",
             !searched.isEmpty(),
             searched.isEmpty() ? QString("%1 lines, none about the client search").arg(lines.size())
                                : QString("%1 lines, e.g. %2").arg(searched.size()).arg(searched.filter(QRegularExpression("^skipping ")).value(0, searched.filter(QRegularExpression("^found ")).value(0, searched.first()))));
#endif
        QCheckBox *debugger = logging->findChild<QCheckBox *>(QStringLiteral("debuggerLog"));
        const bool offAtFirst = debugger && !debugger->isChecked() && !toDebugLog::enabled();
        TODEBUGLOG(QStringLiteral("smoke test"), QStringLiteral("a line while switched off"));
        if (debugger)
            debugger->setChecked(true);
        TODEBUGLOG(QStringLiteral("smoke test"), QStringLiteral("a line while switched on"));
        if (debugger)
            debugger->setChecked(false);
        TODEBUGLOG(QStringLiteral("smoke test"), QStringLiteral("a line after switching off"));
        wait(500);
        const QString shown = text ? text->toPlainText() : QString();
        const bool right = shown.contains("debugger smoke test: a line while switched on") && !shown.contains("a line while switched off") && !shown.contains("a line after switching off");
        step("Logging docklet: the debugger's log is off until switched on there, and then shows its lines",
             offAtFirst && right,
             !debugger ? QString("no switch in the docklet") : !offAtFirst ? QString("it was on at the start") : right ? QString() : QString("the docklet shows: ") + shown.right(300));
        logging->hide();
    }
    wait(1500);
    bool alive = look("connect");
    // Issue 29: a new SQL Editor takes its highlighter from the preference,
    // whose Native choice is the Oracle lexer on an Oracle connection only
    if (alive)
    {
        {
            // the tabs of the tool windows: as wide as their words, the tool by name, the whole title as the tooltip
            m_doing = "Window tabs";
            const qsizetype had = toWorkSpaceSingle::Instance().toolWindowList().size();
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                    tool->createWindow();
            waitUntil([&]() { return toWorkSpaceSingle::Instance().toolWindowList().size() > had; }, 10);
            const QList<toToolWidget*> windows = toWorkSpaceSingle::Instance().toolWindowList();
            QTabBar *bar = m_window->findChild<QTabBar*>("ToolWidgetArea");
            QString said;
            bool brief = bar && !bar->expanding() && !windows.isEmpty() && bar->count() == windows.size();
            for (int i = 0; brief && i < bar->count(); ++i)
            {
                said += bar->tabText(i) + " | " + bar->tabToolTip(i) + "; ";
                brief = !bar->tabText(i).isEmpty() && !bar->tabText(i).contains(m_connection->description())
                        && bar->tabToolTip(i).contains(m_connection->description()) && bar->tabToolTip(i).endsWith(bar->tabText(i));
            }
            step("Window tabs: as wide as their words, named by the tool, with the whole title as the tooltip", brief, said);
            if (!windows.isEmpty() && windows.size() > had)
                toWorkSpaceSingle::Instance().closeToolWidget(windows.last());
        }
        m_doing = "Syntax highlighting preference";
        toConfiguration &configuration = toConfigurationNewSingle::Instance();
        const QVariant before = configuration.option(ToConfiguration::Editor::SyntaxHighlightingInt);
        auto opened = [&](int preference, bool pick) {
            configuration.setOption(ToConfiguration::Editor::SyntaxHighlightingInt, QVariant(preference));
            QSet<toToolWidget*> known;
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                known.insert(window);
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                    tool->createWindow();
            wait(1000);
            QString result = "no editor";
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(window); sheet && !known.contains(window))
                {
                    result = QString::number(int(sheet->editor()->highlighter()));
                    if (pick)
                    {
                        // The user's own choice in the status bar, then the editor hidden and shown again
                        // (off screen nothing makes the window the active one by itself)
                        m_window->activateWindow();
                        if (m_window->windowHandle())
                            m_window->windowHandle()->requestActivate();
                        sheet->editor()->setFocus();
                        wait(200);
                        if (QApplication::focusWidget() != sheet->editor())
                        {
                            // a test run without the desktop's keyboard (macOS over ssh): the pick cannot be made
                            result += " pick not possible";
                            sheet->editor()->setModified(false);
                            toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                            wait(300);
                            continue;
                        }
                        toHighlighterTypeButtonSingle::Instance().setValue(toSqlText::None);
                        emit toHighlighterTypeButtonSingle::Instance().toggled(int(toSqlText::None));
                        wait(200);
                        sheet->editor()->hide();
                        sheet->editor()->show();
                        wait(200);
                        result += QString(" picked %1").arg(int(sheet->editor()->highlighter()));
                    }
                    sheet->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                    wait(300);
                }
            return result;
        };
        const QString native = opened(1, false);
        const QString plain = opened(0, false);
        const QString picked = opened(1, true);
        configuration.setOption(ToConfiguration::Editor::SyntaxHighlightingInt, before);
        const QString wanted = QString::number(int(m_oracle ? toSqlText::Oracle : toSqlText::QsciSql));
        step(QString("Syntax highlighting: a new SQL Editor takes the preference; Native is the Oracle lexer only on Oracle (here %1)").arg(m_oracle ? "Oracle" : "QsciSQL"),
             native == wanted && plain == QString::number(int(toSqlText::QsciSql))
                 && (picked == wanted + QString(" picked %1").arg(int(toSqlText::None)) || picked == wanted + " pick not possible"),
             QString("Native: %1 (wanted %2); QsciSQL: %3; Native, then None picked in the status bar and shown again: %4").arg(native, wanted, plain, picked));
    }
    if (alive)
    {
        // a color added in "Connection colors" is there when the dialog opens
        // again, and is in the settings saved (issue #88)
        m_doing = "Connection colors";
        toConfiguration &configuration = toConfigurationNewSingle::Instance();
        const QVariant before = configuration.option(ToConfiguration::Global::ColorizedConnectionsMap);
        {
            ConnectionColorsDialog dialog(m_window);
            QTreeWidgetItem *item = new QTreeWidgetItem(dialog.treeWidget);
            item->setText(1, "Smoke test color");
            item->setText(2, "#123456");
            QMetaObject::invokeMethod(&dialog, "accept");
        }
        QStringList again;
        {
            ConnectionColorsDialog dialog(m_window);
            for (int i = 0; i < dialog.treeWidget->topLevelItemCount(); ++i)
                again << dialog.treeWidget->topLevelItem(i)->text(2) + " " + dialog.treeWidget->topLevelItem(i)->text(1);
        }
        configuration.saveAll();
        QString saved;
        {
            QSettings file(configuration.settingsFileName(), QSettings::defaultFormat());
            for (const QString &key : file.allKeys())
                if (key.contains("ColorizedConnectionsMap"))
                    saved += key + "=" + file.value(key).toString() + QStringList(file.value(key).toMap().keys()).join(",") + " ";
        }
        configuration.setOption(ToConfiguration::Global::ColorizedConnectionsMap, before);
        configuration.saveAll();
        step("Connection colors: a color added is there when the dialog opens again, and in the settings saved",
             again.contains("#123456 Smoke test color") && saved.contains("123456"),
             QString("dialog again: %1; saved: %2").arg(again.join(", "), saved.isEmpty() ? QString("nothing") : saved.left(300)));
    }
    if (alive)
    {
        // long lines wrap in a new editor when the option says so; the text is not changed
        m_doing = "Wrap long lines preference";
        toConfiguration &configuration = toConfigurationNewSingle::Instance();
        const QVariant before = configuration.option(ToConfiguration::Editor::WrapLinesBool);
        const QString longLine = QString("select ") + QString("'a long line that is wider than the editor', ").repeated(30) + "1 from dual";
        auto opened = [&](bool wrap) {
            configuration.setOption(ToConfiguration::Editor::WrapLinesBool, QVariant(wrap));
            QSet<toToolWidget*> known;
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                known.insert(window);
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                    tool->createWindow();
            wait(1000);
            QString result = "no editor";
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(window); sheet && !known.contains(window))
                {
                    sheet->editor()->setText(longLine);
                    wait(300);
                    // the rows the one line takes on screen
                    const int rows = int(sheet->editor()->SendScintilla(QsciScintilla::SCI_WRAPCOUNT, 0));
                    result = QString("%1 line, %2 %3, text %4").arg(sheet->editor()->lines()).arg(rows).arg(rows == 1 ? "row" : "rows")
                             .arg(sheet->editor()->text() == longLine ? "unchanged" : "CHANGED");
                    sheet->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                    wait(300);
                }
            return result;
        };
        const QString wrapped = opened(true);
        const QString plain = opened(false);
        configuration.setOption(ToConfiguration::Editor::WrapLinesBool, before);
        step("Editor: with \"Wrap long lines\" a long line takes several rows and stays one line; without it, one row",
             wrapped.startsWith("1 line, ") && !wrapped.contains(" 1 row,") && wrapped.endsWith("unchanged") && plain == "1 line, 1 row, text unchanged"
             && !before.toBool(),
             QString("on: %1; off: %2; default %3").arg(wrapped, plain, before.toBool() ? "on" : "off"));
    }
    if (alive)
    {
        // the editor's colors and font: a word of each kind, the cursor on line 3
        m_doing = "Editor colors";
        QSet<toToolWidget*> known;
        for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
            known.insert(window);
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                tool->createWindow();
        wait(1000);
        for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
            if (toWorksheet *sheet = qobject_cast<toWorksheet*>(window); sheet && !known.contains(window))
            {
                sheet->editor()->setText("-- departments with more than :minimum people\n"
                                         "select d.department_name as \"Department\",\n"
                                         "       count(*) + 1 as people, upper(d.location) as place\n"
                                         "  from departments d join employees e on e.department_id = d.department_id\n"
                                         " where d.status = 'OPEN'\n"
                                         " group by d.department_name, d.location;\n");
                sheet->window()->resize(1300, 800);
                sheet->editor()->setCursorPosition(2, 10);
                sheet->editor()->setFocus();
                wait(800);
                {
                    // the font used when none is chosen, and what the editor shows
                    const QFontInfo standard(toEditorTheme::defaultCodeFont());
#if defined(Q_OS_WIN)
                    const bool right = standard.family() == "Cascadia Mono" || standard.family() == "Consolas";
#elif defined(Q_OS_MACOS)
                    const bool right = standard.family() == "Menlo";
#else
                    const bool right = standard.fixedPitch();
#endif
                    const QFontInfo shown(sheet->editor()->lexer() ? sheet->editor()->lexer()->font(toSyntaxAnalyzer::Keyword) : sheet->editor()->font());
                    // Qt's offscreen platform on Windows has no fonts at all
                    if (QFontDatabase::families().isEmpty())
                        printf("SKIP  Editor: the default font: this platform (%s) has no fonts\n", qPrintable(QGuiApplication::platformName()));
                    else
                    step("Editor: the font used when none is chosen is a fixed font the system draws well, and the editor's words use it",
                         right && shown.family() == standard.family(), QString("default %1 %2 pt, fixed pitch %3; the editor shows %4 %5 pt")
                                    .arg(standard.family()).arg(standard.pointSizeF()).arg(standard.fixedPitch() ? "yes" : "no")
                                    .arg(shown.family()).arg(shown.pointSizeF()));
                    // the light scheme: every word's color 4.5:1 or more against white and
                    // against the current line's tint at its default strength (WCAG AA)
                    const auto luminance = [](const QColor &color) {
                        const auto part = [](double c) { return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
                        return 0.2126 * part(color.redF()) + 0.7152 * part(color.greenF()) + 0.0722 * part(color.blueF());
                    };
                    const auto contrast = [&](const QColor &a, const QColor &b) {
                        const double x = luminance(a), y = luminance(b);
                        return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
                    };
                    const QColor white(Qt::white);
                    const QColor tint("#3daee9");
                    const int alpha = toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::CaretLineAlphaInt).toInt();   // the test starts with no settings: the default
                    const QColor line = QColor::fromRgbF(1 - (1 - tint.redF()) * alpha / 255.0, 1 - (1 - tint.greenF()) * alpha / 255.0,
                                                         1 - (1 - tint.blueF()) * alpha / 255.0);
                    const toStylesMap light = toEditorTheme::builtinStyles(false, toEditorTheme::defaultCodeFont());
                    double worst = 99;
                    QString weakest;
                    QStringList short_;
                    for (auto it = light.begin(); it != light.end(); ++it)
                    {
                        const double least = std::min(contrast(it.value().FGColor, white), contrast(it.value().FGColor, line));
                        if (least < worst)
                        {
                            worst = least;
                            weakest = it.value().Name + " " + it.value().FGColor.name();
                        }
                        if (least < 4.5)
                            short_ << QString("%1 %2 %3").arg(it.value().Name, it.value().FGColor.name()).arg(least, 0, 'f', 2);
                    }
                    step("Editor: in the light colors every kind of word reads at 4.5:1 or more, on the current line too",
                         short_.isEmpty(), short_.isEmpty() ? QString("lowest %1:1 (%2), current line %3").arg(worst, 0, 'f', 2).arg(weakest, line.name())
                                                            : "short: " + short_.join(", "));
                }
                {
                    // the two number margins say which numbers they give
                    toSqlText *editor = sheet->editor();
                    const int fileX = editor->marginWidth(0) / 2;
                    int statementX = 0;
                    for (int m = 0; m < 2; ++m)
                        statementX += editor->marginWidth(m);
                    statementX += editor->marginWidth(2) / 2;
                    const QString file = editor->marginToolTip(fileX), statement = editor->marginToolTip(statementX);
                    step("Editor: the file's line numbers and the statement's line numbers each say which they are",
                         file.contains("file") && statement.contains("statement") && editor->marginWidth(2) > 0,
                         QString("left margin: \"%1\"; statement margin (%2 px): \"%3\"").arg(file).arg(editor->marginWidth(2)).arg(statement));
                }
                if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
                    sheet->editor()->grab(QRect(0, 0, 900, 150)).save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/editor.png");
                sheet->editor()->setModified(false);
                toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                wait(300);
            }
    }
    // TORA_SMOKE_ONLY=catalog: the Schema Browser for a login that reads the dictionary only, alone
    if (alive && m_oracle)
        catalogRoleTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("catalog"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=pgtransaction: how a PostgreSQL session's transaction and schema end, alone
    if (m_pg && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("pgtransaction"))
    {
        pgTransactionTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=loblife: Oracle LOB values that outlive their session, alone
    if (alive && m_oracle)
        lobLifeTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("loblife"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=ownership: closing a connection that is still in use, alone
    if (alive)
        ownershipTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("ownership"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=exit: TOra is closed as its user closes it, with or
    // without work that has not finished (TORA_TEST_EXIT). The runner
    // judges how the program ended.
    if (alive && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("exit"))
    {
        exitTest();
        return;
    }
    // TORA_SMOKE_ONLY=audit: every tool opened, every tab of it shown, and
    // what each showed written down. No step of it fails by itself: the
    // lines are read by a person.
    if (alive && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("audit"))
    {
        auditTools();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    if (alive && m_oracle)
        debuggerTest();
    // TORA_SMOKE_ONLY=import: the import of table data alone, to work on it
    if (alive && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("import"))
    {
        importTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=debugger: the steps up to here and the debugger's,
    // nothing that makes or changes other objects of the login
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("debugger"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    // ---- every tool that has a menu entry and takes this connection
    toWorksheet *sheet = nullptr;
    toBrowser *browser = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!alive)
            break;
        if (!tool->menuItem() || !tool->canHandle(*m_connection) || !tool->offered())
            continue;
        const QString name = QString::fromLatin1(tool->menuItem());
        m_doing = "open " + name;
        const qsizetype before = toWorkSpaceSingle::Instance().toolWindowList().size();
        QString problem;
        try
        {
            tool->createWindow();
        }
        catch (const QString &thrown)
        {
            problem = thrown;
        }
        catch (...)
        {
            problem = "an exception";
        }
        wait(2000);
        const QList<toToolWidget*> windows = toWorkSpaceSingle::Instance().toolWindowList();
        // a tool may be a panel at the side and not a window: no window is no failure
        step("open " + name, problem.isEmpty(), problem.isEmpty() && windows.size() == before ? QString("no window: a panel, or it was open") : problem);
        alive = look("open " + name);
        for (toToolWidget *window : windows)
        {
            if (toWorksheet *found = qobject_cast<toWorksheet*>(window))
                sheet = found;
            if (toBrowser *found = qobject_cast<toBrowser*>(window))
                browser = found;
        }
    }

    if (alive && browser)
        oldToolsTest(browser);
    alive = alive && look("the tools found broken by the audit");

    // The Schema Browser's Refresh is in the assistant's list of actions by that name
    if (alive && browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(300);
        QString found;
        for (const toAssistantGui::Found &each : toAssistantGui::actions(m_window, browser))
            if (each.action && each.action->objectName() == "browserRefresh")
                found = each.described.id + " / " + each.described.tooltip;
        step("Schema Browser: Refresh is listed for the assistant as browserRefresh", found.startsWith("browserrefresh") || found.startsWith("browserRefresh"),
             found.isEmpty() ? QString("not listed") : found);
    }

    // ---- a query in the SQL Editor, and its plan
    if (alive && sheet)
    {
        m_doing = "SQL Editor";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(500);
        sheet->editor()->setText(m_mysql ? "select now(), current_user()" : m_pg ? "select now(), current_user" : "select sysdate, user from dual");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(1000);
        QStringList row;
        const bool triggered = trigger(sheet, "Execute current statement");
        const bool rows = triggered && waitForRows(sheet, 20, &row);
        const toAssistantContext::Grid seen = toAssistantGui::readGrid(sheet, 5);
        step("SQL Editor: execute a query", rows, !triggered ? QString("the action \"Execute current statement\" was not found or is disabled")
             : rows ? row.join(" | ") : QString("no row came (%1)").arg(seen.problem.isEmpty() ? QString("the grid has %1 rows").arg(seen.rows.size()) : seen.problem));
        alive = look("execute a query");
        if (alive && m_oracle)
        {
            // an NCLOB is read in the form of the national character set (ORA-24806 ended the program)
            sheet->editor()->setText("select to_nclob('national text') n from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            QStringList national;
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &national);
            step("SQL Editor: an NCLOB column is read", came && national.join(" ").contains("national text"), national.join(" | "));
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // What the result grid looks like here: its font, the height of a
            // row, the alternating rows. Said in the step (the look depends on
            // the platform, its fonts and Qt); TORA_SMOKE_PICTURES keeps a picture.
            sheet->editor()->setText("select level n, 'row ' || level t, to_char(sysdate + level, 'YYYY-MM-DD') d, level * 1.5 x from dual connect by level <= 14");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(700);
            QTableView *grid = nullptr;
            for (QTableView *view : sheet->findChildren<QTableView*>())
                if (view->isVisible() && view->model() && view->model()->rowCount() >= 14)
                    grid = view;
            QString look = "no grid";
            if (grid)
            {
                const QFontInfo font(grid->font());
                look = QString("%1 %2 pt (%3 px), UI font %4 pt, row %5 px, text %6 px high, alternating rows %7, style %8, Qt %9")
                       .arg(font.family()).arg(font.pointSizeF()).arg(font.pixelSize()).arg(QFontInfo(QApplication::font()).pointSizeF())
                       .arg(grid->rowHeight(0)).arg(grid->fontMetrics().height()).arg(grid->alternatingRowColors() ? "on" : "off")
                       .arg(QApplication::style()->name(), QString::fromLatin1(qVersion()));
            }
            step("Result grid: rows alternate, and a row is as high as its text needs",
                 came && grid && grid->alternatingRowColors() && grid->rowHeight(0) >= grid->fontMetrics().height() && grid->rowHeight(0) <= grid->fontMetrics().height() + 8, look);
            if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
            {
                sheet->window()->resize(1300, 800);
                wait(500);
                sheet->window()->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/result-grid.png");
            }
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // A LOB that cannot be read (a BFILE in a directory that is not
            // there) shows the reason in its cell: reading it ended the program
            sheet->editor()->setText("select 'before' b, bfilename('TORA_NO_SUCH_DIRECTORY', 'none.bin') f, 'after' a from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            const QString all = grid.rows.isEmpty() ? grid.problem : grid.rows.first().join(" | ");
            step("SQL Editor: a LOB that cannot be read shows the reason in its cell",
                 came && all.contains("before") && all.contains("after") && all.contains("could not be read") && all.contains("ORA-"), all);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // The same with nothing beside it: a query cannot be fetched
            // with no column defined at all (it failed with ORA-24374), so
            // the object is fetched and given back unread
            sheet->editor()->setText("select sys.aq$_agent('a', null, null) agent from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            QStringList lines;
            for (const QStringList &line : grid.rows)
                lines << line.join(" | ");
            const QString all = lines.join(" / ");
            step("SQL Editor: a query of an object type column alone runs, showing its type",
                 came && grid.rows.size() == 3 && all.count("{SYS.AQ$_AGENT}") == 3,
                 came ? all : grid.problem.isEmpty() ? QString("no rows") : grid.problem);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // A column of a type TOra has no reader for (an object type): the
            // query runs, the column shows the name of its type, and the
            // columns around it and every row come (issues #90, #138)
            sheet->editor()->setText("select level n, sys.aq$_agent('a', null, null) agent, 'after' || level t from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20);
            wait(500);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            QStringList lines;
            for (const QStringList &line : grid.rows)
                lines << line.join(" | ");
            const QString all = lines.join(" / ");
            step("SQL Editor: a query with an object type column runs, the column showing its type",
                 came && grid.rows.size() == 3 && all.count("{SYS.AQ$_AGENT}") == 3 && all.contains("after1") && all.contains("after3"),
                 came ? all : grid.problem);
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // XMLTYPE: its text shows, without Oracle's XML library (it was
            // "{SYS.XMLTYPE}", before that the query failed; issue #90). A
            // short one, none, and one of some 300,000 characters among
            // other columns.
            sheet->editor()->setText("select level n,\n"
                                     "       case level when 1 then xmltype('<a><b>1</b><c x=\"2\">text ' || chr(38) || 'amp; more</c></a>')\n"
                                     "                  when 3 then (select xmlelement(\"r\", xmlagg(xmlelement(\"i\", rpad('z', 1000, 'z')))) from dual connect by level <= 300)\n"
                                     "       end doc,\n"
                                     "       'after' || level t\n"
                                     "from dual connect by level <= 3");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
            wait(500);
            QString first, second, third, tail, seen;
            int length = -1;
            for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            {
                const QAbstractItemModel *model = view->model();
                if (!view->isVisible() || !model)
                    continue;
                seen += QString("[%1 x %2] ").arg(model->rowCount()).arg(model->columnCount());
                if (model->rowCount() != 3 || model->columnCount() < 4)
                    continue;
                const int doc = model->columnCount() - 2;
                first = model->data(model->index(0, doc), Qt::EditRole).toString();
                second = model->data(model->index(1, doc), Qt::EditRole).toString();
                third = model->data(model->index(2, doc), Qt::EditRole).toString();
                tail = model->data(model->index(2, doc + 1), Qt::EditRole).toString();
                length = third.size();
            }
            if (length < 0)
                first = "no grid of 3 rows: " + seen + toAssistantGui::readGrid(sheet, 5).problem;
            // the long one comes whole: the limit for LONG values is not for documents
            const int most = toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::MaxLong).toInt();
            const bool longRight = third.startsWith("<r><i>zzzz") && length > 300000 && third.endsWith("</i></r>");
            step("SQL Editor: an XMLTYPE column shows its text",
                 // (the client writes a document out with line breaks and indents)
                 came && QString(first).remove(QRegularExpression(">\\s+<")).trimmed().isEmpty() == false
                 && QString(first).replace(QRegularExpression(">\\s+<"), "><").trimmed() == "<a><b>1</b><c x=\"2\">text &amp; more</c></a>"
                 && (second.isEmpty() || second == "{null}") && longRight && tail == "after3",
                 QString("short \"%1\"; none \"%2\"; long %3 characters (LONG limit %4), begins \"%5\", ends \"%6\"; column after \"%7\"")
                 .arg(first, second).arg(length).arg(most).arg(third.left(12), third.right(10), tail));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // The cell editor shows a value that is JSON laid out, folding
            // at its objects and arrays: text that is JSON on every
            // database, and the database's own JSON type where it has one.
            // Nothing of the value changes: the 20 digits stay.
            const QString text = "{\"a\":1,\"b\":[1,2,{\"c\":null}],\"n\":12345678901234567890.5}";
            const bool native = !m_oracle || !(m_connection->version() < "23");
            const QString own = m_mysql ? "json_object('k', json_array(1, 2))"
                                : m_pg ? "'{\"k\": [1, 2]}'::jsonb"
                                : native ? "json('{\"k\":[1,2]}')" : "'{\"k\":[1,2]}'";
            sheet->editor()->setText("select '" + text + "' j, " + own + " o, 'plain {text}' p" + QString(m_oracle ? " from dual" : ""));
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
            wait(500);
            QString seen, laid, ownLaid, folded;
            bool offered = false, shown = false, ownOffered = false, plainOffered = true, textKept = false, foldable = false, backToText = false;
            for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            {
                QAbstractItemModel *model = view->model();
                if (!view->isVisible() || !model || model->rowCount() != 1 || model->columnCount() < 4)
                    continue;
                seen = QString("[%1 x %2]").arg(model->rowCount()).arg(model->columnCount());
                const int first = model->columnCount() - 3;
                const bool before = QSettings().value("memoEditor/jsonView", true).toBool();
                QSettings().remove("memoEditor/jsonView");
                {
                    toModelEditor memo(view, model, model->index(0, first), false, false);
                    wait(200);
                    offered = memo.jsonOffered();
                    shown = memo.jsonShown() && memo.findChild<QsciScintilla*>("memoJson")->isVisible();
                    laid = memo.jsonText();
                    // the editor beside it holds the value as it came
                    for (toScintilla *editor : memo.findChildren<toScintilla*>())
                        textKept = textKept || editor->text() == text;
                    // Fold: the lines below the first level go out of sight, and come back
                    QsciScintilla *json = memo.findChild<QsciScintilla*>("memoJson");
                    QAction *fold = memo.findChild<QAction*>("memoJsonFold"), *as = memo.findChild<QAction*>("memoJsonView");
                    const auto visibleLines = [json]()
                    {
                        int count = 0;
                        for (int line = 0; line < json->lines(); ++line)
                            if (json->SendScintilla(QsciScintilla::SCI_GETLINEVISIBLE, line))
                                ++count;
                        return count;
                    };
                    const int all = visibleLines();
                    if (fold)
                        fold->trigger();
                    wait(100);
                    const int less = visibleLines();
                    if (fold)
                        fold->trigger();
                    wait(100);
                    foldable = fold && less < all && visibleLines() == all;
                    folded = QString("%1 lines, %2 folded").arg(all).arg(less);
                    // the JSON button off: the text as it is stored
                    if (as)
                        as->trigger();
                    wait(100);
                    backToText = as && !memo.jsonShown() && !json->isVisible();
                    memo.close();
                }
                // the choice was kept by that click: put back for the next ones
                QSettings().remove("memoEditor/jsonView");
                {
                    toModelEditor memo(view, model, model->index(0, first + 1), false, false);
                    wait(200);
                    ownOffered = memo.jsonOffered();
                    ownLaid = memo.jsonText();
                    memo.close();
                }
                // an Oracle client older than 21 is given the JSON type as a BLOB: no text to lay out
                if (m_oracle && model->data(model->index(0, first + 1), Qt::EditRole).toString().startsWith("Datatype: Oracle BLOB"))
                {
                    ownOffered = true;
                    ownLaid = "\"k\": [\n (a BLOB: an Oracle client older than 21)";
                }
                {
                    toModelEditor memo(view, model, model->index(0, first + 2), false, false);
                    wait(200);
                    plainOffered = memo.jsonOffered() || memo.jsonShown();
                    memo.close();
                }
                QSettings().setValue("memoEditor/jsonView", before);
            }
            const QString expected = "{\n  \"a\": 1,\n  \"b\": [\n    1,\n    2,\n    {\n      \"c\": null\n    }\n  ],\n  \"n\": 12345678901234567890.5\n}";
            step("Cell editor: a value that is JSON opens laid out and folds; other text opens as it is",
                 came && offered && shown && laid == expected && textKept && foldable && backToText
                 && ownOffered && ownLaid.contains("\"k\": [\n") && !plainOffered,
                 came ? QString("grid %1; JSON offered %2, shown %3, text kept %4; %5; back to text %6; the database's own JSON offered %7: %8; plain text offered %9; laid out: %10")
                 .arg(seen).arg(offered).arg(shown).arg(textKept).arg(folded).arg(backToText).arg(ownOffered)
                 .arg(QString(ownLaid).replace('\n', ' ')).arg(plainOffered).arg(QString(laid).replace('\n', ' ').left(200))
                 : toAssistantGui::readGrid(sheet, 5).problem);
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // part of a line selected: that part runs, not the whole line
            const QString dual = m_oracle ? " from dual" : "";
            sheet->editor()->setText("select 'part' p" + dual + " where 1=2");
            sheet->editor()->setSelection(0, 0, 0, int(QString("select 'part' p" + dual).size()));
            sheet->editor()->setFocus();
            wait(300);
            QStringList part;
            const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &part);
            step("SQL Editor: with part of a line selected, exactly that part runs", ran && part.join(" ").contains("part"), part.join(" | "));
            // A statement over several lines, its semicolon on a line of its
            // own, run with the cursor on its first line and on its second:
            // the whole statement runs each time, its WHERE with it (issue
            // 150: "From clause is missing", or the statement without its WHERE)
            {
                const QString from = m_pg ? QString("from (select 1) d") : QString("from dual");
                QStringList problems;
                const auto runAt = [&](const QString &text, int line, const QString &wanted)
                {
                    sheet->editor()->setText(text);
                    sheet->editor()->setCursorPosition(line, 2);
                    sheet->editor()->setFocus();
                    wait(300);
                    QStringList row;
                    const bool ran = trigger(sheet, "Execute current statement");
                    wait(1500);
                    waitIdle(sheet, 20);
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                    const QString got = grid.rows.isEmpty() ? QString("(no rows)") : grid.rows.first().join(" ");
                    if (!ran || !got.contains(wanted))
                        problems << QString("cursor on line %1: %2").arg(line + 1).arg(got.left(80));
                };
                const QString three = "select 'whole' w\n" + from + "\nwhere 1 = 1\n;\n";
                runAt(three, 0, "whole");
                runAt(three, 1, "whole");
                runAt(three, 2, "whole");
                const QString two = "select 'unfiltered' u " + from + "\nwhere 1 = 2\n;\n";
                runAt(two, 0, "(no rows)");
                runAt(two, 1, "(no rows)");
                step("SQL Editor: a statement over several lines runs whole from any of its lines, its WHERE with it",
                     problems.isEmpty(), problems.join("; "));
            }
            // Opening the File menu lit Commit and Rollback for any open
            // connection, and pressing them then took TOra down (issue 134):
            // with nothing to commit they stay grey, menu opened or not
            {
                if (sheet->hasTransaction())
                    rollBack(sheet);
                wait(500);
                QAction *commit = nullptr, *rollback = nullptr;
                QMenu *fileMenu = nullptr;
                for (QWidget *widget : QApplication::allWidgets())
                    if (QMenu *menu = qobject_cast<QMenu*>(widget))
                        for (QAction *action : menu->actions())
                        {
                            if (action->text().remove('&') == "Commit Connection")
                            {
                                commit = action;
                                fileMenu = menu;
                            }
                            else if (action->text().remove('&') == "Rollback Connection")
                                rollback = action;
                        }
                const bool before = commit && rollback && !commit->isEnabled() && !rollback->isEnabled();
                if (fileMenu)
                    emit fileMenu->aboutToShow();
                wait(300);
                const bool after = commit && rollback && !commit->isEnabled() && !rollback->isEnabled();
                step("File menu: opening it does not light Commit and Rollback when nothing waits to be committed",
                     before && after, QString("found: %1; grey before the menu opened: %2, after: %3").arg(commit && rollback).arg(before).arg(after));
            }
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // Substitution variables ("&name"): on Oracle a statement asks for
            // their values before it is sent, as SQL*Plus and Toad do; on the
            // other databases "&" is an operator and nothing is asked
            struct Asked { int windows = 0; QStringList fields; QString intro; bool progressShown = false; };
            // runs "run" with a hand at the ready that fills in and answers the question when it comes
            // (waitTicks: tenths of a second the question stays open first)
            const auto answering = [&](const QMap<QString, QString> &answers, bool ok, const std::function<void()> &run, int waitTicks = 0)
            {
                Asked asked;
                QTimer hand;
                QObject::connect(&hand, &QTimer::timeout, &hand, [&]()
                {
                    QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                    if (!dialog || dialog->objectName() != "substitutionDialog" || dialog->property("smokeAnswered").toBool())
                        return;
                    const int ticks = dialog->property("smokeTicks").toInt();
                    if (ticks < waitTicks)
                    {
                        dialog->setProperty("smokeTicks", ticks + 1);
                        return;
                    }
                    dialog->setProperty("smokeAnswered", true);
                    ++asked.windows;
                    if (const QLabel *intro = dialog->findChild<QLabel*>("substitutionIntro"))
                        asked.intro = intro->text();
                    // the progress window of a script is out of the way while the question is asked
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (qobject_cast<QProgressDialog*>(top) && top->isVisible())
                            asked.progressShown = true;
                    const QList<QLineEdit*> edits = dialog->findChildren<QLineEdit*>();
                    for (QLineEdit *edit : edits)
                    {
                        const QString name = edit->objectName().mid(int(strlen("substitution_")));
                        asked.fields << name;
                        if (answers.contains(name))
                            edit->setText(answers.value(name));
                    }
                    if (ok)
                        dialog->accept();
                    else
                        dialog->reject();
                });
                hand.start(100);
                run();
                wait(400);
                hand.stop();
                return asked;
            };
            // the statement at the cursor, run with Execute
            const auto execute = [&](const QString &text)
            {
                sheet->editor()->setText(text);
                sheet->editor()->setCursorPosition(0, 2);
                sheet->editor()->setFocus();
                wait(300);
                trigger(sheet, "Execute current statement");
            };
            // the first row of the result, once it holds what is expected
            const auto firstRow = [&](const QString &expected)
            {
                QString row;
                waitUntil([&]()
                {
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                    row = grid.rows.isEmpty() ? grid.problem : grid.rows.first().join(" | ");
                    return row.contains(expected);
                }, 20);
                return row;
            };
            const auto status = [&]() { return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString(); };
            typedef QMap<QString, QString> Answers;

            if (m_oracle)
            {
                m_doing = "Substitution variables";
                // two variables, one of them inside a string: one window, a field each
                Asked asked = answering(Answers{{"SMOKE_A", "hello"}, {"SMOKE_N", "41 + 1"}}, true,
                                        [&] { execute("select '&smoke_a' a, &smoke_n n, '&Smoke_A' again from dual -- &not_asked"); });
                QString row = firstRow("hello");
                step("Substitution variables: a statement with &name asks for each name once and runs with the values",
                     asked.windows == 1 && asked.fields == QStringList({"SMOKE_A", "SMOKE_N"}) && row.count("hello") == 2 && row.contains("42")
                     && asked.intro.contains("(&name)"),
                     QString("windows %1, fields %2, row %3, text [%4]").arg(asked.windows).arg(asked.fields.join(","), row, asked.intro.left(60)));

                // "&&name" keeps its value: the next statement is not asked
                asked = answering(Answers{{"SMOKE_K", "kept"}}, true, [&] { execute("select '&&smoke_k' k from dual"); });
                firstRow("kept");
                Asked again = answering(Answers(), true, [&] { execute("select '&smoke_k' || ' still' k from dual"); });
                row = firstRow("kept still");
                step("Substitution variables: a name written &&name keeps its value for the tab",
                     asked.windows == 1 && again.windows == 0 && row.contains("kept still"),
                     QString("windows %1 then %2, row %3").arg(asked.windows).arg(again.windows).arg(row));

                // UNDEFINE takes the value away, DEFINE gives one
                answering(Answers(), true, [&] { execute("undefine smoke_k"); });
                const QString undefined = status();
                Asked afterUndefine = answering(Answers{{"SMOKE_K", "new"}}, true, [&] { execute("select '&smoke_k' || ' value' k from dual"); });
                row = firstRow("new value");
                answering(Answers(), true, [&] { execute("define smoke_d = 7"); });
                const QString defined = status();
                Asked afterDefine = answering(Answers(), true, [&] { execute("select &smoke_d * 6 d from dual"); });
                const QString product = firstRow("42");
                step("Substitution variables: UNDEFINE takes a value away and DEFINE gives one, said in the status line",
                     undefined.contains("SMOKE_K") && afterUndefine.windows == 1 && row.contains("new value")
                     && defined.contains("SMOKE_D") && defined.contains("7") && afterDefine.windows == 0 && product.contains("42"),
                     QString("undefine [%1], asked again %2, row %3; define [%4], asked %5, row %6")
                     .arg(undefined).arg(afterUndefine.windows).arg(row, defined).arg(afterDefine.windows).arg(product));

                // SET DEFINE OFF: "&" is text
                answering(Answers(), true, [&] { execute("set define off"); });
                const QString off = status();
                asked = answering(Answers{{"T", "wrong"}}, true, [&] { execute("select 'AT&T' t from dual"); });
                row = firstRow("AT&T");
                answering(Answers(), true, [&] { execute("set define on"); });
                step("Substitution variables: after SET DEFINE OFF nothing is asked and & is sent as written",
                     off.contains("off") && asked.windows == 0 && row.contains("AT&T"),
                     QString("status [%1], windows %2, row %3").arg(off).arg(asked.windows).arg(row));

                // Cancel: the statement does not run
                execute("select 'ran before' r from dual");
                firstRow("ran before");
                asked = answering(Answers{{"SMOKE_C", "x"}}, false, [&] { execute("select '&smoke_c' c from dual"); });
                wait(1000);
                const QString afterCancel = status();
                row = firstRow("ran before");
                step("Substitution variables: Cancel in the question runs nothing",
                     asked.windows == 1 && afterCancel.contains("Aborted") && row.contains("ran before"),
                     QString("windows %1, status [%2], result still %3").arg(asked.windows).arg(afterCancel, row));

                // a script: DEFINE on a line of its own, then only the name without a value is asked for
                asked = answering(Answers{{"SMOKE_T", "37"}}, true, [&]
                {
                    sheet->editor()->setText("define smoke_s = 5\nselect &smoke_s + &smoke_t total from dual;\nundefine smoke_s smoke_d\n");
                    QMetaObject::invokeMethod(sheet, "slotExecuteAll");
                }, 15);     // long enough for the progress window to come up by its timer
                // after a script its log is in front: it lists the statement as it was sent
                QString sent;
                waitUntil([&]()
                {
                    QStringList lines;
                    frontTab(sheet, "Messages");
                    const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 500);   // (the log of the whole tab: this script's line is its last)
                    for (const QStringList &line : grid.rows)
                        lines << line.join(" | ");
                    sent = lines.join(" / ");
                    return sent.contains("select 5 + 37 total");
                }, 20);
                Asked later = answering(Answers{{"SMOKE_S", "1"}}, true, [&] { execute("select &smoke_s + 1 s from dual"); });
                const QString two = firstRow("2");
                step("Substitution variables: Run Script carries out DEFINE and UNDEFINE and asks only for names without a value",
                     asked.windows == 1 && asked.fields == QStringList({"SMOKE_T"}) && !asked.progressShown && sent.contains("select 5 + 37 total")
                     && later.windows == 1 && two.contains("2"),
                     QString("windows %1, fields %2, progress window beside the question: %3; after UNDEFINE asked %4, row %5; the log: %6")
                     .arg(asked.windows).arg(asked.fields.join(","), asked.progressShown ? "yes" : "no").arg(later.windows).arg(two, sent.right(300)));

                // "Turn Off Substitution" in the question: the statement runs as
                // written (an &amp; of XML text), the tab asks no more, and
                // SET DEFINE ON brings the question back
                {
                    bool pressed = false;
                    QTimer hand;
                    QObject::connect(&hand, &QTimer::timeout, &hand, [&]()
                    {
                        QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                        if (!dialog || dialog->objectName() != "substitutionDialog" || pressed)
                            return;
                        if (QPushButton *off = dialog->findChild<QPushButton*>("substitutionOff"))
                        {
                            pressed = true;
                            off->click();
                        }
                    });
                    hand.start(100);
                    execute("select '<a>x &amp; y</a>' x from dual");
                    const QString asWritten = firstRow("&amp;");
                    hand.stop();
                    const bool offNow = !sheet->substitutionState().On;
                    const Asked next = answering(Answers{{"Q", "wrong"}}, true, [&] { execute("select 'p&q' x from dual"); });
                    const QString plain = firstRow("p&q");
                    execute("set define on");
                    wait(300);
                    const Asked again = answering(Answers{{"SMOKE_ON", "7"}}, true, [&] { execute("select &smoke_on + 1 s from dual"); });
                    const QString eight = firstRow("8");
                    const bool onAgain = sheet->substitutionState().On;
                    step("Substitution variables: \"Turn Off Substitution\" in the question runs the statement as written and asks no more in the tab",
                         pressed && asWritten.contains("<a>x &amp; y</a>") && offNow && onAgain && next.windows == 0 && plain.contains("p&q")
                         && again.windows == 1 && eight.contains("8"),
                         QString("button %1; row %2; variables of the tab then %3; next statement asked %4 times, row %5; after SET DEFINE ON asked %6, row %7")
                         .arg(pressed ? "pressed" : "NOT FOUND", asWritten, offNow ? "off" : "STILL ON").arg(next.windows).arg(plain).arg(again.windows).arg(eight));
                }

                // switched off in Preferences: as before
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::SubstitutionBool, false);
                asked = answering(Answers{{"B", "wrong"}}, true, [&] { execute("select 'A&B off' x from dual"); });
                row = firstRow("A&B off");
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::SubstitutionBool, true);
                step("Substitution variables: with the preference off nothing is asked",
                     asked.windows == 0 && row.contains("A&B off"), QString("windows %1, row %2").arg(asked.windows).arg(row));
                m_doing.clear();
            }
            else
            {
                const Asked asked = answering(Answers{{"B", "wrong"}}, true, [&] { execute("select 'A&B' x, 5 & 3 y"); });
                const QString row = firstRow("A&B");
                step("SQL Editor: & is an operator here and asks for nothing",
                     asked.windows == 0 && row.contains("A&B") && row.contains("1"), QString("windows %1, row %2").arg(asked.windows).arg(row));
            }
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            // Describe (F4) on a public synonym of a table: the table's columns, no error
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                }
                catch (const QString &)
                {
                }
            };
            run("drop public synonym TORA_F4_SYN");
            run("drop table TORA_F4_T purge");
            run("create table TORA_F4_T (ID number, F4_NAME varchar2(20))");
            run("create public synonym TORA_F4_SYN for TORA_F4_T");
            sheet->editor()->setText("select * from TORA_F4_SYN");
            sheet->editor()->setCursorPosition(0, 18);
            sheet->editor()->setFocus();
            wait(500);
            const bool described = trigger(sheet, "Describe under cursor");
            // the description opens in a window of its own (the default) or in the Columns tab
            QString seen, said;
            for (int waited = 0; waited < 15000 && !seen.contains("F4_NAME") && said.isEmpty(); waited += 500)
            {
                wait(500);
                seen.clear();
                QList<QAbstractItemView*> views = sheet->findChildren<QAbstractItemView*>();
                for (const QAbstractItemView *view : std::as_const(views))
                    if (view->model())
                        for (int row = 0; row < qMin(view->model()->rowCount(), 20); ++row)
                            for (int column = 0; column < qMin(view->model()->columnCount(), 4); ++column)
                                seen += view->model()->index(row, column).data().toString() + " ";
                if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                {
                    said = box->text();
                    box->close();
                }
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            said = message->Message->text();
                            message->Message->clear();
                            message->hide();
                        }
            }
            // the window goes again: the steps after this read the worksheet's own grids
            for (toDescribe *window : sheet->findChildren<toDescribe*>())
            {
                window->close();
                delete window;
            }
            wait(300);
            run("drop public synonym TORA_F4_SYN");
            run("drop table TORA_F4_T purge");
            step("SQL Editor: Describe on a public synonym of a table shows the table's columns",
                 described && seen.contains("F4_NAME") && said.isEmpty(),
                 !described ? QString("the action was not found or is disabled") : said.isEmpty() ? seen.left(300) : said.left(300));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // blank lines inside a statement: its end by default, part of it with the option off
            toConfiguration &configuration = toConfigurationNewSingle::Instance();
            const QVariant before = configuration.option(ToConfiguration::Editor::BlankLineEndsStatementBool);
            const QString dual = m_oracle ? "\n\nfrom dual" : "";
            const QString text = "select 'blank' b\n" + dual + "\n\nwhere 1 = 1;\n\nselect 'next' n" + (m_oracle ? " from dual" : "") + ";\n";
            const auto at = [&](bool ends) {
                configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, QVariant(ends));
                sheet->editor()->setText(text);
                sheet->editor()->setCursorPosition(0, 3);
                // the kind of a statement is read from the colors of its words
                wait(500);
                return sheet->editor()->currentStatement().sql.simplified();
            };
            const QString cut = at(true);
            const QString whole = at(false);
            // and the statement margin numbers the statement's lines as the option cuts it
            const int whereLine = text.left(text.indexOf("where")).count('\n');
            QString numbered;
            waitUntil([&]() {
                char buffer[32] = {};
                const long length = sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, whereLine, (long) 0);
                if (length > 0 && length < 30)
                    sheet->editor()->SendScintilla(QsciScintilla::SCI_MARGINGETTEXT, whereLine, buffer);
                numbered = QString::fromLatin1(buffer);
                return numbered == QString::number(whereLine + 1);
            }, 5);
            QStringList row;
            sheet->editor()->setFocus();
            wait(300);
            const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &row);
            configuration.setOption(ToConfiguration::Editor::BlankLineEndsStatementBool, before);
            step("SQL Editor: a blank line ends the statement at the cursor, and with the option off it is part of it",
                 before.toBool() && cut == "select 'blank' b" && whole == QString("select 'blank' b %1where 1 = 1").arg(m_oracle ? "from dual " : "")
                 && ran && row.join(" ").contains("blank") && numbered == QString::number(whereLine + 1),
                 QString("on: [%1]; off: [%2]; run: %3; statement margin at \"where\": %4").arg(cut, whole, row.join(" | "), numbered));
            sheet->editor()->setModified(false);
        }
        if (alive)
        {
            // several statements selected: each runs in its order, and the first that fails ends it
            const QString dual = m_oracle ? " from dual" : "";
            const auto selected = [&](const QString &text)
            {
                sheet->editor()->setText(text);
                sheet->editor()->selectAll();
                sheet->editor()->setFocus();
                wait(300);
                trigger(sheet, "Execute current statement");
                wait(1500);
                waitUntil([&]() { return !toQuestion::open(); }, 20);
                sheet->editor()->setModified(false);
                return m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
            };
            // (the last being a query, its rows are in the grid)
            selected("select 1 a" + dual + ";\nselect 2 b" + dual + ";\n");
            frontTab(sheet, "Result");
            QStringList lastRow;
            waitForRows(sheet, 10, &lastRow);
            const QString both = lastRow.value(0) == "2" ? QString("All 2 selected statements ran") : "the grid holds: " + lastRow.join(", ");
            const QString broken = selected("select 1 a" + dual + ";\nselect * from tora_no_such_table_here;\nselect 3 c" + dual + ";\n");
            step("SQL Editor: several statements selected run in their order, and the first that fails ends it",
                 both.startsWith("All 2 selected statements ran") && broken.startsWith("1 of the 3 selected statements ran; statement 2 failed"),
                 both + " || " + broken);
            // a selection of only a comment runs nothing, and says so
            const QString comment = selected("-- only a comment here\n");
            step("SQL Editor: a selection with nothing to run in it says so",
                 comment.startsWith("Nothing to run"), comment);
            // text the assistant writes leaves no selection behind: Execute ran
            // the statement the last run had highlighted, now other text
            {
                toWorkSpaceSingle::Instance().setCurrentTool(sheet);
                QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
                QStringList left;
                const QList<QPair<QString, toAssistantContext::WriteMode>> modes {
                    { "replace", toAssistantContext::ReplaceAll },
                    { "insert", toAssistantContext::InsertAtCursor },
                    { "replace_selection", toAssistantContext::ReplaceSelection } };
                for (const auto &mode : modes)
                {
                    sheet->editor()->setText("select 1 a" + dual + ";\n\nselect 2 b" + dual + ";\n");
                    sheet->editor()->setSelection(2, 0, 2, 10);
                    session->writeEditor("-- written\nselect 3 c" + dual + ";\n", mode.second);
                    if (sheet->editor()->hasSelectedText())
                        left << mode.first + ": [" + sheet->editor()->selectedText() + "]";
                }
                // and Execute right after a replace runs the new text's statement
                sheet->editor()->setText("select 1 a" + dual + ";\n\nselect 2 b" + dual + ";\n");
                sheet->editor()->setCursorPosition(2, 3);
                sheet->editor()->setFocus();
                wait(300);
                trigger(sheet, "Execute current statement");
                wait(1500);
                session->writeEditor("-- written\nselect 3 c" + dual + ";\n", toAssistantContext::ReplaceAll);
                QStringList row;
                const bool ran = trigger(sheet, "Execute current statement") && waitForRows(sheet, 20, &row);
                const QString status = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                left << QString("after replace: selected [%1] ran [%2] status [%3]")
                        .arg(sheet->editor()->selectedText(), row.join(" | "), status);
                delete session.data();
                sheet->editor()->setModified(false);
                step("Assistant: text written into the editor leaves no selection that Execute would run",
                     left.size() == 1 && ran && row.join(" ").contains("3"), left.join("; "));
            }
            // the steps after this one work on the statement the editor began with
            sheet->editor()->setText(m_mysql ? "select now(), current_user()" : m_pg ? "select now(), current_user" : "select sysdate, user from dual");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            sheet->editor()->setModified(false);
            wait(500);
        }
        if (alive && m_oracle)
        {
            // an invalid synonym is compiled again; a public one by ALTER PUBLIC SYNONYM
            const toConnectionTraits &traits = m_connection->getTraits();
            const QString me = otherSession("select user from dual");
            const auto run = [&](const QString &sql) -> QString
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                    return QString();
                }
                catch (const QString &problem) { return problem; }
            };
            run("drop synonym TORA_SYN_S");
            run("drop table TORA_SYN_T");
            QString problem = run("create table TORA_SYN_T (X number)");
            problem += run("create synonym TORA_SYN_S for TORA_SYN_T");
            problem += run("drop table TORA_SYN_T");
            problem += run("create table TORA_SYN_T (X number)");
            const QString status = "select status from user_objects where object_name = 'TORA_SYN_S'";
            const QString before = otherSession(status);
            const QString sql = toInvalid::recompileSql(me, "TORA_SYN_S", "SYNONYM", traits);
            problem += run(sql);
            const QString after = otherSession(status);
            run("drop synonym TORA_SYN_S");
            run("drop table TORA_SYN_T");
            step("Invalid Objects: an invalid synonym is compiled again, a public one by ALTER PUBLIC SYNONYM",
                 problem.isEmpty() && before == "INVALID" && after == "VALID"
                 && toInvalid::recompileSql("PUBLIC", "Some Name", "SYNONYM", traits) == "ALTER PUBLIC SYNONYM \"Some Name\" COMPILE",
                 QString("%1 -> %2 by %3 %4").arg(before, after, sql, problem));
        }
        if (alive && m_mysql)
        {
            // EXPLAIN FORMAT=JSON read into the plan tree: the query above
            // has no table; a table's row says how it is read
            const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE");
            QStringList explained;
            for (const QString &sql : { QString("select now(), current_user()"),
                                        table.isEmpty() ? QString() : QString("select * from %1 where id = 2").arg(table) })
            {
                if (sql.isEmpty())
                    continue;
                sheet->editor()->setText(sql);
                sheet->editor()->setCursorPosition(0, 5);
                sheet->editor()->setFocus();
                wait(300);
                if (!trigger(sheet, "Explain plan of current statement") && !trigger(sheet, "Explain plan"))
                    break;
                QString text;
                const QString want = sql.contains(" where ") ? QString("TABLE") : QString("QUERY BLOCK");
                for (int waited = 0; waited < 10000 && !text.contains(want); waited += 500)
                {
                    wait(500);
                    text.clear();
                    for (const QStringList &line : toAssistantGui::readGrid(sheet, 20, "Operation").rows)
                        text += line.join(" ").simplified() + " / ";
                }
                alive = look("explain plan");
                explained << text;
                if (!alive)
                    break;
            }
            picture("sql-editor-plan");
            const bool ok = explained.size() == (table.isEmpty() ? 1 : 2) && explained.first().contains("QUERY BLOCK")
                            && (table.isEmpty() || (explained.last().contains("TABLE") && explained.last().contains("PRIMARY")));
            step("SQL Editor: explain plan", ok, explained.isEmpty() ? QString("the action was not found or is disabled") : explained.join(" || ").left(300));
            sheet->editor()->setModified(false);
        }
        if (alive && m_pg)
        {
            // EXPLAIN (FORMAT JSON) read into the plan tree: the query above
            // is a Result; a table's row names it; a DELETE is planned, not run
            const QString table = qEnvironmentVariable("TORA_TEST_EDIT_TABLE").toLower();
            const QString before = table.isEmpty() ? QString() : otherSession("select count(*) from " + table);
            QStringList explained;
            for (const QString &sql : { QString("select now(), current_user"),
                                        table.isEmpty() ? QString() : QString("select * from %1 where id = 2").arg(table),
                                        table.isEmpty() ? QString() : QString("delete from %1").arg(table) })
            {
                if (sql.isEmpty())
                    continue;
                sheet->editor()->setText(sql);
                sheet->editor()->setCursorPosition(0, 5);
                sheet->editor()->setFocus();
                wait(300);
                if (!trigger(sheet, "Explain plan of current statement") && !trigger(sheet, "Explain plan"))
                    break;
                QString text;
                const QString want = sql.startsWith("delete") ? QString("Delete") : sql.contains(" where ") ? table : QString("Result");
                for (int waited = 0; waited < 10000 && !text.contains(want); waited += 500)
                {
                    wait(500);
                    text.clear();
                    for (const QStringList &line : toAssistantGui::readGrid(sheet, 20, "Operation").rows)
                        text += line.join(" ").simplified() + " / ";
                }
                alive = look("explain plan");
                explained << text;
                if (!alive)
                    break;
            }
            picture("sql-editor-plan");
            const QString after = table.isEmpty() ? QString() : otherSession("select count(*) from " + table);
            const bool ok = explained.size() == (table.isEmpty() ? 1 : 3) && explained.first().contains("Result")
                            && (table.isEmpty() || (explained.at(1).contains(table) && explained.at(2).contains("Delete")
                                                    && before == after && !sheet->hasTransaction()));
            step("SQL Editor: explain plan (a DELETE is planned, not run)", ok,
                 explained.isEmpty() ? QString("the action was not found or is disabled")
                 : explained.join(" || ").left(300) + QString("; rows before %1, after %2").arg(before, after));
            sheet->editor()->setModified(false);
        }
        if (alive && m_oracle)
        {
            const bool explained = trigger(sheet, "Explain plan of current statement") || trigger(sheet, "Explain plan");
            wait(3000);
            picture("sql-editor-plan");
            alive = look("explain plan");
            const toAssistantContext::Grid plan = toAssistantGui::readGrid(sheet, 20);
            QString text;
            for (const QStringList &line : plan.rows)
                text += line.join(" ") + " / ";
            step("SQL Editor: explain plan", explained && text.contains("SELECT STATEMENT", Qt::CaseInsensitive),
                 !explained ? QString("the action was not found or is disabled") : text.isEmpty() ? QString("the plan is empty") : text);

            // an explain and a cursor's plan read in the same widget at once:
            // the cursor's end let the explain's session go, and the explain
            // then read its plan on none (TOra ended, SIGSEGV)
            {
                QString sqlId = otherSession("select sql_id || ',' || child_number from v$sql "
                                             "where sql_text like 'select sysdate, user from dual%' and rownum = 1");
                toResultPlanAbstr *plan = nullptr;
                for (toResultPlanAbstr *each : sheet->findChildren<toResultPlanAbstr*>())
                    plan = plan ? plan : each;
                int rounds = 0;
                if (plan && sqlId.contains(','))
                    for (; rounds < 5 && alive; ++rounds)
                    {
                        plan->queryPlanTable(toQueryParams() << QString("select * from dual"));
                        plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                        wait(2500);
                        alive = look("explain with a cursor's plan read at the same time");
                    }
                // and a cursor's plan alone fills the tree
                int planRows = -1;
                if (plan && sqlId.contains(',') && alive)
                {
                    plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                    QTreeView *tree = nullptr;
                    for (QTreeView *each : plan->findChildren<QTreeView*>())
                        tree = tree ? tree : each;
                    waitUntil([&]() { planRows = tree && tree->model() ? tree->model()->rowCount() : -2; return planRows > 0; }, 10);
                }
                // a read of a plan that fails ends too: the pane waited for it for
                // good, blank, and the error was never said ("x" is no child number)
                if (plan && sqlId.contains(',') && alive)
                {
                    if (m_window && m_window->statusBar())
                        m_window->statusBar()->clearMessage();
                    // the message is taken as it is shown: under load another message
                    // may replace it before the status line is next looked at
                    QString said;
                    QMetaObject::Connection heard;
                    if (m_window && m_window->statusBar())
                        heard = QObject::connect(m_window->statusBar(), &QStatusBar::messageChanged, m_window->statusBar(),
                                                 [&said](const QString &text) { if (text.contains("ORA-")) said = text; });
                    // The error comes only while the cursor is in the shared pool: with
                    // no row of that SQL ID the database never looks at the child number
                    // and gives an empty plan, no error (the step failed so whenever the
                    // cursor had aged out, on a busy database). So the cursor is loaded
                    // again and its SQL ID read anew before the read, and once more
                    // should the read have ended with nothing said.
                    int primed = 0;
                    for (int round = 0; round < 3 && !said.contains("ORA-"); ++round)
                    {
                        otherSession("select sysdate, user from dual");
                        const QString now = otherSession("select sql_id || ',' || child_number from v$sql "
                                                         "where sql_text like 'select sysdate, user from dual%' and rownum = 1");
                        if (now.contains(','))
                            sqlId = now;
                        ++primed;
                        plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << QString("x"));
                        // (or in TOra's window of warnings: where it is said first is a matter of timing)
                        waitUntil([&]()
                        {
                            if (!said.contains("ORA-"))
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible() && message->Message->text().contains("ORA-01722"))
                                            said = message->Message->text().simplified().left(120);
                            return said.contains("ORA-");
                        }, 15);
                    }
                    QObject::disconnect(heard);
                    wait(600);
                    plan->grab();   // draws it: a pane still waiting puts its cover up here
                    bool covered = false;
                    for (toWorkingWidget *cover : plan->findChildren<toWorkingWidget*>())
                        covered = covered || cover->isVisible();
                    // and the next plan is shown
                    plan->queryCursorPlan(toQueryParams() << sqlId.section(',', 0, 0) << sqlId.section(',', 1, 1));
                    {
                        QTreeView *tree = nullptr;
                        for (QTreeView *each : plan->findChildren<QTreeView*>())
                            tree = tree ? tree : each;
                        waitUntil([&]() { return tree && tree->model() && tree->model()->rowCount() > 0; }, 10);
                        wait(300);
                    }
                    plan->grab();
                    bool coveredAfter = false;
                    for (toWorkingWidget *cover : plan->findChildren<toWorkingWidget*>())
                        coveredAfter = coveredAfter || cover->isVisible();
                    step("Plan pane: a read of a plan that fails says its error and leaves the pane ready",
                         said.contains("ORA-") && !covered && !coveredAfter,
                         QString("status [%1]; still covered after the failure: %2; after the next plan: %3; cursor loaded %4 time(s)").arg(said.left(80), covered ? "yes" : "no", coveredAfter ? "yes" : "no").arg(primed));
                    // the error the step asked for, in TOra's window of warnings: taken away
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (toMessage *message = qobject_cast<toMessage*>(top))
                            if (message->isVisible() && message->Message->text().contains("ORA-01722"))
                            {
                                message->Message->clear();
                                message->hide();
                            }
                    alive = look("a plan read that fails");
                    // an explain that fails says the database's error, not that
                    // its session was closed (the explain's end, which follows
                    // the error, said that over it)
                    if (m_window && m_window->statusBar())
                        m_window->statusBar()->clearMessage();
                    plan->queryPlanTable(toQueryParams() << QString("select * from tora_no_such_table_x"));
                    QString failed;
                    waitUntil([&]() { failed = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString(); return failed.contains("ORA-00942"); }, 30);
                    wait(1500);
                    const QString later = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                    // and the next explain shows its plan
                    plan->queryPlanTable(toQueryParams() << QString("select * from dual"));
                    QTreeView *tree = nullptr;
                    for (QTreeView *each : plan->findChildren<QTreeView*>())
                        tree = tree ? tree : each;
                    int next = -1;
                    waitUntil([&]() { next = tree && tree->model() ? tree->model()->rowCount() : -2; return next > 0; }, 30);
                    step("Plan pane: an explain that fails says the database's error, and the next explain shows its plan",
                         failed.contains("ORA-00942") && !later.contains("session was closed") && next > 0,
                         QString("status [%1], then [%2]; next plan: %3 rows").arg(failed.left(80), later.left(80)).arg(next));
                    alive = look("an explain that fails");
                }
                if (plan && sqlId.contains(','))
                    step("SQL Editor: an explain and a cursor's plan read at once in the same plan widget leave TOra running, and a cursor's plan fills the tree",
                         alive && rounds == 5 && planRows > 0, QString("%1 rounds; cursor %2: %3 rows in the tree").arg(rounds).arg(sqlId).arg(planRows));
                else
                    printf("SKIP  SQL Editor: an explain and a cursor's plan read at once: %s\n", plan ? "no cursor of the test's statement in V$SQL" : "no plan widget");
            }

            // a statement never run is explained, not the one last executed
            // (the plan of that one came, or nothing)
            sheet->editor()->setText("select table_name from user_tables where table_name like 'X%'");
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            trigger(sheet, "Explain plan of current statement") || trigger(sheet, "Explain plan");
            // a plan of a dictionary view can take more than a few seconds
            // on a cold database
            QString other, front;
            for (int waited = 0; waited < 20000 && !other.contains("SELECT STATEMENT", Qt::CaseInsensitive); waited += 1000)
            {
                wait(1000);
                other.clear();
                for (const QStringList &line : toAssistantGui::readGrid(sheet, 40, "Operation").rows)
                    other += line.join(" ") + " / ";
            }
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                if (tabs->isVisible() && tabs->count() > 3)
                    front = tabs->tabText(tabs->currentIndex()).remove('&');
            step("SQL Editor: explain plan of a statement not run, not of the last one",
                 other.contains("SELECT STATEMENT", Qt::CaseInsensitive) && !other.contains("FAST DUAL", Qt::CaseInsensitive),
                 (other.isEmpty() ? QString("the plan is empty") : other.left(200)) + " (in front: " + front + ")");
            sheet->editor()->setModified(false);
        }
    }
    else if (alive)
        step("SQL Editor: execute a query", false, "no SQL Editor window was opened");

    // ---- the Schema Browser: the list of tables, one table, its data
    if (alive && browser)
    {
        m_doing = "Schema Browser";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        // the names of a schema of some thousand objects, over a slow line, take their time
        const bool listed = waitForRows(browser, 120);
        QString why;
        if (!listed)
        {
            // what there is to see, for the one who reads the failure
            const toAssistantContext::Grid seen = toAssistantGui::readGrid(browser, 3);
            int views = 0, showing = 0, withRows = 0;
            for (QTableView *view : browser->findChildren<QTableView*>())
            {
                ++views;
                showing += view->isVisible() ? 1 : 0;
                withRows += view->model() && view->model()->rowCount() > 0 ? 1 : 0;
            }
            why = QString("no table was listed in 2 minutes (%1; %2 grids, %3 showing, %4 with rows; the browser shows: %5; in front: %6)")
                  .arg(seen.problem.isEmpty() ? QString("the grid read has %1 rows").arg(seen.rows.size()) : seen.problem)
                  .arg(views).arg(showing).arg(withRows).arg(browser->isVisible() ? "yes" : "no")
                  .arg(toWorkSpaceSingle::Instance().currentTool() == browser ? "the browser" : "another tool");
            QStringList combos;
            for (const QComboBox *combo : browser->findChildren<QComboBox*>())
                if (combo->isVisible())
                    combos << QString("%1 of %2").arg(combo->currentText().left(30)).arg(combo->count());
            why += QString("; its schema: \"%1\"; the connection's: \"%2\"; drop-downs: %3; the cache of names is being read: %4")
                   .arg(browser->schema(), m_connection->defaultSchema(), combos.join(", "),
                        m_connection->getCache().cacheRefreshRunning() ? "yes" : "no");
        }
        step("Schema Browser: the list of tables", listed, why);
        alive = look("the list of tables");
        picture("schema-browser-tables");
        if (alive && listed)
        {
            // the list is the first visible table view with rows; choose its first row
            QTableView *list = nullptr;
            for (QTableView *view : browser->findChildren<QTableView*>())
                if (view->isVisible() && view->model() && view->model()->rowCount() > 0 && !list)
                    list = view;
            if (list)
            {
                list->setCurrentIndex(list->model()->index(0, 1));
                list->selectRow(0);
                // until its columns are listed
                waitUntil([&]
                {
                    for (toResultCols *cols : browser->findChildren<toResultCols*>("columnsWidget"))
                        if (cols->isVisible())
                            for (toResultTableView *view : cols->findChildren<toResultTableView*>())
                                if (view->model() && view->model()->rowCount() > 0)
                                    return true;
                    return false;
                }, 30);
                wait(500);
                alive = look("choose a table");
                step("Schema Browser: choose a table", alive, list->model()->index(0, 1).data().toString());
                // its Columns tab, in front after the choice: the columns of the
                // table under the headings of TOra's grid, not a dictionary view's
                {
                    int rows = -1;
                    QString heading;
                    for (toResultCols *cols : browser->findChildren<toResultCols*>("columnsWidget"))
                        if (cols->isVisible())
                            for (toResultTableView *view : cols->findChildren<toResultTableView*>())
                                if (view->model())
                                {
                                    rows = view->model()->rowCount();
                                    heading = view->model()->headerData(1, Qt::Horizontal).toString();
                                }
                    step("Schema Browser: the Columns tab", rows > 0 && heading == "Column Name",
                         QString("%1 columns, the first heading \"%2\"").arg(rows).arg(heading));
                }
                // its Indexes tab: the list, and below it the parameters of the first index
                {
                    bool there = false;
                    // of the table's own tabs - the ones with a Data tab -, not the browser's tab of all indexes
                    for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    {
                        bool ofTable = false;
                        for (int i = 0; i < tabs->count(); ++i)
                            ofTable = ofTable || tabs->tabText(i).remove('&') == "Data";
                        for (int i = 0; i < tabs->count() && ofTable && !there; ++i)
                            if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Indexes")
                            {
                                tabs->setCurrentIndex(i);
                                there = true;
                            }
                    }
                    int listed = -1, parameters = -1;
                    auto read = [&]
                    {
                        listed = parameters = -1;
                        // MySQL and PostgreSQL: one list of the indexes, no parameters
                        if (!m_oracle)
                            for (toResultTableView *view : browser->findChildren<toResultTableView*>("indexView"))
                                if (view->isVisible() && view->model())
                                    listed = parameters = view->model()->rowCount() > 0 ? 100 : 0;
                        for (toResultTableIndexes *indexes : browser->findChildren<toResultTableIndexes*>())
                            if (indexes->isVisible())
                                for (toResultTableView *view : indexes->findChildren<toResultTableView*>())
                                {
                                    const int rows = view->model() ? view->model()->rowCount() : 0;
                                    if (view->objectName() == "tableIndexes")
                                        listed = rows;
                                    else if (view->objectName() == "tableIndexParameters")
                                        parameters = rows;
                                }
                    };
                    // a table without an index never lists one: that much is
                    // waited for at most; with one, its parameters are
                    waitUntil([&] { read(); return listed > 0; }, 4);
                    if (listed > 0)
                        waitUntil([&] { read(); return parameters > 20; }, 30);
                    alive = look("the Indexes tab");
                    read();
                    // a table without an index has nothing in either part; with one, the lower part is filled
                    step("Schema Browser: the Indexes tab", there && alive && listed >= 0 && (listed == 0 || parameters > 20),
                         QString("%1 index columns, %2 parameters of the first index").arg(listed).arg(parameters));
                }
                // its Data tab
                bool shown = false;
                for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count() && !shown; ++i)
                        if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                        {
                            tabs->setCurrentIndex(i);
                            shown = true;
                        }
                wait(4000);
                waitIdle(browser, 30);
                if (alive)
                    alive = look("the Data tab");
                step("Schema Browser: the Data tab", shown && alive, shown ? QString() : QString("no tab named Data"));
            }
            else
                step("Schema Browser: choose a table", false, "no list of tables shows");
        }
    }
    else if (alive)
        step("Schema Browser: the list of tables", false, "no Schema Browser window was opened");

    // ---- the Code tab: a package's spec read after its body. The two tabs
    // once went by one name, and the spec stayed empty. MySQL has no packages.
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, Code";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        toBrowserCodeWidget *code = browser->findChild<toBrowserCodeWidget*>();
        if (!code)
            step("Schema Browser: a package's spec and body", false, "no code view in the browser");
        else if (package.isEmpty() || package == "(none)")
            step("Schema Browser: a package's spec and body", true, "skipped: the user owns no package body");
        else
        {
            auto shown = [code](const char *view)
            {
                QWidget *page = code->findChild<QWidget*>(QLatin1String(view));
                toSqlText *text = page ? page->findChild<toSqlText*>() : nullptr;
                return text ? text->text().trimmed() : QString();
            };
            code->setCurrentIndex(toBrowserCodeWidget::BodyTab);
            code->changeParams(browser->schema(), package, "PACKAGE");
            // each waited for until its text is there: the body first, since
            // the spec is asked for through the same session behind it
            waitUntil([&] { return !shown("bodyView").isEmpty(); }, 60);
            code->setCurrentIndex(toBrowserCodeWidget::SpecTab);
            waitUntil([&] { return !shown("declarationView").isEmpty(); }, 60);
            const QString body = shown("bodyView"), spec = shown("declarationView");
            const bool ok = body.startsWith("PACKAGE BODY", Qt::CaseInsensitive)
                            && spec.startsWith("PACKAGE", Qt::CaseInsensitive) && !spec.startsWith("PACKAGE BODY", Qt::CaseInsensitive);
            step("Schema Browser: a package's spec and body", ok,
                 QString("%1: spec \"%2\", body \"%3\"").arg(package, spec.left(40).simplified(), body.left(40).simplified()));
        }
    }

    // ---- the DDL tab with the BODY row of a package chosen in the Code tree:
    // the tree names the part "BODY", which is no object type ("Unsupported
    // object type to handle BODY" before)
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, DDL of a package body";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        toBrowserCodeWidget *code = browser->findChild<toBrowserCodeWidget*>();
        toResultCode *ddl = code ? code->findChild<toResultCode*>("extractView") : nullptr;
        if (!code || !ddl)
            step("Schema Browser: the DDL of a package chosen by its body", false, "no DDL tab in the browser");
        else if (package.isEmpty() || package == "(none)")
            step("Schema Browser: the DDL of a package chosen by its body", true, "skipped: the user owns no package body");
        else
        {
            // a warning shown now is the DDL tab's
            auto warning = []()
            {
                QString seen;
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            seen += message->Message->text().simplified().left(200);
                            message->Message->clear();
                            message->hide();
                        }
                return seen;
            };
            warning();
            ddl->clear();
            code->setCurrentWidget(ddl);
            code->changeParams(browser->schema(), package, "BODY");
            waitUntil([ddl] { return !ddl->text().trimmed().isEmpty(); }, 60);
            wait(500);
            const QString text = ddl->text(), shown = warning();
            const bool ok = text.contains(QRegularExpression("PACKAGE\\s+BODY", QRegularExpression::CaseInsensitiveOption)) && shown.isEmpty();
            step("Schema Browser: the DDL of a package chosen by its body", ok,
                 QString("%1: %2 lines").arg(package).arg(text.count('\n')) + (shown.isEmpty() ? QString() : "; warning: " + shown));
        }
    }

    // ---- the Code tab's toolbar: a package chosen in the list, loaded into the PL/SQL Editor
    if (alive && browser && m_oracle)
    {
        m_doing = "Schema Browser, Load in PL/SQL Editor";
        const QString package = otherSession("select min(object_name) from user_objects where object_type = 'PACKAGE BODY'");
        QAction *load = browser->findChild<QAction*>("browserLoadCode");
        toBrowserSchemaCodeBrowser *list = browser->findChild<toBrowserSchemaCodeBrowser*>();
        QTabWidget *tabs = nullptr;
        for (QTabWidget *each : browser->findChildren<QTabWidget*>(Qt::FindDirectChildrenOnly))
            tabs = tabs ? tabs : each;
        if (package.isEmpty() || package == "(none)")
            step("Schema Browser: Load in PL/SQL Editor", true, "skipped: the user owns no package body");
        else if (!load || !list || !tabs)
            step("Schema Browser: Load in PL/SQL Editor", false, "no Code tab, list or button");
        else
        {
            // as the user does: "Packages" in the drop-down of object kinds, or the code tab
            QComboBox *kinds = browser->findChild<QComboBox*>("browserObjectType");
            const int packages = kinds ? kinds->findText("Packages") : -1;
            if (kinds && kinds->isVisible() && packages >= 0)
            {
                kinds->setCurrentIndex(packages);
                emit kinds->activated(packages);
            }
            else
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->widget(i)->isAncestorOf(list))
                        tabs->setCurrentIndex(i);
            QModelIndex found;
            for (int tries = 0; tries < 40 && !found.isValid(); ++tries)
            {
                wait(500);
                const QModelIndexList hits = list->model()->match(list->model()->index(0, 0), Qt::DisplayRole, package, 1,
                                                                  Qt::MatchExactly | Qt::MatchRecursive);
                if (!hits.isEmpty())
                    found = hits.first();
            }
            QString text;
            QStringList seen;
            toToolWidget *opened = nullptr;
            if (found.isValid())
            {
                list->setCurrentIndex(found);
                wait(2000);
                picture("schema-browser-packages");
                load->trigger();
                // until the editor it opens holds the package
                waitUntil([&]
                {
                    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                        if (tool->metaObject()->className() == QByteArray("toPLSQL"))
                            for (toSqlText *editor : tool->findChildren<toSqlText*>())
                                if (editor->text().contains(package, Qt::CaseInsensitive))
                                    return true;
                    return false;
                }, 30);
                wait(500);
                for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                    if (tool->metaObject()->className() == QByteArray("toPLSQL"))
                    {
                        opened = tool;
                        for (toSqlText *editor : tool->findChildren<toSqlText*>())
                        {
                            // the editor writes the code as it is to be run: CREATE OR REPLACE PACKAGE ...
                            const QString first = editor->text().trimmed().section('\n', 0, 0);
                            if (first.contains("PACKAGE", Qt::CaseInsensitive) && first.contains(package, Qt::CaseInsensitive))
                                text = editor->text().trimmed();
                            else if (text.isEmpty() && !first.isEmpty())
                                seen << first.left(60);
                        }
                    }
            }
            step("Schema Browser: Load in PL/SQL Editor", !text.isEmpty(),
                 !found.isValid() ? QString("%1 is not in the Code list").arg(package)
                 : !opened ? QString("no PL/SQL Editor opened") : text.isEmpty() ? QString("the editor shows no package; it shows: %1").arg(seen.join(" | "))
                 : QString("%1: \"%2\"").arg(package, text.left(40).simplified()));
            if (opened)
                toWorkSpaceSingle::Instance().closeToolWidget(opened);
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
        }
    }

    // PostgreSQL folds unquoted names to lower case: its scratch table is tora_edit_test
    const QString editTable = m_pg ? QString::fromLocal8Bit(qgetenv("TORA_TEST_EDIT_TABLE")).toLower()
                                   : QString::fromLocal8Bit(qgetenv("TORA_TEST_EDIT_TABLE")).toUpper();
    if (alive && browser && !editTable.isEmpty())
        editTest(browser, editTable);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        editTypesTest(browser);
    if (alive && browser && !editTable.isEmpty() && !m_oracle)
        binaryKeyTest(browser);
    if (alive && browser && !editTable.isEmpty())
        dataFailuresTest(browser);
    // TORA_SMOKE_ONLY=datatab: the steps up to here, which end with the Data tab's
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("datatab"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    if (alive && !m_oracle)
    {
        // 10,000 rows, of which one cannot be worked out: the server sends
        // rows first and the error after them. (Qt's MySQL driver reads a
        // result whole when the statement is run, with a bound value or
        // without: there the error is the statement's and no row is given.)
        const QString digits = "(select 0 n union all select 1 union all select 2 union all select 3 union all select 4 union all"
                               " select 5 union all select 6 union all select 7 union all select 8 union all select 9)";
        const QString sql = "select case when a.n + 10 * b.n + 100 * c.n + 1000 * d.n = 7777"
                            " then (select x.n from " + digits + " x where x.n < 2 + a.n * 0)"
                            " else a.n end from " + digits + " a, " + digits + " b, " + digits + " c, " + digits + " d";
        int rows = 0;
        QString said;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, sql, toQueryParams());
            while (!query.eof())
            {
                query.readValue();
                ++rows;
            }
        }
        catch (const QString &problem)
        {
            said = problem;
        }
        step("A query whose rows stop with an error of the server says the error, and does not read as ended",
             !said.isEmpty() && rows < 10000 && (rows > 0 || !m_pg), QString("%1 rows read; said: %2").arg(rows).arg(said.simplified().left(160)));
    }
    if (alive && browser && !editTable.isEmpty())
        exportSqlTest(browser);
    if (alive && !editTable.isEmpty())
        importTest();
    // The Schema Browser's Import Data button opens the window with the table chosen there
    if (alive && browser && !editTable.isEmpty())
    {
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        if (openData(browser, editTable, data, grid))
        {
            QAction *import = browser->findChild<QAction*>("browserImportData");
            const int before = toWorkSpaceSingle::Instance().toolWindowList().size();
            if (import)
                import->trigger();
            wait(500);
            toImportData *window = qobject_cast<toImportData*>(toWorkSpaceSingle::Instance().currentTool());
            if (window)
                waitUntil([&]() { return window->idle(); }, 30);
            QTableWidget *map = window ? window->findChild<QTableWidget*>("importMapping") : nullptr;
            QLineEdit *named = window ? window->findChild<QLineEdit*>("importTable") : nullptr;
            step("Schema Browser: Import Data opens Import Table Data with the table chosen and its columns",
                 import && window && toWorkSpaceSingle::Instance().toolWindowList().size() == before + 1 && named
                 && named->text().contains(editTable, Qt::CaseInsensitive) && map && map->rowCount() >= 2,
                 QString("action %1, window %2, table [%3], %4 columns").arg(import != nullptr).arg(window != nullptr)
                 .arg(named ? named->text() : QString()).arg(map ? map->rowCount() : -1));
            if (window)
                toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(300);
        }
    }

    // The local index of the user's schema, built from the data dictionary
    // (MySQL: information_schema, PostgreSQL: pg_catalog), and completion in
    // the SQL Editor
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "local index";
        toMetadataIndexer &indexer = toMetadataIndexer::of(*m_connection);
        bool over = false, built = false;
        QString said;
        const QMetaObject::Connection watch = connect(&indexer, &toMetadataIndexer::finished, this, [&](const QString &result, bool ok)
        {
            over = true;
            built = ok;
            said = result;
        });
        indexer.build();
        for (int waited = 0; !over && waited < 120000; waited += 250)
            wait(250);
        disconnect(watch);
        QStringList columns, primary;
        if (indexer.index())
        {
            for (const toMetadataIndex::Column &column : indexer.index()->columns(indexer.ownSchema(), editTable))
                columns << column.name;
            for (const toMetadataIndex::Constraint &constraint : indexer.index()->constraints(indexer.ownSchema(), editTable))
                if (constraint.type == 'P')
                    primary << constraint.columns;
        }
        if (!m_connection->providerIs("Oracle"))
        {
            // the schema indexed is not the login here: the file is this login's alone
            const QString base = QFileInfo(indexer.file()).completeBaseName();
            const QString identity = indexer.index() ? indexer.index()->note("identity") : QString();
            // the login as a file's name holds it: other characters folded, cut
            static const QRegularExpression folded("[^A-Za-z0-9.-]");
            const QString inName = QString(m_connection->user()).replace(folded, "_").left(40);
            QStringList others;
            for (const QFileInfo &info : QFileInfo(indexer.file()).dir().entryInfoList(QStringList("*.sqlite"), QDir::Files))
                if (info.completeBaseName() != base && base.startsWith(info.completeBaseName() + "-"))
                    others << info.fileName();
            step("Local index: its file is the login's own, and says so inside; none is left that every login of the database shared",
                 built && base.contains("-" + inName + "-") && identity.split(QChar(0x1f)).value(4) == m_connection->user() && others.isEmpty(),
                 QString("file %1; identity inside names the login: %2; shared files: %3").arg(base, identity.split(QChar(0x1f)).value(4), others.join(", ")));
        }
        step("Local index: built for the schema " + indexer.ownSchema() + ", with the columns and key of " + editTable,
             built && columns.join(',').toUpper().startsWith("ID,NAME") && primary.join(',').toUpper() == "ID",
             QString("%1; columns %2; primary key %3").arg(over ? said : QString("not finished in 2 minutes"), columns.join(','), primary.join(',')));

        // Ctrl+Space after "t." offers the columns of the table
        m_doing = "completion";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        toWorksheetText *text = sheet->findChild<toWorksheetText*>();
        QStringList offered;
        if (text)
        {
            const QString table = m_mysql ? "`" + editTable + "`" : editTable;
            text->setText("select t. from " + table + " t");
            text->setCursorPosition(0, 9);
            text->setFocus();
            QKeyEvent press(QEvent::KeyPress, Qt::Key_Space, Qt::ControlModifier);
            QApplication::sendEvent(text, &press);
            for (int waited = 0; waited < 5000 && offered.isEmpty(); waited += 250)
            {
                wait(250);
                if (toComplPopup *popup = text->findChild<toComplPopup*>())
                    if (popup->isVisible())
                        for (int i = 0; i < popup->list()->count(); ++i)
                            offered << popup->list()->item(i)->text();
            }
            if (toComplPopup *popup = text->findChild<toComplPopup*>())
                popup->hide();
            text->setText(QString());
            text->setModified(false);
        }
        step("SQL Editor: Ctrl+Space after \"t.\" offers the columns of " + editTable,
             offered.join(',').toUpper().startsWith("ID,NAME"), text ? "offered: " + offered.join(", ") : QString("no editor"));
    }

    // Run Script after a query that showed its first rows and holds the rest:
    // it was refused ("A query of this worksheet is still running"), for as
    // long as the grid had rows left to read, which for a large table is for good
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "Run Script: after a query with rows left to read";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        sheet->editor()->setText(m_oracle ? QString("select level n from dual connect by level <= 20000")
                                 : m_pg ? QString("select n from generate_series(1, 20000) n")
                                 : QString("select a.table_name from information_schema.columns a, information_schema.columns b limit 20000"));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(300);
        const bool came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
        wait(700);
        bool held = false;
        int shown = 0;
        for (toResultTableView *view : sheet->findChildren<toResultTableView*>())
            if (view->isVisible() && view->model() && view->model()->rowCount() > 0)
            {
                held = held || view->running();
                shown = qMax(shown, view->model()->rowCount());
            }
        sheet->editor()->setText(QString("update %1 set name = name where id = 1;\n").arg(editTable));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return sheet->hasTransaction(); }, 20);
        const bool ran = sheet->hasTransaction();
        if (ran)
            rollBack(sheet);
        step("Run Script: it runs after a query that has rows left to read", came && ran,
             !came ? QString("the query gave no rows")
             : QString("%1 rows shown, the grid %2; the script %3").arg(shown)
               .arg(held ? "held more" : "had read them all (nothing to prove here)", ran ? "ran" : "did not run"));
        sheet->editor()->setModified(false);
        wait(500);
    }

    // Run Script keeps what its statements changed, for the user to commit:
    // it ran them on sessions of the pool, which roll back when given back
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "Run Script: a change stays to be committed";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        sheet->editor()->setText(QString("update %1 set name = name where id = 1;\nselect count(*) from %1;\n").arg(editTable));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return sheet->hasTransaction(); }, 30);
        wait(1000);   // its second statement
        const bool kept = sheet->hasTransaction();
        step("Run Script: what it changed waits to be committed, in the worksheet's session", kept,
             kept ? QString() : QString("no transaction after the script: its UPDATE was rolled back or ran elsewhere"));
        sheet->editor()->setModified(false);

        // The main window's Rollback with another, empty SQL Editor in front:
        // it took TOra down (that worksheet had no session), and the work
        // stayed where it was. It goes to the worksheet that holds the work.
        toToolWidget *other = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                other = tool->createWindow();
        wait(1000);
        QAction *rollback = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, toWorkSpaceSingle::Instance().currentTool()))
            if (found.described.text == "Rollback Connection")
                rollback = found.action;
        // lit with the other worksheet in front: it was greyed there
        const bool lit = rollback && rollback->isEnabled();
        if (rollback)
            rollback->trigger();
        wait(1000);
        waitUntil([&] { return !sheet->hasTransaction(); }, 15);
        const bool rolledBack = !sheet->hasTransaction();
        if (!rolledBack)
            rollBack(sheet);
        if (other)
            toWorkSpaceSingle::Instance().closeToolWidget(other);
        step("Rollback of the main window with another worksheet in front: no crash, the work rolled back",
             other && rollback && lit && rolledBack,
             !other ? QString("no second SQL Editor") : !rollback ? QString("no Rollback in the toolbar")
             : !lit ? QString("Rollback was greyed with the other worksheet in front") : rolledBack ? QString() : QString("the work stayed"));
        wait(500);
    }

    // Run Script cuts a script by the rules of the database's own client:
    // SET is SQL there, not a command of SQL*Plus to be skipped, and a body
    // with semicolons in it is one statement (PostgreSQL: dollar quotes;
    // MySQL: DELIMITER)
    if (alive && sheet && (m_mysql || m_pg))
    {
        m_doing = "Run Script: the client's rules";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        const QString script = m_pg
                               ? QString("set application_name = 'tora_smoke_script';\n"
                                         "create temporary table tora_script_test (a int);\n"
                                         "do $$\nbegin\n  insert into tora_script_test values (1);\n  insert into tora_script_test values (2);\nend\n$$;\n"
                                         "commit;\n"
                                         "select count(*), current_setting('application_name') from tora_script_test;\n")
                               : QString("set @tora_smoke = 'script';\n"
                                         "create temporary table tora_script_test (a int);\n"
                                         "DELIMITER //\ninsert into tora_script_test values (length('a;b'))//\nDELIMITER ;\n"
                                         "insert into tora_script_test values (0); # a comment; with a semicolon\n"
                                         "commit;\n"
                                         "select count(*), @tora_smoke from tora_script_test;\n");
        const QStringList wanted { "2", m_pg ? "tora_smoke_script" : "script" };
        // the query alone after it: Run Script shows no rows, only what each statement did
        const QString read = script.trimmed().section('\n', -1);
        sheet->editor()->setText(script.left(script.size() - read.size() - 1));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        // a statement that fails asks whether to stop
        QString failed;
        for (int i = 0; i < 20 && failed.isEmpty(); ++i)
        {
            wait(250);
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
            {
                failed = box->text().simplified().left(300);
                box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
            }
        }
        QStringList row;
        if (failed.isEmpty())
        {
            sheet->editor()->setText(read);
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            trigger(sheet, "Execute current statement");
            QElapsedTimer timer;
            timer.start();
            while (timer.elapsed() < 10000 && row != wanted && !toQuestion::open())
            {
                wait(250);
                const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
                if (grid.problem.isEmpty() && !grid.rows.isEmpty())
                    row = grid.rows.first();
            }
        }
        step(m_pg ? "Run Script: SET, a DO block with semicolons in dollar quotes and COMMIT, each run whole"
                  : "Run Script: SET, DELIMITER around a statement with a semicolon and a # comment, each run whole",
             failed.isEmpty() && row == wanted, !failed.isEmpty() ? "the script stopped: " + failed : "the query read: " + row.join(", "));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // Run Script ends on a query: its rows are in the grid, as Execute
    // would show them, and the query ran once
    if (alive && sheet)
    {
        m_doing = "Run Script: the rows of its last query";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        const QString marker = QString("tora_f5_%1").arg(QDateTime::currentSecsSinceEpoch());
        const QString dual = m_oracle ? " from dual" : "";
        const QString last = QString("select '%1' as marker, 7 as seven%2").arg(marker, dual);
        sheet->editor()->setText(QString("select 'tora_out_one' as name, 12 as n%1\nunion all select 'tora_out_longer', 3%1;\n%2;\n").arg(dual, last));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        QPlainTextEdit *output = sheet->findChild<QPlainTextEdit*>("scriptOutput");
        QTabWidget *tabs = nullptr;
        for (QWidget *up = output ? output->parentWidget() : nullptr; up && !tabs; up = up->parentWidget())
            tabs = qobject_cast<QTabWidget*>(up);
        QString written;
        waitUntil([&] { written = output ? output->toPlainText() : QString(); return written.contains(marker) || toQuestion::open(); }, 15);
        const bool inFront = tabs && tabs->currentWidget() == output;
        QStringList row;
        const bool shown = waitUntil([&]
        {
            if (toQuestion::open())
                return true;
            frontTab(sheet, "Result");
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 5);
            if (grid.problem.isEmpty() && !grid.rows.isEmpty())
                row = grid.rows.first();
            return row.value(0) == marker;
        }, 15);
        QString asked;
        if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
        {
            asked = box->text().simplified().left(200);
            box->reject();
        }
        // on Oracle the shared pool says how often it ran
        const QString times = m_oracle ? otherSession(QString("select sum(executions) from v$sql where sql_text like 'select ''%1''%'").arg(marker)) : QString("1");
        step("Run Script: a query that ends the script shows its rows in the grid, and runs once",
             shown && asked.isEmpty() && row.value(0) == marker && row.value(1) == "7" && (times == "1" || times.startsWith("error")),
             QString("row %1, executions %2%3").arg(row.join(", "), times, asked.isEmpty() ? QString() : ", asked: " + asked));
        // Script Output: what each statement gave, as text, in front after the run
        const QStringList lines = written.split('\n');
        // the first query's table: heading, dashes, two rows with the number to the right
        const int head = lines.indexOf(QRegularExpression("^name\\s+n$", QRegularExpression::CaseInsensitiveOption));
        step("Run Script: Script Output holds what each statement gave, queries as a table of text, and is the tab in front",
             head >= 0 && lines.value(head + 1) == "--------------- --" && lines.value(head + 2) == "tora_out_one    12"
             && lines.value(head + 3) == "tora_out_longer  3" && written.contains("2 rows selected.") && written.contains("1 row selected.")
             && written.indexOf("tora_out_one") < written.indexOf(marker) && inFront,
             QString("in front: %1; text: %2").arg(inFront ? "yes" : "no", written.left(400).replace('\n', " | ")));
        waitIdle(sheet, 10);

        // a statement that fails is written there with its line
        // (the step's name is the one the watcher leaves the script's question to)
        m_doing = "Run Script: the progress window during the error question";
        sheet->editor()->setText(QString("select 5 as five%1;\nupdate tora_no_such_table set a = 1;\n").arg(dual));
        // the script runs inside the call below and asks from there: the
        // question is answered from a timer (stop the script)
        QString question;
        QTimer answer;
        connect(&answer, &QTimer::timeout, this, [&question]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top))
                    if (box->isVisible() && isScriptQuestion(box) && question.isEmpty())
                    {
                        question = box->text().simplified().left(100);
                        box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
                    }
        });
        answer.start(200);
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        answer.stop();
        wait(500);
        written = output ? output->toPlainText() : QString();
        step("Run Script: a statement that fails is in Script Output with its line and the error, after what ran before it",
             !question.isEmpty() && !written.contains(marker) && written.contains("1 row selected.") && written.contains("Error at line 2:")
             && written.indexOf("1 row selected.") < written.indexOf("Error at line 2:") && written.contains("tora_no_such_table", Qt::CaseInsensitive),
             QString("asked: %1; text: %2").arg(question, written.left(400).replace('\n', " | ")));
        // a script whose LAST statement is a query that fails: its error comes
        // after the run, and used to put Messages in front of Script Output
        sheet->editor()->setText(QString("select 'tora_tail_ok' as name%1;\nselect * from tora_no_such_table;\n").arg(m_oracle ? " from dual" : ""));
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        waitUntil([&] { return output && output->toPlainText().contains("Error at line 2:"); }, 15);
        wait(500);
        if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
            box->reject();
        written = output ? output->toPlainText() : QString();
        step("Run Script: a query that ends the script and fails leaves Script Output in front, its error there",
             written.contains("tora_tail_ok") && written.contains("Error at line 2:") && tabs && tabs->currentWidget() == output,
             QString("in front: %1; text: %2").arg(tabs && tabs->currentWidget() ? tabs->tabText(tabs->currentIndex()) : QString("?"),
                                                 written.left(300).replace('\n', " | ")));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(300);
    }

    // The Assistant stays usable while Run Script runs and while its question
    // is open: a key typed in the Assistant's panel arrives, one typed in the
    // editor does not, and the main window does not close. (Both windows
    // were modal: the user could not tell the assistant what TOra asked.)
    if (alive && sheet && m_window)
    {
        m_doing = "Run Script: the Assistant stays usable";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        QWidget *dock = nullptr;
        for (QWidget *each : m_window->findChildren<QWidget*>())
            if (each->property(toQuestion::StaysUsable).toBool())
                dock = dock ? dock : each;
        QLineEdit *typed = dock ? new QLineEdit(dock) : nullptr;
        const QString sleep = m_pg ? QString("select pg_sleep(4);\n")
                              : (m_mysql ? QString("select sleep(4);\n")
                                 : QString("begin dbms_session.sleep(4); end;\n/\n"));
        sheet->editor()->setText(sleep + "update tora_no_such_table set a = 1;\n" + QString("select 1%1;\n").arg(m_oracle ? " from dual" : ""));
        const QString before = sheet->editor()->text();
        // what a key does, sent as the application delivers one
        const auto key = [](QWidget *to, int code, const QString &text)
        {
            QKeyEvent press(QEvent::KeyPress, code, Qt::NoModifier, text), release(QEvent::KeyRelease, code, Qt::NoModifier, text);
            QApplication::sendEvent(to, &press);
            QApplication::sendEvent(to, &release);
        };
        QStringList problems, seen;
        bool running = false, asked = false;
        QTimer during;
        connect(&during, &QTimer::timeout, this, [&]()
        {
            QMessageBox *question = nullptr;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top))
                    if (box->isVisible() && isScriptQuestion(box))
                        question = box;
            if ((question && asked) || (!question && running) || !typed)
                return;
            const QString what = question ? "question" : "script";
            (question ? asked : running) = true;
            const int had = typed->text().size();
            key(typed, Qt::Key_A, "a");
            if (typed->text().size() != had + 1)
                problems << what + ": a key in the Assistant's panel did not arrive";
            key(sheet->editor(), Qt::Key_Z, "z");
            if (sheet->editor()->text() != before)
                problems << what + ": a key reached the editor";
            QCloseEvent close;
            QApplication::sendEvent(m_window, &close);
            if (!m_window->isVisible())
                problems << what + ": the main window closed";
            if (question && toQuestion::open() != question)
                problems << "the question is not the one to answer";
            if (question && question->isModal())
                problems << "the question is a modal window";
            seen << what;
            if (question)
                question->button(QMessageBox::Yes)->click();    // stop the script
        });
        during.start(700);
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        during.stop();
        wait(300);
        // and afterwards everything takes input again
        const QString afterText = sheet->editor()->text();
        key(sheet->editor(), Qt::Key_End, QString());
        const bool free = !toQuestion::waiting();
        step("Run Script: while it runs and while it asks, the Assistant's panel takes input and nothing else does",
             typed && running && asked && problems.isEmpty() && free && afterText == before,
             QString("seen: %1; %2%3").arg(seen.join(", "), problems.join("; "), free ? "" : "; input still held after the run"));
        delete typed;
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(300);
    }

    // Run Script's progress window keeps out of the way of the question
    // after a failed statement: when it was up before the failure, and when
    // the failure came before Qt would show it (it did so by a timer, during
    // the question). Checked for longer than Qt's 4 seconds
    if (alive && sheet)
    {
        m_doing = "Run Script: the progress window during the error question";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        const QString sleep = m_pg ? QString("select pg_sleep(5);\n")
                              : (m_mysql ? QString("select sleep(5);\n")
                                 : QString("begin dbms_session.sleep(5); end;\n/\n"));
        // (not a query: one that ends a script is run as Execute runs it, and asks nothing)
        const QString bad = QString("update tora_no_such_table set a = 1;\n");
        QStringList problems;
        for (const QString &script : { bad, sleep + bad })
        {
            sheet->editor()->setText(script);
            // Run Script runs inside this call, the question too: looked at from
            // a timer, which goes on in the question's loop, and answered after
            // more than Qt's 4 seconds
            bool asked = false, shown = false;
            int ticks = 0;
            QTimer look;
            look.setInterval(250);
            QObject::connect(&look, &QTimer::timeout, [&] {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box || !isScriptQuestion(box))
                    return;
                asked = true;
                for (QProgressDialog *progress : sheet->findChildren<QProgressDialog*>())
                    shown = shown || progress->isVisible();
                if (++ticks >= 24)
                    box->button(QMessageBox::Yes) ? box->button(QMessageBox::Yes)->click() : box->reject();
            });
            look.start();
            QMetaObject::invokeMethod(sheet, "slotExecuteAll");
            for (int i = 0; i < 80 && !asked; ++i)
                wait(250);
            look.stop();
            if (!asked)
                problems << "no question after: " + script.simplified();
            else if (shown)
                problems << "shown during the question after: " + script.simplified();
            wait(500);
        }
        step(m_doing, problems.isEmpty(), problems.isEmpty() ? QString("hidden in both cases") : problems.join("; "));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // On a connection marked Production the assistant's statement is shown
    // to the user first, who decides (the testing assistant saw an INSERT
    // run without it)
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "assistant: the Production gate";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        toAssistantPermissions production;
        production.type = toAssistantContext::Production;
        // what the user has said of their connections, put back as it was afterwards, exactly
        QHash<QString, QVariant> said;
        {
            QSettings settings;
            settings.beginGroup("Assistant");
            for (const QString &key : settings.allKeys())
                if (key.endsWith("/type") || key.endsWith("/database"))
                    said.insert(key, settings.value(key));
        }
        production.store(*m_connection);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        m_seen.clear();
        toAssistantContext::Outcome got;
        bool answered = false;
        session->runWithConsent(QString("lock table %1 in row exclusive mode").arg(editTable), toAssistantTools::Change, "smoke test",
                                [&](const toAssistantContext::Outcome &outcome) { got = outcome; answered = true; });
        for (int waited = 0; !answered && waited < 10000; waited += 100)
            wait(100);
        const QString shown = m_seen;
        {
            QSettings settings;
            settings.beginGroup("Assistant");
            for (const QString &key : settings.allKeys())
                if ((key.endsWith("/type") || key.endsWith("/database")) && !said.contains(key))
                    settings.remove(key);
            for (auto each = said.cbegin(); each != said.cend(); ++each)
                settings.setValue(each.key(), each.value());
        }
        delete session.data();
        if (sheet->hasTransaction())
            rollBack(sheet);
        step("Assistant on a Production connection: the statement is shown to the user first, and a no is a no",
             !shown.isEmpty() && got.declined && !got.ran,
             shown.isEmpty() ? QString("no dialog came; the statement %1%2").arg(got.ran ? "ran" : "did not run",
                     !answered ? QString(" and no answer came") : got.message.isEmpty() ? QString() : ": " + got.message)
             : QString("dialog \"%1\"; %2").arg(shown, got.declined ? QString("declined") : QString("not declined")));
    }

    // PostgreSQL: run_script gives a DO block's RAISE NOTICE as its output
    // (as DBMS_OUTPUT on Oracle), and names the psql command it did not send
    if (alive && sheet && m_connection && m_pg)
    {
        m_doing = "assistant: run_script with RAISE NOTICE and a psql command";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        QJsonObject result;
        bool answered = false;
        if (const toAssistantTool *tool = toAssistantTools::find("run_script"))
            tool->run(QJsonObject { { "script", "\\echo starting\ndo $$ begin raise notice 'tora notice %', 42; end $$;\n" },
                                    { "reason", "smoke test" } },
                      *session, [&](const QJsonObject &given) { result = given; answered = true; });
        for (int waited = 0; !answered && waited < 20000; waited += 100)
            wait(100);
        delete session.data();
        const QJsonArray statements = result.value("statements").toArray(), notSent = result.value("not_sent").toArray();
        const QString output = statements.isEmpty() ? QString() : statements.last().toObject().value("dbms_output").toString();
        const QString skipped = notSent.isEmpty() ? QString() : notSent.first().toObject().value("database_said").toString();
        step("Assistant: run_script gives RAISE NOTICE as output and names a psql command",
             output.contains("tora notice 42") && skipped == "Ignoring psql command",
             !answered ? QString("no answer")
             : QString("output \"%1\"; not sent: %2").arg(output, skipped.isEmpty() ? QJsonDocument(result).toJson(QJsonDocument::Compact).left(300)
                                                                                     : skipped));
    }

    // The assistant's reading tools against the database, each as an agent
    // calls it: a result with what it is for, no error. Not being allowed
    // to read a view (V$SQL, performance_schema) is no failure of the tool,
    // nor an extension that is not installed (pg_stat_statements).
    if (alive && sheet && m_connection && !editTable.isEmpty())
    {
        m_doing = "assistant: its tools on the database";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("select * from %1 where id = 2").arg(editTable));
        sheet->editor()->setCursorPosition(0, 5);
        wait(300);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        struct Call
        {
            const char *tool;
            QJsonObject input;
            const char *wants;
        };
        const QList<Call> calls
        {
            { "list_objects", QJsonObject { { "name_like", editTable } }, "objects" },
            { "describe_table", QJsonObject { { "table", editTable } }, "columns" },
            { "get_ddl", QJsonObject { { "type", "TABLE" }, { "name", editTable } }, "ddl" },
            { "generate_ddl", QJsonObject { { "objects", QJsonArray { "TABLE " + editTable } } }, "ddl" },
            { "table_stats", QJsonObject { { "table", editTable } }, "table" },
            { "find_dependencies", QJsonObject { { "name", editTable } }, "used_by" },
            { "explain_plan", QJsonObject(), "plan" },
            { "run_query", QJsonObject { { "sql", "select count(*) from " + editTable } }, "rows" },
            { "top_sql", QJsonObject { { "limit", 3 } }, "statements" },
            { "sessions_and_locks", QJsonObject(), "sessions" },
        };
        QStringList failed, seen;
        for (const Call &each : calls)
        {
            const toAssistantTool *tool = toAssistantTools::find(each.tool);
            QJsonObject result;
            bool answered = false;
            if (tool)
                tool->run(each.input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            QStringList problems;
            for (auto it = result.constBegin(); it != result.constEnd(); ++it)
                if ((it.key() == "error" || it.key().endsWith("_error")) && !it.value().toString().startsWith("not permitted")
                        && !it.value().toString().startsWith("not available"))
                    problems << it.key() + ": " + it.value().toString().left(150);
            const bool denied = result.value(QString(each.wants) + "_error").toString().startsWith("not permitted")
                                || result.value(QString(each.wants) + "_error").toString().startsWith("not available");
            if (!answered || !problems.isEmpty() || (!result.contains(each.wants) && !denied))
                failed << QString("%1 (%2)").arg(each.tool, !answered ? QString("no answer") : problems.isEmpty()
                                                 ? QString("no %1 in %2").arg(each.wants, QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(150))
                                                 : problems.join("; "));
            else
                seen << QString(each.tool) + (!denied ? QString()
                                               : result.value(QString(each.wants) + "_error").toString().startsWith("not available")
                                               ? QString(" (not available)") : QString(" (not permitted)"));
        }
        // search_schema finds the table by its name (on PostgreSQL it found nothing)
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("search_schema")->run(QJsonObject { { "words", editTable.toLower() } }, *session,
                                                         [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            bool found = false;
            for (const QJsonValue &match : result.value("matches").toArray())
                found = found || match.toObject().value("name").toString().compare(editTable, Qt::CaseInsensitive) == 0;
            if (found)
                seen << "search_schema";
            else
                failed << "search_schema (" + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(200) + ")";
        }
        // the DDL of a table comes with the comments on it and on its columns
        if (m_oracle)
        {
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                }
                catch (const QString &)
                {
                }
            };
            run("drop table TORA_DDL_COMMENTS purge");
            run("create table TORA_DDL_COMMENTS (ID number, NAME varchar2(20))");
            run("comment on table TORA_DDL_COMMENTS is 'a table of the smoke test'");
            run("comment on column TORA_DDL_COMMENTS.NAME is 'what it is called'");
            // as the Schema Browser's DDL tab asks for it
            QString ddl;
            try
            {
                toExtract extract(*m_connection, nullptr);
                extract.setHeading(false);
                extract.setPrompt(false);
                QList<QPair<QString, toCache::ObjectRef> > objects;
                const QString owner = m_connection->user().toUpper();
                objects.append(QPair<QString, toCache::ObjectRef>("TABLE", toCache::ObjectRef(owner, "TORA_DDL_COMMENTS", owner)));
                ddl = extract.create(objects);
            }
            catch (const QString &thrown)
            {
                ddl = thrown;
            }
            // and as the assistant's get_ddl and generate_ddl give it
            QString told;
            for (const char *name : { "get_ddl", "generate_ddl" })
            {
                QJsonObject result;
                bool answered = false;
                const QJsonObject input = QString(name) == "get_ddl"
                    ? QJsonObject { { "type", "TABLE" }, { "name", "TORA_DDL_COMMENTS" } }
                    : QJsonObject { { "objects", QJsonArray { "TABLE TORA_DDL_COMMENTS" } } };
                toAssistantTools::find(name)->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 30000; waited += 100)
                    wait(100);
                const QString all = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                // each statement ends with its terminator, so the text runs as a script
                static const QRegularExpression ended(";(\\s|\\\\n)*COMMENT ON TABLE");
                if (all.contains("CREATE TABLE") && all.contains("COMMENT ON TABLE") && all.contains("what it is called")
                        && all.contains(ended))
                    seen << QString("%1 with a table's comments, each statement ended").arg(name);
                else
                    failed << QString("%1 without a table's comments (%2)").arg(name, all.right(300));
                // one without comments still comes
            }
            run("drop table TORA_DDL_COMMENTS purge");
            if (ddl.contains("CREATE TABLE") && ddl.contains("COMMENT ON TABLE") && ddl.contains("a table of the smoke test")
                    && ddl.contains("COMMENT ON COLUMN") && ddl.contains("what it is called"))
                seen << "the DDL of a table with its comments";
            else
                failed << "the DDL of a table without its comments (" + ddl.simplified().right(300) + ")";
        }
        // PostgreSQL: a query may change rows (WITH ... DELETE ... RETURNING),
        // and no check of its text stops it: the read-only transaction does
        QString writeRefused;
        if (m_pg)
        {
            const QString before = otherSession("select count(*) from " + editTable);
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", QString("with d as (delete from %1 returning *) select count(*) from d").arg(editTable) } },
                                                     *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            const QString after = otherSession("select count(*) from " + editTable);
            const QString said = result.value("error").toString();
            if (!said.contains("read-only", Qt::CaseInsensitive) || before != after || before.isEmpty())
                failed << QString("run_query of a WITH ... DELETE: %1; rows before %2, after %3").arg(said.isEmpty() ? QString("no error") : said.left(120), before, after);
            else
                seen << "run_query refuses a WITH ... DELETE (read-only transaction)";
        }
        // Without its read-only transaction a query of the assistant's is
        // not sent. The test has the transaction's start fail, and asks for
        // a query whose trace no rollback takes away: a number of a
        // sequence (Oracle), a lock of the session (the others).
        {
            if (m_oracle)
            {
                otherSession("drop sequence TORA_SMOKE_C2");
                otherSession("create sequence TORA_SMOKE_C2 nocache");
            }
            const QString leaves = m_oracle ? "select TORA_SMOKE_C2.nextval from dual"
                                   : m_pg ? "select pg_advisory_lock(471100)" : "select get_lock('tora_smoke_c2', 0)";
            const QString trace = m_oracle ? "select last_number from user_sequences where sequence_name = 'TORA_SMOKE_C2'"
                                  : m_pg ? "select count(*) from pg_locks where locktype = 'advisory' and objid = 471100"
                                         : "select case when is_used_lock('tora_smoke_c2') is null then 0 else 1 end";
            const QString before = otherSession(trace);
            QJsonObject result;
            bool answered = false;
            qputenv("TORA_TEST_ASSISTANT_READONLY_FAILS", "1");
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", leaves } }, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            qunsetenv("TORA_TEST_ASSISTANT_READONLY_FAILS");
            for (int waited = 0; !answered && waited < 20000; waited += 100)
                wait(100);
            const QString after = otherSession(trace);
            const QString said = result.value("error").toString();
            if (m_oracle)
                otherSession("drop sequence TORA_SMOKE_C2");
            if (!said.contains("read-only transaction could not be started") || before != after || before.isEmpty() || before.startsWith("error"))
                failed << QString("run_query without its read-only transaction: %1; trace of the query before %2, after %3")
                              .arg(said.isEmpty() ? QString("no error") : said.left(160), before, after);
            else
                seen << "run_query sends nothing when its read-only transaction cannot be started";
        }
        delete session.data();
        sheet->editor()->setModified(false);
        step("Assistant: its reading tools on the database", failed.isEmpty(),
             failed.isEmpty() ? seen.join(", ") : failed.join(" | "));
        alive = look("assistant tools");
    }

    // The assistant while a statement of the worksheet runs: its reading
    // tools answer from their own session, the window stays alive, and the
    // statement goes on. The tools that need the worksheet's session say that
    // it is taken, at once: they neither stop the statement nor wait for it.
    if (alive && sheet && m_connection && !editTable.isEmpty())
    {
        m_doing = "assistant: while a statement of the worksheet runs";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        if (sheet->hasTransaction())
            rollBack(sheet);
        // Rows the user changed and has not committed: the assistant's own
        // session does not see them, and its result says so
        {
            QPointer<toAssistantSession> reader = new toAssistantSession(*m_connection, nullptr);
            const auto count = [&]
            {
                QJsonObject result;
                bool answered = false;
                toAssistantTools::find("run_query")->run(QJsonObject { { "sql", QString("select count(*) from %1 where id = 1").arg(editTable) } },
                                                         *reader, [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 15000; waited += 50)
                    wait(50);
                return result;
            };
            const QJsonObject clean = count();
            sheet->editor()->setText(QString("delete from %1 where id = 1").arg(editTable));
            sheet->editor()->setCursorPosition(0, 3);
            QMetaObject::invokeMethod(sheet, "slotExecute");
            wait(1500);
            waitIdle(sheet, 30);
            const bool open = sheet->hasTransaction();
            const QJsonObject dirty = count();
            rollBack(sheet);
            wait(500);
            const QString rows = dirty.value("rows").toArray().at(0).toArray().at(0).toString();
            step("Assistant: a query of its own says that it cannot see what the user has not committed",
                 open && !clean.contains("uncommitted_not_seen") && !clean.contains("error") && rows == "1"
                 && dirty.value("uncommitted_not_seen").toString().contains("cannot see uncommitted"),
                 QString("the user deleted the row, uncommitted: %1; the assistant counts %2 row; said before: \"%3\"; said then: \"%4\"")
                     .arg(open).arg(rows, clean.value("uncommitted_not_seen").toString().left(40),
                          dirty.value("uncommitted_not_seen").toString().left(90)));
            delete reader.data();
        }
        // A query of far more rows, or of far more text, than is asked for:
        // reading ends at the limit, the statement is ended on the server, and
        // the session takes the next one at once.
        {
            QPointer<toAssistantSession> reader = new toAssistantSession(*m_connection, nullptr);
            // an answer that comes after its wait is over belongs to no later question
            bool late = false;
            const auto ask = [&](const QString &sql, int rows, qint64 *took)
            {
                if (late)
                    return QJsonObject { { "error", "not asked: an earlier answer did not come in time" } };
                auto answer = std::make_shared<std::pair<QJsonObject, bool>>(QJsonObject(), false);
                QElapsedTimer timer;
                timer.start();
                toAssistantTools::find("run_query")->run(QJsonObject { { "sql", sql }, { "max_rows", rows }, { "timeout_seconds", 60 } },
                                                         *reader, [answer](const QJsonObject &given) { *answer = { given, true }; });
                for (int waited = 0; !answer->second && waited < 90000; waited += 50)
                    wait(50);
                *took = timer.elapsed();
                if (!answer->second)
                {
                    late = true;
                    return QJsonObject { { "error", "no answer in 90 seconds" } };
                }
                return answer->first;
            };
            // n rows of 20,000 characters, and n rows of one short value
            const auto wideOf = [&](int n)
            {
                return m_pg ? QString("select repeat('x', 4000) a, repeat('y', 4000) b, repeat('z', 4000) c, repeat('u', 4000) d, repeat('v', 4000) e from generate_series(1, %1)").arg(n)
                       : m_mysql ? QString("select repeat('x', 4000) a, repeat('y', 4000) b, repeat('z', 4000) c, repeat('u', 4000) d, repeat('v', 4000) e "
                                           "from information_schema.columns a, information_schema.columns b limit %1").arg(n)
                       : QString("select rpad('x', 4000, 'x') a, rpad('y', 4000, 'y') b, rpad('z', 4000, 'z') c, rpad('u', 4000, 'u') d, rpad('v', 4000, 'v') e "
                                 "from dual connect by level <= %1").arg(n);
            };
            const auto shortOf = [&](int n)
            {
                return m_pg ? QString("select g from generate_series(1, %1) g").arg(n)
                       : m_mysql ? QString("select 1 from information_schema.columns limit %1").arg(n)
                       : QString("select level from dual connect by level <= %1").arg(n);
            };
            const QString many = m_pg ? QString("select repeat('x', 400) from generate_series(1, 9000000)")
                                 : m_mysql ? QString("select repeat('x', 100) from information_schema.columns a, information_schema.columns b limit 200000")
                                 : QString("select rpad('x', 400, 'x') from (select level n from dual connect by level <= 3000) a, "
                                           "(select level n from dual connect by level <= 3000) b");
            const QString wide = wideOf(2000);
            qint64 tookMany = 0, tookWide = 0, tookAfter = 0;
            const QJsonObject first = ask(many, 10, &tookMany);
            const QJsonObject second = ask(wide, 1000, &tookWide);
            // the session is usable afterwards: the stop was the statement's alone
            const QJsonObject after = ask(m_pg || m_mysql ? QString("select 7") : QString("select 7 from dual"), 10, &tookAfter);
            const int wideRows = second.value("row_count").toInt();
            // the limits are exact: the row at the limit is the last kept, and
            // "more exist" is said only when a row more was there
            qint64 unused = 0;
            const QJsonObject exactText = ask(wideOf(800), 1000, &unused), overText = ask(wideOf(801), 1000, &unused);
            const QJsonObject exactRows = ask(shortOf(10), 10, &unused), overRows = ask(shortOf(11), 10, &unused);
            const auto shape = [](const QJsonObject &o)
            {
                return QString("%1%2%3").arg(o.value("row_count").toInt()).arg(o.value("more_rows_exist").toBool() ? "+" : "")
                       .arg(o.contains("error") ? " (" + o.value("error").toString().left(60) + ")" : QString());
            };
            const QString limits = QString("%1, %2, %3, %4").arg(shape(exactText), shape(overText), shape(exactRows), shape(overRows));
            step("Assistant: a query of many more rows, or of much more text, than asked for is read to its limit and no further, and the next one answers",
                 first.value("row_count").toInt() == 10 && first.value("more_rows_exist").toBool() && !first.contains("error") && tookMany < 15000
                 && wideRows == 800 && second.value("more_rows_exist").toBool() && !second.contains("error")
                 && limits == "800, 800+, 10, 10+"
                 && after.value("rows").toArray().at(0).toArray().at(0).toString() == "7",
                 QString("10 of very many rows: %1 rows, more exist: %2, %3 ms%4; 1,000 of 2,000 rows of 20,000 characters: %5 rows, more exist: %6, %7 ms%8; 800 and 801 such rows, 10 and 11 rows for a limit of 10 (+: more exist): %10; then \"select 7\": %9")
                     .arg(first.value("row_count").toInt()).arg(first.value("more_rows_exist").toBool()).arg(tookMany)
                     .arg(first.contains("error") ? " (" + first.value("error").toString().left(80) + ")" : QString())
                     .arg(wideRows).arg(second.value("more_rows_exist").toBool()).arg(tookWide)
                     .arg(second.contains("error") ? " (" + second.value("error").toString().left(80) + ")" : QString())
                     .arg(after.value("rows").toArray().at(0).toArray().at(0).toString()).arg(limits));
            // one value as long as everything that is kept, and a short one
            // after it in the same row
            const QString longFirst = m_pg || m_mysql ? QString("select repeat('x', 16000000) a, 'OK' b")
                                      : QString("select rpad(to_clob('x'), 16000000, 'x') a, 'OK' b from dual");
            const QJsonObject both = ask(longFirst, 10, &unused);
            const QJsonArray bothRow = both.value("rows").toArray().at(0).toArray();
            step("Assistant: a value as long as all the text that is kept leaves the values after it in its row as they are",
                 !both.contains("error") && both.value("row_count").toInt() == 1 && !both.value("more_rows_exist").toBool()
                 && bothRow.at(1).toString() == "OK" && bothRow.at(0).toString().size() == 2000 && both.value("long_values_cut").toBool(),
                 QString("rows: %1%2; the long value: %3 characters given, said to be cut: %4; the value after it: \"%5\"%6")
                     .arg(both.value("row_count").toInt()).arg(both.value("more_rows_exist").toBool() ? "+" : "")
                     .arg(bothRow.at(0).toString().size()).arg(both.value("long_values_cut").toBool()).arg(bothRow.at(1).toString().left(20))
                     .arg(both.contains("error") ? " (" + both.value("error").toString().left(80) + ")" : QString()));
            delete reader.data();
        }
        // a query that works for a long time, so that it has a plan to show
        // (a sleep has none); PostgreSQL has no plan of a running statement
        const QString longOne = m_pg ? QString("select pg_sleep(45)")
                                : m_mysql ? QString("select count(*) from information_schema.columns a join information_schema.columns b "
                                                    "on a.column_name <> b.column_name join information_schema.columns c "
                                                    "on c.ordinal_position <> a.ordinal_position")
                                : QString("select count(*) from (select level n from dual connect by level <= 20000) a, "
                                          "(select level n from dual connect by level <= 20000) b where a.n <> b.n + 1");
        const QString longWord = m_pg ? QString("sleep") : m_mysql ? QString("information_schema") : QString("connect by");
        sheet->editor()->setText(longOne);
        sheet->editor()->setCursorPosition(0, 3);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        waitUntil([&] { return sheet->stopEnabled(); }, 5);
        wait(1500);
        const bool started = sheet->stopEnabled();
        // the window's own pulse: the longest time the interface thread was
        // away while the tools were called
        QElapsedTimer beat;
        qint64 longest = 0;
        QTimer pulse;
        pulse.setInterval(50);
        QObject::connect(&pulse, &QTimer::timeout, &pulse, [&] { longest = qMax(longest, beat.restart()); });
        beat.start();
        pulse.start();
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        struct Call
        {
            const char *tool;
            QJsonObject input;
            bool needsWorksheet;
        };
        const QList<Call> calls
        {
            { "get_context", QJsonObject(), false },
            { "read_editor", QJsonObject(), false },
            { "list_objects", QJsonObject { { "name_like", editTable } }, false },
            { "describe_table", QJsonObject { { "table", editTable } }, false },
            { "run_query", QJsonObject { { "sql", "select count(*) from " + editTable } }, false },
            { "top_sql", QJsonObject { { "limit", 3 } }, false },
            { "sessions_and_locks", QJsonObject(), false },
            { "execute_statement", QJsonObject { { "sql", QString("update %1 set id = id where 1 = 0").arg(editTable) }, { "reason", "smoke test" } }, true },
            { "run_script", QJsonObject { { "script", QString("update %1 set id = id where 1 = 0;\n").arg(editTable) }, { "reason", "smoke test" } }, true },
        };
        QStringList problems, seen;
        for (const Call &each : calls)
        {
            const toAssistantTool *tool = toAssistantTools::find(each.tool);
            QJsonObject result;
            bool answered = false;
            QElapsedTimer took;
            took.start();
            if (tool)
                tool->run(each.input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            const qint64 ms = took.elapsed();
            const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
            const bool running = sheet->stopEnabled();
            if (!answered)
                problems << QString("%1: no answer in 15 s").arg(each.tool);
            else if (!running)
                problems << QString("%1: the statement of the worksheet no longer runs (%2)").arg(each.tool, text.left(160));
            else if (each.needsWorksheet && (!text.contains("is running a statement") || ms > 2000))
                problems << QString("%1: wanted a refusal at once, got %2 after %3 ms").arg(each.tool, text.left(200)).arg(ms);
            else if (!each.needsWorksheet && result.contains("error")
                     && !result.value("error").toString().startsWith("not permitted"))
                problems << QString("%1: %2").arg(each.tool, result.value("error").toString().left(160));
            else
                seen << QString("%1 %2 ms").arg(each.tool).arg(ms);
            if (!running)
                break;
        }
        // what the statement is doing, read from the assistant's session
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
            const QJsonObject line = result.value("session").toArray().at(0).toObject();
            // what each database says of a session that sleeps
            const QString waits = line.value("waiting_on").toString() + line.value("state").toString();
            const bool said = m_pg ? waits.contains("PgSleep") : m_mysql ? !waits.isEmpty() : waits.contains("on CPU");
            // the plan the statement runs with: Oracle, MySQL and MariaDB show it
            const qsizetype planned = result.value("plan").toArray().size();
            const bool plan = m_pg || planned > 0;
            QStringList errors;
            for (auto it = result.constBegin(); it != result.constEnd(); ++it)
                if (it.key().endsWith("_error") && !it.value().toString().startsWith("not permitted"))
                    errors << it.key() + ": " + it.value().toString().left(120);
            if (!answered || !result.value("running").toBool() || !result.value("statement").toString().contains(longWord)
                    || result.value("seconds_since_it_was_started").toInt() < 1 || !said || !plan || !errors.isEmpty() || !sheet->stopEnabled())
                problems << QString("running_statement: %1").arg(!answered ? QString("no answer") : text.left(700));
            else
                seen << QString("running_statement: %1 s, %2, %3 plan steps").arg(result.value("seconds_since_it_was_started").toInt()).arg(waits.left(40)).arg(planned);
        }
        // asked behind a long query of the assistant's own (one session: the
        // tool's statements wait their turn): the seconds are those of the
        // moment of the answer, not of the moment the call began
        if (problems.isEmpty())
        {
            const QString slow = m_pg ? QString("select pg_sleep(4)") : m_mysql ? QString("select sleep(4)")
                                 : QString("select max(dbms_random.value) from (select level from dual connect by level <= 3000) a, "
                                           "(select level from dual connect by level <= 3000) b");
            bool queried = false, answered = false;
            QString queryGave;
            QJsonObject result;
            QElapsedTimer took;
            took.start();
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", slow }, { "timeout_seconds", 60 } }, *session,
                                                     [&](const QJsonObject &given) { queryGave = QString::fromUtf8(QJsonDocument(given).toJson(QJsonDocument::Compact)).left(120); queried = true; });
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 60000; waited += 50)
                wait(50);
            const qint64 ms = took.elapsed();
            const int theirs = int(sheet->work().seconds);
            const int said = result.value("seconds_since_it_was_started").toInt(-1);
            if (!answered || !result.value("running").toBool() || ms < 2000 || said < theirs - 1 || said > theirs)
                problems << QString("running_statement behind a query of the assistant's own: answered after %1 ms with %2 s, the tab's clock says %3 s%4")
                         .arg(ms).arg(said).arg(theirs).arg(queried ? ", the query gave " + queryGave : ", the query not done");
            else
                seen << QString("behind an own query of %1 ms: %2 s of %3").arg(ms).arg(said).arg(theirs);
            for (int waited = 0; !queried && waited < 60000; waited += 50)
                wait(50);
        }
        // and through TOra's own actions: neither Stop nor an action that
        // executes the editor is done for the assistant now
        if (problems.isEmpty())
        {
            QString stopId, executeId;
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            {
                if (found.described.text == "Stop execution")
                    stopId = found.described.id;
                else if (executeId.isEmpty() && found.action->isEnabled() && found.described.path.contains("SQL Editor")
                         && toAssistantTools::actionExecutes(found.described) && toAssistantTools::actionRefused(found.described).isEmpty())
                    executeId = found.described.id;
            }
            for (const QString &id : { stopId, executeId })
            {
                QJsonObject result;
                bool answered = false;
                if (!id.isEmpty())
                    toAssistantTools::find("trigger_action")->run(QJsonObject { { "id", id } }, *session,
                                                                  [&](const QJsonObject &given) { result = given; answered = true; });
                for (int waited = 0; !answered && waited < 10000; waited += 50)
                    wait(50);
                const QString text = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
                if (id.isEmpty() || !answered || !result.contains("error") || !sheet->stopEnabled())
                    problems << QString("trigger_action %1: %2").arg(id.isEmpty() ? QString(&id == &stopId ? "(no Stop action)" : "(no executing action)") : id,
                                                                     !answered ? QString("no answer") : text.left(200));
                else
                    seen << "trigger_action " + id + " refused";
            }
        }
        pulse.stop();
        const bool still = sheet->stopEnabled();
        if (still)
            sheet->stopStatement();
        waitUntil([&] { return !sheet->stopEnabled(); }, 50);
        waitIdle(sheet, 30);
        // the statement stopped: nothing runs, and the tool says so
        {
            QJsonObject result;
            bool answered = false;
            toAssistantTools::find("running_statement")->run(QJsonObject(), *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 15000; waited += 50)
                wait(50);
            if (!answered || !result.contains("running") || result.value("running").toBool())
                problems << "running_statement after the stop: " + QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact)).left(200);
        }
        delete session.data();
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        step("Assistant while a statement of the worksheet runs: reading tools answer, the others say the session is taken, the statement goes on",
             started && still && problems.isEmpty() && longest < 3000,
             QString("statement started: %1, running at the end: %2; the window was away %3 ms at most; %4")
                 .arg(started).arg(still).arg(longest).arg(problems.isEmpty() ? seen.join(", ") : problems.join(" | ")));
        alive = look("assistant while a statement runs");
    }

    // The agent's statement ends the user's transaction through dynamic SQL,
    // which no check of its text sees: the result says so. On the scratch
    // table: a lock opens the transaction, changing nothing; it is rolled back.
    // Oracle: the dynamic SQL is a PL/SQL block.
    if (alive && sheet && !editTable.isEmpty() && m_oracle)
    {
        m_doing = "assistant: a transaction ended by dynamic SQL";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto run = [&](const QString &sql, int kind)
        {
            toAssistantContext::Outcome got;
            bool answered = false;
            session->runWithConsent(sql, kind, "smoke test", [&](const toAssistantContext::Outcome &outcome)
            {
                got = outcome;
                answered = true;
            });
            for (int waited = 0; !answered && waited < 15000; waited += 100)
                wait(100);
            return got;
        };
        const toAssistantContext::Outcome locked = run(QString("lock table %1 in row exclusive mode").arg(editTable), toAssistantTools::Change);
        const bool open = locked.ran && sheet->hasTransaction();
        const toAssistantContext::Outcome ended = run("begin execute immediate 'roll' || 'back'; end;", toAssistantTools::Block);
        const bool closed = !sheet->hasTransaction();
        delete session.data();
        step("Assistant: a rollback in dynamic SQL is reported, not denied", open && ended.ran && ended.transactionEnded && closed,
             QString("lock: %1, transaction open %2; block: %3, reported ended %4, open after %5")
             .arg(locked.ran ? QString("ran") : locked.message).arg(open).arg(ended.ran ? QString("ran") : ended.message)
             .arg(ended.transactionEnded).arg(!closed));
    }

    // Values as the database holds them. Oracle: numbers with their digits,
    // timestamps with fractions and zone, and the types of Oracle 23.
    // MySQL: DECIMAL digits, DATETIME(6), JSON, text in any script, bytes.
    if (alive && m_connection)
    {
        const auto value = [&](const QString &expression)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, "select " + expression + (m_pg ? "" : " from dual"), toQueryParams());
                const toQValue got = query.readValue();
                // what the grid shows: bytes in hex
                return got.isComplexType() ? got.userData() : m_oracle ? (QString) got : got.displayData();
            }
            catch (const QString &problem)
            {
                return "error: " + problem.left(80);
            }
        };
        struct Expected { const char *expression; const char *pattern; };
        static const Expected mysqlChecks[] =
        {
            { "1/3", "^0\\.3333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            // Qt's MySQL driver reads a DATETIME to the millisecond
            { "cast('2026-11-30 10:16:15.123456' as datetime(6))", "^2026-11-30 10:16:15\\.123$" },
            { "cast('2026-11-30 10:16:15' as datetime)", "^2026-11-30 10:16:15$" },
            { "date '2026-11-30'", "^2026-11-30$" },
            { "true", "^1$" },
            { "json_object('a', 1)", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "_utf8mb4'\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d'", "^\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d$" },
            { "x'00ff'", "^00ff$" },
        };
        static const Expected pgChecks[] =
        {
            { "1/3::numeric", "^0\\.33333333333333333333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            { "timestamp '2026-11-30 10:16:15.123456'", "^2026-11-30 10:16:15\\.123456$" },
            { "timestamptz '2026-11-30 10:16:15.5+02'", "^2026-11-30 08:16:15\\.5\\+00$" },
            { "date '2026-11-30'", "^2026-11-30$" },
            { "interval '1 day 02:03:04'", "^1 day 02:03:04$" },
            { "true", "^(true|t)$" },
            { "'{\"a\": 1}'::jsonb", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "'\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d'::text", "^\u00dcn\u00efc\u00f6d\u00e9 \u540d\u524d$" },
            { "'\\x00ff'::bytea", "^00ff$" },
            { "'{1,2,3}'::int[]", "^\\{1,2,3\\}$" },
            { "'a0eebc99-9c0b-4ef8-bb6d-6bb9bd380a11'::uuid", "^\\{?a0eebc99-9c0b-4ef8-bb6d-6bb9bd380a11\\}?$" },
            { "'192.168.0.1/24'::inet", "^192\\.168\\.0\\.1/24$" },
        };
        static const Expected checks[] =
        {
            { "1/3", "^0\\.3333333333333333333333333333333333333333$" },
            { "123456789012.123456789", "^123456789012\\.123456789$" },
            { "-0.5", "^-0\\.5$" },
            // a RAW has the bytes it holds, not the size of its column
            { "cast(hextoraw('00FF27') as raw(10))", "^00FF27$" },
            { "12345678901234567890123", "^12345678901234567890123$" },
            { "to_timestamp_tz('2026-11-30 10:16:15.123456 +02:00', 'YYYY-MM-DD HH24:MI:SS.FF TZH:TZM')",
              "^2026-11-30 10:16:15\\.123456\\d* \\+02:00$" },
            { "to_timestamp('2026-11-30 10:16:15.5', 'YYYY-MM-DD HH24:MI:SS.FF')", "^2026-11-30 10:16:15\\.50*$" },
            { "to_binary_float(1.5)", "^1\\.5" },
            { "to_binary_double(0.25)", "^2\\.5E-0*1$|^0\\.25$" },
            { "true", "^(TRUE|true|1)$" },
            { "json_object('a' value 1 returning json)", "^\\{\\s*\"a\"\\s*:\\s*1\\s*\\}$" },
            { "to_vector('[1,2,3]')", "^\\[\\s*1(\\.0+)?(E\\+0+)?\\s*,\\s*2" },
        };
        QStringList wrong, read;
        const QList<Expected> all = m_mysql ? QList<Expected>(std::begin(mysqlChecks), std::end(mysqlChecks))
                                    : m_pg ? QList<Expected>(std::begin(pgChecks), std::end(pgChecks))
                                    : QList<Expected>(std::begin(checks), std::end(checks));
        for (const Expected &check : all)
        {
            // BOOLEAN, the JSON type as a result and VECTOR came with Oracle 21 and 23
            const QByteArray expression(check.expression);
            if (m_oracle && m_connection->version() < "23"
                    && (expression == "true" || expression.contains("returning json") || expression.contains("to_vector")))
            {
                read << QString("%1: not in Oracle %2").arg(QString::fromUtf8(expression).left(12), m_connection->version());
                continue;
            }
            const QString got = value(QString::fromUtf8(check.expression));
            read << got.left(50);
            // A client older than 21 does not know the JSON type: the
            // database sends such a value to it as a BLOB. What the client
            // is, is the user's; noted, not a failure.
            if (QByteArray(check.expression).contains("returning json") && got.startsWith("Datatype: Oracle BLOB"))
            {
                read.last() = "JSON as a BLOB: an Oracle client older than 21";
                continue;
            }
            if (!QRegularExpression(QString::fromUtf8(check.pattern), QRegularExpression::CaseInsensitiveOption).match(got).hasMatch())
                wrong << QString("%1 gave \"%2\"").arg(QString::fromUtf8(check.expression).left(40), got.left(60));
        }
        step(m_mysql ? "Values as MySQL has them: DECIMAL digits, DATETIME(6), JSON, Unicode, bytes"
             : m_pg ? "Values as PostgreSQL has them: numeric digits, timestamps to the microsecond, interval, JSON, Unicode, bytea, arrays, uuid, inet"
             : "Values as Oracle has them: NUMBER digits, timestamps, BINARY_*, BOOLEAN, JSON, VECTOR", wrong.isEmpty(),
             wrong.isEmpty() ? read.join(" | ") : wrong.join("; "));
    }

    // PostgreSQL: the type of each column of a result. Qt gave its number
    // as QSqlField::typeID() and stopped (6.8): every column read "UNKNOWN".
    if (alive && m_connection && m_pg)
    {
        QStringList types;
        QString problem;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, "select 1::int4, 'a'::text, now(), 1.5::numeric, true, '\\x00'::bytea", toQueryParams());
            for (const toCache::ColumnDescription &column : query.describe())
                types << column.Datatype.section(' ', 0, 0);   // without the size
        }
        catch (const QString &text)
        {
            problem = text;
        }
        step("PostgreSQL: a result's columns have their types", problem.isEmpty()
             && types.join(" ") == "INT4OID TEXTOID TIMESTAMPTZOID NUMERICOID BOOLOID BYTEAOID",
             problem.isEmpty() ? types.join(" ") : problem);
    }

    // Sorting the grid by a click on a header. Rows with the same key keep
    // their order ascending and turn around descending (as it always was);
    // on Oracle a LOB column too: sorting on it took the LOBs out of the
    // cells, which then read "deleted value(clone)".
    if (alive && sheet)
    {
        m_doing = "sort the grid";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        QStringList selects;
        for (int n = 1; n <= 6; ++n)
            selects << QString("select %1 n, %2 k, %3 c%4").arg(n).arg(n % 2)
                       .arg(m_oracle ? QString("to_clob('text %1')").arg(n) : QString("'text %1'").arg(n), m_pg ? "" : " from dual");
        sheet->editor()->setText(selects.join(" union all "));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(300);
        const bool triggered = trigger(sheet, "Execute current statement");
        QTableView *view = nullptr;
        for (int waited = 0; triggered && !view && waited < 20000; waited += 200)
        {
            wait(200);
            for (QTableView *candidate : sheet->findChildren<QTableView*>())
                if (candidate->isVisible() && candidate->model() && candidate->model()->rowCount() == 6 && candidate->model()->columnCount() == 4)
                    view = candidate;
        }
        QString up, down, lobs;
        if (view)
        {
            const auto column = [&](int which)
            {
                QStringList cells;
                for (int row = 0; row < view->model()->rowCount(); ++row)
                    cells << view->model()->index(row, which).data().toString();
                return cells.join(which == 1 ? "" : " | ");
            };
            view->sortByColumn(2, Qt::AscendingOrder);
            wait(200);
            up = column(1);
            view->sortByColumn(2, Qt::DescendingOrder);
            wait(200);
            down = column(1);
            view->sortByColumn(3, Qt::AscendingOrder);
            wait(200);
            view->sortByColumn(3, Qt::DescendingOrder);
            wait(200);
            lobs = column(3);
        }
        step("Grid: sorted by a column, rows with the same key in their order, a LOB column unharmed",
             up == "246135" && down == "531642" && !lobs.contains("deleted value") && !lobs.isEmpty(),
             !view ? QString("no grid with the six rows") : QString("ascending %1, descending %2, third column after sorting on it: %3").arg(up, down, lobs.left(120)));
        alive = look("sort the grid");
    }

    // A column of numbers and codes is sorted the same way whatever order
    // its rows came in; the row that is selected stays selected; and a grid
    // that has read more rows since is sorted again when asked the same way.
    if (alive && sheet)
    {
        m_doing = "sort a column of mixed values";
        const auto run = [&](const QString &sql, int columns, int atLeast) -> QTableView*
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 5);
            sheet->editor()->setFocus();
            wait(300);
            QTableView *view = nullptr;
            const bool triggered = trigger(sheet, "Execute current statement");
            for (int waited = 0; triggered && !view && waited < 20000; waited += 200)
            {
                wait(200);
                for (QTableView *candidate : sheet->findChildren<QTableView*>())
                    if (candidate->isVisible() && candidate->model() && candidate->model()->rowCount() >= atLeast
                            && candidate->model()->columnCount() == columns)
                        view = candidate;
            }
            return view;
        };
        const auto column = [](QTableView *view, int which, int most)
        {
            QStringList cells;
            for (int row = 0; row < view->model()->rowCount() && row < most; ++row)
                cells << view->model()->index(row, which).data().toString();
            return cells.join(' ');
        };
        const QString dual = m_pg ? "" : " from dual";
        QString up, down, chosen;
        if (QTableView *view = run(QString("select '1a' c%1 union all select '10'%1 union all select '2'%1").arg(dual), 2, 3))
        {
            view->sortByColumn(1, Qt::AscendingOrder);
            wait(200);
            up = column(view, 1, 10);
            for (int row = 0; row < view->model()->rowCount(); ++row)
                if (view->model()->index(row, 1).data().toString() == "10")
                    view->setCurrentIndex(view->model()->index(row, 1));
            view->sortByColumn(1, Qt::DescendingOrder);
            wait(200);
            down = column(view, 1, 10);
            chosen = view->currentIndex().data().toString() + " in row " + QString::number(view->currentIndex().row() + 1);
        }
        // more rows than the first reading takes, the largest first
        const int many = 5000;
        const QString big = m_pg ? QString("select %1 - g n from generate_series(0, %1 - 1) g").arg(many)
                            : m_mysql ? QString("select n from (select row_number() over () n from information_schema.columns a, "
                                                "information_schema.columns b limit %1) t order by n desc").arg(many)
                            : QString("select %1 - level + 1 n from dual connect by level <= %1").arg(many);
        int first = 0, all = 0;
        bool ordered = false;
        QString head;
        if (QTableView *view = run(big, 2, 1))
        {
            QAbstractItemModel *model = view->model();
            first = model->rowCount();
            model->sort(1, Qt::AscendingOrder);
            for (int waited = 0; model->rowCount() < many && waited < 60000; waited += 100)
            {
                if (model->canFetchMore(QModelIndex()))
                    model->fetchMore(QModelIndex());
                wait(100);
            }
            all = model->rowCount();
            model->sort(1, Qt::AscendingOrder);
            wait(200);
            ordered = all == many;
            for (int row = 0; ordered && row < all; ++row)
                ordered = model->index(row, 1).data().toString().remove(QRegularExpression("[^0-9]")).toInt() == row + 1;
            head = column(view, 1, 3);
        }
        const bool tried = first > 0 && first < all;
        step("Grid: a column of numbers and codes is in one order however its rows came, the chosen row stays chosen, and rows read after a sort are sorted when the same sort is asked again",
             up == "2 10 1a" && down == "1a 10 2" && chosen == "10 in row 2" && tried && ordered,
             QString("ascending: %1; descending: %2; chosen: %3; %4 of %5 rows there at the first sort%6; in order after the second: %7 (begins %8)")
                 .arg(up, down, chosen).arg(first).arg(all).arg(tried ? "" : " - not tried: every row was there already").arg(ordered).arg(head));
        alive = look("sort a column of mixed values");
    }

    // A LONG longer than one piece of the fetch (8 KB): the text of a view.
    // Rows with one were lost without an error when they came first. Oracle's.
    if (alive && m_connection && m_oracle)
    {
        const auto rows = [&](const QString &sql, QStringList &names, QList<int> &lengths)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                while (!query.eof())
                {
                    names << (QString) query.readValue();
                    toQValue text = query.readValue();
                    lengths << (text.isComplexType() ? text.userData() : (QString) text).size();
                }
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        const QString big = otherSession("select view_name from (select view_name from user_views where text_length > 8192 "
                                         "order by text_length) where rownum = 1");
        const QString bigLength = otherSession(QString("select text_length from user_views where view_name = '%1'").arg(big));
        const QString shortView = otherSession("select view_name from (select view_name from user_views where text_length < 1000 "
                                           "order by text_length desc) where rownum = 1");
        if (big == "(none)" || shortView == "(none)")
            step("LONG over 8 KB: a view's text whole", true, "no view of this user has text over 8 KB and one under 1 KB: not tested");
        else
        {
            QStringList alone, firstOfTwo, afterShort;
            QList<int> aloneLength, firstLength, afterLength;
            QString why = rows(QString("select view_name, text from user_views where view_name = '%1'").arg(big), alone, aloneLength);
            if (why.isEmpty())
                why = rows(QString("select view_name, text from user_views where view_name in ('%1', '%2') order by text_length desc").arg(big, shortView),
                           firstOfTwo, firstLength);
            if (why.isEmpty())
                why = rows(QString("select view_name, text from user_views where view_name in ('%1', '%2') order by text_length").arg(big, shortView),
                           afterShort, afterLength);
            const int expected = bigLength.toInt();
            step("LONG over 8 KB: a view's text whole, alone, first of two and after a short one",
                 why.isEmpty() && alone == QStringList { big } && aloneLength.value(0) == expected
                 && firstOfTwo == QStringList({ big, shortView }) && firstLength.value(0) == expected
                 && afterShort == QStringList({ shortView, big }) && afterLength.value(1) == expected,
                 !why.isEmpty() ? why
                 : QString("%1 (%2 characters): alone %3 rows %4; first of two %5 rows %6; after a short one %7 rows %8")
                   .arg(big, bigLength).arg(alone.size()).arg(aloneLength.value(0)).arg(firstOfTwo.size()).arg(firstLength.value(0))
                   .arg(afterShort.size()).arg(afterLength.value(1)));
        }
    }

    // Long values of the kinds read as text. A JSON value of over 32,767
    // bytes failed the query (ORA-40478) and a VECTOR was cut there without
    // a word: both come whole now. A LONG past the limit of the preferences
    // is cut as before, and its cell says so.
    if (alive && m_connection && m_oracle)
    {
        const auto one = [&](const QString &sql, QString &text)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                if (!query.eof())
                {
                    toQValue got = query.readValue();
                    text = got.isComplexType() ? got.userData() : (QString) got;
                }
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        QStringList says, wrong;
        {
            // a document with letters outside ASCII, read through toQuery
            QString document;
            const QString why = one(QString::fromUtf8("select xmltype('<d>\u00e9\u20ac \u4e2d</d>') x from dual"), document);
            says << QString("XMLTYPE \"%1\"%2").arg(document.simplified(), why.isEmpty() ? QString() : ": " + why);
            if (!why.isEmpty() || !document.contains(QString::fromUtf8("<d>\u00e9\u20ac \u4e2d</d>")))
                wrong << "the XMLTYPE with letters outside ASCII";
        }
        if (m_connection->version() < "23")
            says << QString("JSON and VECTOR: not in Oracle %1").arg(m_connection->version());
        else
        {
            QString json, vector;
            QString why = one("select json_arrayagg(rpad('z', 1000, 'z') returning json) j from dual connect by level <= 60", json);
            // A client older than 21 is given JSON as text in a BLOB: it is
            // read as the text all the same, with any client.
            says << QString("JSON of %1 characters%2").arg(json.size()).arg(why.isEmpty() ? QString() : ": " + why);
            if (!why.isEmpty() || json.size() != 60181 || !json.startsWith("[\"zzzz") || !json.endsWith("zzzz\"]"))
                wrong << "the JSON value";
            {
                // a document read in several pieces, with letters of two
                // bytes all along it: none is broken where a piece ends
                QString wide;
                why = one(QString::fromUtf8("select json_arrayagg(rpad('\u00e9', 999, '\u00e9') || level returning json) j from dual connect by level <= 400"), wide);
                const qsizetype letters = wide.count(QChar(0x00e9)), broken = wide.count(QChar(0xfffd));
                says << QString("JSON of %1 characters in several pieces: %2 letters of two bytes, %3 broken%4").arg(wide.size()).arg(letters).arg(broken)
                        .arg(why.isEmpty() ? QString() : ": " + why);
                if (!why.isEmpty() || letters != 400 * 999 || broken || !wide.endsWith("400\"]"))
                    wrong << "the JSON value read in several pieces";
            }
            {
                // letters outside ASCII in a document, and a BLOB of the
                // user's own beside it, which stays a BLOB
                QStringList row;
                QString problem;
                bool blobKept = false;
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, QString::fromUtf8("select json('{\"n\":\"\u00e9\u20ac \u4e2d\"}') j, "
                                  "to_blob(utl_raw.cast_to_raw('{\"plain\":1}')) b from dual"), toQueryParams());
                    if (!query.eof())
                    {
                        toQValue j = query.readValue(), b = query.readValue();
                        row << (j.isComplexType() ? j.userData() : (QString) j);
                        blobKept = b.isComplexType();
                    }
                }
                catch (const QString &text)
                {
                    problem = text;
                }
                says << QString("JSON beside a BLOB: \"%1\", the BLOB a BLOB: %2%3").arg(row.value(0)).arg(blobKept)
                        .arg(problem.isEmpty() ? QString() : ": " + problem);
                if (!problem.isEmpty() || !blobKept || !row.value(0).contains(QString::fromUtf8("\u00e9\u20ac \u4e2d")))
                    wrong << "the JSON value beside a BLOB";
            }
            why = one("select to_vector('[' || rtrim(xmlcast(xmlagg(xmlelement(e, level || ',') order by level) as clob), ',') || ']') v "
                      "from dual connect by level <= 8000", vector);
            if (vector.startsWith("Datatype: Oracle CLOB"))
                says << "VECTOR as a CLOB: an Oracle client older than 23";
            else
            {
                says << QString("VECTOR of %1 characters, %2 numbers%3").arg(vector.size()).arg(vector.count(',') + 1).arg(why.isEmpty() ? QString() : ": " + why);
                if (!why.isEmpty() || vector.count(',') != 7999 || !vector.startsWith("[1") || !vector.endsWith("E+003]"))
                    wrong << "the VECTOR value";
            }
        }
        const int most = toConfigurationNewSingle::Instance().option(ToConfiguration::Oracle::MaxLong).toInt();
        // a view of the test's own whose text is longer than the limit (made here, dropped here)
        if (most <= 0)
            says << "LONG past the limit: there is no limit set, not tested";
        else
        {
            const auto run = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, sql, toQueryParams());
                    query.eof();
                    return QString();
                }
                catch (const QString &problem)
                {
                    return problem;
                }
            };
            QStringList columns;
            for (int i = 0; i <= most / 100 + 20; ++i)
                columns << QString("'%1' c%2").arg(QString(90, QChar('a' + i % 26))).arg(i);
            QString why = run("create or replace view TORA_SMOKE_LONG_V as select " + columns.join(", ") + " from dual");
            QString text, lengthSaid;
            if (why.isEmpty())
            {
                one("select text_length from user_views where view_name = 'TORA_SMOKE_LONG_V'", lengthSaid);
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    toQuery query(session, QString("select view_name, text from user_views where view_name = 'TORA_SMOKE_LONG_V'"), toQueryParams());
                    if (!query.eof())
                    {
                        query.readValue();
                        toQValue got = query.readValue();
                        text = got.isComplexType() ? got.userData() : (QString) got;
                    }
                }
                catch (const QString &problem)
                {
                    why = problem;
                }
            }
            const QString dropped = run("drop view TORA_SMOKE_LONG_V");
            const QString mark = QString(" {cut: the first %1 characters}").arg(QLocale(QLocale::English).toString(most));
            says << QString("a LONG of %1 characters past the limit of %2: %3 characters read, ends \"%4\"%5%6").arg(lengthSaid).arg(most).arg(text.size())
                    .arg(text.right(40).simplified(), why.isEmpty() ? QString() : ": " + why, dropped.isEmpty() ? QString() : "; drop: " + dropped);
            if (!why.isEmpty() || !dropped.isEmpty() || lengthSaid.toInt() <= most || !text.endsWith(mark) || text.size() != most + mark.size())
                wrong << "the LONG cut at the limit";
        }
        step("Long values on Oracle: JSON and VECTOR whole, a LONG cut at its limit says so", wrong.isEmpty(),
             (wrong.isEmpty() ? QString() : "WRONG: " + wrong.join(", ") + ". ") + says.join("; "));
    }

    // The file of an editor: a change made to it by another program is asked
    // about, also after a Save As that was canceled, an Open that failed
    // and a "No" to the question; and opening another file over a changed
    // text does what the button chosen says.
    {
        m_doing = "editor files";
        QTemporaryDir folder;
        toWorksheetText *editor = sheet->editor();
        const QString textWas = editor->text();
        const auto closeMessages = [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top); message && message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        };
        const auto put = [&](const QString &name, const QByteArray &bytes)
        {
            QFile file(folder.filePath(name));
            if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
                file.write(bytes);
            file.close();
            return folder.filePath(name);
        };
        // boxes shown and the button pressed in each, by its text
        int boxes = 0;
        QString press = "No";
        QTimer presser;
        connect(&presser, &QTimer::timeout, this, [&]()
        {
            for (QWidget *top : QApplication::topLevelWidgets())
                if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible())
                    for (QAbstractButton *button : box->buttons())
                        if (button->text().remove('&') == press)
                        {
                            ++boxes;
                            button->click();
                            return;
                        }
        });
        m_answersOwn = true;
        presser.start(100);
        const auto asked = [&](const std::function<void()> &change)
        {
            const int before = boxes;
            change();
            wait(1200);
            return boxes - before;
        };
        const QString one = put("one.sql", "select 1 from dual"), two = folder.filePath("two.sql");
        QStringList wrong;
        editor->openFilename(one);
        wait(300);
        if (asked([&] { put("one.sql", "select 11 from dual"); }) != 1)
            wrong << "a change to the opened file was not asked about once";
        if (asked([&] { put("one.sql", "select 12 from dual"); }) != 1)
            wrong << "after No, the next change was not asked about";
        // Save As, canceled in the dialog
        qputenv("TORA_TEST_SAVE_FILE_AS", QByteArray());
        const bool canceled = !editor->editSave(true);
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        if (!canceled || asked([&] { put("one.sql", "select 13 from dual"); }) != 1)
            wrong << "after a canceled Save As, a change was not asked about";
        // an Open that fails
        bool threw = false;
        try
        {
            editor->openFilename(folder.filePath("none.sql"));
        }
        catch (...)
        {
            threw = true;
        }
        wait(300);
        closeMessages();
        if (!threw || editor->filename() != one || asked([&] { put("one.sql", "select 14 from dual"); }) != 1)
            wrong << QString("after an Open that failed (threw %1, file %2), a change was not asked about").arg(threw).arg(QFileInfo(editor->filename()).fileName());
        // another program saves by putting a new file in its place; Yes reads it
        press = "Yes";
        if (asked([&] { put("new.sql", "select 15 from dual"); QFile::remove(one); QFile::rename(folder.filePath("new.sql"), one); }) != 1
                || editor->text() != "select 15 from dual")
            wrong << "a file replaced by another was not asked about and read: the editor holds " + editor->text().left(30);
        press = "No";
        if (asked([&] { put("one.sql", "select 16 from dual"); }) != 1)
            wrong << "after such a replacement, the next change was not asked about";
        // Save As to another file: that one is watched, the first no more
        qputenv("TORA_TEST_SAVE_FILE_AS", two.toUtf8());
        const bool savedAs = editor->editSave(true);
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        wait(300);
        if (!savedAs || asked([&] { put("two.sql", "select 2 from dual"); }) != 1 || asked([&] { put("one.sql", "select 17 from dual"); }) != 0)
            wrong << "after Save As, the new file was not watched alone";
        step("SQL Editor: a file changed by another program is asked about each time, also after a canceled Save As, a failed Open and a \"No\"",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 questions answered").arg(boxes) : wrong.join(" | "));

        // opening a file over a text that was changed
        QStringList openWrong;
        const QString three = put("three.sql", "select 3 from dual");
        const auto openOver = [&](const QString &button)
        {
            editor->setText("a draft");
            editor->setModified(true);
            press = button;
            const bool opened = editor->editOpen(three);
            wait(300);
            return opened;
        };
        // Discard: the file is opened here
        if (!openOver("Discard") || editor->text() != "select 3 from dual" || editor->filename() != three)
            openWrong << "Discard did not open the file: the editor holds " + editor->text().left(30);
        // Save: the draft goes to the editor's file, then the other is opened
        editor->openFilename(two);
        wait(200);
        if (!openOver("Save") || editor->text() != "select 3 from dual" || Utils::toReadFile(two) != "a draft")
            openWrong << QString("Save did not save and open: the editor holds [%1], its file had [%2]").arg(editor->text().left(30), Utils::toReadFile(two).left(30));
        // Save that is canceled at the name: the draft stays
        editor->setFilename(QString());
        qputenv("TORA_TEST_SAVE_FILE_AS", QByteArray());
        const bool openedAnyway = openOver("Save");
        qunsetenv("TORA_TEST_SAVE_FILE_AS");
        if (openedAnyway || editor->text() != "a draft" || !editor->isModified())
            openWrong << "a Save canceled at the file name did not keep the draft: the editor holds " + editor->text().left(30);
        presser.stop();
        m_answersOwn = false;
        step("SQL Editor: opening a file over a changed text saves it, or discards it, as chosen, and a Save that is canceled keeps the text",
             openWrong.isEmpty(), openWrong.isEmpty() ? QString("Discard, Save, Save canceled") : openWrong.join(" | "));
        editor->openFilename(three);     // a file that stays: none of the folder is watched for long
        editor->setFilename(QString());
        editor->setText(textWas);
        editor->setModified(false);
        closeMessages();
        m_doing = "connect";
    }
    // Save last SQL, then Insert saved and Recall: their buttons open their
    // menus on a click (they did nothing), and Recall runs the saved
    // statement itself, not what stands in the editor
    if (alive && sheet)
    {
        m_doing = "SQL Editor: saved SQL";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        // PostgreSQL has no DUAL
        const QString dual = m_pg ? QString() : QString(" from dual");
        sheet->editor()->setText("select 'tora recall test' saved" + dual);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(500);
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 20, nullptr);
        trigger(sheet, "Save last SQL");
        wait(300);
        QStringList why;
        QMenu *recall = nullptr;
        for (QToolButton *button : sheet->findChildren<QToolButton*>())
        {
            QAction *action = button->defaultAction();
            if (!action || !action->menu())
                continue;
            const QString text = action->text();
            if (text != "Run current saved SQL" && text != "Insert current saved SQL")
                continue;
            if (button->popupMode() != QToolButton::InstantPopup)
                why << text + ": opens only when held";
            emit action->menu()->aboutToShow();
            bool listed = false;
            for (QAction *entry : action->menu()->actions())
                listed = listed || entry->data().toString().contains("tora recall test");
            if (!listed)
                why << text + ": the saved statement is not listed";
            if (text == "Run current saved SQL")
                recall = action->menu();
        }
        // both are among the actions the assistant is shown
        QStringList listed;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            listed << found.described.text;
        for (const char *name : { "Insert current saved SQL", "Run current saved SQL" })
            if (!listed.contains(QString::fromLatin1(name)))
                why << QString::fromLatin1(name) + ": not among the assistant's actions";
        // something else in the editor: Recall runs the saved statement
        sheet->editor()->setText("select 'not this one' other" + dual);
        QStringList row;
        if (recall)
            for (QAction *entry : recall->actions())
                if (entry->data().toString().contains("tora recall test"))
                {
                    emit recall->triggered(entry);
                    break;
                }
        if (!recall)
            why << "no Recall button";
        else if (!waitForRows(sheet, 20, &row) || !row.join(" ").contains("tora recall test"))
            why << "Recall gave: " + row.join(" | ");
        step("SQL Editor: Insert saved and Recall open on a click and Recall runs the saved statement", why.isEmpty(), why.join("; "));
        sheet->editor()->setModified(false);
    }

    // Read All of the grid, triggered as the assistant does (not from the
    // menu on the right mouse button): it did nothing
    if (alive && sheet)
    {
        m_doing = "SQL Editor: Read All";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(m_oracle ? "select object_name from all_objects" : "select * from information_schema.columns");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(300);
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 30, nullptr);
        const int first = toAssistantGui::readGrid(sheet, 1).loaded;
        QAction *readAll = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Read All")
                readAll = found.action;
        if (readAll)
            readAll->trigger();
        int after = first;
        for (int waited = 0; after <= first && waited < 20000; waited += 500)
        {
            wait(500);
            after = toAssistantGui::readGrid(sheet, 1).loaded;
        }
        step("SQL Editor: Read All, triggered as the assistant does, reads every row", readAll && after > first,
             !readAll ? QString("no Read All among the actions") : QString("%1 rows loaded, then %2").arg(first).arg(after));
        sheet->editor()->setModified(false);
    }

    // A statement that changes the state of its session: the tab keeps the
    // session from then on, says so, and the next statement finds what was
    // set. With no transaction open each statement took any free session of
    // the pool; here the first statement's session, if it went back to the
    // pool, is held by the test, so that the second cannot have it by luck.
    if (alive && sheet && m_connection)
    {
        m_doing = "SQL Editor: a tab keeps its session after a statement that changes it";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        waitIdle(sheet, 30);
        if (sheet->hasTransaction())
            rollBack(sheet);
        wait(500);
        QAction *lock = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Lock connection to this worksheet")
                lock = found.action;
        if (lock && lock->isChecked())
            lock->setChecked(false);
        wait(300);
        QLabel *says = sheet->findChild<QLabel*>("worksheetKeepsSession");
        const bool saidBefore = says && says->isVisible();
        const auto run = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            wait(300);
            trigger(sheet, "Execute current statement");
            wait(1500);
            waitIdle(sheet, 30);
        };
        run(m_pg ? "set tora.pin = 'held'" : m_mysql ? "set @tora_pin = 'held'"
            : "alter session set nls_date_format = 'YYYY\"-held-\"MM'");
        const bool kept = sheet->keepsSession(), said = says && says->isVisible(), ticked = lock && lock->isChecked();
        const QString mine = sheet->work().session.join(",");
        bool marked = false;
        if (const QSharedPointer<toConnectionSubLoan> its = sheet->assistantLoan())
            marked = (*its)->isAltered();
        // the sessions of the pool, taken one after the other: the tab's is
        // not among them, and what is taken goes back afterwards, so that
        // there are several to choose from
        bool pooled = false;
        {
            std::vector<std::unique_ptr<toConnectionSubLoan>> loans;
            for (int i = 0; i < 5 && !pooled; ++i)
                try
                {
                    loans.emplace_back(new toConnectionSubLoan(*m_connection));
                    QStringList ids;
                    for (const toQValue &id : (*loans.back())->sessionId())
                        ids << id.displayData();
                    pooled = !mine.isEmpty() && ids.join(",") == mine;
                    if (pooled)
                    {
                        // held while the second statement runs
                        run(m_pg ? "select current_setting('tora.pin', true) v" : m_mysql ? "select @tora_pin v"
                            : "select to_char(date '2026-03-04') v from dual");
                    }
                }
                catch (...)
                {
                    break;
                }
        }
        if (!pooled)
            run(m_pg ? "select current_setting('tora.pin', true) v" : m_mysql ? "select @tora_pin v"
                : "select to_char(date '2026-03-04') v from dual");
        frontTab(sheet, "Result");
        const toAssistantContext::Grid grid = toAssistantGui::readGrid(sheet, 2);
        const QString got = grid.rows.isEmpty() ? QString("(no rows)") : grid.rows.first().join(" ");
        const bool held = got.contains("held");
        const QString after = sheet->work().session.join(",");
        // the button releases it again
        if (lock && lock->isChecked())
            lock->setChecked(false);
        wait(300);
        const bool released = !sheet->keepsSession() && says && !says->isVisible();
        step(m_doing + ": it says so, and the next statement finds the setting",
             !saidBefore && kept && said && ticked && !pooled && held && after == mine && !mine.isEmpty() && released,
             QString("said before: %1; after the statement: keeps %2, says so %3, button ticked %4; its session in the pool: %5; "
                     "the next statement read \"%6\" in session %7 (was %8); released by the button: %9")
                 .arg(saidBefore).arg(kept).arg(said).arg(ticked).arg(pooled).arg(got.left(60), after, mine).arg(released));
        // Nobody else is lent a session in which a statement of the user's
        // has set something: nothing puts a session back as it was. The
        // tab's session is marked so (read here before the button released
        // it), and a session so marked is closed when it is given back.
        // (A setting is the wrong witness on PostgreSQL, where the rollback
        // of a returned session takes a SET with it; the session's id is not.)
        {
            const QString self = m_oracle ? "select sys_context('userenv', 'sid') || ',' || sys_context('userenv', 'sessionid') from dual"
                                 : m_pg ? "select pg_backend_pid()" : "select connection_id()";
            QString error, gone;
            QStringList lent;
            try
            {
                {
                    toConnectionSubLoan one(*m_connection);
                    toQuery who(one, self, toQueryParams());
                    gone = (QString) who.readValue();
                    one->setAltered();
                }
                std::vector<std::unique_ptr<toConnectionSubLoan>> loans;
                for (int i = 0; i < 6; ++i)
                {
                    loans.emplace_back(new toConnectionSubLoan(*m_connection));
                    toQuery who(*loans.back(), self, toQueryParams());
                    lent << (QString) who.readValue();
                }
            }
            catch (const QString &said)
            {
                error = said;
            }
            step("Session pool: a session in which a statement of the user's changed something is marked, and is closed when it is given back, not lent again",
                 marked && error.isEmpty() && !gone.isEmpty() && lent.size() == 6 && !lent.contains(gone),
                 QString("the tab's session marked: %1; a marked session %2 given back; lent after it: %3 %4").arg(marked).arg(gone, lent.join(" "), error));
        }
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
    }

    // The server closes a session that was idle too long (MySQL's
    // wait_timeout, 8 hours by default; PostgreSQL's idle timeouts): the
    // next statement says so, the session is dropped with no transaction
    // left (closing TOra was refused, its ROLLBACK failing), and the one
    // after runs in a new session. Made to happen in 2 seconds here
    if (alive && sheet && (m_mysql || m_pg))
    {
        m_doing = "SQL Editor: the server closes an idle session";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            wait(300);
            trigger(sheet, "Execute current statement");
            wait(2500);
            waitIdle(sheet, 30);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        m_seen += message->Message->text().simplified().left(200);
                        message->Message->clear();
                        message->hide();
                    }
        };
        m_seen.clear();
        // the session is kept by the worksheet for this: with none kept and
        // no transaction open, each statement takes any free session of the
        // pool, and the setting went to one and the query to another
        QAction *keep = nullptr;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
            if (found.described.text == "Lock connection to this worksheet")
                keep = found.action;
        const bool kept = keep && keep->isChecked();
        if (keep && !kept)
            keep->setChecked(true);
        wait(300);
        // PostgreSQL's time is longer than the test waits between its
        // statements: the session was closed before the second setting
        run(m_pg ? "set idle_session_timeout = '6s'" : "set session wait_timeout = 2");
        if (m_pg)
            run("set idle_in_transaction_session_timeout = '6s'");
        wait(m_pg ? 8000 : 4000);
        run("select 1 as after_timeout");
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        const bool told = said.contains("server closed this session");
        const bool open = sheet->hasTransaction();
        QStringList row;
        run("select 2 as new_session");
        const bool again = waitForRows(sheet, 10, &row) && row.value(0) == "2";
        step(m_doing + ": the next statement says so, nothing is left open, the one after runs in a new session",
             told && !open && again,
             QString("said: %1; transaction left open: %2; next: %3%4").arg(said.left(160), open ? "yes" : "no", row.join(", "),
                     m_seen.isEmpty() ? QString() : "; window: " + m_seen));
        m_seen.clear();
        if (keep && !kept)
            keep->setChecked(false);
        wait(300);
        sheet->editor()->setModified(false);
    }

    // Run Script's window during a long statement: it shows (title, size),
    // and its Cancel stops the statement running, without the question
    // whether to go on (it was frozen until the statement ended)
    if (alive && sheet)
    {
        m_doing = "Run Script: Cancel during a long statement";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(300);
        // the statement after the one stopped leaves a mark in the session: it must not run
        const QString sleep = m_pg ? QString("select pg_sleep(30);\nselect set_config('tora.after_cancel', 'ran', false);\n")
                              : (m_mysql ? QString("select sleep(30);\nset @tora_after_cancel = 'ran';\n")
                                 : QString("begin dbms_session.sleep(30); end;\n/\nbegin dbms_application_info.set_client_info('ran'); end;\n/\n"));
        const QString mark = m_pg ? QString("select coalesce(nullif(current_setting('tora.after_cancel', true), ''), 'not run')")
                             : (m_mysql ? QString("select coalesce(@tora_after_cancel, 'not run')")
                                : QString("select nvl(sys_context('userenv', 'client_info'), 'not run') from dual"));
        sheet->editor()->setText(sleep);
        bool shown = false, asked = false;
        QString title;
        int width = 0;
        QTimer look;
        look.setInterval(250);
        QElapsedTimer clock;
        clock.start();
        qint64 canceledAt = -1;
        QObject::connect(&look, &QTimer::timeout, [&] {
            if (qobject_cast<QMessageBox*>(toQuestion::open()))
            {
                asked = true;
                toQuestion::open()->close();
                return;
            }
            for (QProgressDialog *progress : sheet->findChildren<QProgressDialog*>())
                if (progress->isVisible() && canceledAt < 0)
                {
                    shown = true;
                    title = progress->windowTitle();
                    width = progress->width();
                    canceledAt = clock.elapsed();
                    progress->cancel();
                    emit progress->canceled();
                }
        });
        look.start();
        QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        // refused while the statement of the step before still reads its
        // rows (a database across a slow link): it says so and returns at once
        for (int again = 0; again < 10 && canceledAt < 0 && !asked && clock.elapsed() < 500; ++again)
        {
            wait(2000);
            clock.restart();
            QMetaObject::invokeMethod(sheet, "slotExecuteAll");
        }
        const qint64 ended = clock.elapsed();
        look.stop();
        const qint64 afterCancel = canceledAt < 0 ? -1 : ended - canceledAt;
        // in the worksheet's session, which the script ran in
        QStringList row;
        sheet->editor()->setText(mark);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(300);
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 10, &row);
        step(m_doing + ": the window shows, Cancel stops the statement without asking, and the rest of the script is not run",
             shown && title == "Run Script" && width >= 480 && !asked && afterCancel >= 0 && afterCancel < 8000 && row.value(0) == "not run",
             QString("shown %1, title \"%2\", width %3, asked %4, ended %5 ms after Cancel (%6 ms in all), the next statement: %7")
                 .arg(shown ? "yes" : "no", title).arg(width).arg(asked ? "yes" : "no").arg(afterCancel).arg(ended).arg(row.join(", ")));
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
        wait(500);
    }

    // The Schema Browser's Body tab of a PostgreSQL routine: the definition
    // the server keeps, argument names and language included (it was
    // rebuilt by hand: names lost, types out of order, "language plpgsql")
    if (alive && m_pg && m_connection)
    {
        m_doing = "Schema Browser: Body of a PostgreSQL function";
        const QString wanted = otherSession("select pg_get_functiondef(p.oid) || ';' from pg_proc p join pg_namespace n on n.oid = p.pronamespace"
                                            " where n.nspname = 'public' and p.proname = 'emp_count'");
        QString shown;
        try
        {
            toConnectionSubLoan other(*m_connection);
            toQuery body(other, toSQL::string("toBrowser:CodeBody", *m_connection), toQueryParams() << QString("public") << QString("emp_count"));
            shown = body.eof() ? QString("(none)") : (QString) body.readValue();
        }
        catch (const QString &problem)
        {
            shown = "error: " + problem;
        }
        step(m_doing + ": the server's own definition", !wanted.startsWith("(none)") && shown == wanted
             && shown.contains("dept integer") && shown.contains("LANGUAGE sql"),
             shown.simplified().left(200));
    }

    // PostgreSQL: the triggers of a table (Schema Browser, Triggers). The
    // statement read a column that went with 9.0 and failed on every server
    // since. A table with one trigger is made and dropped.
    if (alive && m_pg && m_connection)
    {
        m_doing = "Schema Browser: triggers of a PostgreSQL table";
        // in one session: DDL is committed as it runs
        const auto runAll = [&](toConnectionSubLoan &session, std::initializer_list<const char*> statements)
        {
            for (const char *sql : statements)
            {
                toQuery make(session, QString::fromLatin1(sql), toQueryParams());
                make.eof();
            }
        };
        const auto drop = [&]()
        {
            try
            {
                toConnectionSubLoan other(*m_connection);
                runAll(other, { "drop table if exists tora_trigger_test", "drop function if exists tora_trigger_test_f()" });
            }
            catch (const QString &)
            {
            }
        };
        drop();
        QString shown;
        try
        {
            toConnectionSubLoan other(*m_connection);
            runAll(other, { "create table tora_trigger_test (id int)",
                            "create function tora_trigger_test_f() returns trigger language plpgsql as $$ begin return new; end $$",
                            "create trigger tora_trigger_test_t before insert on tora_trigger_test "
                            "for each row execute function tora_trigger_test_f()" });
            toQuery triggers(other, toSQL::string("toBrowser:TableTrigger", *m_connection),
                             toQueryParams() << QString("public") << QString("tora_trigger_test"));
            shown = triggers.eof() ? QString("(none)") : (QString) triggers.readValue();
            if (!triggers.eof())
                shown += " | " + (QString) triggers.readValue();
        }
        catch (const QString &problem)
        {
            shown = "error: " + problem;
        }
        drop();
        step(m_doing, shown.startsWith("tora_trigger_test_t | CREATE TRIGGER"), shown.simplified().left(200));
    }

    // MySQL, MariaDB, PostgreSQL: the statements behind a table's Triggers
    // and Information panes in the Schema Browser run on this server
    if (alive && (m_pg || m_mysql) && m_connection)
    {
        m_doing = "Schema Browser: a table's Triggers and Information statements";
        const QString schema = m_pg ? QString("public") : otherSession("select database()");
        const QString table = m_pg ? QString("departments") : qEnvironmentVariable("TORA_TEST_EDIT_TABLE", "TORA_EDIT_TEST");
        QStringList said;
        bool ok = true;
        for (const char *name : { "toBrowser:TableTrigger", "toBrowser:TableInformation" })
        {
            try
            {
                toConnectionSubLoan other(*m_connection);
                toQuery query(other, toSQL::string(name, *m_connection), toQueryParams() << schema << table);
                const toQColumnDescriptionList described = query.describe();
                const int columns = described.size();
                int values = 0;
                while (!query.eof())
                {
                    query.readValue();
                    ++values;
                }
                said << QString("%1: %2 columns, %3 values").arg(QLatin1String(name)).arg(columns).arg(values);
                // PostgreSQL: what a person asks of a table under names of its own, not the row of pg_class
                if (m_pg && QByteArray(name).endsWith("Information"))
                {
                    QStringList names;
                    for (const auto &column : described)
                        names << column.Name;
                    if (!names.contains("Owner") || !names.contains("Total size") || names.contains("relfilenode"))
                    {
                        ok = false;
                        said << "its columns: " + names.join(",").left(150);
                    }
                }
                // a table has a row of information
                if (QByteArray(name).endsWith("Information") && values == 0)
                    ok = false;
            }
            catch (const QString &problem)
            {
                ok = false;
                said << QString("%1: %2").arg(QLatin1String(name), problem.simplified().left(120));
            }
        }
        step(m_doing, ok, said.join("; "));
    }

    // a view's SQL tab on PostgreSQL: the statement that makes the view, not its query alone
    if (alive && m_pg && m_connection)
    {
        m_doing = "Schema Browser: a view's SQL";
        QString text;
        try
        {
            toConnectionSubLoan other(*m_connection);
            toQuery query(other, toSQL::string("toBrowser:ViewSQL", *m_connection), toQueryParams() << QString("public") << QString("emp_details"));
            text = query.readValue().displayData();
        }
        catch (const QString &problem)
        {
            text = problem;
        }
        step("Schema Browser: a view's SQL is the statement that makes it (PostgreSQL)",
             text.startsWith("CREATE OR REPLACE VIEW public.emp_details AS\n") && text.contains("SELECT", Qt::CaseInsensitive),
             text.simplified().left(160));
    }

    // Help, Report a Bug: the entry is there, and what it fills in is known
    // (the Oracle client's version from the client TOra loaded). The
    // browser is not opened here
    if (alive)
    {
        QAction *report = m_window->findChild<QAction*>("helpReportBug");
        const QString client = toBugReport::oracleClientVersion(toConnectionProviderRegistrySing::Instance().loaded("Oracle").value("LIBPATH").toString());
        const QUrl url = toBugReport::url(QString::fromLatin1(TORAVERSION), toBugReport::operatingSystem(), QString::fromLatin1(qVersion()), client);
        const bool oracle = !m_pg && !m_mysql;
        step("Help: Report a Bug is in the menu and fills in the versions", report && url.isValid() && (!oracle || !client.isEmpty()),
             QString::fromLatin1(url.toEncoded()));
    }

    // Help, Check for Updates: the check reads a list of releases (a file
    // of the test's own in GitHub's form, never the network) and tells of a
    // newer one with its downloads for this system, in the About dialog and
    // in the status bar
    if (alive)
    {
        QTemporaryDir folder;
        const QString list = folder.path() + "/releases.json";
        QFile file(list);
        const QString asset = toReleaseCheck::platform() == QLatin1String("windows") ? QStringLiteral("TOra-99.0.0-windows-x64.msi")
                               : toReleaseCheck::platform() == QLatin1String("macos") ? QStringLiteral("TOra-99.0.0-macos-arm64.zip")
                               : QStringLiteral("tora_99.0.0-1_amd64.deb");
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(QStringLiteral("[{\"tag_name\": \"v99.0.0\", \"draft\": false, \"prerelease\": false, \"name\": \"TOra 99\", "
                                      "\"body\": \"Smoke notes\", \"html_url\": \"https://example.invalid/v99\", "
                                      "\"assets\": [{\"name\": \"%1\", \"browser_download_url\": \"https://example.invalid/%1\"}]}]").arg(asset).toUtf8());
            file.close();
        }
        QString told;
        bool newer = false;
        toUpdater &updater = toUpdaterSingle::Instance();
        const auto finished = connect(&updater, &toUpdater::updatingFinished, this, [&told](const QString &text) { told = text; });
        const auto announced = connect(&updater, &toUpdater::newerVersion, this, [&newer](const QString &version) { newer = version == QLatin1String("v99.0.0"); });
        qputenv("TORA_UPDATE_URL", QUrl::fromLocalFile(list).toEncoded());
        updater.check();
        waitUntil([&told]() { return !told.isEmpty(); }, 10);
        qunsetenv("TORA_UPDATE_URL");
        disconnect(finished);
        disconnect(announced);
        QLabel *label = m_window->findChild<QLabel*>("newerVersion");
        const bool menu = m_window->findChild<QAction*>("helpCheckUpdates") != nullptr;
        step("Help: Check for Updates finds a newer release with its download for this system, and the status bar says so",
             menu && newer && told.contains("v99.0.0") && told.contains(asset) && told.contains("Smoke notes") && label && label->text().contains("TOra 99.0.0 is out"),
             QString("menu %1, newer %2, status bar %3; ").arg(menu).arg(newer).arg(label ? label->text() : QString("none")) + told.left(160).simplified());
        delete label;
        // and for a run that may use the network (TORA_TEST_UPDATE_LIVE): the
        // real list, read from GitHub over an encrypted connection
        if (qEnvironmentVariableIsSet("TORA_TEST_UPDATE_LIVE"))
        {
            QString live;
            const auto ended = connect(&updater, &toUpdater::updatingFinished, this, [&live](const QString &text) { live = text; });
            updater.check();
            waitUntil([&live]() { return !live.isEmpty(); }, 30);
            disconnect(ended);
            delete m_window->findChild<QLabel*>("newerVersion");
            step("Help: Check for Updates reads the list of releases from GitHub",
                 live.contains("4.0.0") && !live.contains("could not reach") && !live.contains("HTTP"), live.left(200).simplified());
        }
    }

    // Keep idle sessions open (Firewall Mode, Preferences, Database): a
    // session pinged within the server's idle timeout stays open. The
    // timeout is made 7 seconds; idle 4, pinged, idle 5 more: 9 in all,
    // which without the ping closed it. Oracle: the ping changes nothing
    if (alive && sheet && m_connection)
    {
        m_doing = "Keep idle sessions open";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 2);
            sheet->editor()->setFocus();
            wait(300);
            trigger(sheet, "Execute current statement");
            wait(1000);
            waitIdle(sheet, 30);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        m_seen += message->Message->text().simplified().left(200);
                        message->Message->clear();
                        message->hide();
                    }
        };
        const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::FirewallModeBool);
        // the preference stays off: the round below is asked for directly, so
        // that the connection's own minute timer cannot ping at another moment
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::FirewallModeBool, QVariant(false));
        m_seen.clear();
        if (m_pg)
        {
            run("set idle_session_timeout = '7s'");
            run("set idle_in_transaction_session_timeout = '7s'");
        }
        else if (m_mysql)
            run("set session wait_timeout = 7");
        const bool openBefore = sheet->hasTransaction();
        wait(3000);
        QMetaObject::invokeMethod(m_connection, "keepAliveNow");
        wait(4500);
        const bool openAfter = sheet->hasTransaction();
        QStringList row;
        // (a query without FROM is Oracle 23ai's; 19c wants DUAL)
        run(QString("select 3 as still_open") + (m_oracle ? " from dual" : ""));
        const bool alive3 = waitForRows(sheet, 10, &row) && row.value(0) == "3";
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::FirewallModeBool, before);
        // the session's timeout put back as the server has it
        if (m_pg)
        {
            run("reset idle_session_timeout");
            run("reset idle_in_transaction_session_timeout");
        }
        else if (m_mysql)
            run("set session wait_timeout = @@global.wait_timeout");
        step(m_doing + ": a pinged session outlives the server's idle timeout, and the ping opens no transaction",
             alive3 && openBefore == openAfter,
             QString("next statement: %1 (%2); transaction before %3, after %4%5")
                 .arg(row.join(", "), said.left(120), openBefore ? "open" : "none", openAfter ? "open" : "none",
                      m_seen.isEmpty() ? QString() : "; window: " + m_seen));
        m_seen.clear();
        sheet->editor()->setModified(false);
    }

    // A statement with a password in it that fails: the password is in
    // nothing TOra shows about it (the error of Oracle quotes the whole
    // statement), only in the editor where it was typed
    if (alive && sheet)
    {
        m_doing = "A password in a failed statement";
        const QString secret = "Tora5ecret7Word";
        const QString statement = m_mysql ? "ALTER USER 'tora_smoke_no_such_user'@'nowhere' IDENTIFIED BY '" + secret + "'"
                                  : m_pg ? "ALTER ROLE tora_smoke_no_such_user PASSWORD '" + secret + "'"
                                  : "ALTER USER tora_smoke_no_such_user IDENTIFIED BY \"" + secret + "\"";
        // as a tool runs it, and the error as a tool reports it
        const QString error = otherSession(statement);
        Utils::toStatusMessage(error);
        // as the user runs it
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(statement);
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(500);
        trigger(sheet, "Execute current statement");
        wait(3000);
        waitIdle(sheet, 30);
        QStringList where;
        auto look = [&](const QString &text, const QString &place) {
            if (text.contains(secret) && !where.contains(place))
                where << place;
        };
        look(error, "the error of a query");
        look(m_window->statusBar()->currentMessage(), "the status line");
        for (QWidget *widget : QApplication::allWidgets())
        {
            if (qobject_cast<QsciScintilla*>(widget))
                continue;   // the editor has what was typed
            const QString place = QString::fromLatin1(widget->metaObject()->className());
            if (const QLabel *label = qobject_cast<const QLabel*>(widget))
                look(label->text(), place);
            if (const QPlainTextEdit *edit = qobject_cast<const QPlainTextEdit*>(widget))
                look(edit->toPlainText(), place);
            if (const QTextEdit *edit = qobject_cast<const QTextEdit*>(widget))
                look(edit->toPlainText(), place);
            if (const QTreeWidget *tree = qobject_cast<const QTreeWidget*>(widget))
                for (int row = 0; row < qMin(tree->topLevelItemCount(), 500); ++row)
                    for (int column = 0; column < tree->columnCount(); ++column)
                        look(tree->topLevelItem(row)->text(column), place);
            else if (const QAbstractItemView *view = qobject_cast<const QAbstractItemView*>(widget))
                if (const QAbstractItemModel *model = view->model())
                    for (int row = 0; row < qMin(model->rowCount(), 500); ++row)
                        for (int column = 0; column < model->columnCount(); ++column)
                            look(model->index(row, column).data().toString(), place);
            for (const QAction *action : widget->actions())
                look(action->text() + action->toolTip() + action->statusTip(), place + ", an action");
        }
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        // the log (what the Logging docklet shows): a statement on one line, and over two
        toLog::instance().append("execute: alter user tora_smoke identified by " + secret);
        toLog::instance().append("ALTER USER tora_smoke IDENTIFIED BY");
        toLog::instance().append("  \"" + secret + "\" ACCOUNT UNLOCK");
        for (const QString &line : toLog::instance().lines())
            look(line, "the log");
        step("A failed statement with a password: the password shows nowhere but in the editor",
             error.startsWith("error: ") && where.isEmpty(),
             !error.startsWith("error: ") ? QString("the statement did not fail: ") + error.left(100) : where.isEmpty() ? QString() : "it shows in: " + where.join(", "));
        sheet->editor()->setModified(false);
    }

    // A statement that fails in the SQL Editor: its error shows in the
    // editor's Messages tab and the status bar, as a console would, not in
    // a window of warnings (it came twice)
    if (alive && sheet)
    {
        m_doing = "SQL Editor: a statement that fails";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText("select * from tora_smoke_no_such_table");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(500);
        // the longest time the window does not answer while the statement fails
        QElapsedTimer beat;
        qint64 stall = 0;
        QTimer heart;
        connect(&heart, &QTimer::timeout, this, [&]() { stall = qMax(stall, beat.restart()); });
        beat.start();
        heart.start(10);
        trigger(sheet, "Execute current statement");
        wait(3000);
        heart.stop();
        step("SQL Editor: a statement that fails does not freeze the window", stall < 500,
             QString("the longest freeze was %1 ms").arg(stall));
        bool window = false;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    window = true;
                    m_seen = message->Message->text().simplified().left(300);
                    message->Message->clear();
                    message->hide();
                }
        QString front;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            if (tabs->isVisible())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages" && tabs->currentIndex() == i)
                        front = "Messages";
        step("SQL Editor: a failed statement shows in its Messages tab, not in a window", !window && front == "Messages",
             window ? QString("a window of warnings opened: ") + m_seen : front.isEmpty() ? QString("the Messages tab is not in front") : QString());
        sheet->editor()->setModified(false);
    }

    // A DELETE run alone says what it did in the Messages tab, in front,
    // as Toad does ("0 rows deleted."): it said nothing on screen but a
    // passing line in the status bar, the pane under the editor closed
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "SQL Editor: a DELETE says what it did";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("delete from %1 where 1 = 0").arg(editTable));
        sheet->editor()->setCursorPosition(0, 3);
        sheet->editor()->setFocus();
        wait(500);
        trigger(sheet, "Execute current statement");
        wait(3000);
        waitIdle(sheet, 30);
        QString said;
        bool front = false;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                {
                    front = tabs->isVisible() && tabs->currentIndex() == i;
                    if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                        for (int j = 0; j < list->topLevelItemCount(); ++j)
                            if (list->topLevelItem(j)->text(0).startsWith("delete from"))
                                said = list->topLevelItem(j)->text(1);
                }
        step("SQL Editor: a DELETE says \"0 rows deleted.\" in the Messages tab, in front", front && said == "0 rows deleted.",
             !front ? QString("the Messages tab is not in front") : QString("it says: ") + said);
        if (sheet->hasTransaction())
            rollBack(sheet);
        sheet->editor()->setModified(false);
    }

    // Stop on MySQL, MariaDB and PostgreSQL: KILL QUERY or a cancel request,
    // from a session of its own. The stopped statement alone is undone; a
    // change made before it still waits in the worksheet's session, uncommitted.
    // And a statement that fails undoes itself alone (PostgreSQL refuses all
    // after an error in a transaction, unless TOra's savepoint undoes it).
    if (alive && sheet && !editTable.isEmpty())
    {
        m_doing = "SQL Editor: Stop, and a failed statement in a transaction";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        auto run = [&](const QString &sql) {
            sheet->editor()->setText(sql);
            sheet->editor()->setCursorPosition(0, 3);
            sheet->editor()->setFocus();
            wait(300);
            return trigger(sheet, "Execute current statement");
        };
        // PostgreSQL folds unquoted names to lower case
        const auto name = [&](const QString &n) { return m_pg ? n.toLower() : n; };
        const QString table = name(editTable), id = name("ID"), nameColumn = name("NAME");
        const QString dual = m_oracle ? QString(" from dual") : QString();
        const QString read = QString("select %1 from %2 where %3 = 1").arg(nameColumn, table, id);
        // what the worksheet and another session read of row 1
        const auto both = [&](QString &own, QString &others) {
            QStringList row;
            const bool usable = run(read) && waitForRows(sheet, 10, &row);
            own = row.join(" ");
            others = otherSession(read);
            return usable;
        };

        // A row inserted, then two statements that fail (a division by
        // zero, a duplicate key): the row is still there, uncommitted, and
        // Commit saves it. PostgreSQL refuses everything after an error in
        // a transaction, until a ROLLBACK that would take the row with it:
        // TOra runs each statement behind a savepoint and undoes the failed
        // one alone.
        {
            const QString count = QString("select count(*) from %1 where %2 = 4").arg(table, id);
            const QString mine = QString("select %1 from %2 where %3 = 4").arg(nameColumn, table, id);
            run(QString("insert into %1 (%2, %3) values (4, 'survivor')").arg(table, id, nameColumn));
            wait(2000);
            waitIdle(sheet, 30);
            run("select 1/0 as broken" + dual);
            wait(2000);
            waitIdle(sheet, 30);
            run(QString("insert into %1 (%2, %3) values (1, 'duplicate')").arg(table, id, nameColumn));
            wait(2000);
            waitIdle(sheet, 30);
            QStringList row;
            const bool usable = run(mine) && waitForRows(sheet, 10, &row);
            const QString own = row.join(" ");
            const QString before = otherSession(count);
            const bool open = sheet->hasTransaction();
            sheet->commitChanges();
            wait(1500);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor: insert, then two failing statements: the insert is still there, uncommitted, and Commit saves it",
                 usable && own.contains("survivor") && before == "0" && open && after == "1" && !sheet->hasTransaction(),
                 QString("the worksheet reads \"%1\"; another session counts %2 before the commit, %3 after; transaction open before: %4")
                     .arg(own, before, after).arg(open));
            // the table as it was
            run(QString("delete from %1 where %2 = 4").arg(table, id));
            wait(1500);
            waitIdle(sheet, 30);
            sheet->commitChanges();
            wait(1000);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the inserted row removed again", false, "another session still counts " + otherSession(count));
        }

        // A rollback to a savepoint ends nothing: the row inserted before
        // the savepoint still waits, the tab still says so, and Commit
        // saves it. (MySQL's session took the statement for a ROLLBACK:
        // the tab looked clean and its session went back to the pool with
        // the row in it.)
        {
            const QString count = QString("select count(*) from %1 where %2 = 5").arg(table, id);
            const QString mine = QString("select %1 from %2 where %3 = 5").arg(nameColumn, table, id);
            const auto then = [&](const QString &sql) { run(sql); wait(1500); waitIdle(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (5, 'kept')").arg(table, id, nameColumn));
            then("savepoint tora_smoke_sp");
            then(QString("update %1 set %2 = 'changed' where %3 = 5").arg(table, nameColumn, id));
            then("rollback to savepoint tora_smoke_sp");
            const bool open = sheet->hasTransaction();
            QStringList row;
            const bool usable = run(mine) && waitForRows(sheet, 10, &row);
            const QString own = row.join(" ");
            const QString before = otherSession(count);
            sheet->commitChanges();
            wait(1500);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor: after a rollback to a savepoint the changes before it still wait, the tab says so, and Commit saves them",
                 usable && open && own.contains("kept") && before == "0" && after == "1",
                 QString("uncommitted changes shown after it: %1; the worksheet reads \"%2\"; another session counts %3 before the commit, %4 after")
                     .arg(open).arg(own, before, after));
            then(QString("delete from %1 where %2 = 5").arg(table, id));
            sheet->commitChanges();
            wait(1000);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the row of the savepoint step removed again", false, "another session still counts " + otherSession(count));
        }
        // PostgreSQL: a statement that changes rows needs a transaction
        // opened before it, or the server commits it as it ends. Two such
        // statements were read as "only reads": EXPLAIN with ANALYZE among
        // options in parentheses, and a WITH whose text has "--" in a string
        // before the UPDATE. Each must wait uncommitted and go with Rollback.
        if (m_pg)
        {
            const QString was = otherSession(read);
            const auto then = [&](const QString &sql) { run(sql); wait(1500); waitIdle(sheet, 30); };
            QStringList said;
            bool fine = true;
            const QStringList statements =
            {
                QString("explain (analyze) update %1 set %2 = 'explained' where %3 = 1").arg(table, nameColumn, id),
                QString("explain (verbose true, costs true, analyze true) update %1 set %2 = 'explained' where %3 = 1").arg(table, nameColumn, id),
                QString("with x as (select '--' as c) update %1 set %2 = 'with' where %3 = 1").arg(table, nameColumn, id),
            };
            for (const QString &statement : statements)
            {
                then(statement);
                const bool open = sheet->hasTransaction();
                const QString during = otherSession(read);
                sheet->rollbackChanges();
                wait(1000);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
                const QString after = otherSession(read);
                fine = fine && open && during == was && after == was;
                said << QString("%1: waits %2, others read \"%3\" meanwhile, \"%4\" after Rollback")
                        .arg(statement.section(' ', 0, 1)).arg(open ? "yes" : "NO").arg(during, after);
            }
            step("SQL Editor, PostgreSQL: EXPLAIN (ANALYZE) of an UPDATE and a WITH that has -- in a string wait uncommitted and Rollback undoes them",
                 fine && !was.isEmpty(), QString("row 1 was \"%1\"; %2").arg(was, said.join("; ")));
            if (otherSession(read) != was)
            {
                // the table as it was, whatever happened
                then(QString("update %1 set %2 = '%3' where %4 = 1").arg(table, nameColumn, was, id));
                sheet->commitChanges();
                wait(1000);
                waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            }
        }
        // An export of all rows, stopped by its Abort before the last row is
        // read: no file. (The rows read so far went into the file as if they
        // were the result.)
        {
            m_doing = "Export stopped by the user";
            const QString digits = "(select 0 as n union all select 1 union all select 2 union all select 3 union all select 4 "
                                   "union all select 5 union all select 6 union all select 7 union all select 8 union all select 9)";
            const QString many = m_oracle ? QString("select level as n from dual connect by level <= 3000000")
                                 : m_pg ? QString("select n from generate_series(1, 3000000) as n")
                                 : QString("select a.n from %1 a, %1 b, %1 c, %1 d, %1 e, %1 f, %1 g limit 3000000").arg(digits);
            QStringList row;
            const bool shown = run(many) && waitForRows(sheet, 30, &row);
            toResultTableView *grid = nullptr;
            for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                    grid = each;
            QTemporaryDir folder;
            const QString book = folder.filePath("stopped.xlsx"), text = folder.filePath("stopped.csv");
            int stops = 0;
            QTimer stopper;
            connect(&stopper, &QTimer::timeout, this, [&stops]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QProgressDialog *progress = qobject_cast<QProgressDialog*>(top))
                        if (progress->isVisible() && !progress->wasCanceled() && progress->labelText().startsWith("Fetching All"))
                        {
                            progress->cancel();
                            ++stops;
                        }
            });
            QString bookSays;
            bool textWhole = true;
            QString textGot;
            int read = -1;
            if (grid)
            {
                stopper.start(20);
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                if (toXlsxWriter::available())
                    bookSays = grid->exportWorkbook(book, all);
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                textGot = grid->exportAsText(csv, &textWhole);
                stopper.stop();
                read = grid->model()->rowCount();
            }
            step("Export of all rows, stopped by the user before the last row was read: no workbook, no text, and it says so",
                 shown && grid && stops >= 1 && read > 0 && read < 3000000 && !textWhole && textGot.isEmpty() && !QFile::exists(book)
                 && (!toXlsxWriter::available() || bookSays.contains("no file was written")),
                 !grid ? QString("no result grid (query shown: %1)").arg(shown)
                 : QString("stopped %1 times with %2 of 3,000,000 rows read; workbook: %3 (file there: %4); text whole: %5, %6 characters")
                   .arg(stops).arg(read).arg(bookSays.isEmpty() ? QString("no message") : bookSays).arg(QFile::exists(book)).arg(textWhole).arg(textGot.size()));
            // the rest of the rows is not wanted: Stop, and then the rows
            // shown are still not the result
            trigger(sheet, "Stop execution");
            wait(1000);
            waitIdle(sheet, 30);
            if (grid)
            {
                {
                    QFile was(book);
                    if (was.open(QIODevice::WriteOnly))
                        was.write("the workbook that was there");
                }
                const int stopsBefore = stops;
                stopper.start(20);
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                const QString allSays = toXlsxWriter::available() ? grid->exportWorkbook(book, all) : QString();
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                bool whole = true;
                QString why;
                const QString allText = grid->exportAsText(csv, &whole, &why);
                stopper.stop();
                QFile kept(book);
                const QByteArray holds = kept.open(QIODevice::ReadOnly) ? kept.readAll() : QByteArray();
                toExportSettings shownRows(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                           false, true, ",", "\"");
                bool shownWhole = false;
                const QString shownText = grid->exportAsText(shownRows, &shownWhole);
                const int rows = grid->model()->rowCount();
                step("Export of all rows after Stop: the rows shown are not the result, nothing is written and the file there stays; the rows shown can still be exported",
                     stops == stopsBefore && !whole && allText.isEmpty() && why.contains("stopped") && holds == "the workbook that was there"
                     && (!toXlsxWriter::available() || allSays.contains("stopped")) && shownWhole && shownText.count('\n') >= rows,
                     QString("%1 rows shown; workbook: %2; the file holds %3 bytes; text whole: %4 (%5), %6 characters; the rows shown: whole %7, %8 lines")
                     .arg(rows).arg(allSays.isEmpty() ? QString("no message") : allSays).arg(holds.size()).arg(whole).arg(why).arg(allText.size())
                     .arg(shownWhole).arg(shownText.count('\n')));
                QFile::remove(book);
            }
            // and a statement run after it is whole again
            {
                const bool again = run(m_oracle ? QString("select level as n from dual connect by level <= 700")
                                       : m_pg ? QString("select n from generate_series(1, 700) as n")
                                       : QString("select a.n from %1 a, %1 b, %1 c limit 700").arg(digits)) && waitForRows(sheet, 30);
                toResultTableView *fresh = nullptr;
                for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                    if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                        fresh = each;
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, false, ",", "\"");
                bool whole = false;
                const QString text = again && fresh ? fresh->exportAsText(csv, &whole) : QString();
                step("Export of all rows of a statement run after a stopped one: all its rows", again && whole && text.count('\n') >= 700,
                     QString("ran %1, whole %2, %3 lines").arg(again).arg(whole).arg(text.count('\n')));
            }
            run("select 1" + dual);
            waitForRows(sheet, 15);
        }
        // What the writers of text make of awkward values, read back: a
        // heading with "%1", the chosen text delimiter inside a value, a
        // character XML has no way to write; and a tree, which the
        // assistant's export does not take for rows.
        {
            QStandardItemModel model(2, 3);
            model.setHorizontalHeaderLabels({ "#", "Share %1", "Label" });
            model.setItem(0, 0, new QStandardItem("1"));
            model.setItem(0, 1, new QStandardItem("O'Brien said \"no\""));
            model.setItem(0, 2, new QStandardItem("50 %2"));
            model.setItem(1, 0, new QStandardItem("2"));
            model.setItem(1, 1, new QStandardItem(QString::fromUtf8("caf\xc3\xa9")));
            model.setItem(1, 2, new QStandardItem("x"));
            const auto made = [&](int type, const QString &delimiter, QString *refused = nullptr)
            {
                toExportSettings settings(toExportSettings::RowsAll, toExportSettings::ColumnsAll, type, false, true, ",", delimiter);
                std::unique_ptr<toListViewFormatter> formatter(toListViewFormatterFactory::Instance().CreateObject(type));
                const QString text = formatter->getFormattedString(settings, &model);
                if (refused)
                    *refused = settings.notWritten;
                return text;
            };
            const QStringList quoted = made(toListViewFormatterIdentifier::CSV, "\"").split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
            const QStringList single = made(toListViewFormatterIdentifier::CSV, "'").split(QRegularExpression("\r?\n"), Qt::SkipEmptyParts);
            const bool csv = quoted.value(0) == "\"Share %1\",\"Label\"" && quoted.value(1) == "\"O'Brien said \"\"no\"\"\",\"50 %2\""
                             && single.value(0) == "'Share %1','Label'" && single.value(1) == "'O''Brien said \"no\"','50 %2'";
            QString refusedPlain, refusedTab;
            const QString xml = made(toListViewFormatterIdentifier::XLSX, QString(), &refusedPlain);
            QXmlStreamReader reader(xml.toUtf8());
            QStringList cells;
            while (!reader.atEnd())
                if (reader.readNext() == QXmlStreamReader::StartElement && reader.name() == QLatin1String("Data"))
                    cells << reader.readElementText();
            const bool xmlReads = !reader.hasError() && refusedPlain.isEmpty() && cells.value(0) == "Share %1" && cells.contains(QString::fromUtf8("caf\xc3\xa9"));
            model.setItem(1, 2, new QStandardItem(QString("a") + QChar(0x0B) + "b"));
            made(toListViewFormatterIdentifier::XLSX, QString(), &refusedTab);
            // a tree in a tool in front of the assistant
            QWidget holder(m_window);
            holder.setWindowFlag(Qt::Window);
            holder.resize(400, 300);
            QTreeView tree(&holder);
            tree.resize(400, 300);
            QStandardItemModel plan;
            plan.setHorizontalHeaderLabels({ "Operation", "Options", "Object name" });
            QStandardItem *root = new QStandardItem(QString());
            root->appendRow({ new QStandardItem("TABLE ACCESS"), new QStandardItem("FULL"), new QStandardItem("EMP") });
            plan.appendRow(root);
            tree.setModel(&plan);
            holder.show();
            wait(200);
            QTemporaryDir folder;
            const QString book = folder.filePath("plan.xlsx"), text = folder.filePath("plan.csv");
            const QString bookSays = toAssistantGui::exportGrid(&holder, "xlsx", book, nullptr);
            const QString textSays = toAssistantGui::exportGrid(&holder, "csv", text, nullptr);
            holder.hide();
            step("Export: a heading with \"%1\" and a value with the text delimiter are written so that they read back; XML refuses a character it cannot hold; a tree is not exported as rows",
                 csv && xmlReads && refusedTab.contains("row 2, column 2") && bookSays.contains("tree") && textSays.contains("tree")
                 && !QFile::exists(book) && !QFile::exists(text),
                 // put together: the values hold "%1"
                 "with quotes: " + quoted.value(0) + " | " + quoted.value(1) + "; with apostrophes: " + single.value(0) + " | " + single.value(1)
                 + QString("; the XML reads: %1 (").arg(xmlReads) + reader.errorString() + "), with a vertical tab: " + refusedTab
                 + "; the tree: " + bookSays.left(60) + QString(" (files: %1 %2)").arg(QFile::exists(book)).arg(QFile::exists(text)));
        }
        // Oracle: a result whose reading fails after the first rows (a
        // division by zero at row 20,000). The rows read are not the result:
        // an export of all rows writes nothing and names the error. (The
        // error was passed over: the grid ended as if whole, and the file
        // held the 19,999 rows as the result.)
        if (m_oracle)
        {
            m_doing = "Export of a result that fails while it is read";
            QStringList row;
            const bool shown = run("select 1/(20000 - level) as n from dual connect by level <= 40000") && waitForRows(sheet, 30, &row);
            toResultTableView *grid = nullptr;
            for (toResultTableView *each : sheet->findChildren<toResultTableView*>())
                if (each->isVisible() && each->model() && each->model()->rowCount() > 0)
                    grid = each;
            QTemporaryDir folder;
            const QString book = folder.filePath("failed.xlsx");
            QString bookSays, textGot;
            bool textWhole = true;
            int read = -1;
            if (grid)
            {
                toExportSettings all(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                     false, true, QString(), QString());
                if (toXlsxWriter::available())
                    bookSays = grid->exportWorkbook(book, all);
                toExportSettings csv(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                     false, true, ",", "\"");
                textGot = grid->exportAsText(csv, &textWhole);
                read = grid->model()->rowCount();
            }
            step("Export of all rows of a result whose reading fails part way: nothing is written, and the error is named",
                 shown && grid && read > 0 && read < 40000 && !textWhole && textGot.isEmpty() && !QFile::exists(book)
                 && (!toXlsxWriter::available() || bookSays.contains("ORA-01476")),
                 !grid ? QString("no result grid (query shown: %1)").arg(shown)
                 : QString("%1 rows read; workbook: %2 (file there: %3); text whole: %4, %5 characters")
                   .arg(read).arg(bookSays.isEmpty() ? QString("no message") : bookSays.left(120)).arg(QFile::exists(book)).arg(textWhole).arg(textGot.size()));
            run("select 1" + dual);
            waitForRows(sheet, 15);
        }
        // MySQL, MariaDB: the same with a comment inside the statements. The
        // comment hid "TO SAVEPOINT" and "TEMPORARY": the tab looked clean
        // with a row pending, and gave its session back to be rolled back.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 6").arg(table, id);
            const auto then = [&](const QString &sql) { run(sql); wait(1500); waitIdle(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (6, 'behind a comment')").arg(table, id, nameColumn));
            then("savepoint tora_smoke_sp2");
            then("rollback /* probe */ to savepoint tora_smoke_sp2");
            const bool afterRollbackTo = sheet->hasTransaction();
            then("create /* probe */ temporary table tora_smoke_tmp2 (id int)");
            const bool afterTemporary = sheet->hasTransaction();
            then("drop /* probe */ temporary table tora_smoke_tmp2");
            // and in the comments the server carries out: /*! ... */, and on
            // MariaDB /*M! ... */ (to MySQL that one is a plain comment)
            then("savepoint tora_smoke_sp3");
            then("rollback /*! to savepoint tora_smoke_sp3 */");
            bool afterExecutable = sheet->hasTransaction();
            then("create /*!50000 temporary */ table tora_smoke_tmp3 (id int)");
            afterExecutable = afterExecutable && sheet->hasTransaction();
            then("drop /*! temporary */ table tora_smoke_tmp3");
            if (m_connection->mariaDb())
            {
                then("savepoint tora_smoke_sp4");
                then("rollback /*M! to savepoint tora_smoke_sp4 */");
                afterExecutable = afterExecutable && sheet->hasTransaction();
            }
            QStringList mine;
            const bool readable = run(QString("select %1 from %2 where %3 = 6").arg(nameColumn, table, id)) && waitForRows(sheet, 10, &mine);
            const QString before = otherSession(count);
            sheet->commitChanges();
            wait(1500);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString after = otherSession(count);
            step("SQL Editor, MySQL: a rollback to a savepoint and a temporary table written with a comment inside leave the row waiting, and Commit saves it",
                 afterRollbackTo && afterTemporary && afterExecutable && readable && mine.join(" ").contains("behind a comment")
                 && before == "0" && after == "1",
                 QString("uncommitted changes shown after the rollback to the savepoint: %1, after the temporary table: %2, after the same in /*! */: %5; "
                         "the tab reads \"%6\"; another session counts %3 before the commit, %4 after")
                     .arg(afterRollbackTo).arg(afterTemporary).arg(before, after).arg(afterExecutable).arg(mine.join(" ")));
            then(QString("delete from %1 where %2 = 6").arg(table, id));
            sheet->commitChanges();
            wait(1000);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            if (otherSession(count) != "0")
                step("SQL Editor: the row of the commented statements removed again", false, "another session still counts " + otherSession(count));
        }
        // MySQL, MariaDB: a temporary table is made and dropped without the
        // commit that other DDL brings. The row inserted before it still
        // waits, the tab says so, and Rollback takes it away.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 7").arg(table, id);
            const auto then = [&](const QString &sql) { run(sql); wait(1500); waitIdle(sheet, 30); };
            then(QString("insert into %1 (%2, %3) values (7, 'before a temporary table')").arg(table, id, nameColumn));
            then("create temporary table tora_smoke_temp (id int)");
            const bool afterCreate = sheet->hasTransaction();
            then("drop temporary table tora_smoke_temp");
            const bool afterDrop = sheet->hasTransaction();
            rollBack(sheet);
            wait(1000);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString left = otherSession(count);
            step("SQL Editor, MySQL: making and dropping a temporary table commits nothing; the changes before it still wait, and Rollback undoes them",
                 afterCreate && afterDrop && left == "0",
                 QString("uncommitted changes shown after CREATE TEMPORARY TABLE: %1, after DROP TEMPORARY TABLE: %2; rows left after Rollback: %3")
                     .arg(afterCreate).arg(afterDrop).arg(left));
            if (left != "0")
            {
                then(QString("delete from %1 where %2 = 7").arg(table, id));
                sheet->commitChanges();
                wait(1000);
            }
            // a temporary table is the session's: the tab kept its session
            // for it. Let go again, for the steps that follow.
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.described.text == "Lock connection to this worksheet" && found.action->isChecked())
                    found.action->setChecked(false);
            wait(300);
        }
        // MySQL, MariaDB: a session that goes back to the pool is rolled
        // back whatever TOra noted of its statements. Here one text holds
        // two statements, and only the first, a COMMIT, is seen: the insert
        // behind it must not wait in the pool for the next borrower's
        // COMMIT to save it.
        if (!m_oracle && !m_pg)
        {
            const QString count = QString("select count(*) from %1 where %2 = 6").arg(table, id);
            QString said;
            try
            {
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery hidden(lent, QString("commit; insert into %1 (%2, %3) values (6, 'pooled')").arg(table, id, nameColumn), toQueryParams());
                    hidden.eof();
                }
                // every idle session of the pool commits what it holds
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                for (auto &each : all)
                {
                    toQuery commit(*each, QString("commit"), toQueryParams());
                    commit.eof();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            const QString left = otherSession(count);
            step("Session pool: a session given back is rolled back first, whatever was noted of its statements; the next borrower's commit saves nothing of it",
                 said.isEmpty() && left == "0", QString("rows of the hidden insert committed by the next borrowers: %1 %2").arg(left, said));
            if (left != "0")
            {
                try
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery undo(lent, QString("delete from %1 where %2 = 6").arg(table, id), toQueryParams());
                    undo.eof();
                    lent->commit();
                }
                catch (const QString &)
                {
                }
            }
        }

        // A session lent with a schema stays on that schema when it is
        // given back. The next borrower that names none is put back on
        // the login's own first: its unqualified names are not looked up
        // in somebody else's schema.
        {
            const QString other = m_oracle ? "SYSTEM" : "information_schema";
            const QString where = m_oracle ? "select sys_context('userenv', 'current_schema') from dual"
                                  : m_pg ? "select current_schema()" : "select database()";
            QString said, own, switched;
            QStringList found;
            try
            {
                {
                    toConnectionSubLoan plain(*m_connection);
                    toQuery ask(plain, where, toQueryParams());
                    own = (QString) ask.readValue();
                }
                {
                    // the pool emptied, so that it has room for the session that comes back
                    std::vector<std::unique_ptr<toConnectionSubLoan>> held;
                    for (int i = 0; i < 8; i++)
                        held.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                    toConnectionSubLoan lent(*m_connection, other);
                    toQuery ask(lent, where, toQueryParams());
                    switched = (QString) ask.readValue();
                }
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                {
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                    toQuery ask(*all.back(), where, toQueryParams());
                    found << (QString) ask.readValue();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            step("Session pool: after a borrower with a schema, the next one that names none is on the login's own schema again",
                 said.isEmpty() && !own.isEmpty() && switched.compare(other, Qt::CaseInsensitive) == 0 && found.size() == 6
                 && found.filter(other, Qt::CaseInsensitive).isEmpty() && found.count(own) == 6,
                 QString("the login's schema: %1; a session lent on %2 read %3; six lent after it without a schema read: %4 %5")
                     .arg(own, other, switched, found.join(" "), said));
        }

        if (m_pg)
            pgTransactionTest();

        // A statement that cannot be started after its session was put on a
        // schema: its error is said, once, and the session goes on. Both the
        // way a tool reads directly and the way a grid reads.
        {
            const QString other = m_oracle ? "SYSTEM" : "information_schema";
            const QString one = m_oracle ? "select 1 from dual" : "select 1";
            QString direct, grid, after;
            int errors = 0, dones = 0;
            bool setUpDirect = false, setUpGrid = false;
            // every idle session back on the login's schema, so that the
            // loan that follows has to put its session on the other one
            const auto allBack = [&]
            {
                try
                {
                    std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                    for (int i = 0; i < 8; i++)
                    {
                        all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                        toQuery ask(*all.back(), one, toQueryParams());
                        ask.eof();
                    }
                }
                catch (const QString &)
                {
                }
            };
            allBack();
            try
            {
                toConnectionSubLoan lent(*m_connection, other);
                setUpDirect = !lent.SchemaInitialized;
                toTestBarrier::failNext("query.start");
                toQuery ask(lent, one, toQueryParams());
                direct = "no error";
            }
            catch (const QString &error)
            {
                direct = error;
            }
            allBack();
            {
                QSharedPointer<toConnectionSubLoan> lent(new toConnectionSubLoan(*m_connection, other));
                setUpGrid = !lent->SchemaInitialized;
                bool over = false;
                toTestBarrier::failNext("query.start");
                toEventQuery *query = new toEventQuery(this, lent, one, toQueryParams(), toEventQuery::READ_ALL);
                connect(query, &toEventQuery::error, this, [&](toEventQuery*, const toConnection::exception &problem) { grid = problem; ++errors; });
                connect(query, &toEventQuery::done, this, [&](toEventQuery*, unsigned long) { if (grid.isEmpty()) grid = "no error"; ++dones; over = true; });
                query->start();
                waitUntil([&] { return over; }, 20);
                wait(500);
                disconnect(query, nullptr, this, nullptr);
                delete query;
            }
            try
            {
                toConnectionSubLoan plain(*m_connection);
                toQuery ask(plain, one, toQueryParams());
                after = (QString) ask.readValue();
            }
            catch (const QString &error)
            {
                after = error;
            }
            step("A statement that fails to start on a session just put on a schema says its error once, both ways of reading, and the next statement runs",
                 setUpDirect && setUpGrid && direct.contains("the test asked for") && grid.contains("the test asked for") && errors == 1 && dones == 1 && after == "1",
                 QString("the session had to be put on the schema: %1, %2; read directly: %3; read as a grid does: %4, said %5 time(s), done %6 time(s); then \"%7\" gave %8")
                     .arg(setUpDirect).arg(setUpGrid).arg(direct.left(60), grid.left(60)).arg(errors).arg(dones).arg(one, after));
        }

        // The menu of a connection's sessions, used a while after it was
        // made: "Cancel" of a session that has been given back since cancels
        // nothing and closes nothing; "Close" of an idle session closes that
        // one session.
        {
            const auto entry = [](QMenu &menu, bool cancels) -> QAction*
            {
                for (QAction *top : menu.actions())
                    if (top->menu())
                        for (QAction *action : top->menu()->actions())
                            if (action->property("session").isValid() && action->property("cancels").toBool() == cancels)
                                return action;
                return nullptr;
            };
            QMenu menu;
            int openBefore = 0, afterStale = 0, afterClose = 0;
            bool hadCancel = false, hadClose = false;
            {
                toConnectionSubLoan lent(*m_connection);
                toQuery ask(lent, m_oracle ? "select 1 from dual" : "select 1", toQueryParams());
                ask.eof();
                m_connection->connectionsMenu(&menu);
            }
            wait(500);
            openBefore = toConnectionSub::open();
            if (QAction *cancel = entry(menu, true))
            {
                hadCancel = true;
                cancel->trigger();
                wait(500);
            }
            afterStale = toConnectionSub::open();
            m_connection->connectionsMenu(&menu);
            if (QAction *close = entry(menu, false))
            {
                hadClose = true;
                close->trigger();
                wait(500);
            }
            afterClose = toConnectionSub::open();
            m_connection->connectionsMenu(&menu);
            QString after;
            try
            {
                toConnectionSubLoan plain(*m_connection);
                toQuery ask(plain, m_oracle ? "select 1 from dual" : "select 1", toQueryParams());
                after = (QString) ask.readValue();
            }
            catch (const QString &error)
            {
                after = error;
            }
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            step("Sessions menu: an entry made for a session that has been given back since does nothing to it; Close of an idle session closes that one",
                 hadCancel && afterStale == openBefore && hadClose && afterClose == openBefore - 1 && after == "1",
                 QString("sessions open %1; after the stale Cancel entry (there: %2) %3; after Close of an idle one (there: %4) %5; a statement then gave %6")
                     .arg(openBefore).arg(hadCancel).arg(afterStale).arg(hadClose).arg(afterClose).arg(after));
        }

        // "Cancel" of the menu stops the statement the menu named and no
        // other: one session runs the same statement twice and then a long
        // one, the menu made during the first is used during the second, and
        // a menu made during the third is used at once.
        {
            const auto sleeps = [&](int seconds)
            {
                return m_pg ? QString("select pg_sleep(%1)").arg(seconds)
                       : m_mysql ? QString("select sleep(%1)").arg(seconds)
                       : QString("begin dbms_session.sleep(%1); end;").arg(seconds);
            };
            const auto entryOf = [](QMenu &menu, int serial) -> QAction*
            {
                for (QAction *top : menu.actions())
                    if (top->menu())
                        for (QAction *action : top->menu()->actions())
                            if (action->property("cancels").toBool() && action->property("session").toInt() == serial)
                                return action;
                return nullptr;
            };
            auto lent = std::make_unique<toConnectionSubLoan>(*m_connection);
            const int serial = (*lent)->serial();
            // what the test allows, what the thread has done, and the test's
            // word that nothing more is to start: each written by one side
            std::atomic<int> allowed{0}, finished{0};
            std::atomic<bool> over{false};
            QMutex told;
            QString results[3];
            qint64 took[3] = {0, 0, 0};
            std::thread worker([&]
            {
                const int seconds[3] = {3, 3, 30};
                for (int i = 0; i < 3; i++)
                {
                    // the test says when the next one starts
                    while (allowed.load() < i && !over.load())
                        QThread::msleep(20);
                    if (over.load())
                        break;
                    QElapsedTimer timer;
                    timer.start();
                    QString result = "ran";
                    try
                    {
                        toQuery query(*lent, sleeps(seconds[i]), toQueryParams());
                        query.eof();
                    }
                    catch (const QString &error)
                    {
                        result = error.simplified().left(80);
                    }
                    catch (...)
                    {
                        result = "an error";
                    }
                    {
                        QMutexLocker lock(&told);
                        results[i] = result;
                        took[i] = timer.elapsed();
                    }
                    finished = i + 1;
                }
            });
            QMenu early, late;
            QString saidStale;
            bool hadEarly = false, hadLate = false;
            wait(700);
            m_connection->connectionsMenu(&early);
            const bool first = waitUntil([&] { return finished.load() >= 1; }, 20);
            bool second = false, third = false;
            if (first)
            {
                allowed = 1;
                wait(700);
                if (QAction *cancel = entryOf(early, serial))
                {
                    hadEarly = true;
                    cancel->trigger();
                    if (m_window && m_window->statusBar())
                        saidStale = m_window->statusBar()->currentMessage();
                }
                second = waitUntil([&] { return finished.load() >= 2; }, 20);
            }
            if (second)
            {
                allowed = 2;
                wait(700);
                m_connection->connectionsMenu(&late);
                if (QAction *cancel = entryOf(late, serial))
                {
                    hadLate = true;
                    cancel->trigger();
                }
                third = waitUntil([&] { return finished.load() >= 3; }, 40);
            }
            // nothing more starts; a statement still at work is stopped, and
            // each of them ends by itself in the end
            over = true;
            if (!third)
            {
                try
                {
                    (*lent)->cancel();
                }
                catch (...)
                {
                }
            }
            worker.join();
            lent.reset();
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            QMutexLocker lock(&told);
            step("Sessions menu: Cancel made for one statement leaves the next statement of that session alone, the same text or not; Cancel made for the running one stops it",
                 first && second && third && hadEarly && hadLate && results[0] == "ran" && took[1] >= 2500 && (m_mysql || results[1] == "ran")
                 && took[2] < 20000 && (m_mysql || results[2] != "ran"),
                 QString("first: %1 in %2 ms; second, after the first one's Cancel entry (there: %3): %4 in %5 ms; third, after its own entry (there: %6): %7 in %8 ms")
                     .arg(results[0]).arg(took[0]).arg(hadEarly).arg(results[1]).arg(took[1]).arg(hadLate).arg(results[2]).arg(took[2]));
        }

        // A session whose rollback failed when it was given back is closed,
        // not lent again: nobody knows what it still holds.
        {
            const QString self = m_oracle ? "select sys_context('userenv', 'sid') || ',' || sys_context('userenv', 'sessionid') from dual"
                                 : m_pg ? "select pg_backend_pid()" : "select connection_id()";
            QString said, failed;
            QStringList lentAfter;
            try
            {
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery who(lent, self, toQueryParams());
                    failed = (QString) who.readValue();
                    qputenv("TORA_TEST_POOL_ROLLBACK_FAILS", "1");
                }
                qunsetenv("TORA_TEST_POOL_ROLLBACK_FAILS");
                std::vector<std::unique_ptr<toConnectionSubLoan>> all;
                for (int i = 0; i < 6; i++)
                    all.push_back(std::make_unique<toConnectionSubLoan>(*m_connection));
                for (auto &each : all)
                {
                    toQuery who(*each, self, toQueryParams());
                    lentAfter << (QString) who.readValue();
                }
            }
            catch (const QString &error)
            {
                said = error;
            }
            qunsetenv("TORA_TEST_POOL_ROLLBACK_FAILS");
            step("Session pool: a session whose rollback failed when it was given back is closed, not lent again",
                 said.isEmpty() && !failed.isEmpty() && lentAfter.size() == 6 && !lentAfter.contains(failed),
                 QString("session %1; lent after it: %2 %3").arg(failed, lentAfter.join(" "), said));
            // the failure is told to the user; the test's own is taken away again
            wait(500);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->Message->text().contains("the test had the rollback"))
                    {
                        message->Message->clear();
                        message->hide();
                    }
        }

        // PostgreSQL: DDL is committed at once, as on Oracle; after the
        // user's own BEGIN it joins that transaction and waits
        if (m_pg)
        {
            const QString exists = "select count(*) from information_schema.tables where table_name = 'tora_ddl_test'";
            otherSession("drop table if exists tora_ddl_test");
            run("create table tora_ddl_test (x int)");
            wait(1500);
            waitIdle(sheet, 30);
            const QString made = otherSession(exists);
            const bool none = !sheet->hasTransaction();
            run("begin");
            wait(1000);
            waitIdle(sheet, 30);
            run("drop table tora_ddl_test");
            wait(1500);
            waitIdle(sheet, 30);
            const QString waiting = otherSession(exists);
            const bool open = sheet->hasTransaction();
            rollBack(sheet);
            wait(1000);
            waitUntil([&] { return !sheet->hasTransaction(); }, 15);
            const QString back = otherSession(exists);
            run("drop table tora_ddl_test");
            wait(1500);
            waitIdle(sheet, 30);
            const QString gone = otherSession(exists);
            step("SQL Editor: CREATE TABLE is committed at once; after BEGIN a DROP waits, and Rollback brings the table back",
                 made == "1" && none && waiting == "1" && open && back == "1" && gone == "0" && !sheet->hasTransaction(),
                 QString("another session sees the table: after CREATE %1, after BEGIN; DROP %2, after Rollback %3, after DROP %4; "
                         "transaction after CREATE: %5, after BEGIN; DROP: %6").arg(made, waiting, back, gone).arg(!none).arg(open));
        }

        // "Auto commit": the commit belongs to the statement's result. One
        // that fails is the result, in the status line, in Messages and for
        // the assistant; one that works leaves nothing waiting.
        {
            const QString t = name("TORA_AUTO_COMMIT");
            const auto sqlRun = [&](const QStringList &statements)
            {
                try
                {
                    toConnectionSubLoan session(*m_connection);
                    for (const QString &sql : statements)
                    {
                        toQuery query(session, sql, toQueryParams());
                        query.eof();
                    }
                    session->commit();
                }
                catch (const QString &said)
                {
                    return said;
                }
                return QString();
            };
            const QString dropIt = m_oracle ? "begin execute immediate 'drop table " + t + " purge'; exception when others then null; end;" : "drop table if exists " + t;
            sqlRun({ dropIt });
            const QString made = sqlRun({ "create table " + t + " (id integer primary key, u integer"
                                          + (m_mysql ? QString() : ", constraint " + t + "_u unique (u) deferrable initially deferred") + ")",
                                          "insert into " + t + " values (1, 10)", "insert into " + t + " values (2, 20)" });
            const QString u = "select u from " + t + " where id = 1";
            QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
            const auto status = [&]() { return main && main->statusBar() ? main->statusBar()->currentMessage().simplified() : QString(); };
            const auto logged = [&](const QString &part)
            {
                QStringList found;
                for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Messages")
                            if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                                for (int j = 0; j < list->topLevelItemCount(); ++j)
                                    if (list->topLevelItem(j)->text(0).contains(part))
                                        found << list->topLevelItem(j)->text(1).simplified().left(90);
                return found;
            };
            const auto calm = [&]()
            {
                wait(1500);
                waitIdle(sheet, 30);
                // the failure is told in the window of warnings too: read, taken away
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            message->Message->clear();
                            message->hide();
                        }
            };
            const QVariant before = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::AutoCommitBool);
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, true);
            // a commit that works
            run("update " + t + " set u = 12 where id = 1");
            calm();
            const bool saved = otherSession(u) == "12" && !sheet->hasTransaction() && logged("set u = 12").size() == 1
                               && logged("set u = 12").first().contains("1 row");
            const QString savedSaid = QString("another session reads %1, transaction open: %2, Messages %3").arg(otherSession(u)).arg(sheet->hasTransaction())
                                      .arg(logged("set u = 12").join(" / "));
            // one made to fail
            qputenv("TORA_TEST_AUTO_COMMIT_FAILS", "1");
            run("update " + t + " set u = 13 where id = 1");
            calm();
            const QString failedStatus = status();
            const QStringList failedLog = logged("set u = 13");
            // and for the assistant
            bool told = false, toldError = false;
            QString toldText;
            sheet->runForAssistant("update " + t + " set u = 14 where id = 1", toSyntaxAnalyzer::DML, [&](bool error, const QString &message)
            {
                told = true;
                toldError = error;
                toldText = message;
            });
            waitUntil([&] { return told; }, 20);
            calm();
            qunsetenv("TORA_TEST_AUTO_COMMIT_FAILS");
            if (sheet->hasTransaction())
                rollBack(sheet);
            wait(800);
            step("SQL Editor, auto commit: a commit that fails is the statement's result, in the status line, in Messages and for the assistant",
                 made.isEmpty() && saved && failedStatus.contains("commit after it") && failedLog.size() == 1 && failedLog.first().contains("commit after it")
                 && told && toldError && toldText.contains("commit after it") && otherSession(u) == "12",
                 QString("%1 a commit that works: %2; made to fail: status [%3], Messages [%4]; the assistant was told: %5 error %6 [%7]; another session reads %8")
                 .arg(made.left(100), savedSaid, failedStatus.left(120), failedLog.join(" / ")).arg(told).arg(toldError).arg(toldText.simplified().left(90), otherSession(u)));
            if (!m_mysql)
            {
                // the database's own refusal: a constraint it looks at when the commit comes
                run("update " + t + " set u = 20 where id = 1");
                calm();
                const QString refusedStatus = status();
                const QStringList refusedLog = logged("set u = 20");
                if (sheet->hasTransaction())
                    rollBack(sheet);
                wait(800);
                step("SQL Editor, auto commit: a commit the database refuses for a deferred constraint is not followed by \"1 row processed\"",
                     refusedLog.size() == 1 && refusedLog.first().contains("commit after it") && !refusedLog.first().contains("processed")
                     && refusedStatus.contains("commit after it") && otherSession(u) == "12" && !sheet->hasTransaction(),
                     QString("status [%1], Messages [%2], another session reads %3").arg(refusedStatus.left(160), refusedLog.join(" / "), otherSession(u)));
            }
            toConfigurationNewSingle::Instance().setOption(ToConfiguration::Database::AutoCommitBool, before);
            // Closing the tab: "Discard" for the text, then "Cancel" at the
            // question about the transaction. The tab stays, and its text is
            // as unsaved as it was.
            {
                run("update " + t + " set u = 15 where id = 1");
                calm();
                const bool open = sheet->hasTransaction();
                toConfiguration &configuration = toConfigurationNewSingle::Instance();
                const QVariant asks = configuration.option(ToConfiguration::Worksheet::CheckSaveBool);
                configuration.setOption(ToConfiguration::Worksheet::CheckSaveBool, true);
                const bool modifiedWas = sheet->editor()->isModified();
                sheet->editor()->setModified(true);
                QStringList pressed;
                QTimer presser;
                connect(&presser, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible())
                        {
                            if (QAbstractButton *discard = box->button(QMessageBox::Discard))
                            {
                                pressed << "Discard";
                                discard->click();
                                return;
                            }
                            for (QAbstractButton *button : box->buttons())
                                if (button->text().remove('&') == "Cancel")
                                {
                                    pressed << "Cancel";
                                    button->click();
                                    return;
                                }
                        }
                });
                m_answersOwn = true;
                presser.start(150);
                const bool closed = sheet->slotClose();
                wait(300);
                presser.stop();
                m_answersOwn = false;
                const bool unsaved = sheet->editor()->isModified();
                step("SQL Editor: a close canceled at the transaction's question leaves the text unsaved, though \"Discard\" was answered for it",
                     !closed && open && unsaved && pressed == QStringList({ "Discard", "Cancel" }),
                     QString("closed %1, a transaction was open %2, answered: %3; the text counts as changed: %4")
                     .arg(closed).arg(open).arg(pressed.join(", ")).arg(unsaved));
                if (sheet->hasTransaction())
                    rollBack(sheet);
                wait(500);
                sheet->editor()->setModified(modifiedWas);
                configuration.setOption(ToConfiguration::Worksheet::CheckSaveBool, asks);
            }
            sqlRun({ dropIt });
        }

        if (!m_oracle)
        {
            run(QString("update %1 set %2 = 'cancel test' where %3 = 1").arg(table, nameColumn, id));
            wait(2000);
            waitIdle(sheet, 30);
            const bool changed = sheet->hasTransaction();
            // 31: Run Script's step sleeps 30 and is in the same list
            run(m_pg ? "select pg_sleep(31)" : "select sleep(31)");
            wait(1000);
            QElapsedTimer stopping;
            stopping.start();
            const bool stopped = trigger(sheet, "Stop execution");
            bool running = true;
            while (running && stopping.elapsed() < 35000)
            {
                running = false;
                for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                    if (found.described.text == "Stop execution" && found.action->isEnabled())
                        running = true;
                if (running)
                    wait(50);
            }
            const qint64 took = stopping.elapsed();
            wait(300);
            QMainWindow *main = qobject_cast<QMainWindow*>(m_window);
            const QString status = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
            // the session answers, in the same transaction
            QStringList row;
            QString ownText, others;
            const bool usable = both(ownText, others);
            row = ownText.split(' ');
            const bool own = ownText.contains("cancel test");
            // the list of statements names the stopped one, once
            QStringList logged;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(31)"))
                                    logged << list->topLevelItem(j)->text(1);
            step("SQL Editor: Stop ends a 31 s sleep within 2 s, says Cancelled in the status line and in Messages, the change before it still uncommitted",
                 changed && stopped && took <= 2000 && status.startsWith("Cancelled") && logged == QStringList("Cancelled.")
                 && usable && own && others == "one" && sheet->hasTransaction(),
                 QString("stopped in %1 ms; status \"%2\"; Messages \"%6\"; the worksheet reads \"%3\", another session \"%4\"%5")
                     .arg(took).arg(status.left(120)).arg(row.join(" | ")).arg(others)
                     .arg(!changed ? QString("; the UPDATE left no transaction") : !stopped ? QString("; Stop was greyed") : QString())
                     .arg(logged.join(" / ")));
            if (sheet->hasTransaction())
                rollBack(sheet);
            wait(1000);

            // the same with no transaction open, as a statement alone in a
            // new tab is: the stop ends the statement and frees the session
            // in one go, and the row in Messages was lost over it
            run(m_pg ? "select pg_sleep(29)" : "select sleep(29)");
            wait(2000);
            const bool again = trigger(sheet, "Stop execution");
            wait(3000);
            waitIdle(sheet, 30);
            QStringList alone;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(29)"))
                                    alone << list->topLevelItem(j)->text(1);
            step("SQL Editor: Stop with no transaction open lists the statement as Cancelled in Messages",
                 again && alone == QStringList("Cancelled."),
                 QString("Messages \"%1\"%2").arg(alone.join(" / "), again ? QString() : QString("; Stop was greyed")));
        }

        // File > Stop All Queries: lit while a statement of the connection
        // runs, and it stops it. It was never lit, and what it called was
        // not written.
        {
            QAction *all = nullptr;
            for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, sheet))
                if (found.described.text == "Stop All Queries")
                    all = found.action;
            waitIdle(sheet, 30);
            waitUntil([&] { return all && !all->isEnabled(); }, 20);
            const bool unlit = all && !all->isEnabled();
            run(m_pg ? "select pg_sleep(27)" : m_mysql ? "select sleep(27)" : "begin dbms_session.sleep(27); end;");
            waitUntil([&] { return all && all->isEnabled(); }, 5);
            wait(1000);
            const bool lit = all && all->isEnabled();
            QElapsedTimer stopping;
            stopping.start();
            if (all && lit)
                all->trigger();
            waitUntil([&] { return !sheet->stopEnabled(); }, 35);
            const qint64 took = stopping.elapsed();
            waitIdle(sheet, 30);
            waitUntil([&] { return all && !all->isEnabled(); }, 20);
            const bool after = all && !all->isEnabled();
            QStringList said;
            for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->tabText(i).remove('&') == "Messages")
                        if (QTreeWidget *list = qobject_cast<QTreeWidget*>(tabs->widget(i)))
                            for (int j = 0; j < list->topLevelItemCount(); ++j)
                                if (list->topLevelItem(j)->text(0).contains("sleep(27)"))
                                    said << list->topLevelItem(j)->text(1);
            step("File menu: Stop All Queries is lit while a statement runs, stops it, and is greyed again",
                 unlit && lit && took <= 5000 && after && said == QStringList("Cancelled."),
                 QString("greyed before: %1; lit while a 27 s sleep runs: %2; stopped in %3 ms; greyed after: %4; Messages \"%5\"")
                     .arg(unlit).arg(lit).arg(took).arg(after).arg(said.join(" / ")));
            if (sheet->hasTransaction())
                rollBack(sheet);
            wait(500);
        }

        // A list of the shared kind (Pending Locks, Wait Chains, plan tables,
        // binds) holds every row of its statement, not the first 50.
        {
            toResultLock *list = new toResultLock(sheet);
            list->setSQL(m_pg ? QString("select g as \"Session\", g as n from generate_series(1, 120) g")
                         : m_mysql ? QString("with recursive r(n) as (select 1 union all select n + 1 from r where n < 120) select n as `Session`, n from r")
                         : QString("select level as \"Session\", level as n from dual connect by level <= 120"));
            list->refreshWithParams(toQueryParams());
            waitUntil([&] { return list->rowCount(QModelIndex()) >= 120; }, 20);
            wait(500);
            const int rows = list->rowCount(QModelIndex());
            step("Lists of the shared kind (Pending Locks, Wait Chains): every row of the statement is in the list",
                 rows == 120, QString("%1 of 120 rows").arg(rows));
            delete list;
            if (sheet->hasTransaction())
                rollBack(sheet);
        }
        sheet->editor()->setModified(false);
    }

    // The Storage Manager lists the tablespaces (Oracle; it was empty: their query's
    // rows were connected from the other query, null at the time)
    if (alive && m_oracle)
    {
        toToolWidget *storage = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toStorage")
                storage = w;
        const QString readable = otherSession("select count(*) from sys.dba_tablespaces");
        if (!storage)
            step("Storage Manager: the tablespaces are listed", true, "not tested: the tool did not open");
        else if (readable.startsWith("error"))
            step("Storage Manager: the tablespaces are listed", true, "not tested: the user may not read DBA_TABLESPACES");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(storage);
            QMetaObject::invokeMethod(storage, "refresh");
            // each tablespace with its files under it: rows of both kinds
            toAssistantContext::Grid grid;
            for (int waited = 0; grid.rows.isEmpty() && waited < 10000; waited += 500)
            {
                wait(500);
                grid = toAssistantGui::readGrid(storage, 200);
            }
            bool system = false;
            for (const QStringList &row : grid.rows)
                system = system || row.value(0).trimmed() == "SYSTEM";
            step("Storage Manager: the tablespaces are listed", system && grid.rows.size() >= readable.toInt(),
                 QString("%1 rows (tablespaces and their files) for %2 tablespaces%3").arg(grid.rows.size()).arg(readable)
                 .arg(system ? QString() : QString(", SYSTEM not among them")));
        }
    }

    // The Storage Manager's dialogs: a new tablespace as its dialog writes it,
    // then the size of its file changed in the datafile dialog (issues #27
    // and #73). Only for a login that may make and drop a tablespace; the
    // tablespace is the test's own and goes again.
    if (alive && m_oracle && otherSession("select count(*) from session_privs where privilege in ('CREATE TABLESPACE', 'DROP TABLESPACE', 'ALTER DATABASE')") == "3")
    {
        toToolWidget *storage = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toStorage")
                storage = w;
        // beside a file the database has
        const QString folder = otherSession("select substr(file_name, 1, instr(file_name, '/', -1)) from sys.dba_data_files where tablespace_name = 'SYSTEM' and rownum = 1");
        if (!storage || !folder.startsWith('/'))
            step("Storage Manager: a tablespace is made by the dialog, and its file's size changed", true,
                 !storage ? QString("not tested: the tool did not open") : QString("not tested: no folder of the database's files was read (%1)").arg(folder.left(100)));
        else
        {
            const auto run = [&](const QString &sql) -> QString
            {
                try
                {
                    toConnectionSubLoan other(*m_connection);
                    other.execute(sql);
                    return QString();
                }
                catch (const QString &thrown)
                {
                    return thrown.simplified().left(200);
                }
            };
            const QString file = folder + "tora_smoke_ts01.dbf";
            run("drop tablespace TORA_SMOKE_TS including contents and datafiles");
            QStringList made, problems;
            {
                toStorageDialog dialog(QString(), storage);
                dialog.Datafile->Name->setText("tora_smoke_ts");
                dialog.Datafile->Filename->setText(file);
                dialog.Datafile->InitialSize->setValue(10 * 1024);
                for (const QString &sql : dialog.sql())
                {
                    made << sql;
                    const QString problem = run(sql);
                    if (!problem.isEmpty())
                        problems << problem;
                }
            }
            const QString sizeMade = otherSession("select bytes / 1048576 from sys.dba_data_files where tablespace_name = 'TORA_SMOKE_TS'");
            QStringList resized;
            if (sizeMade == "10")
            {
                toStorageDialog dialog(*m_connection, "TORA_SMOKE_TS", file, storage);
                dialog.Datafile->InitialSize->setValue(20 * 1024);
                for (const QString &sql : dialog.sql())
                {
                    resized << sql;
                    const QString problem = run(sql);
                    if (!problem.isEmpty())
                        problems << problem;
                }
            }
            const QString sizeAfter = otherSession("select bytes / 1048576 from sys.dba_data_files where tablespace_name = 'TORA_SMOKE_TS'");
            const QString dropped = run("drop tablespace TORA_SMOKE_TS including contents and datafiles");
            const QString left = otherSession("select count(*) from sys.dba_tablespaces where tablespace_name = 'TORA_SMOKE_TS'");
            step("Storage Manager: a tablespace is made by the dialog, and its file's size changed",
                 problems.isEmpty() && sizeMade == "10" && sizeAfter == "20" && dropped.isEmpty() && left == "0"
                 && resized.join(" ").contains("RESIZE"),
                 QString("made %1 MB by [%2]; then %3 MB by [%4]; %5; left behind: %6")
                 .arg(sizeMade, made.join("; ").left(250), sizeAfter, resized.join("; ").left(250),
                      problems.isEmpty() ? QString("no errors") : problems.join(" | "), left));
        }
    }

    // Sessions on MySQL: the list from performance_schema, and the tabs of
    // a session: the one that listed them has its statement in its history
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *sessions = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toSession")
                sessions = w;
        if (!sessions)
            step("Sessions: the list, and the tabs of a session", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(sessions);
            QMetaObject::invokeMethod(sessions, "slotRefresh");
            const bool listed = waitForRows(sessions, 20, nullptr);
            // the list, and the row of the session that read it
            QAbstractItemView *list = nullptr;
            int sidColumn = -1, statementColumn = -1;
            for (QAbstractItemView *view : sessions->findChildren<QAbstractItemView*>())
            {
                QAbstractItemModel *model = view->model();
                if (!model)
                    continue;
                for (int c = 0; c < model->columnCount(); ++c)
                {
                    const QString heading = model->headerData(c, Qt::Horizontal).toString();
                    if (heading == "SID")
                        sidColumn = c;
                    if (heading == "Statement")
                        statementColumn = c;
                }
                if (sidColumn >= 0 && statementColumn >= 0)
                {
                    list = view;
                    break;
                }
                sidColumn = statementColumn = -1;
            }
            QString sid;
            if (list)
                for (int r = 0; r < list->model()->rowCount(); ++r)
                    if (list->model()->index(r, statementColumn).data().toString().startsWith(m_pg ? "SELECT a.pid AS \"SID\"" : "SELECT p.id \"SID\""))
                    {
                        sid = list->model()->index(r, sidColumn).data().toString();
                        list->setCurrentIndex(list->model()->index(r, sidColumn));
                        break;
                    }
            // each tab: its rows, read when it comes to the front
            QStringList problems, seen;
            QTabWidget *tabs = nullptr;
            for (QTabWidget *t : sessions->findChildren<QTabWidget*>())
                for (int i = 0; i < t->count(); ++i)
                    if (t->tabText(i).remove('&') == "Current Statement")
                        tabs = t;
            // without SELECT on performance_schema there is no History, and a tab says why
            bool history = false, privileges = false;
            for (int i = 0; tabs && i < tabs->count(); ++i)
            {
                history = history || tabs->tabText(i).remove('&') == "History";
                privileges = privileges || tabs->tabText(i).remove('&') == "Privileges";
            }
            bool historyHasIt = !history;
            if (tabs && !sid.isEmpty())
                for (int i = 0; i < tabs->count(); ++i)
                {
                    const QString name = tabs->tabText(i).remove('&');
                    tabs->setCurrentIndex(i);
                    int rows = 0;
                    for (int waited = 0; waited < 3000; waited += 250)
                    {
                        wait(250);
                        if (toQuestion::open())
                        {
                            problems << name + ": a dialog came up";
                            toQuestion::open()->close();
                            break;
                        }
                        QAbstractItemView *view = qobject_cast<QAbstractItemView*>(tabs->widget(i));
                        rows = view && view->model() ? view->model()->rowCount() : 0;
                        // any column: a grid may number its rows in the first
                        if (name == "History" && view && view->model())
                            for (int r = 0; r < rows; ++r)
                                for (int c = 0; c < view->model()->columnCount(); ++c)
                                    historyHasIt = historyHasIt
                                                   || view->model()->index(r, c).data().toString().startsWith("SELECT p.id \"SID\"");
                        if (rows > 0 && (name != "History" || historyHasIt))
                            break;
                    }
                    seen << QString("%1 %2").arg(name).arg(rows);
                    if ((name == "Statistics" || name == "Connect Info" || (m_pg && name == "Current Statement")) && rows == 0)
                        problems << name + ": no rows";
                }
            // PostgreSQL keeps no statements a session ran: no History, and nothing to say about it
            step("Sessions: the list, and the tabs of a session",
                 listed && !sid.isEmpty() && tabs && historyHasIt && (history || privileges || m_pg) && problems.isEmpty(),
                 !listed ? QString("no sessions listed")
                 : sid.isEmpty() ? QString("the session that read the list is not in it")
                 : !tabs ? QString("no Current Statement tab")
                 : !history && !privileges && !m_pg ? QString("neither a History tab nor one that says why it is missing")
                 : !historyHasIt ? QString("the History of session %1 lacks the statement that listed the sessions").arg(sid)
                 : !problems.isEmpty() ? problems.join("; ")
                 : QString("session %1%2; rows: %3").arg(sid, history || m_pg ? QString() : QString(", no History tab (performance_schema off or not readable)"),
                                                         seen.join(", ")));
        }
    }

    // Sessions on Oracle: what did nothing at all: the Filter box, the
    // Previous Statement tab, the list at the Refresh interval, and
    // Disconnect, tried on a session of the test's own
    if (alive && m_oracle)
    {
        m_doing = "Sessions on Oracle";
        toToolWidget *sessions = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Sessions" && tool->canHandle(*m_connection))
                sessions = tool->createWindow();
        toResultSchema *show = sessions ? sessions->findChild<toResultSchema*>() : nullptr;
        QAbstractItemView *list = nullptr;
        int sidColumn = -1, serialColumn = -1;
        QString mine;   // "sid,serial#" of the session to end
        if (!sessions || !show)
            step("Sessions on Oracle: the list", false, "the tool did not open");
        else
        {
            toConnectionSubLoan victim(*m_connection);
            try
            {
                toQuery marker(victim, "select 'tora smoke previous statement' from dual", toQueryParams());
                marker.eof();
                toQuery who(victim, "select sid || ',' || serial# from v$session where sid = sys_context('userenv', 'sid')", toQueryParams());
                if (!who.eof())
                    mine = (QString)who.readValue();
            }
            catch (const QString &problem)
            {
                mine = QString();
            }
            toWorkSpaceSingle::Instance().setCurrentTool(sessions);
            // "All": the second session is idle, which "Only active users" leaves out
            waitUntil([&] { return show->findText("All") >= 0; }, 20);
            show->setCurrentIndex(show->findText("All"));
            QMetaObject::invokeMethod(sessions, "slotRefresh");
            const auto findList = [&]
            {
                list = nullptr;
                for (QAbstractItemView *view : sessions->findChildren<QAbstractItemView*>())
                {
                    QAbstractItemModel *model = view->model();
                    sidColumn = serialColumn = -1;
                    for (int c = 0; model && c < model->columnCount(); ++c)
                    {
                        const QString heading = model->headerData(c, Qt::Horizontal).toString();
                        if (heading == "SID")
                            sidColumn = c;
                        if (heading == "Serial#")
                            serialColumn = c;
                    }
                    if (sidColumn >= 0 && serialColumn >= 0)
                    {
                        list = view;
                        return;
                    }
                }
            };
            const auto rowOfMine = [&]
            {
                findList();
                for (int r = 0; list && r < list->model()->rowCount(); ++r)
                    if (list->model()->index(r, sidColumn).data().toString() + ',' + list->model()->index(r, serialColumn).data().toString() == mine)
                        return r;
                return -1;
            };
            // (a reading of the list that was under way is not started again: asked for until the list is of "All")
            for (int attempt = 0; attempt < 6 && !waitUntil([&] { return rowOfMine() >= 0; }, 6); ++attempt)
                QMetaObject::invokeMethod(sessions, "slotRefresh");
            const int row = rowOfMine();
            step("Sessions on Oracle: the list, with the test's own second session", !mine.isEmpty() && row >= 0,
                 mine.isEmpty() ? QString("the session could not say which it is (V$SESSION not readable?)")
                 : QString("session %1 %2").arg(mine, row >= 0 ? "listed" : "not in the list"));
            auto *table = qobject_cast<QTableView*>(list);
            if (row >= 0 && table)
            {
                // the Filter box: a text no row holds hides them all; none shows them all
                QLineEdit *filter = sessions->findChild<QLineEdit*>("sessionFilter");
                const auto shown = [&]
                {
                    int n = 0;
                    for (int r = 0; r < table->model()->rowCount(); ++r)
                        n += table->isRowHidden(r) ? 0 : 1;
                    return n;
                };
                // the statement behind Pending Locks: it took a minute and more on a
                // database without statistics on the fixed tables
                {
                    QElapsedTimer took;
                    took.start();
                    QString problem;
                    try
                    {
                        toConnectionSubLoan other(*m_connection);
                        toQuery locks(other, toSQL::string("toResultLock:Locks", *m_connection), toQueryParams() << mine.section(',', 0, 0));
                        while (!locks.eof())
                            locks.readValue();
                    }
                    catch (const QString &said)
                    {
                        problem = said;
                    }
                    step("Sessions on Oracle: the pending locks of a session are answered within ten seconds",
                         problem.isEmpty() && took.elapsed() < 10000,
                         problem.isEmpty() ? QString("%1 ms").arg(took.elapsed()) : problem);
                }
                // every session is in the list, not the first rows fetched (50); over
                // a slow line the later rows come after the first ones are shown
                const int there = otherSession("select count(*) from v$session").toInt();
                waitUntil([&] { return shown() >= there - 5; }, 20);
                const int all = shown();
                step("Sessions on Oracle: the list holds every session with \"All\"", there <= 50 ? all >= there - 3 : all > 50 && all >= there - 5,
                     QString("%1 rows listed, %2 sessions in V$SESSION").arg(all).arg(there));
                if (filter)
                    filter->setText("zz no such session zz");
                const int none = shown();
                if (filter)
                    filter->setText(mine.section(',', 1));   // the serial number of the session: its row at least
                const int some = shown();
                const bool mineShown = !table->isRowHidden(row);
                if (filter)
                    filter->clear();
                step("Sessions on Oracle: the Filter box hides the rows without its text", filter && all > 0 && none == 0 && some >= 1 && some <= all && mineShown && shown() == all,
                     QString("%1 rows; with a text none holds %2; with the serial number of a session %3 (its own row %4); cleared %5")
                     .arg(all).arg(none).arg(some).arg(mineShown ? "shown" : "hidden").arg(shown()));

                // Previous Statement: the statement the session ran before, not an empty tab
                table->clearSelection();
                table->selectionModel()->setCurrentIndex(table->model()->index(row, sidColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                QTabWidget *tabs = nullptr;
                int previous = -1;
                for (QTabWidget *t : sessions->findChildren<QTabWidget*>())
                    for (int i = 0; i < t->count(); ++i)
                        if (t->tabText(i).remove('&') == "Previous Statement")
                        {
                            tabs = t;
                            previous = i;
                        }
                QString text;
                if (tabs)
                {
                    tabs->setCurrentIndex(previous);
                    waitUntil([&]
                    {
                        for (QsciScintilla *editor : tabs->widget(previous)->findChildren<QsciScintilla*>())
                            if (!editor->text().trimmed().isEmpty())
                                text = editor->text().trimmed();
                        return !text.isEmpty();
                    }, 20);
                }
                step("Sessions on Oracle: Previous Statement shows the statement the session ran before", text.contains("v$session", Qt::CaseInsensitive),
                     tabs ? QString("the tab holds: %1").arg(text.left(120).simplified()) : QString("no such tab"));
                {
                    // issue #41: by the address of the cursor (V$SESSION.PREV_SQL_ADDR), and the list shows the SQL ID
                    toSGAStatement *pane = tabs ? qobject_cast<toSGAStatement*>(tabs->widget(previous)) : nullptr;
                    bool sqlIdShown = false;
                    for (int c = 0; c < table->model()->columnCount(); ++c)
                        if (table->model()->headerData(c, Qt::Horizontal).toString().compare("SQL ID", Qt::CaseInsensitive) == 0 && !table->isColumnHidden(c))
                            sqlIdShown = true;
                    step("Sessions on Oracle: the previous statement is looked up by its cursor's address, and the list has a SQL ID column (issue #41)",
                         pane && pane->cursor().Address.size() >= 8 && !pane->cursor().SqlId.isEmpty() && sqlIdShown,
                         pane ? QString("SQL ID %1, child %2, address [%3]; SQL ID column %4").arg(pane->cursor().SqlId, pane->cursor().Child, pane->cursor().Address, sqlIdShown ? "shown" : "not shown")
                              : QString("no statement pane on that tab"));
                }

                // Open Cursors: a cursor chosen in the list shows its statement beside it (issue #91)
                {
                    int cursorsTab = -1;
                    for (int i = 0; tabs && i < tabs->count(); ++i)
                        if (tabs->tabText(i).remove('&') == "Open Cursors")
                            cursorsTab = i;
                    QString statement, chosen;
                    int cursors = 0;
                    if (cursorsTab >= 0)
                    {
                        tabs->setCurrentIndex(cursorsTab);
                        QTableView *open = nullptr;
                        waitUntil([&]
                        {
                            for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                                if (view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() >= 4)
                                    open = view;
                            return open != nullptr;
                        }, 20);
                        if (open)
                        {
                            cursors = open->model()->rowCount();
                            chosen = open->model()->index(0, 1).data().toString().left(60).simplified();
                            // (the list is read once more after the tab comes to the front, which lets go of a selection)
                            wait(2500);
                            open->selectionModel()->setCurrentIndex(open->model()->index(0, 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                            const auto shown = [&]
                            {
                                for (QsciScintilla *editor : tabs->widget(cursorsTab)->findChildren<QsciScintilla*>())
                                    if (!editor->text().trimmed().isEmpty())
                                        statement = editor->text().trimmed();
                                return !statement.isEmpty();
                            };
                            waitUntil(shown, 20);
                        }
                    }
                    step("Sessions on Oracle: a cursor chosen under Open Cursors shows its statement", cursors > 0 && !statement.isEmpty(),
                         cursorsTab < 0 ? QString("no such tab") : QString("%1 cursors; chosen: %2; beside it: %3").arg(cursors).arg(chosen, statement.left(80).simplified()));
                    // the cursor stays chosen when the list is read anew (the
                    // session's tabs are refreshed): it was let go each time
                    if (cursors > 0 && !statement.isEmpty())
                    {
                        QTableView *open = nullptr;
                        for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                            if (view->model() && view->model()->columnCount() >= 4)
                                open = view;
                        const QString before = open && open->currentIndex().isValid()
                                               ? open->model()->index(open->currentIndex().row(), 1).data().toString() : QString();
                        QMetaObject::invokeMethod(sessions, "slotRefreshTabs");
                        wait(3000);
                        waitIdle(sessions, 10);
                        QString after;
                        waitUntil([&]
                        {
                            after = open && open->selectionModel() && open->selectionModel()->hasSelection()
                                    ? open->model()->index(open->selectionModel()->selectedIndexes().first().row(), 1).data().toString() : QString();
                            return !after.isEmpty();
                        }, 10);
                        int there = 0;
                        for (int r = 0; open && r < open->model()->rowCount(); ++r)
                            if (open->model()->index(r, 1).data().toString() == before)
                                ++there;
                        step("Sessions on Oracle: the cursor chosen stays chosen when the list of open cursors is read anew",
                             !before.isEmpty() && after == before,
                             QString("before [%1], after [%2]; %3 rows after, %4 with that text").arg(before.left(50).simplified(), after.left(50).simplified())
                             .arg(open ? open->model()->rowCount() : -1).arg(there));
                    }
                    // issue #41: the statement beside the list is looked up by the
                    // address of the cursor as well, since SQL ID and child number
                    // are not a key of V$SQL; and each open cursor is one row
                    if (cursors > 0 && !statement.isEmpty())
                    {
                        QTableView *open = nullptr;
                        for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                            if (view->model() && view->model()->columnCount() >= 4 && !qobject_cast<QTreeView*>(view))
                                open = view;
                        toSGAStatement *pane = tabs->widget(cursorsTab)->findChild<toSGAStatement*>();
                        const auto text = [&]
                        {
                            QString found;
                            for (QsciScintilla *editor : tabs->widget(cursorsTab)->findChildren<QsciScintilla*>())
                                if (!editor->text().trimmed().isEmpty())
                                    found = editor->text().trimmed();
                            return found;
                        };
                        const toSqlCursor real = pane ? pane->cursor() : toSqlCursor();
                        QString other = "?", again;
                        if (pane && !real.Address.isEmpty())
                        {
                            // the same SQL ID and child number at an address no cursor has: nothing to show
                            pane->changeAddress(toSqlCursor(real.SqlId, real.Child, "00000000000000A1"));
                            waitUntil([&] { return text().isEmpty(); }, 10);
                            other = text();
                            pane->changeAddress(real);
                            waitUntil([&] { return !text().isEmpty(); }, 10);
                            again = text();
                        }
                        step("Sessions on Oracle: the statement of a cursor is looked up by the cursor's address too (issue #41)",
                             pane && real.Address.size() >= 8 && !real.SqlId.isEmpty() && other.isEmpty() && !again.isEmpty(),
                             QString("SQL ID %1, child %2, address %3; at another address: [%4]; at its own: [%5]")
                             .arg(real.SqlId, real.Child, real.Address, other.left(40).simplified(), again.left(40).simplified()));
                        // one row for each open cursor: V$OPEN_CURSOR's own count for the session
                        int visibleId = -1;
                        for (int c = 0; open && c < open->model()->columnCount(); ++c)
                            if (open->model()->headerData(c, Qt::Horizontal).toString().compare("SQL ID", Qt::CaseInsensitive) == 0 && !open->isColumnHidden(c))
                                visibleId = c;
                        QString counted = "?";
                        try
                        {
                            toConnectionSubLoan loan(*m_connection);
                            toQuery q(loan, QString("SELECT COUNT(*) FROM v$open_cursor WHERE sid = %1").arg(mine.section(',', 0, 0)), toQueryParams());
                            counted = q.eof() ? QString("?") : (QString) q.readValue();
                        }
                        catch (const QString &error) { counted = error; }
                        const int listed = open ? open->model()->rowCount() : -1;
                        step("Sessions on Oracle: Open Cursors lists each open cursor once, with its SQL ID (issue #41)",
                             visibleId >= 0 && counted.toInt() > 0 && qAbs(listed - counted.toInt()) <= 3,
                             QString("%1 rows listed, V$OPEN_CURSOR holds %2 for the session; SQL ID column %3").arg(listed).arg(counted)
                             .arg(visibleId >= 0 ? "shown" : "not shown"));
                    }
                    // and its plan, as a tree, on the tab beside the statement
                    if (cursorsTab >= 0 && !statement.isEmpty())
                    {
                        QString planTold = "no Execution plan tab";
                        int planShown = -1;
                        for (QTabWidget *beside : tabs->widget(cursorsTab)->findChildren<QTabWidget*>())
                            for (int i = 0; i < beside->count(); ++i)
                                if (beside->tabText(i).remove('&') == "Execution plan")
                                {
                                    beside->setCurrentIndex(i);
                                    QTreeView *tree = beside->widget(i)->findChild<QTreeView*>();
                                    // the operations the tree shows, at every depth
                                    QStringList operations;
                                    const std::function<void(const QModelIndex &)> walk = [&](const QModelIndex &parent)
                                    {
                                        for (int row = 0; tree && tree->model() && row < tree->model()->rowCount(parent); ++row)
                                        {
                                            const QModelIndex each = tree->model()->index(row, 0, parent);
                                            if (!each.data().toString().trimmed().isEmpty())
                                                operations << each.data().toString().trimmed();
                                            walk(each);
                                        }
                                    };
                                    // cursors chosen one right after another, the plan in front:
                                    // the tree shows the plan of the last, and of one chosen after
                                    QTableView *open = nullptr;
                                    for (QTableView *view : tabs->widget(cursorsTab)->findChildren<QTableView*>())
                                        if (view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() >= 4 && !qobject_cast<QTreeView*>(view))
                                            open = view;
                                    int burstShown = -1, slowShown = -1;
                                    // (the cursors that have a plan: queries and DML with a child
                                    // number; the list holds PL/SQL blocks and cursors whose child
                                    // has left the shared pool as well)
                                    QList<int> withPlan;
                                    for (int r = 0, child = -1; open && r < open->model()->rowCount(); ++r)
                                    {
                                        for (int c = 0; child < 0 && c < open->model()->columnCount(); ++c)
                                            if (open->model()->headerData(c, Qt::Horizontal).toString().toLower().remove(' ').remove('_') == "childnumber")
                                                child = c;
                                        const QString word = open->model()->index(r, 1).data().toString().trimmed().section(QRegularExpression("\\s"), 0, 0).toLower();
                                        if (child >= 0 && !open->model()->index(r, child).data().toString().trimmed().isEmpty()
                                                && open->model()->index(r, child).data().toString() != "{null}"
                                                && (word == "select" || word == "with" || word == "insert" || word == "update" || word == "delete" || word == "merge"))
                                            withPlan << r;
                                    }
                                    // (the first row may be a PL/SQL block, which has no plan: one that has is chosen)
                                    if (open && !withPlan.isEmpty())
                                    {
                                        open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.first(), 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                        wait(300);
                                    }
                                    waitUntil([&] { operations.clear(); walk(tree ? tree->rootIndex() : QModelIndex()); return operations.join(" ").contains("STATEMENT"); }, 15);
                                    planShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                    planTold = QString("%1 operations in the tree: %2").arg(operations.size()).arg(operations.join(" / ").left(120));
                                    if (open && planShown > 0 && !withPlan.isEmpty())
                                    {
                                        const int rows = withPlan.size();
                                        for (int n = 0; n < 8; ++n)
                                        {
                                            open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.at((n * 3 + 1) % rows), 1),
                                                                                    QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                            wait(60);
                                        }
                                        waitUntil([&] { operations.clear(); walk(tree->rootIndex()); return operations.join(" ").contains("STATEMENT"); }, 20);
                                        burstShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                        wait(1500);
                                        open->selectionModel()->setCurrentIndex(open->model()->index(withPlan.at(2 % rows), 1), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                        wait(500);
                                        waitUntil([&] { operations.clear(); walk(tree->rootIndex()); return operations.join(" ").contains("STATEMENT"); }, 20);
                                        slowShown = operations.join(" ").contains("STATEMENT") ? int(operations.size()) : 0;
                                        planTold += QString("; after eight quick choices %1 operations; after one more %2").arg(burstShown).arg(slowShown);
                                        if (burstShown <= 0 || slowShown <= 0)
                                            planShown = 0;
                                    }
                                    beside->setCurrentIndex(0);
                                }
                        step("Sessions on Oracle: a cursor chosen under Open Cursors shows its plan as a tree", planShown > 0, planTold);
                    }
                }

                // Every tab of a session reads without an error, as the statements
                // are written for this database: with TORA_TEST_FORCE_CLUSTER their
                // cluster forms (GV$ views, with the instance), which a database of
                // one instance runs as well. Not a test on a cluster.
                {
                    const bool forced = qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER");
                    int instColumn = -1;
                    for (int c = 0; c < table->model()->columnCount(); ++c)
                        if (table->model()->headerData(c, Qt::Horizontal).toString() == "Inst")
                            instColumn = c;
                    const QString instance = instColumn < 0 ? QString() : table->model()->index(row, instColumn).data().toString();
                    QStringList read, wrong;
                    for (const QString &name : { "Connect Info", "Transaction", "Accessing", "Locked Objects", "Open Cursors", "Statistics",
                                                 "Wait events", "Pending Locks", "Long ops", "Current Statement", "Previous Statement" })
                        for (int i = 0; tabs && i < tabs->count(); ++i)
                            if (tabs->tabText(i).remove('&') == name)
                            {
                                if (m_window && m_window->statusBar())
                                    m_window->statusBar()->clearMessage();
                                tabs->setCurrentIndex(i);
                                wait(700);
                                waitIdle(sessions, 20);
                                const QString said = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
                                if (said.contains("ORA-") || said.contains("reads the instance"))
                                    wrong << QString("%1: %2").arg(name, said.left(120));
                                read << name;
                            }
                    look("Sessions on Oracle: the tabs of a session");
                    step(forced ? "Sessions on Oracle, statements for a cluster: every tab of a session reads without an error, the session with its instance"
                                : "Sessions on Oracle: every tab of a session reads without an error",
                         read.size() >= 9 && wrong.isEmpty() && (forced ? !instance.isEmpty() : instColumn < 0),
                         QString("%1 tabs read; %2; instance column: %3").arg(read.size()).arg(wrong.isEmpty() ? QString("no error") : wrong.join(" | "),
                                 instColumn < 0 ? QString("none") : "\"" + instance + "\""));

                    // the marks of a statement, and what ends a session of a cluster
                    const QString written = "select 1 from v$session /*g*/ a, v$parameter p\n where a.sid = :f1<int>\n--rac and a.inst_id = :inst<char[10],in>\n order by 1";
                    const QString one = toOracleCluster::sql(written, false), many = toOracleCluster::sql(written, true);
                    QMap<QString, QString> who;
                    who["SID"] = "12"; who["SERIAL"] = "345"; who["IMMEDIAT"] = "false";
                    const QString plain = toSession::sessionKillProcOracle(ToConfiguration::Session::Kill, who);
                    who["INST_ID"] = "2";
                    const QString named = toSession::sessionKillProcOracle(ToConfiguration::Session::Kill, who);
                    const QString instead = toSession::sessionKillProcOracle(ToConfiguration::Session::Disconnect, who);
                    const bool killProc = toConfigurationNewSingle::Instance().option(ToConfiguration::Session::KillProcUseKillProcBool).toBool();
                    step("Oracle cluster: a statement's marks give its text for one instance and for a cluster; a session of a cluster is ended by its instance",
                         !one.contains("rac") && !one.contains("/*g*/") && !one.contains(":inst") && one.contains("from v$session a, v$parameter p")
                         && many.contains("from gv$session /*g*/ a, v$parameter p") && many.contains("and a.inst_id = :inst<char[10],in>") && !many.contains("--rac")
                         && toOracleCluster::planFilter("2", "77mtwmnd4c4pk", "0") == "inst_id = 2 AND sql_id = '77mtwmnd4c4pk' AND child_number = 0"
                         && toOracleCluster::planFilter("2", "x' or 1=1 --", "0").isEmpty() && toOracleCluster::planFilter("2 or 1=1", "77mtwmnd4c4pk", "0").isEmpty()
                         && toOracleCluster::withInstance("select 1 from v$sql_monitor\n where sql_id = :a<char[16],in>", "v$sql_monitor", " and inst_id = :inst<char[10],in>")
                                .contains("from gv$sql_monitor")
                         && toOracleCluster::withInstance("select 1 from my_view where sql_id = :a<char[16],in>", "v$sql_monitor", " and inst_id = :i<int>").isEmpty()
                         && (killProc || (plain.contains("KILL SESSION '12,345'") && named.contains("KILL SESSION '12,345,@2'")
                                          && instead.contains("KILL SESSION '12,345,@2' IMMEDIATE") && !instead.contains("DISCONNECT"))),
                         QString("one instance: %1 || cluster: %2 || %3 || %4 || %5").arg(one.simplified(), many.simplified(), plain.simplified(), named.simplified(), instead.simplified()));

                    // the plan text of a cursor of another instance comes from
                    // DBMS_XPLAN.DISPLAY over GV$SQL_PLAN_STATISTICS_ALL: asked here
                    // for a cursor of this instance, the only one there is
                    QString planText = "no cursor with a plan found";
                    try
                    {
                        toConnectionSubLoan loan(*m_connection);
                        toQuery pick(loan, QString("SELECT inst_id, sql_id, child_number FROM gv$sql_plan WHERE id = 1 AND operation = 'FAST DUAL' AND ROWNUM = 1"), toQueryParams());
                        if (!pick.eof())
                        {
                            const QString inst = (QString) pick.readValue(), id = (QString) pick.readValue(), child = (QString) pick.readValue();
                            const QString filter = toOracleCluster::planFilter(inst, id, child);
                            toQuery plan(loan, QString("SELECT * FROM TABLE(DBMS_XPLAN.DISPLAY(table_name => 'gv$sql_plan_statistics_all', statement_id => NULL,"
                                                       " filter_preds => :filter<char[200],in>, format => :format<char[20],in>))"),
                                         toQueryParams() << filter << QString("TYPICAL"));
                            planText.clear();
                            while (!plan.eof())
                                planText += (QString) plan.readValue() + "\n";
                        }
                    }
                    catch (const QString &error) { planText = error; }
                    step("Oracle cluster: the plan text of a cursor named by its instance, from DBMS_XPLAN.DISPLAY over GV$SQL_PLAN_STATISTICS_ALL",
                         planText.contains("FAST DUAL") && planText.contains("Plan hash value"), planText.left(200).simplified());
                }

                // the Refresh interval reads the list again, not only the tabs
                int reads = 0;
                const QMetaObject::Connection counting = connect(table->model(), &QAbstractItemModel::modelReset, this, [&reads] { ++reads; });
                const QMetaObject::Connection counting2 = connect(table->model(), &QAbstractItemModel::rowsInserted, this, [&reads] { ++reads; });
                toRefreshCombo *interval = sessions->findChild<toRefreshCombo*>();
                if (interval)
                    interval->setRefreshInterval("2 seconds");
                waitUntil([&] { return reads > 0; }, 10);
                if (interval)
                    interval->setRefreshInterval("None");
                disconnect(counting);
                disconnect(counting2);
                step("Sessions on Oracle: the Refresh interval reads the session list again", interval && reads > 0,
                     interval ? QString("the list changed %1 times in the interval").arg(reads) : QString("no Refresh list"));
                // Another connection of TOra closes: the list is read again
                // (it kept the closed connection's sessions)
                {
                    wait(1500);
                    toConnection *other = nullptr;
                    QString why;
                    try
                    {
                        toConnectionOptions second = m_connection->connectionOptions();
                        second.color = "#010203";   // the same login twice: told apart by this
                        other = new toConnection(second);
                        toConnectionRegistrySing::Instance().addConnection(other);
                    }
                    catch (const QString &error)
                    {
                        why = error;
                        other = nullptr;
                    }
                    wait(3000);
                    int reread = 0;
                    const QMetaObject::Connection a = connect(table->model(), &QAbstractItemModel::modelReset, this, [&reread] { ++reread; });
                    const QMetaObject::Connection b = connect(table->model(), &QAbstractItemModel::rowsInserted, this, [&reread] { ++reread; });
                    if (other)
                        toConnectionRegistrySing::Instance().removeConnection(other);
                    waitUntil([&] { return reread > 0; }, 8);
                    disconnect(a);
                    disconnect(b);
                    step("Sessions on Oracle: the list is read again when another connection of TOra closes", other && reread > 0,
                         other ? QString("the list changed %1 times after the close").arg(reread) : QString("no second connection: %1").arg(why));
                    toWorkSpaceSingle::Instance().setCurrentTool(sessions);
                    wait(1000);
                }
                wait(1500);

                // Disconnect: the test's own second session, where the login may (ALTER SYSTEM)
                if (otherSession("select count(*) from session_privs where privilege = 'ALTER SYSTEM'") != "1")
                    step("Sessions on Oracle: Disconnect skipped", true, "the login has no ALTER SYSTEM");
                else
                {
                    waitUntil([&] { return rowOfMine() >= 0; }, 20);
                    const int now = rowOfMine();
                    table = qobject_cast<QTableView*>(list);
                    QString state = "not in the list";
                    if (now >= 0 && table)
                    {
                        table->clearSelection();
                        table->selectionModel()->setCurrentIndex(table->model()->index(now, sidColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                        QMetaObject::invokeMethod(sessions, "disconnectSelected", Q_ARG(bool, false));
                        const QString ask = QString("select max(status) from v$session where sid = %1 and serial# = %2").arg(mine.section(',', 0, 0), mine.section(',', 1));
                        waitUntil([&] { state = otherSession(ask); return state != "INACTIVE" && state != "ACTIVE"; }, 15);
                    }
                    // gone from V$SESSION, or marked until its next call
                    step("Sessions on Oracle: Disconnect ends the selected session", state == "KILLED" || state.isEmpty() || state == "(none)" || state == "{null}",
                         QString("session %1 is now: %2").arg(mine, state.isEmpty() ? QString("gone") : state));
                }
            }
            // ended or not, this session is not for the pool again
            victim->setBroken();
        }
        // A cluster statement that fails (TOra's, known by its mark): shown to
        // nobody, the connection reads the V$ views from then on, the log
        // says why, and Session Manager reads its list again without the
        // instance. Last of the cluster steps: it ends them for this run.
        if (sessions && qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER") && toOracleCluster::is(*m_connection))
        {
            bool errored = false, ended = false;
            auto *query = new toEventQuery(sessions, *m_connection, QString("select count(*) from gv$tora_no_such_view /*g*/"), toQueryParams(), toEventQuery::READ_ALL);
            connect(query, &toEventQuery::error, this, [&errored](toEventQuery *, const toConnection::exception &) { errored = true; });
            connect(query, &toEventQuery::done, this, [&ended](toEventQuery *, unsigned long) { ended = true; });
            // (a statement of the user's with a GV$ view is none of this: its error is its own)
            bool usersErrored = false, usersEnded = false;
            auto *users = new toEventQuery(sessions, *m_connection, QString("select count(*) from gv$tora_no_such_view"), toQueryParams(), toEventQuery::READ_ALL);
            connect(users, &toEventQuery::error, this, [&usersErrored](toEventQuery *, const toConnection::exception &) { usersErrored = true; });
            connect(users, &toEventQuery::done, this, [&usersEnded](toEventQuery *, unsigned long) { usersEnded = true; });
            users->start();
            waitUntil([&] { return usersErrored || usersEnded; }, 20);
            const bool stillCluster = toOracleCluster::is(*m_connection);
            query->start();
            waitUntil([&] { return errored || ended; }, 20);
            wait(4000);
            waitIdle(sessions, 20);
            bool instShown = false;
            int rows = 0;
            for (QTableView *view : sessions->findChildren<QTableView*>())
                if (view->model() && view->model()->rowCount() > rows)
                {
                    rows = view->model()->rowCount();
                    instShown = false;
                    for (int c = 0; c < view->model()->columnCount(); ++c)
                        if (view->model()->headerData(c, Qt::Horizontal).toString() == "Inst")
                            instShown = true;
                }
            QString said;
            for (const QString &line : toLog::instance().lines())
                if (line.contains("a statement on the GV$ views failed"))
                    said = line;
            step("Oracle cluster: a cluster statement that fails is shown to nobody, the connection reads the V$ views from then on and the log says why",
                 ended && !errored && usersErrored && stillCluster && !toOracleCluster::is(*m_connection) && toOracleCluster::gaveUp(*m_connection)
                 && !said.isEmpty() && rows > 0 && !instShown,
                 QString("TOra's statement: %1; a user's GV$ statement: %2, cluster statements after it %3; after TOra's: %4; list: %5 rows, Inst column %6; log: %7")
                 .arg(errored ? "ERROR SHOWN" : ended ? "ended quietly" : "no end", usersErrored ? "its own error" : "NO ERROR", stillCluster ? "still on" : "OFF",
                      toOracleCluster::is(*m_connection) ? "STILL ON" : "off").arg(rows).arg(instShown ? "STILL SHOWN" : "gone").arg(said.left(200)));
        }
        if (sessions)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(sessions);
            wait(500);
        }
    }

    // Preferences, Tools: which tools are on is a check box each. It was the
    // highlight of the row, so a click on a row to look at it switched the
    // tool off at the next start.
    if (alive)
    {
        const QVariant toolsBefore = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap);
        const QVariant defaultBefore = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool);
        toToolSetting *page = new toToolSetting(nullptr);
        QTreeWidget *tools = page->findChild<QTreeWidget*>("Enabled");
        bool boxes = tools && tools->topLevelItemCount() > 5 && tools->selectionMode() == QAbstractItemView::NoSelection;
        QString switched, key;
        int ticked = 0;
        if (tools)
        {
            for (int i = 0; i < tools->topLevelItemCount(); ++i)
            {
                QTreeWidgetItem *item = tools->topLevelItem(i);
                boxes = boxes && (item->flags() & Qt::ItemIsUserCheckable) && !(item->flags() & Qt::ItemIsSelectable);
                if (item->checkState(0) == Qt::Checked)
                    ++ticked;
            }
            // a click on a row changes nothing; unticking its box switches the tool off
            tools->setCurrentItem(tools->topLevelItem(0));
            page->saveSetting();
        }
        const bool clickKept = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap) == toolsBefore;
        // the tool that opens with a connection: the saved one is shown, Ok
        // saves it again, and it comes back after its tool was off and on
        QComboBox *chosen = page->findChild<QComboBox*>("DefaultTool");
        QString savedName, shownAtOpen = chosen ? chosen->currentText() : QString();
        QTreeWidgetItem *savedItem = nullptr;
        for (int i = 0; tools && i < tools->topLevelItemCount(); ++i)
            if (tools->topLevelItem(i)->text(2) == defaultBefore.toString())
                savedItem = tools->topLevelItem(i);
        if (savedItem)
            savedName = savedItem->text(0);
        const bool defaultKept = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::DefaultTool) == defaultBefore;
        bool cameBack = false;
        if (savedItem && chosen && savedItem->checkState(0) == Qt::Checked)
        {
            savedItem->setCheckState(0, Qt::Unchecked);
            const bool gone = chosen->findText(savedName) < 0;
            savedItem->setCheckState(0, Qt::Checked);
            cameBack = gone && chosen->currentText() == savedName;
        }
        const bool defaultRight = !savedName.isEmpty() && shownAtOpen == savedName && defaultKept && cameBack;
        if (tools && tools->topLevelItemCount())
        {
            QTreeWidgetItem *last = tools->topLevelItem(tools->topLevelItemCount() - 1);
            switched = last->text(0);
            key = last->text(2);
            last->setCheckState(0, Qt::Unchecked);
            page->saveSetting();
        }
        const bool off = !key.isEmpty() && !toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ToolsMap).toMap().value(key).toBool();
        // the list of default tools follows the boxes
        const QComboBox *defaults = page->findChild<QComboBox*>("DefaultTool");
        const bool followed = defaults && defaults->findText(switched) < 0 && defaults->count() == ticked - 1;
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ToolsMap, toolsBefore);
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::DefaultTool, defaultBefore);
        delete page;
        step("Preferences, Tools: each tool has a check box; a click on a row switches nothing, the box does",
             boxes && clickKept && off && followed && defaultRight,
             QString("check boxes %1, %2 ticked; after a click on a row the saved tools are %3; \"%4\" unticked is saved %5; default tool list %6; "
                     "default tool saved \"%7\", shown \"%8\", after Ok %9, after its tool was off and on %10")
             .arg(boxes ? "yes" : "NO").arg(ticked).arg(clickKept ? "unchanged" : "CHANGED", switched, off ? "off" : "STILL ON", followed ? "follows" : "DOES NOT FOLLOW")
             .arg(savedName, shownAtOpen, defaultKept ? "unchanged" : "CHANGED", cameBack ? "chosen again" : "NOT CHOSEN"));
    }

    // Four more settings that were taken and never kept (setOption() dropped
    // any type it had no version for): the template files, the additional
    // help files, the way to end a session, the browser's filter type.
    if (alive)
    {
        toConfiguration &conf = toConfigurationNewSingle::Instance();
        // template files
        const QVariant templatesBefore = conf.option(ToConfiguration::Template::TemplateMap);
        bool templateKept = false;
        {
            toTemplateSetting page(nullptr, nullptr);
            new toTreeWidgetItem(page.FileList, QString("Smoke templates"), QString("/tmp/tora-smoke.tpl"));
            page.saveSetting();
            templateKept = conf.option(ToConfiguration::Template::TemplateMap).toMap().value("Smoke templates").toString() == "/tmp/tora-smoke.tpl";
        }
        conf.setOption(ToConfiguration::Template::TemplateMap, templatesBefore);
        // additional help
        const QVariant helpBefore = conf.option(ToConfiguration::Help::AdditionalHelpMap);
        bool helpKept = false;
        {
            toHelpSetting page(nullptr, nullptr);
            new toTreeWidgetItem(page.FileList, QString("Smoke manual"), QString("/tmp/tora-smoke/toc.html"));
            page.saveSetting();
            helpKept = conf.option(ToConfiguration::Help::AdditionalHelpMap).toMap().value("Smoke manual").toString() == "/tmp/tora-smoke/toc.html";
        }
        conf.setOption(ToConfiguration::Help::AdditionalHelpMap, helpBefore);
        // the way to end a session: the dialog's choice is the next dialog's
        const QVariant killBefore = conf.option(ToConfiguration::Session::KillSessionModeInt);
        bool killKept = false;
        {
            QStandardItemModel none(0, 3);
            QTableView list;
            list.setModel(&none);
            conf.setOption(ToConfiguration::Session::KillSessionModeInt, (int)ToConfiguration::Session::KillImmediate);
            {
                toSessionDisconnect first(&list, 0, 1, -1);
                emit first.KillRdio->pressed();
            }
            const int saved = conf.option(ToConfiguration::Session::KillSessionModeInt).toInt();
            toSessionDisconnect second(&list, 0, 1, -1);
            killKept = saved == ToConfiguration::Session::Kill && second.KillRdio->isChecked();
        }
        conf.setOption(ToConfiguration::Session::KillSessionModeInt, killBefore);
        // the browser's object list filter: its kind is kept with its text
        const QVariant typeBefore = conf.option(ToConfiguration::Browser::FilterType);
        const QVariant textBefore = conf.option(ToConfiguration::Browser::FilterText);
        QString filterSays = "no Schema Browser";
        bool filterKept = false;
        {
            // the browser that is open (there is one for a connection, and
            // the steps after this use it), or one of this step's own
            toBrowser *browser = nullptr;
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                if (toBrowser *found = qobject_cast<toBrowser*>(window))
                    browser = found;
            const bool own = !browser;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !browser && tool->canHandle(*m_connection))
                    browser = qobject_cast<toBrowser*>(tool->createWindow());
            QAction *define = nullptr, *clear = nullptr;
            if (browser)
                for (QAction *act : browser->findChildren<QAction*>())
                {
                    if (act->text() == "&Object list filter...")
                        define = act;
                    else if (act->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_H))
                        clear = act;
                }
            if (browser && define && clear)
            {
                waitIdle(browser, 30);
                const QString before = m_doing;
                m_doing = "browser filter dialog";
                bool answered = false;
                QTimer answer;
                connect(&answer, &QTimer::timeout, this, [&]()
                {
                    QDialog *dialog = qobject_cast<QDialog*>(toQuestion::open());
                    if (!dialog || answered)
                        return;
                    QRadioButton *starts = dialog->findChild<QRadioButton*>("StartWith");
                    QLineEdit *text = dialog->findChild<QLineEdit*>("String");
                    if (!starts || !text)
                        return;
                    answered = true;
                    starts->setChecked(true);
                    text->setText("TORA_SMOKE_NO_SUCH");
                    dialog->accept();
                });
                // the funnel is lit while there is a filter, and only then:
                // a browser opened with "no filter" kept had it lit
                const bool litAtFirst = define->isChecked();
                answer.start(100);
                define->trigger();
                answer.stop();
                const bool litWith = define->isChecked();
                const int kind = conf.option(ToConfiguration::Browser::FilterType).toInt();
                const QString text = conf.option(ToConfiguration::Browser::FilterText).toString();
                waitIdle(browser, 30);
                clear->trigger();
                waitIdle(browser, 30);
                const int cleared = conf.option(ToConfiguration::Browser::FilterType).toInt();
                m_doing = before;
                const bool litAfter = define->isChecked();
                filterKept = answered && kind == 1 && text == "TORA_SMOKE_NO_SUCH" && cleared == 0
                             && (typeBefore.toInt() != 0 || !litAtFirst) && litWith && !litAfter;
                filterSays = QString("dialog %1, kind saved %2 with text \"%3\", after Clear %4; funnel lit: at first %5 (kind kept then %6), with the filter %7, after Clear %8")
                             .arg(answered ? "answered" : "NOT SEEN").arg(kind).arg(text).arg(cleared)
                             .arg(litAtFirst).arg(typeBefore.toInt()).arg(litWith).arg(litAfter);
            }
            else if (browser)
                filterSays = "its filter actions were not found";
            if (browser && own)
                toWorkSpaceSingle::Instance().closeToolWidget(browser);
        }
        conf.setOption(ToConfiguration::Browser::FilterType, typeBefore.toInt());
        conf.setOption(ToConfiguration::Browser::FilterText, textBefore.toString());
        step("Preferences: template files, help files, the way to end a session and the browser's filter kind are kept",
             templateKept && helpKept && killKept && filterKept,
             QString("template files %1; additional help %2; way to end a session %3; browser filter: %4")
             .arg(templateKept ? "kept" : "DROPPED", helpKept ? "kept" : "DROPPED", killKept ? "kept and chosen in the next dialog" : "DROPPED", filterSays));
    }

    // Server Tuning on Oracle: the tabs chosen in the preferences are saved
    // (nothing was), and File I/O is read again by Refresh (it was read once)
    if (alive && m_oracle)
    {
        m_doing = "Server Tuning on Oracle";
        toTool *tuning = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Server Tuning" && tool->canHandle(*m_connection))
                tuning = tool;
        QWidget *page = tuning ? tuning->configurationTab(nullptr) : nullptr;
        QTreeWidget *chosen = page ? page->findChild<QTreeWidget*>("EnabledTabs") : nullptr;
        const bool before = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::FileIOBool).toBool();
        if (chosen)
        {
            for (int i = 0; i < chosen->topLevelItemCount(); ++i)
                chosen->topLevelItem(i)->setCheckState(0, chosen->topLevelItem(i)->text(0) == "File I/O" ? Qt::Checked : Qt::Unchecked);
            if (auto *tab = dynamic_cast<toSettingTab*>(page))
                tab->saveSetting();
        }
        const bool after = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::FileIOBool).toBool();
        const bool others = toConfigurationNewSingle::Instance().option(ToConfiguration::Tuning::ChartsBool).toBool();
        // each a check box, not a highlighted row
        const bool boxes = chosen && chosen->topLevelItemCount() == 4 && (chosen->topLevelItem(0)->flags() & Qt::ItemIsUserCheckable);
        step("Server Tuning: the background views chosen in the preferences are saved", chosen && boxes && !before && after && !others,
             chosen ? QString("File I/O before %1, after %2; Charts %3").arg(before).arg(after).arg(others) : QString("no preferences page"));
        delete page;

        toToolWidget *window = tuning ? tuning->createWindow() : nullptr;
        toTuningFileIO *fileIO = window ? window->findChild<toTuningFileIO*>() : nullptr;
        if (!fileIO)
            step("Server Tuning: File I/O is read again by Refresh", false, "no File I/O tab");
        else
        {
            for (QTabWidget *tabs : window->findChildren<QTabWidget*>())
                if (tabs->indexOf(fileIO) >= 0)
                    tabs->setCurrentWidget(fileIO);
            // its first reading over, then Refresh as the toolbar and the interval call it
            waitUntil([&] { return fileIO->findChildren<toEventQuery*>().isEmpty(); }, 30);
            const bool idle = fileIO->findChildren<toEventQuery*>().isEmpty();
            QMetaObject::invokeMethod(window, "refresh");
            const bool reading = !fileIO->findChildren<toEventQuery*>().isEmpty();
            waitUntil([&] { return fileIO->findChildren<toEventQuery*>().isEmpty(); }, 30);
            step("Server Tuning: File I/O is read again by Refresh", idle && reading,
                 QString("first reading %1; after Refresh %2").arg(idle ? "over" : "still running").arg(reading ? "a new reading" : "nothing read"));
        }
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::FileIOBool, false);
        if (window)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(500);
        }
    }

    // Check syntax (Ctrl+F9) says what it found: it said nothing, error or none
    if (alive && m_oracle && sheet)
    {
        m_doing = "SQL Editor: Check syntax";
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        const auto check = [&](const QString &text)
        {
            sheet->editor()->setText(text);
            sheet->editor()->setCursorPosition(0, 0);
            wait(1000);   // the editor reads its statements a moment after the text changes
            QMetaObject::invokeMethod(sheet, "slotParse");
            return sheet->syntaxChecked();
        };
        const QString bad = check("select * from where dual");
        int line = 0, column = 0;
        sheet->editor()->getCursorPosition(&line, &column);
        const QString good = check("select * from dual");
        const QString ddl = check("create table zz_tora_never_made (n number)");
        const QString made = otherSession("select count(*) from user_tables where table_name = 'ZZ_TORA_NEVER_MADE'");
        sheet->editor()->setText(QString());
        sheet->editor()->setModified(false);
        step("SQL Editor: Check syntax names the error and goes to it, says when there is none, and runs no DDL",
             bad.contains("ORA-") && column > 0 && good.contains("No error") && ddl.contains("only") && made == "0",
             QString("an error: %1 (cursor at column %2); none: %3; a CREATE TABLE: %4 (tables made: %5)")
             .arg(bad.left(60), QString::number(column + 1), good, ddl.left(40), made));
    }

    // Saving to a file: the dialog starts in the folder last used, without the
    // name of the file last used there; and a file that exists under the
    // name with its extension added is asked about (it was replaced unasked)
    {
        QTemporaryDir folder;
        const QString there = folder.path() + "/f1.xlsx";
        QFile made(there);
        const bool written = made.open(QIODevice::WriteOnly) && made.write("x") == 1;
        made.close();
        const bool asked = Utils::toSaveReplacesUnasked(folder.path() + "/f1", there);
        const bool notTwice = !Utils::toSaveReplacesUnasked(there, there);   // the dialog asked about that one itself
        const bool notNew = !Utils::toSaveReplacesUnasked(folder.path() + "/f2", folder.path() + "/f2.xlsx");
        const QString base = folder.path() + "/n";
        const bool names = Utils::toSaveName(base, "Spec & Body (*.pls)") == base + ".pls"
                           && Utils::toSaveName(base, "SQL (*.sql *.pkg)") == base + ".sql"
                           && Utils::toSaveName(base, "All (*)") == base
                           && Utils::toSaveName(base, "All files (*.*)") == base
                           && Utils::toSaveName(base, QString()) == base
                           && Utils::toSaveName(base, "All (All)") == base
                           && Utils::toSaveName(base + ".txt", "SQL (*.sql)") == base + ".txt"
                           && Utils::toSaveName(base, "*.sql;;*.txt") == base + ".sql";
        step("Save to a file: a name without an extension takes that of the type chosen, and none with \"All\"; one with an extension is kept",
             names, QString("pls: %1, all: %2").arg(Utils::toSaveName(base, "Spec & Body (*.pls)"), Utils::toSaveName(base, "All (*)")));
        step("Save to a file: starts in the last folder without the last name; asks before replacing a file whose extension it added",
             written && Utils::toSaveFolder(there) == folder.path() && Utils::toSaveFolder(folder.path()) == folder.path() && asked && notTwice && notNew,
             QString("folder of %1: %2; asked %3, not twice %4, not for a new file %5").arg(there, Utils::toSaveFolder(there)).arg(asked).arg(notTwice).arg(notNew));
        // an export's own extension, added to a name that ends otherwise
        {
            QDir(folder.path()).mkdir("dir.v1");
            for (const QString &name : { QString("report.v2.xlsx"), QString("REPORT.XLSX") })
            {
                QFile file(folder.filePath(name));
                if (file.open(QIODevice::WriteOnly))
                    file.write("the workbook that was there");
            }
            m_answersOwn = true;
            int questions = 0;
            const auto ask = [&](const QString &given, QMessageBox::StandardButton answer)
            {
                QTimer timer;
                connect(&timer, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->button(answer))
                        {
                            ++questions;
                            box->button(answer)->click();
                        }
                });
                timer.start(150);
                return Utils::toExportFilename(folder.filePath(given), ".xlsx", m_window);
            };
            const QString refusedName = ask("report.v2", QMessageBox::No);
            const int afterNo = questions;
            const QString acceptedName = ask("report.v2", QMessageBox::Yes);
            const int afterYes = questions;
            const QString upper = ask("REPORT.XLSX", QMessageBox::No);
            const QString fresh = ask("budget.2026", QMessageBox::No);
            const QString inDotted = ask("dir.v1/report", QMessageBox::No);
            m_answersOwn = false;
            step("Export to a workbook: a name that gains \".xlsx\" is asked about when a file of the full name is there, and only then",
                 refusedName.isEmpty() && afterNo == 1 && acceptedName == folder.filePath("report.v2.xlsx") && afterYes == 2
                 && upper == folder.filePath("REPORT.XLSX") && fresh == folder.filePath("budget.2026.xlsx")
                 && inDotted == folder.filePath("dir.v1/report.xlsx") && questions == 2,
                 QString("No gave [%1], Yes gave [%2], upper case [%3], a new name [%4], a dot in the folder only [%5]; questions: %6")
                 .arg(refusedName, QFileInfo(acceptedName).fileName(), QFileInfo(upper).fileName(), QFileInfo(fresh).fileName(),
                      QFileInfo(inDotted).fileName()).arg(questions));
        }
    }

    // A click on the number of a row selects the row (a grid that numbers its rows)
    {
        toResultTableView *numbered = nullptr;
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            for (toResultTableView *each : tool->findChildren<toResultTableView*>())
                if (!numbered && each->model() && each->model()->rowCount() >= 2 && each->model()->columnCount() >= 2 && !each->isColumnHidden(0)
                        && !qobject_cast<toResultTableViewEdit*>(each))
                    numbered = each;
        if (!numbered)
            step("Result grid: a click on a row's number selects the row: skipped", true, "no grid with numbered rows is open");
        else
        {
            // real presses on the cells: the grid's own handling of them is part of what is tested
            auto press = [&](int row, Qt::KeyboardModifiers keys)
            {
                numbered->scrollTo(numbered->model()->index(row, 0));
                const QPoint at = numbered->visualRect(numbered->model()->index(row, 0)).center();
                QMouseEvent down(QEvent::MouseButtonPress, at, numbered->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, keys);
                QApplication::sendEvent(numbered->viewport(), &down);
                QMouseEvent up(QEvent::MouseButtonRelease, at, numbered->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, keys);
                QApplication::sendEvent(numbered->viewport(), &up);
            };
            numbered->clearSelection();
            press(1, Qt::NoModifier);
            const QModelIndexList one = numbered->selectionModel()->selectedIndexes();
            bool whole = !one.isEmpty();
            for (const QModelIndex &index : one)
                whole = whole && index.row() == 1;
            step("Result grid: a click on a row's number selects the row", whole && one.size() == numbered->model()->columnCount(),
                 QString("%1 cells selected of %2 columns").arg(one.size()).arg(numbered->model()->columnCount()));
            // Ctrl adds a row that is not beside it, and takes it out again
            bool ctrl = numbered->model()->rowCount() >= 4;
            if (ctrl)
            {
                const int columns = numbered->model()->columnCount();
                press(3, Qt::ControlModifier);
                const int two = numbered->selectionModel()->selectedIndexes().size();
                press(1, Qt::ControlModifier);
                const QModelIndexList left = numbered->selectionModel()->selectedIndexes();
                bool onlyThird = left.size() == columns;
                for (const QModelIndex &index : left)
                    onlyThird = onlyThird && index.row() == 3;
                step("Result grid: Ctrl and a click on a row's number adds that row, and takes it out again", two == 2 * columns && onlyThird,
                     QString("%1 cells after adding, %2 after taking one out (%3 columns)").arg(two).arg(left.size()).arg(columns));
            }
            // Shift extends from the number last pressed to the one pressed now, and nothing else stays
            if (numbered->model()->rowCount() >= 6)
            {
                const int columns = numbered->model()->columnCount();
                press(1, Qt::NoModifier);
                press(4, Qt::ShiftModifier);
                QSet<int> rows;
                for (const QModelIndex &index : numbered->selectionModel()->selectedIndexes())
                    rows << index.row();
                const int cells = numbered->selectionModel()->selectedIndexes().size();
                step("Result grid: Shift and a click on a row's number selects the rows from the last one clicked",
                     rows == QSet<int>({1, 2, 3, 4}) && cells == 4 * columns,
                     QString("%1 rows, %2 cells").arg(rows.size()).arg(cells));
            }
            // Save, with the keyboard in the grid of a tool that has an editor, saves the editor (as Toad does)
            {
                QWidget *editor = nullptr;
                toResultTableView *inTool = nullptr;
                toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
                for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
                {
                    if (editor)
                        break;
                    const QList<toResultTableView*> grids = tool->findChildren<toResultTableView*>();
                    if (grids.isEmpty() || QString(tool->metaObject()->className()) != "toWorksheet")
                        continue;
                    toWorkSpaceSingle::Instance().setCurrentTool(tool);     // its editor is on screen then
                    wait(200);
                    for (QWidget *child : tool->findChildren<QWidget*>())
                        if (!editor && child->inherits("QsciScintilla") && child->isVisible())
                        {
                            editor = child;
                            inTool = grids.first();
                        }
                }
                toEditWidget *target = inTool ? toFileMenu::saveTarget(inTool) : nullptr;
                step("Save with the keyboard in a result grid saves the editor of its tool, not the grid",
                     editor && target && dynamic_cast<QWidget*>(target) == editor && toFileMenu::saveTarget(editor) == target
                     && toFileMenu::saveTarget(numbered) != nullptr,
                     !editor ? QString("no tool with a grid and an editor on screen is open")
                             : QString("target is %1").arg(target ? dynamic_cast<QWidget*>(target)->metaObject()->className() : "nothing"));
                if (front)
                    toWorkSpaceSingle::Instance().setCurrentTool(front);
            }
            // An export's "Include Row Numbers" is its own choice, not the clipboard's
            {
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::ClipboardRHeadersBool, false);
                {
                    toResultListFormat exporting(numbered, toResultListFormat::TypeExport);
                    exporting.includeRowHeaderCheck->setChecked(true);
                    exporting.accept();
                }
                const bool clipboard = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ClipboardRHeadersBool).toBool();
                toResultListFormat again(numbered, toResultListFormat::TypeExport);
                const bool kept = again.includeRowHeaderCheck->isChecked();
                toResultListFormat copying(numbered, toResultListFormat::TypeCopy);
                step("Export: Include Row Numbers is remembered for exports and leaves copies alone",
                     !clipboard && kept && !copying.includeRowHeaderCheck->isChecked(),
                     QString("clipboard setting %1, next export %2").arg(clipboard).arg(kept));
                again.includeRowHeaderCheck->setChecked(false);
                again.accept();
                // A CSV file starts with a byte order mark unless the box is unticked;
                // a copy to the clipboard never does
                {
                    QTemporaryDir folder;
                    const auto bytesOf = [&](bool mark)
                    {
                        toResultListFormat csv(numbered, toResultListFormat::TypeExport);
                        csv.formatCombo->setCurrentIndex(2);
                        csv.csvByteOrderMarkCheck->setChecked(mark);
                        const QString name = folder.filePath(mark ? "marked.csv" : "plain.csv");
                        Utils::toWriteFile(name, numbered->exportAsText(csv.exportSettings()));
                        QFile file(name);
                        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
                    };
                    toResultListFormat fresh(numbered, toResultListFormat::TypeExport);
                    const bool byDefault = fresh.csvByteOrderMarkCheck->isChecked();
                    // the box follows the format however it is set: a change not
                    // made by a click (the assistant's tools) left it greyed
                    fresh.formatCombo->setCurrentIndex(0);
                    const bool greyedText = !fresh.csvByteOrderMarkCheck->isEnabled();
                    fresh.formatCombo->setCurrentIndex(2);
                    const bool activeCsv = fresh.csvByteOrderMarkCheck->isEnabled();
                    step("Export: the CSV box follows the format chosen, also when it is set without a click",
                         greyedText && activeCsv, QString("greyed for text: %1; active for CSV: %2").arg(greyedText).arg(activeCsv));
                    const QByteArray marked = bytesOf(true), plain = bytesOf(false);
                    toResultListFormat copy(numbered, toResultListFormat::TypeCopy);
                    copy.formatCombo->setCurrentIndex(2);
                    const bool clip = copy.exportSettings().byteOrderMark;
                    step("Export: a CSV file starts with a UTF-8 byte order mark by default, and without it when unticked",
                         byDefault && marked.startsWith("\xef\xbb\xbf") && !marked.mid(3).startsWith("\xef\xbb\xbf")
                         && !plain.isEmpty() && !plain.startsWith("\xef\xbb\xbf") && marked.mid(3) == plain && !clip,
                         QString("default %1; marked file starts %2; plain starts %3; copy %4").arg(byDefault)
                         .arg(QString::fromLatin1(marked.left(4).toHex()), QString::fromLatin1(plain.left(4).toHex())).arg(clip));
                }
            }
            // Copy As and Export are one dialog with a destination; each
            // destination has its own formats and remembers its own choices
            {
                QSettings own;
                const QVariant fileFormat = own.value("Export/Format");
                const int clipFormat = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::DefaultListFormatInt).toInt();
                int clipCount = 0, fileCount = 0;
                bool presets = false, rows = false;
                {
                    toResultListFormat dialog(numbered, toResultListFormat::TypeCopy);
                    presets = dialog.clipboardRadio->isChecked() && dialog.selectedRowsRadio->isChecked();
                    clipCount = dialog.formatCombo->count();
                    dialog.fileRadio->setChecked(true);
                    fileCount = dialog.formatCombo->count();
                    rows = dialog.allRowsRadio->isChecked() && dialog.destination() == toResultListFormat::TypeExport;
                    dialog.formatCombo->setCurrentIndex(3);     // HTML, for files
                    dialog.accept();
                }
                {
                    toResultListFormat dialog(numbered, toResultListFormat::TypeCopy);
                    dialog.formatCombo->setCurrentIndex(1);     // tab delimited, for the clipboard
                    dialog.accept();
                }
                toResultListFormat asFile(numbered, toResultListFormat::TypeExport);
                toResultListFormat asCopy(numbered, toResultListFormat::TypeCopy);
                const bool own2 = asFile.fileRadio->isChecked() && asFile.formatCombo->currentIndex() == 3 && asCopy.formatCombo->currentIndex() == 1;
                step("Copy As and Export are one dialog: a destination, its formats, its own remembered format",
                     presets && rows && clipCount == 5 && fileCount > clipCount && own2,
                     QString("formats for the clipboard %1, for a file %2; file format %3, clipboard format %4")
                     .arg(clipCount).arg(fileCount).arg(asFile.formatCombo->currentIndex()).arg(asCopy.formatCombo->currentIndex()));

                // Export, changed to the clipboard in the dialog, copies and asks for no file
                qApp->clipboard()->setText(QStringLiteral("nothing yet"));
                QTimer::singleShot(300, numbered, [numbered]()
                {
                    for (toResultListFormat *open : numbered->findChildren<toResultListFormat*>())
                        if (open->isVisible())
                        {
                            open->clipboardRadio->setChecked(true);
                            open->formatCombo->setCurrentIndex(2);  // CSV
                            open->includeColumnHeaderCheck->setChecked(true);
                            open->displayedRowsRadio->setChecked(true);
                            open->allColumnsRadio->setChecked(true);
                            open->accept();
                        }
                });
                m_answersFormat = true;
                const bool went = numbered->editSave(false);
                m_answersFormat = false;
                const QString copied = qApp->clipboard()->text();
                step("Export with the destination changed to the clipboard copies, with no file asked for",
                     went && copied != "nothing yet" && copied.contains('\n') && !toQuestion::open(),
                     QString("%1 characters on the clipboard").arg(copied.size()));
                numbered->clearSelection();

                if (fileFormat.isValid())
                    own.setValue("Export/Format", fileFormat);
                else
                    own.remove("Export/Format");
                toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DefaultListFormatInt, clipFormat);
            }
            // Ctrl and Shift add a range to what is selected
            if (numbered->model()->rowCount() >= 9)
            {
                press(1, Qt::NoModifier);
                press(4, Qt::ControlModifier);
                press(7, Qt::ControlModifier | Qt::ShiftModifier);
                QSet<int> rows;
                for (const QModelIndex &index : numbered->selectionModel()->selectedIndexes())
                    rows << index.row();
                step("Result grid: Ctrl, Shift and a click on a row's number adds the rows from the last one clicked",
                     rows == QSet<int>({1, 4, 5, 6, 7}), QString("%1 rows").arg(rows.size()));
            }
            numbered->clearSelection();
        }
    }

    // The Directory pane lists TOra's own .pls files among the SQL files
    {
        toDocklet *directory = toDocklet::docklet(QStringLiteral("Directory"));
        QFileSystemModel *files = directory ? directory->findChild<QFileSystemModel*>() : nullptr;
        QToolButton *all = nullptr;
        if (directory)
            for (QToolButton *button : directory->findChildren<QToolButton*>())
                if (button->isCheckable())
                    all = button;
        const bool was = all && all->isChecked();
        if (was)
            all->click();
        step("Directory pane: .pls files are listed with the SQL files",
             files && all && files->nameFilters().contains("*.pls") && files->nameFilters().contains("*.sql"),
             files ? files->nameFilters().join(' ') : QString("no Directory pane"));
        if (was)
            all->click();
    }

    // PL/SQL Profiler: the times of its lists, kept in nanoseconds, are shown as times
    step("PL/SQL Profiler: the times of units and lines are shown as times, not as nanoseconds",
         toProfiler::timeText("5210170") == "5 ms" && toProfiler::timeText("") == "0" && toProfiler::timeText("62500000000") == "1:02.50",
         QString("5210170 -> %1, 62500000000 -> %2").arg(toProfiler::timeText("5210170"), toProfiler::timeText("62500000000")));

    // Statistics Manager on Oracle
    if (alive && m_oracle && !editTable.isEmpty())
    {
        toToolWidget *analyze = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toAnalyze")
                analyze = w;
        if (!analyze)
            step("Statistics Manager: a table named in mixed case is named in quotes", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(analyze);
    // Oracle: a table named in mixed case is named in quotes in the
    // statement (without them it is another table, the one in upper case)
    {
        m_doing = "Statistics Manager: a name in mixed case";
        otherSession("drop table \"Tora_Stat_Mixed\"");
        otherSession("create table \"Tora_Stat_Mixed\" (x number)");
        QMetaObject::invokeMethod(analyze, "slotRefresh");
        wait(3000);
        waitUntil([&]
        {
            for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
                if (QAbstractItemModel *model = view->model())
                    for (int r = 0; r < model->rowCount(); ++r)
                        for (int c = 0; c < model->columnCount(); ++c)
                            if (model->index(r, c).data().toString() == "Tora_Stat_Mixed")
                                return true;
            return false;
        }, 30);
        bool chosen = false;
        for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
        {
            QAbstractItemModel *model = view->model();
            if (!model || !view->selectionModel())
                continue;
            for (int r = 0; r < model->rowCount() && !chosen; ++r)
                for (int c = 0; c < model->columnCount(); ++c)
                    if (model->index(r, c).data().toString() == "Tora_Stat_Mixed")
                    {
                        view->selectionModel()->select(model->index(r, c), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                        chosen = true;
                        break;
                    }
        }
        const QStringList statements = chosen ? static_cast<toAnalyze*>(analyze)->getSQL() : QStringList();
        otherSession("drop table \"Tora_Stat_Mixed\"");
        step("Statistics Manager: a table named in mixed case is named in quotes",
             chosen && statements.size() == 1 && statements.first().contains(".\"Tora_Stat_Mixed\" "),
             !chosen ? QString("the table is not in the list") : statements.join(" | "));
    }
        }
    }

    // Statistics Manager on MySQL: each table with its schema, which the
    // ANALYZE TABLE statements are made from (it read SHOW TABLE STATUS,
    // whose third column is the engine)
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *analyze = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toAnalyze")
                analyze = w;
        if (!analyze)
            step("Statistics Manager: tables with their schema", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(analyze);
            QMetaObject::invokeMethod(analyze, "slotRefresh");
            const bool listed = waitForRows(analyze, 20, nullptr);
            const toAssistantContext::Grid grid = toAssistantGui::readGrid(analyze, 500);
            const qsizetype schema = grid.columns.indexOf("Schema"), table = grid.columns.indexOf("Table");
            QString found;
            for (const QStringList &row : grid.rows)
                if (schema >= 0 && table >= 0 && !row.value(schema).isEmpty() && !row.value(table).isEmpty())
                {
                    found = row.value(schema) + "." + row.value(table);
                    break;
                }
            step("Statistics Manager: tables with their schema", listed && !found.isEmpty(),
                 !listed ? QString("no tables listed") : found.isEmpty() ? QString("columns: ") + grid.columns.join(", ")
                 : QString("%1 tables, the first %2").arg(grid.rows.size()).arg(found));

            // PostgreSQL: ANALYZE of the test table, its name quoted as the
            // server needs it, run by the tool (it ran VACUUM FULL, unquoted)
            if (m_pg && listed && !editTable.isEmpty())
            {
                m_doing = "Statistics Manager: analyze a table";
                const QString before = otherSession("select coalesce(max(analyze_count), 0) from pg_stat_all_tables where relname = '" + editTable + "'");
                bool chosen = false, operation = false, mayMaintain = true;
                for (QComboBox *combo : analyze->findChildren<QComboBox*>())
                    if (combo->findText("Analyze") >= 0 && combo->findText("Vacuum") >= 0)
                    {
                        combo->setCurrentIndex(combo->findText("Analyze"));
                        operation = true;
                    }
                for (QAbstractItemView *view : analyze->findChildren<QAbstractItemView*>())
                {
                    QAbstractItemModel *model = view->model();
                    if (!model || !view->selectionModel())
                        continue;
                    for (int r = 0; r < model->rowCount() && !chosen; ++r)
                        for (int c = 0; c < model->columnCount(); ++c)
                            if (model->headerData(c, Qt::Horizontal).toString() == "Table" && model->index(r, c).data().toString() == editTable)
                            {
                                view->selectionModel()->select(model->index(r, c), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                                chosen = true;
                                // a login that does not own it: the tool leaves it out and says so
                                for (int m = 0; m < model->columnCount(); ++m)
                                    if (model->headerData(m, Qt::Horizontal).toString().compare("May maintain", Qt::CaseInsensitive) == 0)
                                        mayMaintain = model->index(r, m).data().toString() != "no";
                                break;
                            }
                }
                if (chosen && operation)
                    QMetaObject::invokeMethod(analyze, "slotExecute");
                QString after = before;
                for (int waited = 0; waited < (mayMaintain ? 10000 : 3000) && after == before; waited += 500)
                {
                    wait(500);
                    after = otherSession("select coalesce(max(analyze_count), 0) from pg_stat_all_tables where relname = '" + editTable + "'");
                }
                step("Statistics Manager: Analyze runs ANALYZE on the chosen table",
                     chosen && operation && (mayMaintain ? after != before : after == before),
                     !operation ? QString("no Analyze in the operations") : !chosen ? QString("the table %1 is not in the list").arg(editTable)
                     : QString("analyze_count of %1: %2 before, %3 after%4").arg(editTable, before, after,
                               mayMaintain ? QString() : QString(" (the login may not maintain it: left out)")));
            }
        }
    }

    // Security Manager on Oracle: the statement for a privilege ticked on
    // another schema's object names the object with its owner, in quotes
    // (it named the object alone, and so one of the login's schema). The
    // statement is read, never run
    if (alive && m_oracle)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toSecurity")
                security = w;
        toSecurityTreeModel *model = security ? security->findChild<toSecurityTreeModel*>() : nullptr;
        const QString name = "Security Manager: a grant on another schema's object names it as \"OWNER\".\"OBJECT\"";
        if (!model)
            step(name, false, security ? "no tree of object privileges in the tool" : "the tool did not open");
        else
        {
            m_doing = "Security Manager, object privileges";
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            QString problem;
            try
            {
                model->setupModelData("TORA_SMOKE_NO_SUCH_USER");
            }
            catch (const QString &text)
            {
                problem = text;
            }
            // owner, kind, object, privilege: the first of each
            QModelIndex owner, kind, object, right;
            for (int row = 0; row < model->rowCount() && !right.isValid(); ++row)
            {
                owner = model->index(row, 0);
                if (owner.data().toString() == m_connection->user().toUpper())
                    continue;
                kind = model->index(0, 0, owner);
                object = model->index(0, 0, kind);
                right = model->index(0, 0, object);
            }
            if (!problem.isEmpty())
                step(name, true, "not tested: the login may not read the privileges (" + problem.simplified().left(80) + ")");
            else if (!right.isValid())
                step(name, true, "not tested: no object of another schema is in the cache of names");
            else
            {
                model->setData(right, Qt::Checked, Qt::CheckStateRole);
                const QList<QString> statements = model->sql("Tora%2Smoke");
                const QString expected = "GRANT " + right.data().toString() + " ON \"" + owner.data().toString() + "\".\"" + object.data().toString() + "\" TO \"Tora%2Smoke\"";
                step(name, statements.size() == 1 && statements.first() == expected,
                     statements.isEmpty() ? QString("no statement") : statements.first() == expected ? expected : "it says: " + statements.first() + "; expected: " + expected);
                // nothing left ticked
                model->setupModelData("TORA_SMOKE_NO_SUCH_USER");
            }
        }
        // the list of users and roles: its two headings and the first entry
        // of each chosen. A heading has no schema: its empty name was read
        // past its end when quoted (an abort in a build with assertions)
        if (security)
        {
            m_doing = "Security Manager, users and roles";
            QTreeWidget *list = nullptr;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem() && tree->headerItem()->text(0) == "Users/Roles")
                    list = tree;
            int chosen = 0;
            for (int i = 0; list && i < list->topLevelItemCount(); ++i)
            {
                QTreeWidgetItem *heading = list->topLevelItem(i);
                list->clearSelection();
                list->setCurrentItem(heading);
                heading->setSelected(true);
                wait(500);
                ++chosen;
                if (heading->childCount())
                {
                    list->clearSelection();
                    list->setCurrentItem(heading->child(0));
                    heading->child(0)->setSelected(true);
                    wait(1000);
                    ++chosen;
                }
            }
            const QString none = m_connection->getTraits().quote(QString());
            step("Security Manager: the headings Users and Roles and an entry of each chosen; an empty name quoted is empty",
                 list && chosen >= 2 && none.isEmpty() && security->isVisible(),
                 !list ? QString("no list of users and roles") : QString("%1 entries chosen; an empty name gave \"%2\"").arg(chosen).arg(none));
        }
    }

    // Security Manager on PostgreSQL: the roles, the definition of the one
    // chosen (the login's own) and what it owns or may do in this database
    if (alive && m_pg)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toPgSecurity")
                security = w;
        if (!security)
            step("Security Manager: the roles, a definition and its privileges", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            int roles = 0;
            QString chosen, definition;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem()->text(0) == "Role")
                {
                    roles = tree->topLevelItemCount();
                    if (tree->currentItem())
                        chosen = tree->currentItem()->text(0);
                }
            for (QPlainTextEdit *text : security->findChildren<QPlainTextEdit*>())
                definition = text->toPlainText();
            int privileges = 0;
            for (int waited = 0; waited < 5000 && privileges == 0; waited += 250)
            {
                wait(250);
                for (QAbstractItemView *view : security->findChildren<QAbstractItemView*>())
                    for (int c = 0; view->model() && c < view->model()->columnCount(); ++c)
                        if (view->model()->headerData(c, Qt::Horizontal).toString() == "Object")
                            privileges = view->model()->rowCount();
            }
            step("Security Manager: the roles, a definition and its privileges",
                 roles > 0 && chosen == m_connection->user() && definition.startsWith("CREATE ROLE ") && privileges > 0,
                 QString("%1 roles, %2 chosen; %3; %4 privileges").arg(roles).arg(chosen, definition.section('\n', 0, 0)).arg(privileges));
        }
    }

    // Security Manager on MySQL: the accounts, and the grants of the one chosen
    if (alive && m_mysql)
    {
        toToolWidget *security = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == "toMySqlSecurity")
                security = w;
        if (!security)
            step("Security Manager: the accounts and their grants", false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(security);
            int accounts = 0;
            QString chosen, grants;
            for (QTreeWidget *tree : security->findChildren<QTreeWidget*>())
                if (tree->headerItem()->text(0) == "User")
                {
                    accounts = tree->topLevelItemCount();
                    if (tree->currentItem())
                        chosen = tree->currentItem()->text(0) + "@" + tree->currentItem()->text(1);
                }
            for (QPlainTextEdit *text : security->findChildren<QPlainTextEdit*>())
                grants = text->toPlainText();
            step("Security Manager: the accounts and their grants", accounts > 0 && grants.startsWith("GRANT "),
                 QString("%1 accounts, %2 chosen; grants: %3").arg(accounts).arg(chosen, grants.section('\n', 0, 0)));
        }
    }

    // Server Tuning on MySQL: the overview, every status counter, the
    // variables, InnoDB's report (or why there is none) and the reports;
    // on PostgreSQL: overview, statistics, settings and reports
    if (alive && (m_mysql || m_pg))
    {
        toToolWidget *server = nullptr;
        for (toToolWidget *w : toWorkSpaceSingle::Instance().toolWindowList())
            if (QString(w->metaObject()->className()) == (m_pg ? "toPgServer" : "toMySqlServer"))
                server = w;
        const QString tuningStep = m_pg ? QString("Server Tuning: overview, statistics, settings and reports")
                                        : QString("Server Tuning: overview, status, variables, InnoDB and reports");
        if (!server)
            step(tuningStep, false, "the tool did not open");
        else
        {
            toWorkSpaceSingle::Instance().setCurrentTool(server);
            QStringList problems, seen;
            QString version;
            for (QTreeWidget *tree : server->findChildren<QTreeWidget*>())
                for (int i = 0; i < tree->topLevelItemCount(); ++i)
                    if (tree->topLevelItem(i)->text(0).trimmed() == "Version")
                        version = tree->topLevelItem(i)->text(1).trimmed();
            if (version.isEmpty())
                problems << "the overview has no version";
            QTabWidget *tabs = nullptr;
            for (QTabWidget *t : server->findChildren<QTabWidget*>())
                if (t->count() > 0 && t->tabText(0).remove('&') == "Overview")
                    tabs = t;
            for (int i = 0; tabs && i < tabs->count(); ++i)
            {
                const QString name = tabs->tabText(i).remove('&');
                tabs->setCurrentIndex(i);
                int count = 0;
                for (int waited = 0; waited < 5000 && count == 0; waited += 250)
                {
                    wait(250);
                    if (toQuestion::open())
                    {
                        problems << name + ": a dialog came up";
                        toQuestion::open()->close();
                        break;
                    }
                    QWidget *page = tabs->widget(i);
                    if (QPlainTextEdit *text = qobject_cast<QPlainTextEdit*>(page))
                        count = text->toPlainText().size();
                    else if (QLabel *label = qobject_cast<QLabel*>(page))
                        count = label->text().size();
                    else
                        for (QAbstractItemView *view : page->findChildren<QAbstractItemView*>())
                            if (view->model())
                                count = qMax(count, view->model()->rowCount());
                    if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(page))
                        count = view->model() ? view->model()->rowCount() : 0;
                }
                seen << QString("%1 %2").arg(name).arg(count);
                if (count == 0)
                    problems << name + ": empty";
            }
            step(tuningStep, tabs && problems.isEmpty(),
                 !tabs ? QString("no tabs") : !problems.isEmpty() ? problems.join("; ")
                 : QString("%1; %2").arg(version, seen.join(", ")));
        }
    }

    // The pictures of the help manual, while the tools are open
    const QString helpFolder = QString::fromLocal8Bit(qgetenv("TORA_HELP_PICTURES"));
    if (alive && !helpFolder.isEmpty())
        helpPictures(sheet, browser, helpFolder);

    // The assistant's panel opens a quarter of the window wide and no wider
    // than 400 pixels (it took more than half), and once sized by the user
    // it comes back as it was left
    if (alive)
    {
        m_doing = "assistant panel width";
        toDocklet *panel = toDocklet::docklet(QStringLiteral("Assistant"));
        QAction *view = nullptr;
        for (QAction *top : m_window->menuBar()->actions())
            if (panel && top->menu())
                for (QAction *action : top->menu()->actions())
                    if (!action->menu() && QString(action->text()).remove(QChar('&')) == panel->name())
                        view = action;
        if (panel && view)
        {
            const auto open = [&]()
            {
                panel->hide();
                wait(300);
                view->trigger();
                wait(700);
                return panel->isVisible() ? panel->width() : -1;
            };
            // a window with room for it beside any tool (the SQL Editor
            // for Oracle needs some 1,000 pixels for its toolbars)
            const QSize before = m_window->size();
            m_window->resize(1800, before.height());
            wait(500);
            // (never narrower than what is in it needs: the Windows 11 style's buttons are wider)
            const int wanted = qMax(qMin(400, m_window->width() / 4), panel->minimumSizeHint().width());
            // as on a computer where it never showed
            QSettings().remove("Assistant/PanelPlaced");
            const int first = open();
            m_window->resizeDocks({ panel }, { first + 90 }, Qt::Horizontal);   // as the user drags its edge
            wait(500);
            const int sized = panel->width();
            const int again = open();
            panel->hide();
            const int in = m_window->width();
            m_window->resize(before);
            wait(300);
            step("Assistant panel: it opens a quarter of the window wide, 400 pixels at most, and a width the user gave it is kept",
                 first > 0 && qAbs(first - wanted) <= 20 && sized > first + 40 && qAbs(again - sized) <= 20,
                 QString("window %1 wide; opened %2 wide (wanted %3), sized to %4, opened again %5")
                 .arg(in).arg(first).arg(wanted).arg(sized).arg(again));
        }
        else
            step("Assistant panel: it opens a quarter of the window wide, 400 pixels at most, and a width the user gave it is kept",
                 false, panel ? "no entry for it in the View menu" : "no such panel");
    }

    // The window of what the assistant did: "Only what did something" leaves
    // the lookups out, and unticked brings them back
    if (alive)
    {
        m_doing = "assistant: the list of what it did";
        toAssistantLog &log = toAssistantLog::instance();
        log.end(log.begin("smoke test", "describe_table", QJsonObject { { "name", "TORA_SMOKE" } }), QJsonObject(), false);
        log.end(log.begin("smoke test", "write_editor", QJsonObject { { "text", "select 1" } }), QJsonObject(), false);
        toAssistantLogView view;
        view.show();
        wait(300);
        QTableView *table = view.findChild<QTableView*>();
        QCheckBox *only = view.findChild<QCheckBox*>();
        const auto count = [&](bool acts)
        {
            int rows = 0;
            for (int r = 0; table && r < table->model()->rowCount(); ++r)
                if (table->model()->index(r, 0).data(Qt::UserRole).toBool() == acts)
                    ++rows;
            return rows;
        };
        const int lookups = count(false), acts = count(true);
        if (only)
            only->setChecked(true);
        wait(300);
        const int lookupsOnly = count(false), actsOnly = count(true);
        if (only)
            only->setChecked(false);
        wait(300);
        step("Assistant: \"Only what did something\" leaves the lookups out of the list of what it did, and unticked shows them again",
             table && only && lookups >= 1 && acts >= 1 && lookupsOnly == 0 && actsOnly == acts && count(false) == lookups,
             !table || !only ? QString("no list or no box in the window")
             : QString("%1 lookups and %2 others; ticked %3 and %4; unticked %5 lookups").arg(lookups).arg(acts).arg(lookupsOnly).arg(actsOnly).arg(count(false)));
        view.close();
    }

    // A schema chosen in one tool is that tool's: a SQL Editor opened after
    // it runs in the user's own (it ran in the other, without a word)
    if (alive && browser)
    {
        m_doing = "schema drop-down of one tool, then a new SQL Editor";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        // Oracle: the user's own schema, and SYSTEM; MySQL: the database
        // connected to, and information_schema
        // PostgreSQL: public, and information_schema
        const QString ownSchema = m_mysql ? m_connection->database() : m_pg ? QString("public") : m_connection->user().toUpper();
        const QString otherSchema = m_oracle ? QString("SYSTEM") : QString("information_schema");
        QString other;
        // Room for the browser's toolbar: with the side panels the steps
        // before opened (the assistant's is wide on Windows and macOS) what
        // does not fit, the schema box at its end, is behind the arrow
        for (const QToolBar *bar : browser->findChildren<QToolBar*>())
            if (bar->isVisible() && bar->sizeHint().width() > bar->width())
            {
                m_window->resize(m_window->width() + bar->sizeHint().width() - bar->width() + 50, m_window->height());
                wait(500);
            }
        QStringList seenLists;  // for the report, if the schema is not found
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            if (control.kind == "drop-down")
                seenLists << control.id + ": " + control.options.mid(0, 8).join(", ");
        // and those that do not show, or hold nothing
        for (const QComboBox *box : browser->findChildren<QComboBox*>())
            if (!box->isVisible() || box->count() == 0)
                seenLists << QString("%1 %2: %3 entries, %4 wide at %5").arg(box->objectName(), box->isVisible() ? "shows" : "hidden")
                          .arg(box->count()).arg(box->width()).arg(box->x());
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            if (control.kind == "drop-down" && control.options.contains(ownSchema, Qt::CaseInsensitive))
                for (const QString &option : control.options)
                    if (other.isEmpty() && option.compare(ownSchema, Qt::CaseInsensitive) != 0 && option.compare(otherSchema, Qt::CaseInsensitive) == 0)
                    {
                        other = option;
                        const QString refusedBy = toAssistantGui::setControl(browser, control.id, option);
                        if (!refusedBy.isEmpty())
                            seenLists.prepend("choosing it: " + refusedBy.left(120));
                    }
        wait(1500);
        toWorksheet *fresh = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                fresh = qobject_cast<toWorksheet*>(tool->createWindow());
        // its schema list is read from the database first
        for (int waited = 0; fresh && fresh->schema().isEmpty() && waited < 10000; waited += 250)
            wait(250);
        // the main toolbar's schema box shows the schema of the tab in front,
        // and a choice there changes that tab alone
        QStringList box;
        QComboBox *mainBox = nullptr;
        mainBox = m_window->findChild<QComboBox*>("mainSchemaBox");
        if (mainBox && fresh)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
            wait(500);
            box << "browser " + mainBox->currentText();
            for (const QComboBox *own : browser->findChildren<QComboBox*>())
                if (own->inherits("toResultSchema"))
                    seenLists << QString("the browser's own list stands on %1 (%2 entries)").arg(own->currentText()).arg(own->count());
            toWorkSpaceSingle::Instance().setCurrentTool(fresh);
            for (int waited = 0; mainBox->currentText().isEmpty() && waited < 5000; waited += 250)
                wait(250);
            box << "editor " + mainBox->currentText();
        }
        const bool follows = mainBox && fresh && box.value(0) == "browser " + other
                             && box.value(1).compare("editor " + ownSchema, Qt::CaseInsensitive) == 0;
        step("The main toolbar's schema box shows the schema of the tab in front", follows,
             !mainBox ? QString("no schema box in the main toolbar") : box.join("; ") + (follows ? QString() : "; " + seenLists.mid(0, 1).join("; ") + "; " + seenLists.filter("own list").join("; ")));

        // what a new tool starts in: the connection's schema, which the choice
        // in the browser must not have moved; and the new editor's own
        const QString start = m_connection->defaultSchema().toUpper();
        const QString in = fresh ? fresh->schema().toUpper() : QString();
        const QString own = ownSchema.toUpper();
        step("A schema chosen in the Schema Browser stays there: a new SQL Editor starts in the user's own",
             !other.isEmpty() && fresh && (start.isEmpty() || start == own) && (in.isEmpty() || in == own),
             other.isEmpty() ? otherSchema + " was not in the browser's schema list (" + seenLists.join("; ") + ")"
             : QString("connection's schema %1, the new SQL Editor's %2").arg(start, in.isEmpty() ? QString("(its list not read yet)") : in));
        if (fresh)
            toWorkSpaceSingle::Instance().closeToolWidget(fresh);
        // the browser back on the user's own, for the steps after
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(300);
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
            for (const QString &option : control.options)
                if (control.kind == "drop-down" && option.compare(ownSchema, Qt::CaseInsensitive) == 0)
                    toAssistantGui::setControl(browser, control.id, option);
        wait(1500);
    }


    // The assistant chooses in the browser as a user does: the kind of
    // object, an object of the list, a tab of what it shows
    if (alive && browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        const auto find = [&](const std::function<bool(const toAssistantContext::Control &)> &which)
        {
            for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 20))
                if (which(control))
                    return control;
            return toAssistantContext::Control();
        };
        QString why = toAssistantGui::setControl(browser, "browserObjectType", "Tables");
        wait(1500);
        waitUntil([&]
        {
            return !find([](const toAssistantContext::Control &c)
            {
                return c.kind == "list" && !c.options.isEmpty() && c.label.startsWith("Table Name", Qt::CaseInsensitive);
            }).id.isEmpty();
        }, 30);
        const toAssistantContext::Control list = find([](const toAssistantContext::Control &c)
        {
            return c.kind == "list" && !c.options.isEmpty() && c.label.startsWith("Table Name", Qt::CaseInsensitive);
        });
        if (why.isEmpty())
            why = list.id.isEmpty() ? QString("no list of tables shows") : toAssistantGui::setControl(browser, list.id, list.options.value(0));
        wait(1500);
        if (why.isEmpty())
            waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("DDL"); }).id.isEmpty(); }, 30);
        const toAssistantContext::Control tabs = find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("DDL"); });
        if (why.isEmpty())
            why = tabs.id.isEmpty() ? QString("no tabs with DDL show") : toAssistantGui::setControl(browser, tabs.id, "DDL");
        wait(300);
        const QString chosen = find([&](const toAssistantContext::Control &c) { return c.id == list.id; }).current;
        const QString tab = find([&](const toAssistantContext::Control &c) { return c.id == tabs.id; }).current;
        step("Assistant: chooses Tables, a table and its DDL tab in the Schema Browser",
             why.isEmpty() && chosen == list.options.value(0) && tab == "DDL",
             why.isEmpty() ? QString("list %1, row %2, tab %3").arg(list.id, chosen, tab) : why);

        // MySQL writes the DDL itself (SHOW CREATE TABLE): the tab shows the
        // statement, not the table's name
        if (m_mysql)
        {
            QString ddl;
            int waited = 0;
            for (; ddl.isEmpty() && waited < 10000; waited += 250)
            {
                wait(250);
                if (QWidget *view = browser->findChild<QWidget *>("createView"))
                    if (toSqlText *text = view->findChild<toSqlText *>())
                        ddl = text->text().trimmed();
            }
            step("Schema Browser: the DDL tab shows the table's CREATE TABLE",
                 ddl.startsWith("CREATE TABLE", Qt::CaseInsensitive) && ddl.contains(chosen),
                 (ddl.isEmpty() ? QString("empty") : ddl.section('\n', 0, 0)) + QString(" after %1 ms").arg(waited));
        }

        // MySQL has no packages
        if (m_oracle)
        {
            // As the testing assistant went when TOra fell over: Packages, a
            // package, its Declaration, then another package. The list gives the
            // packages (the branch the tree shows), not the kinds of code.
            why = toAssistantGui::setControl(browser, "browserObjectType", "Packages");
            wait(1500);
            // a user with one package or none never has two: that much is waited for at most
            waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "list" && c.options.size() >= 2; }).id.isEmpty(); }, 10);
            const toAssistantContext::Control code = find([](const toAssistantContext::Control &c) { return c.kind == "list" && c.options.size() >= 2; });
            const bool packages = !code.options.isEmpty() && !code.options.contains("Procedure");
            if (why.isEmpty())
                why = code.id.isEmpty() ? QString("no list of packages shows") : toAssistantGui::setControl(browser, code.id, code.options.value(0));
            wait(1500);
            if (why.isEmpty())
                waitUntil([&] { return !find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("Declaration"); }).id.isEmpty(); }, 30);
            const toAssistantContext::Control parts = find([](const toAssistantContext::Control &c) { return c.kind == "tabs" && c.options.contains("Declaration"); });
            if (why.isEmpty())
                why = parts.id.isEmpty() ? QString("no Declaration tab shows") : toAssistantGui::setControl(browser, parts.id, "Declaration");
            wait(500);
            if (why.isEmpty())
                why = toAssistantGui::setControl(browser, code.id, code.options.value(1));
            wait(1500);
            if (why.isEmpty() && code.options.size() >= 2)
                waitUntil([&] { return find([&](const toAssistantContext::Control &c) { return c.id == code.id; }).current == code.options.value(1); }, 30);
            const QString second = find([&](const toAssistantContext::Control &c) { return c.id == code.id; }).current;
            if (code.id.isEmpty() || code.options.size() < 2)
                step("Assistant: a package, its Declaration, then another package", true, "not tested: the user owns fewer than two packages");
            else
            step("Assistant: a package, its Declaration, then another package",
                 why.isEmpty() && packages && second == code.options.value(1),
                 why.isEmpty() ? QString("rows %1; chosen %2").arg(code.options.mid(0, 3).join(", "), second) : why);
        }
    }

    // Closed as a user closes it: its grids go in the middle of the widgets
    // around them, which once took the program down (the Data tab heard from
    // its grid after its own buttons were gone)
    // And closed while its lists are read again: a read under way said
    // "done" to its grid as it went, and the grid went to the browser's
    // filter, gone a moment before (that took the program down too).
    if (alive && browser)
    {
        browser->refresh();
        const bool closed = toWorkSpaceSingle::Instance().closeToolWidget(browser);
        browser = nullptr;
        wait(500);
        step("Schema Browser: close it, its lists being read", closed, closed ? QString() : QString("it would not close"));
    }

    // The connection closed while the assistant holds a session of it, as
    // when TOra is closed with the assistant running: that session goes back
    // before the connection is gone, which once took the program down
    if (alive && m_connection)
    {
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        bool answered = false, told = false;
        QString said;
        const toAssistantStatement *any = toAssistantTools::statement("ddl_no_schema");
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &rows)
        {
            answered = true;
            said = rows.ok ? rows.rows.value(0).value(0) : rows.error;
        });
        for (int waited = 0; !answered && waited < 15000; waited += 100)
            wait(100);
        // and one that waits when the connection goes: it is told so
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &) { told = true; });
        session->run(*any, m_mysql ? "select current_user()" : m_pg ? "select current_user" : "select user from dual", {}, 1, [&](const toAssistantContext::Rows &) { told = true; });
        // what the test typed into its editors is not to be kept
        for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
            for (QsciScintilla *editor : tool->findChildren<QsciScintilla*>())
                editor->setModified(false);
        const bool closed = m_connection->closeWidgets();
        if (closed)
        {
            toConnectionRegistrySing::Instance().removeConnection(m_connection);
            m_connection = nullptr;
        }
        wait(200);
        delete session.data();
        step("Assistant: the connection closes while the assistant holds a session of it", answered && closed && told,
             QString("the assistant's query said %1%2").arg(said, closed ? QString() : QString("; the connection's tools would not close")));
        // With the connection gone its sessions are gone: the idle ones of
        // its pool stayed open on the server until TOra was closed
        if (closed)
        {
            waitUntil([] { return toConnectionSub::open() == 0; }, 20);
            QString where;
            for (const QPointer<toConnection> &left : toConnectionRegistrySing::Instance().closedInUse())
                if (left)
                    where += "; a closed connection: " + left->sessionsWhere();
            for (toConnection *still : toConnectionRegistrySing::Instance().connections())
                where += "; still registered: " + still->description(false) + ": " + still->sessionsWhere();
            step("Disconnect: no session of the connection stays open", toConnectionSub::open() == 0,
                 QString("%1 sessions still open%2").arg(toConnectionSub::open()).arg(where));
        }
    }

    printf("%d of %d steps failed\n", m_failed, m_steps);
    fflush(stdout);
    // without the questions of a program that is closed with work open
    leave(m_failed ? 1 : 0);
}

void toSmokeTest::helpPictures(toWorksheet *sheet, toBrowser *browser, const QString &folder)
{
    m_doing = "pictures for the help";
    QDir().mkpath(folder);
    QStringList saved, missed;
    const auto save = [&](QWidget *widget, const QString &name)
    {
        if (!widget)
        {
            missed << name;
            return;
        }
        wait(400);
        if (widget->grab().save(folder + "/" + name + ".png"))
            saved << name;
        else
            missed << name;
    };
    const QString table = qEnvironmentVariable("TORA_HELP_TABLE", "EMPLOYEES").toUpper();
    // one size for every picture of the main window, without the panels
    // that steps before opened (the template panel of Project Manager)
    m_window->showNormal();
    m_window->resize(1200, 800);
    for (QDockWidget *dock : m_window->findChildren<QDockWidget*>())
        dock->hide();
    wait(500);

    // the connection dialog, filled in as for this connection; the password is masked
    {
        toNewConnection dialog(m_window);
        dialog.Username->setText(m_connection->user());
        dialog.Password->setText("password");
        // a login by connect string (//host:port/service) is shown as the
        // dialog asks for it: host, port and service apart
        QString host = m_connection->host(), database = m_connection->database();
        static const QRegularExpression easy("^/*([^:/]+)(?::(\\d+))?/(.+)$");
        const QRegularExpressionMatch parts = easy.match(database);
        if (parts.hasMatch())
        {
            host = parts.captured(1);
            database = parts.captured(3);
            if (!parts.captured(2).isEmpty())
                dialog.Port->setValue(parts.captured(2).toInt());
        }
        dialog.Host->setCurrentText(host);
        dialog.Database->setCurrentText(database);
        dialog.show();
        save(&dialog, "new-connection");
        dialog.reject();
    }

    // the SQL Editor with a query and its rows
    if (sheet)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        sheet->editor()->setText(QString("select * from %1").arg(table.toLower()));
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(1000);
        // as the user runs it, and its rows waited for
        trigger(sheet, "Execute current statement");
        waitForRows(sheet, 20, nullptr);
        // its rows: an earlier step left the plan in front
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Result")
                    tabs->setCurrentIndex(i);
        wait(500);
        save(m_window, "sql-editor");
        sheet->editor()->setModified(false);
    }

    // the Schema Browser on the table: its columns, then its data
    if (browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        toAssistantGui::setControl(browser, "browserObjectType", "Tables");
        wait(1500);
        QString list;
        for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 5))
            if (control.kind == "list" && control.label.startsWith("Table Name", Qt::CaseInsensitive))
                list = control.id;
        // its list may still be read again (an earlier step changed its schema)
        QString chose = list.isEmpty() ? QString("no list") : toAssistantGui::setControl(browser, list, table);
        for (int waited = 0; !list.isEmpty() && !chose.isEmpty() && waited < 10000; waited += 500)
        {
            wait(500);
            chose = toAssistantGui::setControl(browser, list, table);
        }
        if (!list.isEmpty() && chose.isEmpty())
        {
            wait(1500);
            for (const char *page : { "Columns", "Data" })
                for (const toAssistantContext::Control &control : toAssistantGui::controls(browser, 1))
                    if (control.kind == "tabs" && control.options.contains(QString::fromLatin1(page)))
                    {
                        toAssistantGui::setControl(browser, control.id, QString::fromLatin1(page));
                        wait(4000);   // its rows, not "Please wait"
                        save(m_window, QString("schema-browser-%1").arg(QString::fromLatin1(page).toLower()));
                        break;
                    }
        }
        else
            missed << "schema-browser (no table " + table + ")";
    }

    // the assistant's dock
    for (QDockWidget *dock : m_window->findChildren<QDockWidget*>())
        if (dock->windowTitle().contains("Assistant", Qt::CaseInsensitive))
        {
            dock->show();
            wait(500);
            save(m_window, "assistant-dock");
            dock->hide();
        }

    // the help window on its contents
    toHelp::displayHelp(QString::fromLatin1("toc.html"));
    wait(800);
    QWidget *help = nullptr;
    for (QWidget *top : QApplication::topLevelWidgets())
        if (qobject_cast<toHelp*>(top) && top->isVisible())
            help = top;
    if (help)
        help->resize(1000, 700);
    save(help, "help-contents");
    if (help)
        help->close();

    // each page of the preferences
    {
        // at the size it opens at on a screen of a usual size (offscreen the
        // screen is small, and the dialog keeps within 90% of it)
        QSettings().remove("toPreferences/geometry");
        toPreferences preferences(m_window);
        preferences.resize(preferences.size().expandedTo(QSize(1100, 820)));
        preferences.show();
        for (int row = 0; row < preferences.TabSelection->count(); ++row)
        {
            QListWidgetItem *item = preferences.TabSelection->item(row);
            preferences.TabSelection->setCurrentItem(item);
            preferences.selectTab(item);
            save(&preferences, "preferences-" + toAssistantGui::slug(item->text()));
        }
        preferences.reject();
    }

    // the local index, at its own size
    {
        toMetadataIndexDialog index(*m_connection, m_window);
        index.show();
        save(&index, "local-index");
        index.reject();
    }

    // About, on its license
    {
        toAbout about(m_window, "About", false);
        about.show();
        if (QTabWidget *tabs = about.findChild<QTabWidget*>("aboutTabs"))
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "License")
                    tabs->setCurrentIndex(i);
        save(&about, "about-license");
        about.close();
    }

    step("Pictures for the help in " + folder, missed.isEmpty(), QString("%1 saved%2").arg(saved.size())
         .arg(missed.isEmpty() ? QString() : "; missing: " + missed.join(", ")));
}

// What a session of its own sees: the first value of the first row, "(none)" for no row
void toSmokeTest::rollBack(toWorksheet *sheet)
{
    // the test's own tidying up: a rollback the server refuses is a failed
    // step, not the end of the test
    try
    {
        sheet->rollbackChanges();
    }
    catch (const QString &problem)
    {
        step(m_doing + ": rolling back what the step left", false, problem);
    }
}

// Issue #62: a login that may read the dictionary (SELECT_CATALOG_ROLE) but
// has no privilege on another schema's objects saw that schema empty in the
// Schema Browser, which read the ALL_ views. With TORA_TEST_CATALOG_USER and
// TORA_TEST_CATALOG_PASS (a login with CREATE SESSION and SELECT_CATALOG_ROLE
// only) the browser's lists of the test login's schema are read as that login:
// each holds what the DBA_ view holds, where the ALL_ view holds nothing.
// What the audit of the tools (auditTools) found broken, each as a step.
void toSmokeTest::oldToolsTest(toBrowser *browser)
{
    // ---- Rollback Segments: it has opened for no connection since 2013 and
    // is offered nowhere until it is revived; its code is still in the program
    {
        toTool *rollback = nullptr;
        auto &tools = ToolsRegistrySing::Instance();
        for (auto i = tools.begin(); i != tools.end(); ++i)
            if (i.value() && i.value()->name() == QLatin1String("Rollback Segments"))
                rollback = i.value();
        QStringList found;
        if (rollback && rollback->offered())
            found << "offered";
        for (QAction *action : m_window->findChildren<QAction*>())
            if (action->text().remove('&') == "Rollback Segments")
                for (QObject *holder : action->associatedObjects())
                    if (qobject_cast<QMenu*>(holder) || qobject_cast<QToolBar*>(holder) || qobject_cast<QToolButton*>(holder))
                        found << QString("in %1").arg(holder->metaObject()->className());
        QWidget holder;
        if (rollback && rollback->configurationTab(&holder))
            found << "Preferences page";
        {
            toToolSetting page(&holder);
            if (auto *list = page.findChild<QTreeWidget*>("Enabled"))
                for (int i = 0; i < list->topLevelItemCount(); ++i)
                    if (list->topLevelItem(i)->text(0) == "Rollback Segments")
                        found << "Preferences, Tools";
        }
        step("Rollback Segments: kept in the program, offered nowhere (no menu entry, no button, no Preferences page, no line under Tools)",
             rollback && found.isEmpty(),
             !rollback ? QString("the tool is gone from the registry") : QString("found: [%1]").arg(found.join(", ")));
    }

    // the first row of a list, chosen as a user would
    const auto choose = [](QAbstractItemView *view)
    {
        if (!view || !view->model() || view->model()->rowCount() == 0)
            return false;
        const QModelIndex first = view->model()->index(0, 0);
        if (view->selectionModel())
            view->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
        emit view->clicked(first);
        return true;
    };
    const auto pageOf = [](QWidget *within, const QString &name) -> QWidget*
    {
        for (QTabWidget *tabs : within->findChildren<QTabWidget*>())
            for (int i = 0; i < tabs->count(); i++)
                if (tabs->tabText(i).remove(QChar('&')) == name)
                    return tabs->widget(i);
        return nullptr;
    };

    // PostgreSQL: the Info of a sequence was empty (the sequence was read as
    // a table by its bare name). It shows what the sequence is made of.
    if (m_pg)
    {
        m_doing = "Schema Browser: a sequence's Info";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        frontTab(browser, "Sequences");
        QWidget *page = pageOf(browser, "Sequences");
        QAbstractItemView *list = page ? page->findChild<QAbstractItemView*>() : nullptr;
        waitUntil([&] { return list && list->model() && list->model()->rowCount() > 0; }, 15);
        const bool chosen = choose(list);
        if (page)
            for (QTabWidget *tabs : page->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); i++)
                    if (tabs->tabText(i) == "Info")
                        tabs->setCurrentIndex(i);
        QStringList shown;
        const auto read = [&]
        {
            shown.clear();
            if (page)
                for (QLabel *label : page->findChildren<QLabel*>())
                    if (label->isVisible() && !label->text().simplified().isEmpty())
                        shown << label->text().simplified();
            return shown.size();
        };
        waitUntil([&] { return read() >= 8; }, 15);
        if (!chosen)
            printf("SKIP  Schema Browser, PostgreSQL: a sequence's Info: the schema has no sequence\n");
        else
            step("Schema Browser, PostgreSQL: the Info of a sequence shows what it is made of",
                 shown.contains("Increment") && shown.contains("Last value"), QString("%1 texts: %2").arg(shown.size()).arg(shown.join(" | ").left(200)));
        frontTab(browser, "Tables");
        wait(500);
    }

    // MySQL: the Access tab told a login that may not read the database
    // "mysql" so with an error, at every look. It shows what the login may
    // read of it, which may be nothing.
    if (m_mysql)
    {
        m_doing = "Schema Browser: Access";
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        if (!pageOf(browser, "Access"))
            printf("SKIP  Schema Browser, MySQL: the Access tab is not there\n");
        else
        {
            frontTab(browser, "Access");
            wait(1500);
            waitIdle(browser, 20);
            QString warning;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        warning = message->Message->text().simplified();
                        message->Message->clear();
                        message->hide();
                    }
            QAbstractItemView *list = pageOf(browser, "Access")->findChild<QAbstractItemView*>();
            step("Schema Browser, MySQL: the Access tab lists what the login may read of the database mysql and gives no error",
                 warning.isEmpty(), QString("%1 tables; %2").arg(list && list->model() ? list->model()->rowCount() : -1)
                 .arg(warning.isEmpty() ? QString("no warning") : warning.left(160)));
            frontTab(browser, "Tables");
            wait(500);
        }
    }

    // Oracle: ER Schema's button threw "Tried to get unknown SQL": its
    // statement was filed under version "8000", above every database. It
    // draws the tables of the schema that foreign keys join: three of the
    // test's own, made and dropped here.
    if (m_oracle)
    {
        m_doing = "ER Schema";
        const auto run = [&](const QString &sql)
        {
            try
            {
                toConnectionSubLoan session(*m_connection);
                toQuery query(session, sql, toQueryParams());
                query.eof();
                return QString();
            }
            catch (const QString &problem)
            {
                return problem;
            }
        };
        // Nothing is dropped beforehand: a table of one of these names that
        // this run did not make is not the test's to drop. Where one is in
        // the way the step is passed over, and says which.
        QStringList made;
        QString why;
        const QList<QPair<QString, QString>> tables =
        {
            { "TORA_ER_PARENT", "create table TORA_ER_PARENT (id number primary key)" },
            { "TORA_ER_CHILD", "create table TORA_ER_CHILD (id number primary key, parent_id number references TORA_ER_PARENT)" },
            { "TORA_ER_GRANDCHILD", "create table TORA_ER_GRANDCHILD (id number primary key, child_id number references TORA_ER_CHILD)" },
        };
        for (const QPair<QString, QString> &table : tables)
        {
            if (!why.isEmpty())
                break;
            why = run(table.second);
            if (why.isEmpty())
                made.prepend(table.first);
            else
                why = table.first + ": " + why;
        }
        toToolWidget *window = nullptr;
        if (why.isEmpty())
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "ER Schema" && tool->canHandle(*m_connection))
                    window = tool->createWindow();
        // the tool keeps one window to a connection: opened before, it is that one
        if (why.isEmpty() && !window)
            for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                if (each->inherits("toERSchema"))
                    window = each;
        if (window)
            toWorkSpaceSingle::Instance().setCurrentTool(window);
        int drawn = -1;
        bool pressed = false;
        if (window)
        {
            wait(500);
            pressed = trigger(window, "Start reversing");
            QGraphicsView *drawing = window->findChild<QGraphicsView*>();
            const auto items = [&] { return drawing && drawing->scene() ? int(drawing->scene()->items().size()) : -1; };
            waitUntil([&] { return items() >= 5; }, 30);
            drawn = items();
        }
        if (!why.isEmpty())
            printf("SKIP  ER Schema: the test's tables could not be made: %s\n", qPrintable(why.simplified().left(200)));
        else
            step("ER Schema: its button draws the tables of the schema that foreign keys join", pressed && drawn >= 5,
                 !window ? QString("the tool did not open") : QString("button %1; %2 items drawn (three tables, two foreign keys)").arg(pressed ? "pressed" : "NOT FOUND").arg(drawn));
        look("ER Schema");
        if (window)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(500);
        }
        // DB Extraction: a real extraction of two of those tables, first into
        // the tool's own tab, then into a file. The tool had no test of what
        // it writes.
        if (why.isEmpty())
        {
            m_doing = "DB Extraction";
            toToolWidget *extraction = nullptr;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "DB Extraction/Compare/Search" && tool->canHandle(*m_connection))
                    extraction = tool->createWindow();
            if (!extraction)
                for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                    if (each->inherits("toScript"))
                        extraction = each;
            QString problem;
            QString inTab, inFile;
            QTemporaryDir folder;
            const QString file = folder.filePath("extract.sql");
            if (!extraction)
                problem = "the tool did not open";
            else
            {
                toWorkSpaceSingle::Instance().setCurrentTool(extraction);
                wait(500);
                auto *extract = extraction->findChild<QRadioButton*>("Extract");
                auto *toTab = extraction->findChild<QRadioButton*>("OutputTab");
                auto *toFile = extraction->findChild<QRadioButton*>("OutputFile");
                auto *name = extraction->findChild<QLineEdit*>("Filename");
                auto *content = extraction->findChild<QCheckBox*>("IncludeContent");
                QWidget *source = extraction->findChild<QWidget*>("Source");
                auto *schemas = source ? source->findChild<QComboBox*>("SchemaComboBox") : nullptr;
                auto *tree = source ? source->findChild<QTreeView*>("ObjectsView") : nullptr;
                if (!extract || !toTab || !toFile || !name || !schemas || !tree)
                    problem = "a control of the tool was not found";
                else
                {
                    extract->click();
                    toTab->click();
                    if (content)
                        content->setChecked(false);
                    const QString schema = m_connection->user().toUpper();
                    const int at = schemas->findText(schema);
                    if (at < 0)
                        problem = QString("schema %1 is not in the tool's list of %2").arg(schema).arg(schemas->count());
                    else
                    {
                        schemas->setCurrentIndex(at);     // reads the schema's objects
                        wait(300);
                        QAbstractItemModel *model = tree->model();
                        QStringList chosen;
                        for (int i = 0; model && i < model->rowCount(); i++)
                        {
                            const QModelIndex owner = model->index(i, 0);
                            for (int j = 0; j < model->rowCount(owner); j++)
                            {
                                const QModelIndex kind = model->index(j, 0, owner);
                                if (kind.data().toString() != "TABLE")
                                    continue;
                                for (int k = 0; k < model->rowCount(kind); k++)
                                {
                                    const QModelIndex table = model->index(k, 0, kind);
                                    const QString text = table.data().toString();
                                    if (text == "TORA_ER_PARENT" || text == "TORA_ER_CHILD")
                                    {
                                        tree->selectionModel()->select(table, QItemSelectionModel::Select);
                                        chosen << text;
                                    }
                                }
                            }
                        }
                        if (chosen.size() != 2)
                            problem = QString("the tree offered %1 of the two tables").arg(chosen.size());
                        else
                        {
                            const auto text = [&]
                            {
                                QString all;
                                for (toSqlText *editor : extraction->findChildren<toSqlText*>())
                                    all += editor->text();
                                return all;
                            };
                            if (!trigger(extraction, "Perform defined extraction"))
                                problem = "the tool's button was not found";
                            waitUntil([&] { return text().contains("TORA_ER_CHILD"); }, 60);
                            inTab = text();
                            toFile->click();
                            name->setText(file);
                            trigger(extraction, "Perform defined extraction");
                            waitUntil([&] { return QFileInfo(file).size() > 0 && text().contains("generated to file"); }, 60);
                            QFile written(file);
                            if (written.open(QIODevice::ReadOnly))
                                inFile = QString::fromUtf8(written.readAll());
                            written.close();

                            // an object that fails: the file of the last run stays, the tab names what is missing
                            {
                                QFile mark(file);
                                if (mark.open(QIODevice::WriteOnly))
                                    mark.write("-- the run before\n");
                                mark.close();
                                QTimer yes;
                                yes.setInterval(20);
                                connect(&yes, &QTimer::timeout, this, [&]() {
                                    if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                                        for (QAbstractButton *button : box->buttons())
                                            if (button->text().remove('&') == "Yes")
                                                QTimer::singleShot(0, button, &QAbstractButton::click);
                                });
                                yes.start();
                                qputenv("TORA_TEST_EXTRACT_FAILS", "TORA_ER_CHILD");
                                if (m_window && m_window->statusBar())
                                    m_window->statusBar()->clearMessage();
                                QString warned;
                                trigger(extraction, "Perform defined extraction");
                                waitUntil([&] {
                                    for (QWidget *top : QApplication::topLevelWidgets())
                                        if (toMessage *message = qobject_cast<toMessage*>(top))
                                            if (message->isVisible() && message->Message->text().contains("could not be extracted"))
                                                warned = message->Message->text().simplified();
                                    return !warned.isEmpty();
                                }, 30);
                                yes.stop();
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible())
                                        {
                                            message->Message->clear();
                                            message->hide();
                                        }
                                QFile after(file);
                                QString kept;
                                if (after.open(QIODevice::ReadOnly))
                                    kept = QString::fromUtf8(after.readAll());
                                toTab->click();
                                trigger(extraction, "Perform defined extraction");
                                waitUntil([&] { return text().contains("could not be extracted"); }, 30);
                                const bool tabSays = text().contains("could not be extracted") && text().contains("TORA_ER_CHILD");
                                qunsetenv("TORA_TEST_EXTRACT_FAILS");
                                // the failure is expected: its warnings are not the tool's
                                for (QWidget *top : QApplication::topLevelWidgets())
                                    if (toMessage *message = qobject_cast<toMessage*>(top))
                                        if (message->isVisible())
                                        {
                                            message->Message->clear();
                                            message->hide();
                                        }
                                step("DB Extraction: an object that cannot be extracted leaves the file of the run before, and the tab names it",
                                     kept == "-- the run before\n" && warned.contains("TORA_ER_CHILD") && tabSays,
                                     QString("file now [%1]; warned: %2; tab names it: %3").arg(kept.left(60).simplified(), warned.left(160), tabSays ? "yes" : "no"));
                            }
                            toTab->click();
                            name->clear();
                        }
                    }
                }
            }
            // each table by its own CREATE TABLE, both keys, and the child's
            // reference to the parent: a script with the child alone, which
            // names the parent too, is not enough
            const auto whole = [](const QString &script)
            {
                const QString upper = script.toUpper();
                const QString name = QString::fromLatin1("(?:\"?\\w+\"?\\s*\\.\\s*)?\"?%1\"?\\b");
                const QList<QPair<QString, QString>> parts =
                {
                    { "CREATE TABLE of the parent", "CREATE\\s+TABLE\\s+" + name.arg("TORA_ER_PARENT") },
                    { "CREATE TABLE of the child", "CREATE\\s+TABLE\\s+" + name.arg("TORA_ER_CHILD") },
                    { "column PARENT_ID", "\\bPARENT_ID\\b" },
                    { "two primary keys", "PRIMARY\\s+KEY[\\s\\S]*PRIMARY\\s+KEY" },
                    { "the reference to the parent", "REFERENCES\\s+" + name.arg("TORA_ER_PARENT") },
                };
                QStringList missing;
                for (const QPair<QString, QString> &part : parts)
                    if (!QRegularExpression(part.second).match(upper).hasMatch())
                        missing << part.first;
                if (upper.count(QRegularExpression("CREATE\\s+TABLE\\b")) != 2)
                    missing << QString("%1 CREATE TABLE statements, not 2").arg(upper.count(QRegularExpression("CREATE\\s+TABLE\\b")));
                return missing;
            };
            const QStringList tabLacks = whole(inTab), fileLacks = whole(inFile);
            step("DB Extraction: two tables with their keys are written as statements, into the tool's tab and into a file",
                 problem.isEmpty() && tabLacks.isEmpty() && fileLacks.isEmpty(),
                 !problem.isEmpty() ? problem
                 : QString("tab: %1 characters, lacks [%2]; file: %3 characters, lacks [%4]")
                 .arg(inTab.size()).arg(tabLacks.join(", ")).arg(inFile.size()).arg(fileLacks.join(", ")));
            look("DB Extraction");
            if (extraction)
            {
                toWorkSpaceSingle::Instance().closeToolWidget(extraction);
                wait(500);
            }
        }
        for (const QString &table : std::as_const(made))
            run(QString("drop table %1 purge").arg(table));
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(300);
    }
}

// The audit of the tools: each one on the menus is opened on the test's
// connection, the first row of each of its lists is chosen and each of its
// tabs is shown, as a user going through the tool would. A line per tab
// says how long it took to come to rest, how many rows each list holds and
// what TOra said meanwhile (status line and the window of warnings).
// TORA_AUDIT_ALL=1 also offers the debugger and Server Tuning's views that
// are off by default. The tools that read the Diagnostics Pack's views
// (a license) are offered only by a switch of their own,
// TORA_AUDIT_DIAGNOSTICS_PACK=1.
void toSmokeTest::auditTools()
{
    if (qEnvironmentVariableIsSet("TORA_AUDIT_DIAGNOSTICS_PACK"))
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DiagnosticsPackBool, QVariant(true));
    if (qEnvironmentVariableIsSet("TORA_AUDIT_ALL"))
    {
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::DebuggerEnabledBool, QVariant(true));
        // Server Tuning's four views that work in the background, off by default
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::OverviewBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::FileIOBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::WaitsBool, QVariant(true));
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Tuning::ChartsBool, QVariant(true));
    }

    QStringList said;
    const QMetaObject::Connection hears = connect(m_window->statusBar(), &QStatusBar::messageChanged, this, [&said](const QString &text)
    {
        const QString line = text.simplified();
        if (!line.isEmpty() && (said.isEmpty() || said.last() != line))
            said << line;
    });
    const auto warned = []
    {
        QString text;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    text = message->Message->text().simplified();
                    message->Message->clear();
                    message->hide();
                }
        return text;
    };
    // no tab widget between the widget and the scope it is looked at in
    const auto directly = [](const QWidget *widget, const QWidget *scope)
    {
        for (const QWidget *up = widget->parentWidget(); up && up != scope; up = up->parentWidget())
            if (qobject_cast<const QTabWidget*>(up))
                return false;
        return true;
    };

    QStringList registry;
    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        const QString name = tool->menuItem() ? QString::fromLatin1(tool->menuItem()).remove(QChar('&')) : QString("(no menu entry) ") + tool->name();
        registry << QString("%1 [%2%3%4]").arg(name, tool->menuItem() ? "menu" : "no menu",
                                               tool->canHandle(*m_connection) ? ", takes this connection" : ", not for this connection",
                                               tool->offered() ? "" : ", not offered (switched off)");
    }
    printf("AUDIT-TOOLS  %s\n", qPrintable(registry.join("; ")));
    fflush(stdout);

    for (toTool *tool : ToolsRegistrySing::Instance())
    {
        if (!tool->menuItem() || !tool->canHandle(*m_connection) || !tool->offered())
            continue;
        const QString name = QString::fromLatin1(tool->menuItem()).remove(QChar('&'));
        // TORA_AUDIT_TOOL=<name>: that tool alone
        if (qEnvironmentVariableIsSet("TORA_AUDIT_TOOL") && qEnvironmentVariable("TORA_AUDIT_TOOL") != name)
            continue;
        m_doing = "audit " + name;
        said.clear();
        warned();
        const QList<toToolWidget*> before = toWorkSpaceSingle::Instance().toolWindowList();
        QString problem;
        toToolWidget *window = nullptr;
        QElapsedTimer opened;
        opened.start();
        try
        {
            window = tool->createWindow();
        }
        catch (const QString &thrown)
        {
            problem = thrown;
        }
        catch (...)
        {
            problem = "an exception";
        }
        wait(1500);
        if (!window)
            for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
                if (!before.contains(each))
                    window = each;
        if (!window)
        {
            printf("AUDIT  %s | (no window) | %s | said: %s | warning: %s\n", qPrintable(name), qPrintable(problem),
                   qPrintable(said.join(" / ").left(400)), qPrintable(warned().left(600)));
            fflush(stdout);
            continue;
        }
        QPointer<toToolWidget> alive(window);
        toWorkSpaceSingle::Instance().setCurrentTool(window);

        std::function<void(QWidget*, const QString&, int)> walk = [&](QWidget *scope, const QString &path, int depth)
        {
            if (!alive)
                return;
            QElapsedTimer taken;
            taken.start();
            wait(600);
            bool rested = waitIdle(window, 90);
            // the first row of each list in sight here, as a user would choose it
            QList<QAbstractItemView*> choosable = scope->findChildren<QAbstractItemView*>();
            if (QAbstractItemView *itself = qobject_cast<QAbstractItemView*>(scope))
                choosable.prepend(itself);
            for (QAbstractItemView *view : choosable)
                if (alive && view->isVisible() && (view == scope || directly(view, scope)) && view->model() && view->model()->rowCount() > 0
                        && !view->currentIndex().isValid() && !qobject_cast<QHeaderView*>(view))
                {
                    const QModelIndex first = view->model()->index(0, 0);
                    if (view->selectionModel())
                        view->selectionModel()->setCurrentIndex(first, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
                    else
                        view->setCurrentIndex(first);
                    emit view->clicked(first);
                }
            wait(600);
            if (!alive)
                return;
            rested = waitIdle(window, 90) && rested;
            wait(300);
            QStringList lists;
            // the page itself may be the list or the pane of text
            QList<QWidget*> inSight = scope->findChildren<QWidget*>();
            inSight.prepend(scope);
            int labels = 0, charts = 0;
            for (QWidget *each : inSight)
            {
                if (!each->isVisible() || (each != scope && !directly(each, scope)) || qobject_cast<QHeaderView*>(each))
                    continue;
                const QString called = each->objectName().isEmpty() || each->objectName().startsWith("qt_")
                                       ? QString::fromLatin1(each->metaObject()->className()) : each->objectName();
                if (QAbstractItemView *view = qobject_cast<QAbstractItemView*>(each))
                    lists << QString("%1 %2").arg(called, view->model() ? QString("%1 rows").arg(view->model()->rowCount()) : QString("nothing asked"));
                else if (QsciScintilla *editor = qobject_cast<QsciScintilla*>(each))
                    lists << QString("text %1 chars").arg(editor->length());
                else if (QPlainTextEdit *plain = qobject_cast<QPlainTextEdit*>(each))
                    lists << QString("text %1 chars").arg(plain->toPlainText().size());
                else if (QTextEdit *rich = qobject_cast<QTextEdit*>(each))
                    lists << QString("text %1 chars").arg(rich->toPlainText().size());
                else if (QGraphicsView *drawing = qobject_cast<QGraphicsView*>(each))
                    lists << QString("drawing of %1 items").arg(drawing->scene() ? drawing->scene()->items().size() : 0);
                else if (QLabel *label = qobject_cast<QLabel*>(each))
                    labels += label->text().simplified().isEmpty() ? 0 : 1;
                else if (called.contains("Chart") || called.contains("toResultBar") || called.contains("toResultLine") || called.contains("toResultPie"))
                    ++charts;
            }
            if (labels)
                lists << QString("%1 labels").arg(labels);
            if (charts)
                lists << QString("%1 charts").arg(charts);
            if (lists.isEmpty())
                lists << QString("(%1)").arg(QString::fromLatin1(scope->metaObject()->className()));
            printf("AUDIT  %s | %s | %lld ms%s | %s | said: %s | warning: %s\n", qPrintable(name), qPrintable(path.isEmpty() ? QString("(window)") : path),
                   (long long) taken.elapsed(), rested ? "" : " STILL BUSY", qPrintable(lists.join(", ")),
                   qPrintable(said.join(" / ").left(400)), qPrintable(warned().left(600)));
            fflush(stdout);
            said.clear();
            if (depth >= 3)
                return;
            for (QTabWidget *tabs : scope->findChildren<QTabWidget*>())
            {
                if (!alive || !tabs->isVisible() || !directly(tabs, scope))
                    continue;
                const int was = tabs->currentIndex();
                for (int i = 0; i < tabs->count() && alive; i++)
                {
                    const QString title = tabs->tabText(i).remove(QChar('&'));
                    if (!tabs->isTabEnabled(i) || !tabs->isTabVisible(i))
                    {
                        printf("AUDIT  %s | %s | tab greyed or hidden\n", qPrintable(name), qPrintable(path + (path.isEmpty() ? "" : " > ") + title));
                        continue;
                    }
                    tabs->setCurrentIndex(i);
                    if (QWidget *page = tabs->widget(i))
                        walk(page, path + (path.isEmpty() ? "" : " > ") + title, depth + 1);
                }
                if (alive && was >= 0)
                    tabs->setCurrentIndex(was);
            }
        };
        walk(window, QString(), 0);
        // tools that show nothing before their one button is pressed
        for (const QString &press : { QString("Start reversing"), QString("Generate report") })
            if (alive && (name == "ER Schema" || name == "AWR Report") && trigger(window, press))
            {
                wait(15000);
                walk(window, "after \"" + press + "\"", 0);
            }
        if (!problem.isEmpty())
            printf("AUDIT  %s | thrown on opening: %s\n", qPrintable(name), qPrintable(problem));
        if (!alive)
            printf("AUDIT  %s | THE WINDOW WENT AWAY while it was looked at\n", qPrintable(name));
        else
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            wait(800);
            const QString closing = warned();
            if (alive || !closing.isEmpty() || !said.isEmpty())
                printf("AUDIT  %s | closing | %s | said: %s | warning: %s\n", qPrintable(name), alive ? "STAYED OPEN" : "closed",
                       qPrintable(said.join(" / ").left(300)), qPrintable(closing.left(400)));
        }
        fflush(stdout);
        step("audit: " + name + " was gone through", true, QString("%1 ms").arg(opened.elapsed()));
    }
    disconnect(hears);
}

void toSmokeTest::lookTest()
{
    m_doing = "look";
    wait(500);
    QMainWindow *window = qobject_cast<QMainWindow*>(m_window);
    QToolBar *tools = window ? window->findChild<QToolBar*>("toolsToolbar") : nullptr;
    QToolBar *connections = window ? window->findChild<QToolBar*>("connectionToolbar") : nullptr;
    QAction *compact = window ? window->findChild<QAction*>("viewResetCompact") : nullptr;
    QAction *classic = window ? window->findChild<QAction*>("viewResetClassic") : nullptr;
    if (!tools || !connections || !compact || !classic)
    {
        step("A new profile: the compact layout and the Modern theme", false, "the toolbars or the Reset Layout entries were not found");
        return;
    }
    // the tools that are offered and have an icon: each has a button in the classic layout
    QList<QAction*> offered;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->offered() && !tool->getAction()->icon().isNull())
            offered << tool->getAction();
    const auto panels = [&]()
    {
        QStringList shown;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->isVisible())
                shown << QString::fromLatin1(let->metaObject()->className());
        shown.sort();
        return shown.join(",");
    };
    const auto toolButtons = [&]()
    {
        int count = 0;
        for (QAction *action : tools->actions())
            if (offered.contains(action))
                ++count;
        return count;
    };
    const auto allTools = [&]() -> QToolButton *
    {
        return tools->findChild<QToolButton*>("allToolsButton");
    };

    // ---- a new profile
    {
        QToolButton *all = allTools();
        int inMenu = 0;
        if (all && all->menu())
        {
            QList<QAction*> open = all->menu()->actions();
            while (!open.isEmpty())
            {
                QAction *action = open.takeFirst();
                if (action->menu())
                    open << action->menu()->actions();
                else if (offered.contains(action))
                    ++inMenu;
            }
        }
        const QString shown = panels();
        const bool themed = toLook::modern() && (toLook::modernStyle().isEmpty() ? !qApp->styleSheet().isEmpty()
                            : qApp->style()->name().compare(toLook::modernStyle(), Qt::CaseInsensitive) == 0
                              || (qobject_cast<QProxyStyle*>(qApp->style()) && qobject_cast<QProxyStyle*>(qApp->style())->baseStyle()->name().compare(toLook::modernStyle(), Qt::CaseInsensitive) == 0));
        step("A new profile: the tools used most and a Tools button in the first row, the connections and the assistant beside the work area, the Modern theme",
             all && toolButtons() >= 4 && toolButtons() <= 6 && inMenu == offered.size() && tools->y() == connections->y()
             && shown == "toAssistantDock,toViewConnections" && themed && tools->iconSize().width() == 20 && toLook::compactTools(),
             QString("%1 tool buttons and a menu of %2 of the %3 tools; tools toolbar at y %4, connections toolbar at y %5; panels shown: %6; "
                     "theme %7, style sheet of %8 characters, toolbar icons %9 px")
             .arg(toolButtons()).arg(inMenu).arg(offered.size()).arg(tools->y()).arg(connections->y()).arg(shown,
                     toLook::modern() ? "Modern" : "System").arg(qApp->styleSheet().size()).arg(tools->iconSize().width()));
    }

    // ---- View, Reset Layout: classic and back
    {
        classic->trigger();
        wait(800);
        const int classicButtons = toolButtons();
        const bool second = tools->y() > connections->y();
        const QString classicPanels = panels();
        const bool noMenu = !allTools();
        const bool kept = !toLook::compactTools();
        compact->trigger();
        wait(800);
        step("View, Reset Layout: Classic has a button for every tool in a second row and no panels, Compact is the new profile's again",
             classicButtons == offered.size() && second && classicPanels.isEmpty() && noMenu && kept
             && allTools() && toolButtons() <= 6 && tools->y() == connections->y() && panels() == "toAssistantDock,toViewConnections" && toLook::compactTools(),
             QString("classic: %1 of %2 tool buttons, second row %3, panels \"%4\"; compact again: %5 buttons, same row %6, panels %7")
             .arg(classicButtons).arg(offered.size()).arg(second).arg(classicPanels).arg(toolButtons()).arg(tools->y() == connections->y()).arg(panels()));
    }

    // ---- the theme: System takes the style sheet away, Modern puts it back
    {
        const QString modern = qApp->styleSheet();
        toLook::setModern(false);
        toLook::apply();
        const QString system = qApp->styleSheet();
        toLook::setModern(true);
        toLook::apply();
        step("Theme: System is the system's look, Modern is TOra's",
             system.isEmpty() && qApp->styleSheet() == modern && modern == toLook::styleSheet(),
             QString("style sheet: Modern %1 characters, System %2").arg(modern.size()).arg(system.size()));
    }

    // ---- the assistant's panel: one line and the buttons, the rest behind a link
    {
        QLabel *message = window->findChild<QLabel*>("assistantMessage");
        const QString first = message ? message->text() : QString("no label");
        if (message)
            emit message->linkActivated("tora:what");
        wait(200);
        const QString more = message ? message->text() : QString();
        if (message)
            emit message->linkActivated("tora:what");
        wait(200);
        const QString again = message ? message->text() : QString();
        step("Assistant panel: one line and the buttons; \"What is this?\" shows the rest and hides it again",
             message && first.contains("What is this?") && !first.contains("API key") && more.contains("API key") && more.contains("Less")
             && again == first,
             QString("at first %1 characters, with the rest %2").arg(first.size()).arg(more.size()));
    }

    // ---- the SQL Editor of a new profile: the results get the larger part,
    // the schema is chosen in one place, and CSV is separated by commas
    {
        toToolWidget *front = toWorkSpaceSingle::Instance().currentTool();
        toToolWidget *opened = nullptr;
        if (!front)
        {
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (!opened && tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "SQL Editor")
                    opened = tool->createWindow();
            wait(800);
            front = opened;
        }
        const auto shut = qScopeGuard([&] { if (opened) toWorkSpaceSingle::Instance().closeToolWidget(opened); });
        QSplitter *split = nullptr;
        if (front)
            for (QSplitter *each : front->findChildren<QSplitter*>())
                if (!split && each->orientation() == Qt::Vertical && each->count() == 2)
                    split = each;
        int boxes = 0;
        if (front)
            for (QComboBox *each : front->findChildren<QComboBox*>())
                if (each->inherits("toResultSchema") && each->isVisible())
                    ++boxes;
        QComboBox *mainBox = m_window->findChild<QComboBox*>("mainSchemaBox");
        const QString separator = toConfigurationNewSingle::Instance().option(ToConfiguration::Exporter::CsvSeparator).toString();
        const QList<int> sizes = split ? split->sizes() : QList<int>();
        step("SQL Editor of a new profile: the results get more of the height than the editor, one schema box, CSV separated by commas",
             front && split && sizes.value(1) > sizes.value(0) && boxes == 0 && mainBox && mainBox->isVisible() && separator == ",",
             !front ? QString("no tool in front")
             : QString("editor %1, results %2; schema boxes in the editor's toolbar %3, in the main toolbar %4; separator \"%5\"")
               .arg(sizes.value(0)).arg(sizes.value(1)).arg(boxes).arg(mainBox && mainBox->isVisible() ? "1" : "0", separator));
    }

    // ---- a docked panel's own close button closes it, in either layout and theme
    {
        toDocklet *connections = nullptr;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->inherits("toViewConnections"))
                connections = let;
        toMainWindow *main = toMainWindow::lookup();
        QAction *classic = m_window->findChild<QAction*>("viewResetClassic"), *compact = m_window->findChild<QAction*>("viewResetCompact");
        QStringList said;
        bool all = connections && main && classic && compact;
        for (int round = 0; all && round < 2; ++round)
        {
            if (round == 1)
            {
                // as a profile from before has it: every tool in a second row, the system's look
                classic->trigger();
                toLook::setModern(false);
                toLook::apply();
                wait(300);
            }
            main->showDocklet(connections, true);
            wait(400);
            QAbstractButton *closer = connections->findChild<QAbstractButton*>("qt_dockwidget_closebutton");
            if (!closer)
            {
                all = false;
                said << "no close button";
                break;
            }
            const bool docked = connections->isVisible() && !connections->isFloating();
            const QPoint at = closer->rect().center(), global = closer->mapToGlobal(at);
            QWidget *hit = QApplication::widgetAt(global);
            QWidget *target = hit ? hit : closer;
            QMouseEvent down(QEvent::MouseButtonPress, target->mapFromGlobal(global), global, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(target, &down);
            QMouseEvent up(QEvent::MouseButtonRelease, target->mapFromGlobal(global), global, Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(target, &up);
            wait(100);
            const bool closed = !connections->isVisible();
            wait(1200);
            const bool stays = !connections->isVisible();
            // its tab at the side brings it back where it was, docked, and hides it again
            QAbstractButton *tab = nullptr;
            for (QToolBar *bar : m_window->findChildren<QToolBar*>())
                for (QAbstractButton *each : bar->findChildren<QAbstractButton*>())
                    if (each->isVisible() && each->text().remove(QChar('&')) == connections->name())
                        tab = each;
            if (tab)
                tab->click();
            wait(400);
            const bool back = tab && connections->isVisible() && !connections->isFloating();
            if (tab)
                tab->click();
            wait(300);
            const bool hidden = tab && !connections->isVisible();
            all = all && docked && hit == closer && closed && stays && back && hidden;
            said << QString("%1: docked %2, under the pointer %3, closed %4, still closed after a second %5; its tab %6")
                 .arg(round == 0 ? "Compact, Modern" : "Classic, System", docked ? "yes" : "no",
                      hit ? QString::fromLatin1(hit->metaObject()->className()) : QString("nothing"), closed ? "yes" : "no", stays ? "yes" : "no",
                      !tab ? "not found" : back && hidden ? "shows it docked and hides it" : back ? "shows it docked, does not hide it"
                      : connections->isFloating() ? "brought it back detached" : "did not show it");
        }
        step("Connections panel, docked: its close button closes it, its tab at the side shows it docked again and hides it", all, said.join("; "));

        // its list tells two servers of one host apart: the port with the host, and the kind of database
        QTableView *list = connections ? connections->findChild<QTableView*>() : nullptr;
        QStringList headings, hosts;
        if (list && list->model())
        {
            for (int at = 0; at < list->model()->columnCount(); ++at)
            {
                const int column = list->horizontalHeader()->logicalIndex(at);
                if (!list->isColumnHidden(column))
                    headings << list->model()->headerData(column, Qt::Horizontal).toString();
            }
            for (int row = 0; row < list->model()->rowCount(); ++row)
                hosts << list->model()->index(row, 2).data().toString();
        }
        bool ported = !hosts.isEmpty();
        for (const QString &host : std::as_const(hosts))
            ported = ported && (host.isEmpty() || host.contains(QRegularExpression(":\\d+$")));
        step("Connections panel: the host with its port, and the kind of database in a column",
             list && headings == QStringList({ "Host", "Database", "Username", "Provider" }) && ported,
             QString("columns %1; hosts %2").arg(headings.join(", "), hosts.join(", ")));
        if (compact)
        {
            toLook::setModern(true);
            toLook::apply();
            compact->trigger();
        }
        wait(400);
    }

    // ---- QueryModel: opens for a query that joins tables, and stays closed once closed by hand
    {
        toDocklet *model = nullptr;
        for (const auto all = toDocklet::docklets(); toDocklet *let : all)
            if (let->inherits("toQueryModel"))
                model = let;
        toMainWindow *main = toMainWindow::lookup();
        const bool told = toQueryModel::joins("select * from a join b on a.x = b.x") && toQueryModel::joins("SELECT 1 FROM emp e, dept d WHERE e.d = d.d")
                          && toQueryModel::joins("with q as (select 1 x from dual) select * from q join q r on q.x = r.x")
                          && !toQueryModel::joins("select * from emp") && !toQueryModel::joins("update a set x = (select 1 from b join c on 1 = 1)")
                          && !toQueryModel::joins("select f(a, b) from dual");
        const bool before = toLook::queryModelOpens();
        bool closedStays = false, openedAllows = false;
        int found = 0;
        QString seen;
        if (model && main)
        {
            main->showDocklet(model, true);
            wait(300);
            toLook::setQueryModelOpens(true);
            model->close();
            wait(300);
            closedStays = !model->isVisible() && !toLook::queryModelOpens();
            // opened by hand again (its tab is still at the side), it may open by itself again
            main->showDocklet(model, true);
            found = 1;
            wait(300);
            openedAllows = model->isVisible() && toLook::queryModelOpens();
            seen = QString("entries %1, visible %2, opens %3").arg(found).arg(model->isVisible()).arg(toLook::queryModelOpens());
            main->showDocklet(model, false);
            wait(300);
            toLook::setQueryModelOpens(before);
        }
        step("QueryModel: a query of two tables is told from one of one; closed by hand it stays closed, opened by hand it may open by itself again",
             model && told && closedStays && openedAllows,
             QString("queries told apart %1; closed by hand stays closed %2; opened by hand allows it again %3").arg(told).arg(closedStays).arg(openedAllows) + " (" + seen + ")");
    }
}

void toSmokeTest::lookPictures()
{
    m_doing = "look";
    wait(1500);
    picture("main-window-empty");
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet*>(tool->createWindow());
    wait(1500);
    bool came = false;
    if (sheet)
    {
        sheet->editor()->setText(m_oracle ? "select level as id, 'row ' || level as name, sysdate + level as due\nfrom dual\nconnect by level <= 8;\n"
                                 : m_pg ? "select n as id, 'row ' || n as name, current_date + n as due\nfrom generate_series(1, 8) n;\n"
                                 : "select 1 as id, 'row 1' as name, current_date as due\nunion all\nselect 2, 'row 2', current_date + interval 1 day;\n");
        sheet->editor()->setCursorPosition(0, 5);
        sheet->editor()->setFocus();
        wait(300);
        came = trigger(sheet, "Execute current statement") && waitForRows(sheet, 30);
        wait(1000);
        sheet->editor()->setModified(false);
    }
    picture("main-window");
    step("The main window of a new profile, with a SQL Editor that ran a query", sheet && came,
         QString("pictures in %1").arg(QString::fromLocal8Bit(qgetenv("TORA_TEST_PICTURES"))));
}

void toSmokeTest::catalogRoleTest()
{
    // The Oracle client in use, and the rule that chose it (core/tooracleclientorder.h).
    // TORA_TEST_CLIENT_CHOSEN_AS names the rule a run expects ("ORACLE_HOME").
    {
        m_doing = "Oracle client: which one, and why";
        QString said;
        for (const QString &line : toLog::instance().lines())
            if (line.startsWith("Oracle client: ") && line.contains(", chosen as "))
                said = line;
        const QString expected = qEnvironmentVariable("TORA_TEST_CLIENT_CHOSEN_AS");
        step("Oracle client: the log names the client loaded and the rule that chose it",
             !said.isEmpty() && (expected.isEmpty() || said.endsWith(", chosen as " + expected)),
             said.isEmpty() ? QString("no such line in the log") : said + (expected.isEmpty() ? QString() : "; expected: " + expected));
    }
    // Statements the scanner for bind variables used to refuse ("Parsing
    // failed") before the database saw them, or read a bind into
    {
        m_doing = "Oracle statements the bind scanner used to refuse";
        const auto first = [&](const QString &sql)
        {
            try
            {
                toConnectionSubLoan loan(*m_connection);
                toQuery query(loan, sql, toQueryParams());
                return query.eof() ? QString("(no row)") : (QString) query.readValue();
            }
            catch (const QString &error)
            {
                return "ERROR " + error.simplified().left(90);
            }
        };
        const QString alias = first(QString::fromUtf8("select größe from (select 7 größe from dual)"));
        const QString amp = first("select 'a & b' || chr(38) from dual where 1 = 1 /* & { ? */");
        const QString comment = first("select 5 from dual -- no line end behind this :notabind");
        const QString quoted = first("select q'[it's :not a bind]' from dual");
        const QString open = first("select 'never closed from dual");
        step("Oracle: a name outside ASCII, a comment at the very end and a q-quoted string run; an unclosed string gets the database's own error",
             alias == "7" && amp == "a & b&" && comment == "5" && quoted == "it's :not a bind" && open.contains("ORA-01756") && !open.contains("Parsing failed"),
             QString::fromUtf8("größe: %1; with &: %2; comment with a colon at the end: %3; q-quoted: %4; unclosed string: %5").arg(alias, amp, comment, quoted, open));
    }
    // What TOra asks of an Oracle connection once (the DBA_ views the login
    // can read, the instances): in the background, never by the interface
    {
        m_doing = "Oracle connection: its questions asked in the background";
        waitUntil([&] { return toOracleFacts::known(*m_connection); }, 60);
        toOracleFacts::Facts facts;
        const bool known = toOracleFacts::get(*m_connection, &facts);
        step("Oracle connection: which dictionary views the login can read, and the instances, are asked in the background",
             known && toOracleFacts::askedOnInterfaceThread() == 0 && !facts.OwnInstance.isEmpty(),
             QString("answered: %1; asked by the interface's thread: %2 statements; %3 DBA_ views readable, %4 instance(s), this one %5")
             .arg(known ? "yes" : "NO").arg(toOracleFacts::askedOnInterfaceThread()).arg(facts.DbaViews.size()).arg(facts.Instances).arg(facts.OwnInstance));
        // a cluster whose GV$ views the login cannot read: the V$ views, and the log says why
        if (qEnvironmentVariableIsSet("TORA_TEST_FORCE_CLUSTER") && qEnvironmentVariableIsSet("TORA_TEST_GV_UNREADABLE"))
        {
            const bool cluster = toOracleCluster::is(*m_connection);
            QString said;
            for (const QString &line : toLog::instance().lines())
                if (line.contains("GV$ views cannot be read"))
                    said = line;
            step("Oracle cluster: GV$ views that cannot be read leave the connection on the V$ views, said in the log only",
                 !cluster && !said.isEmpty(), QString("cluster statements: %1; log: %2").arg(cluster ? "ON" : "off", said.left(220)));
        }
    }
    // A drop-down list whose read fails: said, logged, and the list usable again
    {
        m_doing = "A drop-down list whose read fails";
        toToolWidget *holder = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !holder)
                holder = tool->createWindow();
        if (holder)
        {
            wait(1000);
            auto *list = new toResultCombo(holder);
            list->setLogName("Smoke list");
            list->setSQL(QString("select tora_no_such_column from dual"));
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            list->refresh();
            QString failed, schemaRead;
            waitUntil([&]
            {
                for (const QString &line : toLog::instance().lines())
                    if (line.startsWith("Smoke list") && line.contains("read failed"))
                        failed = line;
                return !failed.isEmpty();
            }, 20);
            for (const QString &line : toLog::instance().lines())
                if (line.startsWith("Schema list") && (line.contains("entries")))
                    schemaRead = line;
            // and said: TOra's window of warnings holds the database's answer (taken away here: it is this step's)
            bool said = false;
            wait(500);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible() && message->Message->text().contains("TORA_NO_SUCH_COLUMN"))
                    {
                        said = true;
                        message->Message->clear();
                        message->hide();
                    }
            step("Drop-down lists: a read that fails is said and logged and leaves the list usable; the schema list logs its reads",
                 !failed.isEmpty() && said && !list->signalsBlocked() && !schemaRead.isEmpty(),
                 QString("log: %1; shown to the user: %4; signals %2; schema list: %3").arg(failed.left(160), list->signalsBlocked() ? "BLOCKED" : "free", schemaRead.left(120), said ? "yes" : "NO"));
            toWorkSpaceSingle::Instance().closeToolWidget(holder);
            wait(500);
        }
        else
            step("Drop-down lists: a read that fails is said and logged and leaves the list usable; the schema list logs its reads", false, "no Schema Browser window");
    }
    const QString user = qEnvironmentVariable("TORA_TEST_CATALOG_USER");
    const QString pass = qEnvironmentVariable("TORA_TEST_CATALOG_PASS");
    if (user.isEmpty() || pass.isEmpty())
    {
        step("Schema Browser for a login with SELECT_CATALOG_ROLE only: skipped", true, "TORA_TEST_CATALOG_USER and TORA_TEST_CATALOG_PASS are not set");
        return;
    }
    m_doing = "Schema Browser for a login with SELECT_CATALOG_ROLE only";
    const QString owner = m_connection->user().toUpper();
    toConnection *other = nullptr;
    QString why;
    try
    {
        toConnectionOptions second = m_connection->connectionOptions();
        second.username = user;
        second.password = pass;
        second.schema.clear();
        other = new toConnection(second);
        toConnectionRegistrySing::Instance().addConnection(other);
    }
    catch (const QString &error)
    {
        why = error;
        other = nullptr;
    }
    step("Dictionary login: connected", other != nullptr, other ? QString("as %1").arg(user) : why);
    if (!other)
        return;

    const auto count = [&](const QString &sql, const toQueryParams &params, QString *error = nullptr)
    {
        int rows = 0;
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, sql, params);
            const int columns = qMax(1, int(query.columns()));
            while (!query.eof())
            {
                for (int c = 0; c < columns; ++c)
                    query.readValue();
                ++rows;
            }
        }
        catch (const QString &thrown)
        {
            if (error)
                *error = thrown.left(120);
            return -1;
        }
        return rows;
    };
    const auto number = [&](const QString &sql)
    {
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, sql, toQueryParams());
            return query.eof() ? -1 : ((QString) query.readValue()).toInt();
        }
        catch (const QString &)
        {
            return -1;
        }
    };

    waitUntil([&] { return toOracleFacts::known(*other); }, 60);
    const QSet<QString> can = toDbaViews::readable(*other);
    step("Dictionary login: TOra finds that it may read the DBA_ views", can.size() == toDbaViews::views().size(),
         QString("%1 of %2 views readable").arg(can.size()).arg(toDbaViews::views().size()));
    // the same question for the test's own login, whatever it may read: the lists then name the views it can
    const QSet<QString> mine = toDbaViews::readable(*m_connection);
    const QString minesTables = toSQL::string("toBrowser:ListTables", *m_connection);
    step("Dictionary views: a login's lists read DBA_ exactly when it may",
         mine.contains("ALL_TABLES") == minesTables.contains("DBA_ALL_TABLES", Qt::CaseInsensitive)
         && toDbaViews::rewritten("select 1 from sys.all_tab_privs a, all_tables b, SYS.ALL_ALL_TABLES c, all_tables_x d", can)
            .compare("select 1 from (SELECT tora_p.*, tora_p.owner AS table_schema FROM SYS.DBA_TAB_PRIVS tora_p) a, SYS.DBA_TABLES b, SYS.DBA_ALL_TABLES c, all_tables_x d", Qt::CaseInsensitive) == 0
         && toDbaViews::rewritten("select 1 from all_tables", QSet<QString>()) == "select 1 from all_tables",
         QString("the test's login: %1 of the views; its list of tables reads %2").arg(mine.size())
         .arg(minesTables.contains("DBA_", Qt::CaseInsensitive) ? "DBA_ALL_TABLES" : "ALL_ALL_TABLES"));

    // each list of the browser: the statement TOra runs for this login, against the two views
    struct List { const char *what; const char *statement; const char *view; const char *where; };
    const List lists[] =
    {
        { "tables",      "toBrowser:ListTables",      "all_tables", "owner = '%1' AND iot_name IS NULL" },
        { "views",       "toBrowser:ListView",        "views",      "owner = '%1'" },
        { "indexes",     "toBrowser:ListIndex",       "indexes",    "owner = '%1'" },
        { "sequences",   "toBrowser:ListSequence",    "sequences",  "sequence_owner = '%1'" },
        { "synonyms",    "toBrowser:ListSynonym",     "synonyms",   "table_owner = '%1' OR owner = '%1'" },
        { "triggers",    "toBrowser:ListTrigger",     "triggers",   "owner = '%1'" },
        { "directories", "toBrowser:ListDirectories", "directories", "owner = 'SYS' OR owner = '%1'" }
    };
    QStringList told, wrong;
    for (const List &list : lists)
    {
        QString error;
        const QString sql = toSQL::string(list.statement, *other);
        const int listed = count(sql, toQueryParams() << owner << QString("%"), &error);
        const int before = number(QString("SELECT COUNT(*) FROM sys.all_%1 WHERE %2").arg(list.view, QString(list.where).arg(owner)));
        const int there = number(QString("SELECT COUNT(*) FROM sys.dba_%1 WHERE %2").arg(list.view, QString(list.where).arg(owner)));
        told << QString("%1: %2 listed, DBA_ holds %3, ALL_ %4").arg(list.what).arg(listed).arg(there).arg(before);
        if (listed < 0 || listed != there || sql.contains("ALL_" + QString(list.view), Qt::CaseInsensitive) || !error.isEmpty())
            wrong << QString("%1 (%2 listed, %3 there%4)").arg(list.what).arg(listed).arg(there).arg(error.isEmpty() ? QString() : ": " + error);
    }
    // the Grants page of an object, and the grants of the DDL: DBA_TAB_PRIVS, its owner column under the name the statements use
    {
        QString granted;
        try
        {
            toConnectionSubLoan loan(*other);
            toQuery query(loan, QString("SELECT table_name FROM (SELECT table_name, COUNT(*) n FROM sys.dba_tab_privs WHERE owner = '%1' GROUP BY table_name ORDER BY n DESC, table_name) WHERE ROWNUM = 1").arg(owner), toQueryParams());
            if (!query.eof())
                granted = (QString) query.readValue();
        }
        catch (const QString &) {}
        QString error;
        const QString sql = toSQL::string("toBrowser:AnyGrants", *other);
        const int listed = granted.isEmpty() ? -1 : count(sql, toQueryParams() << owner << granted, &error);
        const int there = number(QString("SELECT COUNT(*) FROM sys.dba_tab_privs WHERE owner = '%1' AND table_name = '%2'").arg(owner, granted));
        const int before = number(QString("SELECT COUNT(*) FROM sys.all_tab_privs WHERE table_schema = '%1' AND table_name = '%2'").arg(owner, granted));
        if (granted.isEmpty())
            step("Dictionary login: the Grants page skipped", true, QString("no object of %1 has a grant").arg(owner));
        else
            step("Dictionary login: the Grants page of another schema's object lists its grants",
                 listed > 0 && listed == there && before < there && sql.contains("DBA_TAB_PRIVS") && error.isEmpty(),
                 QString("%1.%2: %3 listed, DBA_TAB_PRIVS holds %4, ALL_TAB_PRIVS shows %5%6").arg(owner, granted).arg(listed).arg(there).arg(before)
                 .arg(error.isEmpty() ? QString() : "; " + error));
    }
    const int tables = number(QString("SELECT COUNT(*) FROM sys.dba_all_tables WHERE owner = '%1' AND iot_name IS NULL").arg(owner));
    const int seenBefore = number(QString("SELECT COUNT(*) FROM sys.all_all_tables WHERE owner = '%1'").arg(owner));
    step("Dictionary login: every list of the Schema Browser holds what the DBA_ view holds (issue #62)",
         wrong.isEmpty() && tables > 0 && seenBefore < tables,
         told.join("; ") + (wrong.isEmpty() ? QString() : " || WRONG: " + wrong.join(", ")));

    // the browser itself, as that login: the other schema's tables, and the columns of one
    toBrowser *browser = nullptr;
    toConnectionRegistrySing::Instance().changeConnection(*other);
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Schema Browser" && !browser)
            browser = qobject_cast<toBrowser*>(tool->createWindow());
    toConnectionRegistrySing::Instance().changeConnection(*m_connection);
    int shown = -1, columns = -1;
    QString chosen;
    if (browser)
    {
        toWorkSpaceSingle::Instance().setCurrentTool(browser);
        wait(1500);
        toResultSchema *schema = browser->findChild<toResultSchema*>();
        waitUntil([&] { return schema && schema->findText(owner) >= 0; }, 60);
        if (schema && schema->findText(owner) >= 0)
        {
            schema->setCurrentIndex(schema->findText(owner));
            emit schema->activated(schema->currentIndex());   // as a choice with the mouse
        }
        // (the names come from the cache of object names, read for that schema now)
        QStringList first;
        const bool listed = schema && schema->currentText() == owner && waitForRows(browser, 240, &first);
        QTableView *names = nullptr;
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->model() && view->model()->rowCount() > (names ? names->model()->rowCount() : 0)
                    && QString(view->metaObject()->className()).contains("Schema"))
                names = view;
        if (listed && names)
        {
            wait(2000);
            shown = names->model()->rowCount();
            const int nameColumn = names->model()->columnCount() > 1 ? 1 : 0;
            names->selectionModel()->setCurrentIndex(names->model()->index(0, nameColumn), QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
            chosen = names->model()->index(0, nameColumn).data().toString();
            waitUntil([&]
            {
                for (toResultCols *cols : browser->findChildren<toResultCols*>())
                    for (QTableView *view : cols->findChildren<QTableView*>())
                        if (view->model() && view->model()->rowCount() > 0)
                            columns = view->model()->rowCount();
                return columns > 0;
            }, 60);
        }
    }
    look("Dictionary login: the Schema Browser");
    QString state;
    if (browser && (shown <= 0 || columns <= 0))
    {
        QStringList combos, grids;
        for (const QComboBox *combo : browser->findChildren<QComboBox*>())
            if (combo->isVisible())
                combos << QString("%1 of %2").arg(combo->currentText().left(30)).arg(combo->count());
        for (QTableView *view : browser->findChildren<QTableView*>())
            grids << QString("%1%2:%3").arg(view->metaObject()->className(), view->isVisible() ? "(v)" : "").arg(view->model() ? view->model()->rowCount() : -1);
        state = QString("; its schema \"%1\", connection %2, drop-downs: %3; cache being read: %5; grids: %4")
                .arg(browser->schema(), browser->connection().description(false), combos.join(", "), grids.join(" ").left(500),
                     other->getCache().cacheRefreshRunning() ? "yes" : "no");
    }
    step("Dictionary login: the Schema Browser lists the other schema's tables and shows the columns of one (issue #62)",
         browser && shown > 0 && columns > 0,
         browser ? QString("schema %1: %2 tables shown (DBA_ holds %3, ALL_ %4); %5: %6 columns%7").arg(owner).arg(shown).arg(tables).arg(seenBefore).arg(chosen).arg(columns).arg(state)
                 : QString("no browser window for that connection"));
    if (browser)
        toWorkSpaceSingle::Instance().closeToolWidget(browser);
    wait(500);
    toConnectionRegistrySing::Instance().removeConnection(other);
    wait(1000);
}

void toSmokeTest::debuggerTest()
{
    // Experimental in 4.0: off by default, nothing of it offered; the
    // steps after this one switch it on (the test's own preferences)
    {
        m_doing = "PL/SQL Debugger switched off";
        toTool *debuggerTool = nullptr, *editorTool = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Debugger")
                debuggerTool = tool;
            else if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
                editorTool = tool;
        // what is offered with the switch as it stands: tool, its page, Debug in a new PL/SQL Editor, the main menus
        auto offered = [&] {
            QStringList found;
            if (debuggerTool && debuggerTool->offered())
                found << "tool";
            QWidget holder;
            if (debuggerTool && debuggerTool->configurationTab(&holder))
                found << "Preferences page";
            if (auto *editor = editorTool ? qobject_cast<toPLSQL*>(editorTool->createWindow()) : nullptr)
            {
                QAction *debug = editor->findChild<QAction*>("plsqlDebug");
                if (!debug)
                    found << "(no plsqlDebug action)";
                else if (debug->isVisible())
                    found << "PL/SQL Editor Debug";
                toWorkSpaceSingle::Instance().closeToolWidget(editor);
                wait(300);
            }
            else
                found << "(no PL/SQL Editor)";
            if (auto *main = qobject_cast<QMainWindow*>(m_window))
                for (QMenu *menu : main->menuBar()->findChildren<QMenu*>())
                    for (QAction *action : menu->actions())
                        if (action->text() == "PL/SQL Debugger" && action->isVisible())
                            found << "menu " + menu->title().remove('&');
            return found;
        };
        auto &configuration = toConfigurationNewSingle::Instance();
        const bool byDefault = !configuration.option(ToConfiguration::Global::DebuggerEnabledBool).toBool();
        const QStringList off = offered();
        configuration.setOption(ToConfiguration::Global::DebuggerEnabledBool, true);
        // (the main menus are made at the start, so the tool shows there from the next one)
        const QStringList on = offered();
        const bool onWhole = on.contains("tool") && on.contains("Preferences page") && on.contains("PL/SQL Editor Debug");
        step("PL/SQL Debugger: off by default and then nothing of it offered; switched on, the tool, its page and Debug are",
             byDefault && off.isEmpty() && onWhole,
             QString("default %1; offered when off: [%2]; when on: [%3]").arg(byDefault ? "off" : "ON", off.join(", "), on.join(", ")));
    }
    const QString name = "Debugger, DBMS_DEBUG";
    m_doing = name;
    if (otherSession("select count(*) from session_privs where privilege = 'DEBUG CONNECT SESSION'") != "1")
    {
        step(name + ": skipped", true, "the login lacks DEBUG CONNECT SESSION");
        return;
    }
    const QString owner = otherSession("select user from dual");
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("debugger"))
    {
        // Run alone: the engine's log to the output, to read a failure from
        toDebugLog::setSink([](const QString &line) { printf("log %s\n", qPrintable(line)); fflush(stdout); });
        toDebugLog::setEnabled(true);
    }
    // Line numbers below are those of the stored source: keep them in step
    const QString procedure =
        "create or replace procedure tora_dbg_smoke(p_in in number, p_out out varchar2) is\n" // 1
        "  type t_list is table of number index by pls_integer;\n"                            // 2
        "  l_count number := 0;\n"                                                            // 3
        "  l_list t_list; l_nums sys.odcinumberlist := sys.odcinumberlist(7, 8);\n"           // 4
        "  l_name varchar2(30) := 'start'; l_two varchar2(30) := 'one' || chr(10) || 'two';\n" // 5
        "begin\n"                                                                             // 6
        "  for i in 1 .. 3 loop\n"                                                            // 7
        "    l_list(i) := i * p_in;\n"                                                        // 8
        "    l_count := l_count + 1;\n"                                                       // 9
        "  end loop; dbms_output.put_line('loop over');\n"                                    // 10
        "  l_name := 'loop done';\n"                                                          // 11
        "  tora_dbg_smoke_pkg.bump(l_count);\n"                                               // 12
        "  dbms_output.put_line('count ' || l_count || ' ' || l_name);\n"                     // 13
        "  p_out := l_name;\n"                                                                // 14
        "end;";                                                                               // 15
    const QString specification =
        "create or replace package tora_dbg_smoke_pkg is\n"
        "  g_total number := 0;\n"
        "  procedure bump(p_by in number);\n"
        "  function twice(p in number) return number;\n"
        "end;";
    const QString body =
        "create or replace package body tora_dbg_smoke_pkg is\n"  // 1
        "  procedure bump(p_by in number) is\n"                   // 2
        "  begin\n"                                               // 3
        "    g_total := g_total + twice(p_by) - p_by;\n"         // 4
        "  end;\n"                                                // 5
        "  function twice(p in number) return number is\n"       // 6
        "  begin\n"                                               // 7
        "    return p * 2;\n"                                     // 8
        "  end;\n"                                                // 9
        "end;";
    const QString function =
        "create or replace function tora_dbg_smoke_fn(p_flag in boolean, p_when in out date, p_note out varchar2,\n"
        "                                             p_skip in number default 5) return number is\n"
        "begin\n"
        "  p_when := p_when + 1;\n"
        "  p_note := case when p_flag then 'yes' else 'no' end;\n"
        "  return p_skip * 2;\n"
        "end;";
    // A handled exception (line 6), then an unhandled one (line 11) when p_mode = 1; a CLOB of 100 characters
    const QString raising =
        "create or replace procedure tora_dbg_smoke_exc(p_mode in number) is\n"   // 1
        "  l_num number := 1;\n"                                                  // 2
        "  l_text clob := rpad('x', 100, 'x'); l_long clob := rpad('y', 300, 'y');\n" // 3
        "begin\n"                                                                 // 4
        "  begin\n"                                                               // 5
        "    l_num := l_num / 0;\n"                                               // 6
        "  exception\n"                                                           // 7
        "    when zero_divide then\n"                                             // 8
        "      l_num := -1;\n"                                                    // 9
        "  end;\n"                                                                // 10
        "  if p_mode = 1 then l_num := to_number('abc'); end if;\n"               // 11
        "end;";
    // 10,000 NO_DATA_FOUNDs, each handled: the cost of exception events
    const QString notFound =
        "create or replace procedure tora_dbg_smoke_ndf is\n"
        "  l_n number;\n"
        "begin\n"
        "  for i in 1 .. 10000 loop\n"
        "    begin\n"
        "      select 1 into l_n from dual where 1 = 0;\n"
        "    exception\n"
        "      when no_data_found then null;\n"
        "    end;\n"
        "  end loop;\n"
        "end;";
    QStringList made;
    for (const QString &sql : {specification, body, procedure, function, raising, notFound,
                               QString("alter procedure tora_dbg_smoke_ndf compile debug"),
                               QString("alter procedure tora_dbg_smoke_exc compile debug"),
                               QString("alter package tora_dbg_smoke_pkg compile debug"),
                               QString("alter procedure tora_dbg_smoke compile debug"),
                               QString("alter function tora_dbg_smoke_fn compile debug")})
    {
        const QString said = otherSession(sql);
        if (said.startsWith("error: "))
            made.append(said);
    }
    const QString status = otherSession("select count(*) from user_objects where object_name in ('TORA_DBG_SMOKE', 'TORA_DBG_SMOKE_PKG', 'TORA_DBG_SMOKE_FN', 'TORA_DBG_SMOKE_EXC', 'TORA_DBG_SMOKE_NDF') and status = 'VALID'");
    auto dropAll = [&] {
        otherSession("drop procedure tora_dbg_smoke");
        otherSession("drop package tora_dbg_smoke_pkg");
        otherSession("drop function tora_dbg_smoke_fn");
        otherSession("drop procedure tora_dbg_smoke_exc");
        otherSession("drop procedure tora_dbg_smoke_ndf");
        otherSession("drop table tora_dbg_smoke_lock purge");
        otherSession("drop package tora_dbg_smoke_init");
        otherSession("drop procedure tora_dbg_smoke_ins");
        otherSession("drop table tora_dbg_smoke_rows purge");
    };
    if (!made.isEmpty() || status != "6")
    {
        step(name + ": scratch units made and compiled for debugging", false, made.isEmpty() ? QString("valid units: %1 of 6").arg(status) : made.join(" | "));
        dropAll();
        return;
    }

    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const toDebugUnit unit = call.unit;
    const toDebugUnit package{owner, "TORA_DBG_SMOKE_PKG", "PACKAGE BODY"};

    auto *session = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
    session->setStopLimit(30000);
    // What came back, read by the steps
    QList<toDebugStop> stops;
    QList<toDebugOutcome> outcomes;
    QStringList output;
    QStringList failures;
    QList<toDebugFrame> frames;
    QList<toDebugValue> values;
    QList<toDebugValue> elements;
    QList<int> set;
    toDebugValue evaluated;
    bool haveFrames = false, haveValues = false, haveElements = false, haveEvaluated = false, changed = false;
    QObject::connect(session, &toDebugSession::stopped, session, [&](const toDebugStop &stop) { stops.append(stop); });
    QObject::connect(session, &toDebugSession::finished, session, [&](const toDebugOutcome &outcome) { outcomes.append(outcome); });
    QObject::connect(session, &toDebugSession::output, session, [&](const QStringList &lines) { output += lines; });
    QObject::connect(session, &toDebugSession::requestFailed, session, [&](const QString &request, const QString &why) { failures.append(request + ": " + why); });
    QObject::connect(session, &toDebugSession::breakpointFailed, session, [&](int id, const QString &why) { failures.append(QString("breakpoint %1: %2").arg(id).arg(why)); });
    QObject::connect(session, &toDebugSession::breakpointSet, session, [&](int id, int) { set.append(id); });
    QObject::connect(session, &toDebugSession::stack, session, [&](const QList<toDebugFrame> &list) { frames = list; haveFrames = true; });
    QObject::connect(session, &toDebugSession::variables, session, [&](int, const QList<toDebugValue> &list) { values = list; haveValues = true; });
    QObject::connect(session, &toDebugSession::children, session, [&](qint64, const QList<toDebugValue> &list) { elements = list; haveElements = true; });
    QObject::connect(session, &toDebugSession::evaluated, session, [&](int, const QString &, const toDebugValue &value) { evaluated = value; haveEvaluated = true; });
    QObject::connect(session, &toDebugSession::valueSet, session, [&](qint64, const toDebugValue &) { changed = true; });
    auto halted = [&](int count) { return waitUntil([&] { return stops.size() >= count || !outcomes.isEmpty(); }, 60) && stops.size() >= count; };
    auto valueOf = [](const QList<toDebugValue> &list, const QString &named) -> const toDebugValue * {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return &value;
        return nullptr;
    };
    auto shownAs = [&](const QList<toDebugValue> &list, const QString &named) {
        const toDebugValue *value = valueOf(list, named);
        return !value ? QString("(missing)") : value->isNull ? QString("(null)") : value->text;
    };
    auto listed = [](const QList<toDebugValue> &list) {
        QStringList all;
        for (const toDebugValue &value : list)
            all.append(value.name + "=" + (value.isNull ? QString("(null)") : value.text));
        return all.join(", ");
    };

    // A breakpoint in the procedure, after the loop
    const int breakpoint = session->setBreakpoint(unit, 11);
    QString why;
    session->start(call, &why);
    const bool atBreakpoint = halted(1) && stops.first().reason == toDebugStop::Breakpoint && stops.first().line == 11
                              && stops.first().unit.name == "TORA_DBG_SMOKE" && stops.first().breakpoint == breakpoint;
    const QStringList outputAtHalt = output;
    step(name + ": the run halts at a breakpoint in a stored procedure",
         atBreakpoint && set.contains(breakpoint),
         !why.isEmpty() ? why
         : stops.isEmpty() ? QString("no halt; %1").arg(outcomes.isEmpty() ? failures.join(" | ") : outcomes.first().error + " " + outcomes.first().hint)
         : QString("halted at %1:%2, reason %3, breakpoint %4; %5").arg(stops.first().unit.text()).arg(stops.first().line).arg(int(stops.first().reason)).arg(stops.first().breakpoint).arg(failures.join(" | ")));
    step(name + ": what the run wrote with DBMS_OUTPUT before the halt is shown at the halt",
         atBreakpoint && outputAtHalt == QStringList{"loop over"},
         "output at the halt: " + outputAtHalt.join(" / "));
    if (!atBreakpoint)
    {
        session->stop();
        waitUntil([&] { return !outcomes.isEmpty(); }, 35);
        delete session;
        dropAll();
        return;
    }

    session->requestStack();
    waitUntil([&] { return haveFrames || !failures.isEmpty(); }, 30);
    step(name + ": the stack names the procedure over the anonymous call",
         frames.size() == 2 && frames.at(0).unit.name == "TORA_DBG_SMOKE" && frames.at(0).line == 11 && frames.at(1).unit.name.isEmpty() && frames.at(1).line == 4,
         QString("%1 frame(s): %2:%3, %4:%5 %6").arg(frames.size()).arg(frames.value(0).unit.text()).arg(frames.value(0).line).arg(frames.value(1).unit.text()).arg(frames.value(1).line).arg(failures.join(" | ")));

    session->requestVariables(0);
    waitUntil([&] { return haveValues || !failures.isEmpty(); }, 30);
    const toDebugValue *list = valueOf(values, "L_LIST");
    step(name + ": the values at the breakpoint",
         shownAs(values, "L_COUNT") == "3" && shownAs(values, "L_NAME") == "start" && shownAs(values, "P_IN") == "2" && valueOf(values, "P_OUT") && valueOf(values, "P_OUT")->isNull
             && list && list->hasChildren && shownAs(values, "L_NUMS") == "2 element(s)",
         listed(values) + " " + failures.join(" | "));
    if (list && list->hasChildren)
    {
        session->requestChildren(list->id);
        waitUntil([&] { return haveElements || !failures.isEmpty(); }, 30);
        step(name + ": the elements of an index-by table",
             listed(elements) == "(1)=2, (2)=4, (3)=6",
             listed(elements) + " " + failures.join(" | "));
    }

    // Into the package and out again
    session->stepOver();
    const bool over = halted(2) && stops.at(1).line == 12;
    // The package's first call sets up its variables first: a line of its
    // specification, then the routine's first line
    bool into = false;
    for (int tries = 0; over && !into && tries < 4; ++tries)
    {
        const int before = int(stops.size());
        session->stepInto();
        if (!halted(before + 1))
            break;
        into = stops.last().unit.name == "TORA_DBG_SMOKE_PKG" && stops.last().unit.type == "PACKAGE BODY" && stops.last().line == 4;
    }
    haveValues = false;
    values.clear();
    if (into)
    {
        session->requestVariables(0);
        waitUntil([&] { return haveValues || !failures.isEmpty(); }, 30);
    }
    step(name + ": step over, step into a package, its parameter and its variable",
         into && shownAs(values, "P_BY") == "3" && shownAs(values, "TORA_DBG_SMOKE_PKG.G_TOTAL") == "0",
         QString("halts: %1; values: %2 %3").arg([&] {
             QStringList at;
             for (const toDebugStop &stop : stops)
                 at.append(QString("%1:%2").arg(stop.unit.name).arg(stop.line));
             return at.join(", ");
         }(), listed(values), failures.join(" | ")));

    const int beforeOut = int(stops.size());
    session->stepOut();
    const bool out = into && halted(beforeOut + 1) && stops.last().unit.name == "TORA_DBG_SMOKE" && stops.last().line == 13;
    if (out)
    {
        session->evaluate(0, "l_name");
        waitUntil([&] { return haveEvaluated || !failures.isEmpty(); }, 30);
    }
    const bool evaluatedRight = haveEvaluated && evaluated.text == "loop done" && evaluated.changeable;
    if (evaluatedRight)
    {
        session->setValue(evaluated.id, "changed");
        waitUntil([&] { return changed || !failures.isEmpty(); }, 30);
    }
    step(name + ": step out, a value read by name and changed",
         out && evaluatedRight && changed,
         QString("back at %1:%2; l_name = %3; changed: %4 %5").arg(stops.last().unit.name).arg(stops.last().line).arg(evaluated.text).arg(changed ? "yes" : "no").arg(failures.join(" | ")));
    if (out)
    {
        haveEvaluated = false;
        evaluated = toDebugValue();
        session->evaluate(0, "tora_dbg_smoke_pkg.g_total");
        waitUntil([&] { return haveEvaluated || !failures.isEmpty(); }, 30);
    }
    step(name + ": a package's variable read by its name where the package is not the one halted in",
         out && haveEvaluated && evaluated.text == "3",
         QString("tora_dbg_smoke_pkg.g_total = %1 %2").arg(haveEvaluated ? (evaluated.isNull ? QString("(null)") : evaluated.text) : QString("(no answer)"), failures.join(" | ")));

    session->resume();
    waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    step(name + ": the run completes with its output and the changed value",
         outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && output.contains("count 3 changed") && output.count("loop over") == 1,
         outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2; output: %3").arg(int(outcomes.first().kind)).arg(outcomes.first().error, output.join(" / ")));

    // Stop while halted, then a run in the same session
    stops.clear();
    outcomes.clear();
    failures.clear();
    session->start(call);
    const bool second = halted(1);
    QElapsedTimer stopping;
    stopping.start();
    if (second)
        session->stop();
    waitUntil([&] { return !outcomes.isEmpty(); }, 35);
    step(name + ": Stop while halted ends the run as stopped",
         second && outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Stopped && session->state() == toDebugSession::Idle,
         QString("halted: %1; outcome %2 after %3 ms; state %4").arg(second ? "yes" : "no").arg(outcomes.isEmpty() ? -1 : int(outcomes.first().kind)).arg(stopping.elapsed()).arg(int(session->state())));

    stops.clear();
    outcomes.clear();
    output.clear();
    session->clearBreakpoint(breakpoint);
    session->start(call);
    waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    step(name + ": a run after a stop, without breakpoints, completes",
         stops.isEmpty() && outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && output.contains("count 3 loop done"),
         outcomes.isEmpty() ? QString("no end") : QString("%1 halt(s), outcome %2 %3; output: %4").arg(stops.size()).arg(int(outcomes.first().kind)).arg(outcomes.first().error, output.join(" / ")));

    // A function called by the block made from its parameters: a BOOLEAN and
    // a DATE given, a DATE given back, an OUT value, the function's value,
    // and a parameter with a default left to it
    QList<toDebugRoutine> routines;
    QString readProblem;
    try
    {
        toConnectionSubLoan other(*m_connection);
        routines = toDebugRoutines(other, owner, QString(), "TORA_DBG_SMOKE_FN");
    }
    catch (const QString &problem)
    {
        readProblem = problem;
    }
    toDebugCall callFunction;
    callFunction.unit = {owner, "TORA_DBG_SMOKE_FN", "FUNCTION"};
    if (routines.size() == 1)
        callFunction.text = toDebugCallBlock(routines.first(), {"P_SKIP"});
    callFunction.values.insert(toDebugInBind(1), "true");
    callFunction.values.insert(toDebugInBind(2), "2026-12-07 10:00:00");
    outcomes.clear();
    failures.clear();
    if (!callFunction.text.isEmpty())
    {
        session->start(callFunction);
        waitUntil([&] { return !outcomes.isEmpty(); }, 60);
    }
    QMap<QString, QString> results;
    if (!outcomes.isEmpty())
        for (const toDebugResult &result : outcomes.first().results)
            results.insert(result.name, result.isNull ? QString("(null)") : result.text);
    QStringList shownResults;
    for (auto at = results.cbegin(); at != results.cend(); ++at)
        shownResults.append(at.key() + "=" + at.value());
    step(name + ": a function called with its parameters, the values it gives back read",
         outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed && results.value(toDebugOutBind(2)) == "2026-12-08 10:00:00"
             && results.value(toDebugOutBind(3)) == "yes" && results.value(toDebugResultBind()) == "10",
         QString("%1 overload(s) %2; %3; outcome %4 %5; %6")
             .arg(routines.size())
             .arg(readProblem, shownResults.join(", "))
             .arg(outcomes.isEmpty() ? -1 : int(outcomes.first().kind))
             .arg(outcomes.isEmpty() ? QString() : outcomes.first().error, callFunction.text.isEmpty() ? QString("no block") : failures.join(" | ")));

    // Stop while the debugged code waits for a row another session has
    // locked: no line of PL/SQL comes, so only the break ends it
    {
        otherSession("create table tora_dbg_smoke_lock (id number primary key)");
        QString held;
        bool waited = false, stoppedInTime = false;
        qint64 stopTook = -1;
        toDebugSession::State waiting = toDebugSession::Idle;
        int busyFor = 0;
        try
        {
            toConnectionSubLoan holder(*m_connection);
            {
                toQuery insert(holder, "insert into tora_dbg_smoke_lock values (1)", toQueryParams());
                insert.eof();
                toQuery commit(holder, "commit", toQueryParams());
                commit.eof();
                toQuery lock(holder, "update tora_dbg_smoke_lock set id = id where id = 1", toQueryParams());
                lock.eof();
            }
            toDebugCall blocked;
            blocked.text = "begin\n  update tora_dbg_smoke_lock set id = id where id = 1;\nend;";
            outcomes.clear();
            failures.clear();
            session->start(blocked);
            // Still running after three seconds: it waits for the lock
            waitUntil([&] { return !outcomes.isEmpty(); }, 3);
            waiting = session->state();
            busyFor = session->busySeconds();
            waited = outcomes.isEmpty() && waiting == toDebugSession::Running;
            QElapsedTimer stopping;
            stopping.start();
            session->stop();
            stoppedInTime = waitUntil([&] { return !outcomes.isEmpty(); }, 35);
            stopTook = stopping.elapsed();
            holder->rollback();
        }
        catch (const QString &problem)
        {
            held = problem;
        }
        // The session goes on: a run after it completes
        const bool stoppedRight = outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Stopped;
        const QString stoppedText = outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2").arg(int(outcomes.first().kind)).arg(outcomes.first().error);
        outcomes.clear();
        output.clear();
        session->start(call);
        waitUntil([&] { return !outcomes.isEmpty(); }, 60);
        const bool after = outcomes.size() == 1 && outcomes.first().kind == toDebugOutcome::Completed;
        step(name + ": Stop while the code waits for a row lock in SQL ends the run as stopped, and the next run completes",
             held.isEmpty() && waited && stoppedInTime && stoppedRight && after,
             QString("%1waiting: %2 (state %3, busy %4 s); stop took %5 ms, %6; next run %7")
                 .arg(held.isEmpty() ? QString() : "lock: " + held + "; ")
                 .arg(waited ? "yes" : "no").arg(int(waiting)).arg(busyFor).arg(stopTook).arg(stoppedText)
                 .arg(outcomes.isEmpty() ? QString("no end") : QString::number(int(outcomes.first().kind))));
        otherSession("drop table tora_dbg_smoke_lock purge");
    }

    delete session;

    // This program's sessions before the next debug session, to see that
    // closing it closes the two it opened (v$session may not be readable)
    const QString mine = QString("select count(*) from v$session where username = user and process like '%1%%'").arg(QCoreApplication::applicationPid());
    const QString sessionsBefore = otherSession(mine);
    // A new debug session whose only breakpoint is in a package body: its
    // first run halts there (the package not yet used in the target session)
    {
        auto *fresh = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        fresh->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QStringList problems;
        QObject::connect(fresh, &toDebugSession::stopped, fresh, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(fresh, &toDebugSession::finished, fresh, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        QObject::connect(fresh, &toDebugSession::breakpointFailed, fresh, [&](int, const QString &why) { problems.append(why); });
        fresh->setBreakpoint(package, 4);
        fresh->start(call);
        waitUntil([&] { return !halts.isEmpty() || !ends.isEmpty(); }, 60);
        const bool there = !halts.isEmpty() && halts.first().unit.name == "TORA_DBG_SMOKE_PKG" && halts.first().line == 4;
        step(name + ": a breakpoint in a package body halts the first run of a new session",
             there,
             halts.isEmpty() ? QString("no halt; %1 %2").arg(ends.isEmpty() ? QString("no end") : QString("outcome %1").arg(int(ends.first().kind)), problems.join(" | "))
                             : QString("halted at %1 %2:%3 %4").arg(halts.first().unit.type, halts.first().unit.name).arg(halts.first().line).arg(problems.join(" | ")));
        // From that line (it calls TWICE in an expression, lines 6-9): Step
        // Over halts at the next line of the same routine, not in TWICE
        auto nextHalt = [&](int count) { return waitUntil([&] { return halts.size() > count || !ends.isEmpty(); }, 30) && halts.size() > count; };
        auto sameFrame = [&](int a, int b) { return halts.at(a).unit.name == halts.at(b).unit.name && halts.at(a).frames == halts.at(b).frames; };
        bool over = false, inside = false, back = false;
        if (there)
        {
            fresh->stepOver();
            over = nextHalt(1) && sameFrame(1, 0) && halts.at(1).line == 5;
        }
        // Then a second run: Step Into enters TWICE and Step Out comes back
        if (over)
        {
            while (ends.isEmpty())
            {
                const int count = halts.size();
                fresh->resume();
                if (!nextHalt(count) && ends.isEmpty())
                    break;
            }
            const int first = halts.size();
            ends.clear();
            fresh->start(call);
            if (nextHalt(first) && halts.at(first).line == 4)
            {
                fresh->stepInto();
                inside = nextHalt(first + 1) && halts.at(first + 1).unit.name == "TORA_DBG_SMOKE_PKG" && (halts.at(first + 1).line == 7 || halts.at(first + 1).line == 8)
                         && halts.at(first + 1).frames > halts.at(first).frames;
                if (inside)
                {
                    fresh->stepOut();
                    back = nextHalt(first + 2) && sameFrame(first + 2, first) && (halts.at(first + 2).line == 4 || halts.at(first + 2).line == 5);
                }
            }
        }
        QStringList at;
        for (const toDebugStop &stop : std::as_const(halts))
            at.append(QString("%1:%2 (%3)").arg(stop.unit.name).arg(stop.line).arg(stop.frames));
        const QString seen = QString("halts: %1; %2").arg(at.join(", "), ends.isEmpty() ? QString() : QString("ended, outcome %1").arg(int(ends.first().kind)));
        step(name + ": Step Over a line calling a function halts at the next line of the same routine", over, seen);
        step(name + ": Step Into a function called in an expression halts in it, and Step Out returns", inside && back, seen);
        if (ends.isEmpty())
        {
            fresh->stop();
            waitUntil([&] { return !ends.isEmpty(); }, 35);
        }
        delete fresh;
        const bool readable = sessionsBefore.toInt() > 0;
        QString sessionsAfter;
        waitUntil([&] { sessionsAfter = otherSession(mine); return !readable || sessionsAfter.toInt() <= sessionsBefore.toInt(); }, 10);
        step(name + ": closing a debug session closes the database sessions it opened",
             !readable || sessionsAfter.toInt() <= sessionsBefore.toInt(),
             readable ? QString("this program's sessions: %1 before, %2 after").arg(sessionsBefore, sessionsAfter) : QString("v$session not readable: not checked"));
    }

    // An exception halts on the line that raises it, handled or not, with
    // its error; the unhandled one then ends the run with the ORA- lines
    // only. A CLOB shows its text and length
    {
        auto *probe = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        probe->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QList<toDebugValue> seenValues;
        bool readValues = false;
        QObject::connect(probe, &toDebugSession::stopped, probe, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(probe, &toDebugSession::finished, probe, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        QObject::connect(probe, &toDebugSession::variables, probe, [&](int, const QList<toDebugValue> &list) { seenValues = list; readValues = true; });
        toDebugCall raise;
        raise.text = "begin\n  tora_dbg_smoke_exc(1);\nend;";
        raise.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        probe->start(raise);
        QString clob;
        for (int i = 0; i < 6 && ends.isEmpty(); ++i)
        {
            const int count = halts.size();
            waitUntil([&] { return halts.size() > count || !ends.isEmpty(); }, 30);
            if (!ends.isEmpty() || halts.size() <= count)
                break;
            if (halts.size() == 1)
            {
                probe->requestVariables(0);
                waitUntil([&] { return readValues; }, 30);
                clob = shownAs(seenValues, "L_TEXT");
            }
            probe->resume();
        }
        QStringList seen;
        for (const toDebugStop &stop : std::as_const(halts))
            seen.append(QString("%1:%2 %3 %4").arg(stop.unit.name).arg(stop.line).arg(int(stop.reason)).arg(stop.exception));
        const QString ended = ends.isEmpty() ? QString("no end") : QString("outcome %1 at %2: %3").arg(int(ends.first().kind)).arg(ends.first().line).arg(QString(ends.first().error).replace('\n', " / "));
        const bool both = halts.size() == 2
                          && halts.at(0).reason == toDebugStop::Exception && halts.at(0).line == 6 && halts.at(0).exception.startsWith("ORA-01476")
                          && halts.at(1).reason == toDebugStop::Exception && halts.at(1).line == 11 && halts.at(1).exception.startsWith("ORA-06502");
        step(name + ": an exception halts on the line that raises it, handled or not, naming the error",
             both, seen.join(" | ") + "; " + ended);
        const bool clean = ends.size() == 1 && ends.first().kind == toDebugOutcome::Failed && ends.first().line == 11
                           && ends.first().error.startsWith("ORA-06502") && !ends.first().error.contains("SQL position") && !ends.first().error.contains("last SQL statement")
                           && !ends.first().error.contains("ORA-06512: at line ");  // TOra's own block is not shown
        step(name + ": the unhandled one ends the run with its ORA- lines and the line, without the driver's", clean, ended);
        step(name + ": a CLOB shows its text and its length", clob == QString(100, 'x') + " (100 characters)" || clob.endsWith("... (100 characters)"), clob.isEmpty() ? QString("not read") : clob);
        if (ends.isEmpty()) { probe->stop(); waitUntil([&] { return !ends.isEmpty(); }, 35); }
        delete probe;
    }

    // The controls of exception halts: a run of a unit with the given
    // settings, resumed at each halt; what it halted at, its end, what a
    // handler took, and how long it took
    struct ExceptionRun
    {
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QStringList handled;
        qint64 ms = 0;
        QString text() const
        {
            QStringList seen;
            for (const toDebugStop &stop : halts)
                seen.append(QString("%1:%2 %3 bp%4").arg(stop.unit.name).arg(stop.line).arg(stop.exception.section(':', 0, 0)).arg(stop.breakpoint));
            return QString("halts [%1]; handled [%2]; %3; %4 ms").arg(seen.join(" | "), handled.join(" | "),
                   ends.isEmpty() ? QString("no end") : QString("outcome %1").arg(int(ends.first().kind))).arg(ms);
        }
    };
    auto exceptionRun = [&](const QString &text, const QString &routine, bool breakOn, const QList<int> &ignored, int onError) {
        ExceptionRun result;
        auto *probe = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        probe->setStopLimit(60000);
        QObject::connect(probe, &toDebugSession::stopped, probe, [&](const toDebugStop &stop) { result.halts.append(stop); });
        QObject::connect(probe, &toDebugSession::finished, probe, [&](const toDebugOutcome &outcome) { result.ends.append(outcome); });
        QObject::connect(probe, &toDebugSession::handled, probe, [&](const QString &error, const toDebugUnit &, int line) {
            result.handled.append(QString("%1 at %2").arg(error).arg(line));
        });
        if (onError)
            probe->setErrorBreakpoint(onError);
        toDebugCall run;
        run.text = text;
        run.unit = {owner, routine, "PROCEDURE"};
        run.breakOnExceptions = breakOn;
        run.ignoredErrors = ignored;
        QElapsedTimer took;
        took.start();
        probe->start(run);
        for (int i = 0; i < 8 && result.ends.isEmpty(); ++i)
        {
            const int count = result.halts.size();
            // each exception passed by costs a round trip to the server: 10,000 of them
            // took two minutes and more from a machine a dozen milliseconds away
            waitUntil([&] { return result.halts.size() > count || !result.ends.isEmpty(); }, 360);
            if (!result.ends.isEmpty() || result.halts.size() <= count)
                break;
            probe->resume();
        }
        result.ms = took.elapsed();
        if (result.ends.isEmpty())
        {
            probe->stop();
            waitUntil([&] { return !result.ends.isEmpty(); }, 35);
        }
        delete probe;
        return result;
    };
    {
        const QString handledCall = "begin\n  tora_dbg_smoke_exc(0);\nend;";
        const QString failingCall = "begin\n  tora_dbg_smoke_exc(1);\nend;";
        // After the halt at the raise (line 6), Resume: the handler (lines 7-9) is said
        const ExceptionRun handled = exceptionRun(handledCall, "TORA_DBG_SMOKE_EXC", true, {}, 0);
        step(name + ": after a halt for an exception, the line of the handler that takes it is said",
             handled.halts.size() == 1 && handled.halts.first().line == 6 && handled.handled.size() == 1 && handled.handled.first().startsWith("ORA-01476 at ")
                 && !handled.ends.isEmpty() && handled.ends.first().kind == toDebugOutcome::Completed,
             handled.text());
        // ORA-01476 on the ignore list: only the unhandled ORA-06502 halts
        const ExceptionRun ignoring = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", true, {1476}, 0);
        step(name + ": an error on the ignore list goes on without a halt, others still halt",
             ignoring.halts.size() == 1 && ignoring.halts.first().line == 11 && ignoring.halts.first().exception.startsWith("ORA-06502"),
             ignoring.text());
        // Break on exceptions off: no halt, the run ends with the error
        const ExceptionRun off = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", false, {}, 0);
        step(name + ": with Break on exceptions off nothing halts, and the run ends with the error",
             off.halts.isEmpty() && !off.ends.isEmpty() && off.ends.first().kind == toDebugOutcome::Failed,
             off.text());
        // Off, but a breakpoint on ORA-01476: halts there only, as that breakpoint
        const ExceptionRun onError = exceptionRun(failingCall, "TORA_DBG_SMOKE_EXC", false, {}, 1476);
        step(name + ": a breakpoint on ORA-01476 halts where it is raised, and only there, with Break on exceptions off",
             onError.halts.size() == 1 && onError.halts.first().line == 6 && onError.halts.first().breakpoint > 0
                 && !onError.ends.isEmpty() && onError.ends.first().kind == toDebugOutcome::Failed,
             onError.text());
        // The cost: 10,000 NO_DATA_FOUNDs with exception events off, and on with ORA-01403 ignored
        const QString loop = "begin\n  tora_dbg_smoke_ndf;\nend;";
        const ExceptionRun quiet = exceptionRun(loop, "TORA_DBG_SMOKE_NDF", false, {}, 0);
        const ExceptionRun passed = exceptionRun(loop, "TORA_DBG_SMOKE_NDF", true, {1403}, 0);
        step(name + ": 10,000 NO_DATA_FOUNDs on the ignore list go on without a halt (timing in the detail)",
             quiet.halts.isEmpty() && passed.halts.isEmpty() && !passed.ends.isEmpty() && passed.ends.first().kind == toDebugOutcome::Completed,
             QString("exception events off: %1 ms; on with ORA-01403 ignored: %2 ms (%3)").arg(quiet.ms).arg(passed.ms).arg(passed.text()));
    }

    // A session halted with no debugger answering (TOra gone) ends its run
    // by itself after the timeout instead of waiting on its pipe for good
    {
        toDebugEngineDbmsDebug::setTargetTimeoutForTests(5);
        auto *lone = new toDebugSession(new toDebugEngineDbmsDebug(*m_connection));
        lone->setStopLimit(30000);
        QList<toDebugStop> halts;
        QList<toDebugOutcome> ends;
        QObject::connect(lone, &toDebugSession::stopped, lone, [&](const toDebugStop &stop) { halts.append(stop); });
        QObject::connect(lone, &toDebugSession::finished, lone, [&](const toDebugOutcome &outcome) { ends.append(outcome); });
        lone->setBreakpoint(package, 4);
        lone->start(call);
        const bool halted = waitUntil([&] { return !halts.isEmpty() || !ends.isEmpty(); }, 60) && !halts.isEmpty();
        // Nothing is sent to it from here on
        QElapsedTimer waited;
        waited.start();
        const bool ended = halted && waitUntil([&] { return !ends.isEmpty(); }, 45);
        step(name + ": a halted session with no debugger answering ends its run by itself after the timeout, without running the rest",
             ended && ends.first().kind != toDebugOutcome::Completed,
             QString("%1; %2").arg(halted ? QString("halted") : QString("no halt"),
                                   ended ? QString("ended after %1 s, outcome %2 %3").arg(waited.elapsed() / 1000).arg(int(ends.first().kind)).arg(toDebugLog::cut(ends.first().error))
                                         : QString("still waiting after %1 s").arg(waited.elapsed() / 1000)));
        if (ends.isEmpty())
        {
            lone->stop();
            waitUntil([&] { return !ends.isEmpty(); }, 35);
        }
        delete lone;
        toDebugEngineDbmsDebug::setTargetTimeoutForTests(3600);
    }

    // Preferences, PL/SQL Debugger: Break on exceptions and the errors that never halt
    {
        m_doing = "Preferences, PL/SQL Debugger";
        QWidget holder;
        QWidget *page = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Debugger")
                page = tool->configurationTab(&holder);
        auto *box = page ? page->findChild<QCheckBox*>("debuggerBreakOnExceptions") : nullptr;
        auto *notFound = page ? page->findChild<QPushButton*>("debuggerIgnoreNoDataFound") : nullptr;
        auto *list = page ? page->findChild<QListWidget*>("debuggerIgnoredErrors") : nullptr;
        const bool byDefault = box && box->isChecked() && list && list->count() == 0;
        if (notFound)
            notFound->click();
        const bool added = list && list->count() == 1 && list->item(0)->text() == "ORA-01403";
        if (auto *tab = dynamic_cast<toSettingTab*>(page))
            tab->saveSetting();
        const bool saved = toDebugger::breakOnExceptions() && toDebugger::ignoredErrors() == QList<int>{1403};
        QSettings().remove("Debugger/IgnoredErrors");
        step("Preferences, PL/SQL Debugger: Break on exceptions on by default, nothing ignored, NO_DATA_FOUND added with one click and saved",
             byDefault && added && saved,
             QString("page %1; default %2; added %3; saved %4").arg(page ? "yes" : "no").arg(byDefault).arg(added).arg(saved));
    }

    // The PL/SQL Editor's object list follows to the schema of code opened
    // from elsewhere (Toad): SYS.DBMS_OUTPUT, whose specification anyone reads
    {
        m_doing = "PL/SQL Editor: the schema of the code opened";
        toPLSQL *editor = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "PL/SQL Editor")
                editor = qobject_cast<toPLSQL*>(tool->createWindow());
        auto *combo = editor ? editor->findChild<toResultSchema*>("PLSQLEditorSchemaCombo") : nullptr;
        QString before, after;
        if (editor && combo)
        {
            waitUntil([&] { return combo->count() > 0; }, 20);
            before = combo->currentText();
            editor->openObject("SYS", "DBMS_OUTPUT", "PACKAGE", false);
            QApplication::processEvents();
            after = combo->currentText();
        }
        step("PL/SQL Editor: the object list switches to the schema of the code opened",
             combo && before != "SYS" && after == "SYS" && combo->selected() == "SYS",
             combo ? QString("schema before %1, after %2 (selected %3)").arg(before, after, combo->selected()) : QString("no PL/SQL Editor or schema list"));
        // Save to a file that is not a .pls writes the tab in front (it
        // wrote nothing, and said nothing)
        if (editor)
        {
            toPLSQLWidget *front = nullptr;
            waitUntil([&] { front = editor->currentEditor(); return front && front->editor() && !front->editor()->text().isEmpty(); }, 20);
            QTemporaryDir folder;
            const QString file = folder.path() + "/dbms_output.sql";
            bool saved = false;
            QString written;
            if (front && front->editor())
            {
                front->editor()->setFilename(file);
                saved = static_cast<toScintilla*>(front->editor())->editSave(false);   // public there
                QFile look(file);
                if (look.open(QIODevice::ReadOnly))
                    written = QString::fromUtf8(look.readAll());
            }
            step("PL/SQL Editor: Save to a .sql file writes the code of the tab in front",
                 saved && written.contains("dbms_output", Qt::CaseInsensitive),
                 QString("saved %1, %2 characters in the file").arg(saved).arg(written.size()));
        }
        // Tabs and what is typed in them: a sheet with a file is not taken
        // for another object, a draft is not read over, a body that is not
        // there gets no tab, and a changed tab is closed only when asked.
        if (editor)
        {
            m_doing = "PL/SQL Editor: tabs and drafts";
            const QString me = m_connection->user().toUpper();
            const auto ddl = [&](const QString &sql)
            {
                try
                {
                    toConnectionSubLoan lent(*m_connection);
                    toQuery query(lent, sql, toQueryParams());
                    query.eof();
                }
                catch (const QString &error)
                {
                    return error.simplified().left(100);
                }
                return QString();
            };
            const auto dropBoth = [&]()
            {
                ddl("begin execute immediate 'drop procedure TORA_PLS_P'; exception when others then null; end;");
                ddl("begin execute immediate 'drop package TORA_PLS_K'; exception when others then null; end;");
            };
            dropBoth();
            const QString made = ddl("create procedure TORA_PLS_P as\nbegin\n  null;\nend;")
                                 + ddl("create package TORA_PLS_K as\n  n number;\nend;");
            QTabWidget *tabs = nullptr;
            for (QTabWidget *each : editor->findChildren<QTabWidget*>())
                if (qobject_cast<toPLSQLWidget*>(each->widget(0)))
                    tabs = each;
            QTemporaryDir folder;
            const auto fileOf = [&](const QString &name)
            {
                QFile file(folder.filePath(name));
                return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString("(no file)");
            };
            const auto tabOf = [&](const QString &part)
            {
                for (int i = 0; tabs && i < tabs->count(); ++i)
                    if (tabs->tabText(i).contains(part))
                        return qobject_cast<toPLSQLWidget*>(tabs->widget(i));
                return static_cast<toPLSQLWidget*>(nullptr);
            };
            QStringList answers, pressed;
            QTimer presser;
            connect(&presser, &QTimer::timeout, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && !answers.isEmpty())
                        for (QAbstractButton *button : box->buttons())
                            if (button->text().remove('&') == answers.first())
                            {
                                pressed << answers.takeFirst();
                                button->click();
                                return;
                            }
            });
            m_answersOwn = true;
            presser.start(120);
            if (!made.isEmpty() || !tabs)
                step("PL/SQL Editor: the objects of the tab steps", false, made + (tabs ? "" : " no tabs found"));
            else
            {
                // a new sheet saved to a file, one line
                QMetaObject::invokeMethod(editor, "newSheet");
                wait(200);
                toPLSQLWidget *notes = editor->currentEditor();
                notes->editor()->setText("select 1 from dual");
                notes->editor()->setFilename(folder.filePath("notes.sql"));
                const bool notesSaved = static_cast<toScintilla*>(notes->editor())->editSave(false);
                const int before = tabs->count();
                editor->openObject(me, "TORA_PLS_P", "PROCEDURE", false);
                wait(300);
                toPLSQLWidget *proc = tabOf("TORA_PLS_P");
                const bool own = proc && proc != notes && tabs->count() == before + 1 && proc->editor()->filename().isEmpty()
                                 && proc->editor()->text().contains("TORA_PLS_P", Qt::CaseInsensitive);
                // changed there, and Save: the notes are not what is written
                bool notesKept = false;
                if (proc)
                {
                    qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("proc.sql").toUtf8());
                    static_cast<toScintilla*>(proc->editor())->editSave(false);
                    qunsetenv("TORA_TEST_SAVE_FILE_AS");
                    notesKept = fileOf("notes.sql") == "select 1 from dual" && notes->editor()->text() == "select 1 from dual"
                                && fileOf("proc.sql").contains("TORA_PLS_P", Qt::CaseInsensitive);
                }
                step("PL/SQL Editor: code opened from the list gets a tab of its own beside a sheet that was saved to a file, and that file stays",
                     notesSaved && own && notesKept,
                     QString("the sheet saved %1; tabs %2 then %3; a tab of its own %4; notes.sql holds [%5]")
                     .arg(notesSaved).arg(before).arg(tabs->count()).arg(own).arg(fileOf("notes.sql").left(40)));

                // one line typed over the procedure, and the procedure opened again
                bool draftKept = false;
                if (proc)
                {
                    proc->editor()->setText("a draft of one line");
                    proc->editor()->setModified(true);
                    editor->openObject(me, "TORA_PLS_P", "PROCEDURE", false);
                    wait(300);
                    draftKept = proc->editor()->text() == "a draft of one line" && proc->editor()->isModified() && editor->currentEditor() == proc;
                }
                step("PL/SQL Editor: opening code whose tab holds a draft shows the draft, and reads nothing over it", draftKept,
                     proc ? QString("the tab holds [%1], changed: %2").arg(proc->editor()->text().left(40)).arg(proc->editor()->isModified()) : QString("no tab"));

                // a package without a body
                const int beforePackage = tabs->count();
                editor->openObject(me, "TORA_PLS_K", "PACKAGE", true);
                wait(300);
                toPLSQLWidget *spec = tabOf("TORA_PLS_K");
                bool bogus = false;
                for (int i = 0; i < tabs->count(); ++i)
                    if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)))
                        bogus = bogus || each->editor()->text().simplified() == "CREATE OR REPLACE /";
                bool specSaved = false;
                if (spec)
                {
                    tabs->setCurrentWidget(spec);
                    qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("k.pls").toUtf8());
                    specSaved = static_cast<toScintilla*>(spec->editor())->editSave(true);
                    qunsetenv("TORA_TEST_SAVE_FILE_AS");
                }
                step("PL/SQL Editor: a package without a body gets one tab, and its .pls file holds the specification alone",
                     spec && !bogus && tabs->count() == beforePackage + 1 && specSaved && fileOf("k.pls").count("CREATE OR REPLACE", Qt::CaseInsensitive) == 1
                     && fileOf("k.pls").contains("TORA_PLS_K", Qt::CaseInsensitive),
                     QString("tabs %1 then %2, an empty statement in a tab: %3, saved %4, the file has %5 statements")
                     .arg(beforePackage).arg(tabs->count()).arg(bogus).arg(specSaved).arg(fileOf("k.pls").count("CREATE OR REPLACE", Qt::CaseInsensitive)));

                // closing the tab with the draft
                QStringList closeWrong;
                const auto has = [&](toPLSQLWidget *tab) { return tabs->indexOf(tab) >= 0; };
                if (proc)
                {
                    tabs->setCurrentWidget(proc);
                    answers = QStringList({ "Cancel" });
                    QMetaObject::invokeMethod(editor, "closeEditor");
                    wait(400);
                    if (!has(proc) || proc->editor()->text() != "a draft of one line")
                        closeWrong << "Close with Cancel did not keep the tab";
                    answers = QStringList({ "Cancel" });
                    QMetaObject::invokeMethod(editor, "closeAllEditor");
                    wait(400);
                    if (!has(proc) || !has(notes) || (spec && !has(spec)))
                        closeWrong << "Close All with Cancel did not keep the tabs";
                    // closing the tool
                    answers = QStringList({ "Cancel" });
                    toWorkSpaceSingle::Instance().closeToolWidget(editor);
                    wait(400);
                    bool toolThere = false;
                    for (QWidget *each : QApplication::allWidgets())
                        toolThere = toolThere || each == editor;
                    if (!toolThere)
                        closeWrong << "closing the tool with Cancel closed it";
                    else
                    {
                        // Save, canceled at the file name: the tab stays
                        tabs->setCurrentWidget(proc);
                        proc->editor()->setFilename(QString());
                        answers = QStringList({ "Save" });
                        qputenv("TORA_TEST_SAVE_FILE_AS", QByteArray());
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        if (!has(proc) || !proc->editor()->isModified())
                            closeWrong << "Save canceled at the file name did not keep the tab";
                        // Save to a file: written, closed, and nothing compiled
                        answers = QStringList({ "Save" });
                        qputenv("TORA_TEST_SAVE_FILE_AS", folder.filePath("draft.sql").toUtf8());
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        qunsetenv("TORA_TEST_SAVE_FILE_AS");
                        const QString stillValid = otherSession("select status || '/' || (select count(*) from user_source where name = 'TORA_PLS_P') "
                                                                "from user_objects where object_name = 'TORA_PLS_P'");
                        if (has(proc) || fileOf("draft.sql") != "a draft of one line" || stillValid != "VALID/4")
                            closeWrong << QString("Save did not write the draft and close the tab, or compiled: file [%1], the procedure is %2")
                                          .arg(fileOf("draft.sql").left(30), stillValid);
                        // Discard
                        notes->editor()->setText("another draft");
                        notes->editor()->setModified(true);
                        tabs->setCurrentWidget(notes);
                        answers = QStringList({ "Discard" });
                        QMetaObject::invokeMethod(editor, "closeEditor");
                        wait(400);
                        if (has(notes) || fileOf("notes.sql") != "select 1 from dual")
                            closeWrong << "Discard did not close the tab and leave its file";
                    }
                }
                else
                    closeWrong << "no tab to close";
                step("PL/SQL Editor: a changed tab is closed only as answered: Cancel keeps it (Close, Close All, the tool), Save writes a file and compiles nothing, Discard drops it",
                     closeWrong.isEmpty(), closeWrong.isEmpty() ? "answered: " + pressed.join(", ") : closeWrong.join(" | ") + "; answered: " + pressed.join(", "));
            }
            presser.stop();
            m_answersOwn = false;
            qunsetenv("TORA_TEST_SAVE_FILE_AS");
            // what is left open has nothing to ask about
            if (tabs)
                for (int i = 0; i < tabs->count(); ++i)
                    if (toPLSQLWidget *each = qobject_cast<toPLSQLWidget*>(tabs->widget(i)))
                        each->editor()->setModified(false);
            dropBoth();
        }
        if (editor)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(editor);
            wait(500);
        }
    }

    // TORA_TEST_DEBUG_CALLBACK=host:port: where the database is told to
    // connect to for JDWP, for a test host the database reaches only through
    // a forwarded port. Unset: the address the database sees the client as.
    {
        const QString given = qEnvironmentVariable("TORA_TEST_DEBUG_CALLBACK");
        toDebugEngineJdwp::Callback callback;
        if (!given.isEmpty())
        {
            callback.host = given.section(':', 0, -2);
            callback.firstPort = callback.lastPort = quint16(given.section(':', -1).toUInt());
        }
        toDebugSettings::setCallback(callback);
    }
    const bool jdwpWorks = debuggerJdwpTest(owner);
    // The window's steps were written to what DBMS_DEBUG shows (the output at each halt)
    toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    debuggerWindowTest(owner);
    toDebugSettings::setEngine(toDebugSettings::Automatic);
    debuggerEngineTest(owner, jdwpWorks);
    debuggerKeysTest(owner, jdwpWorks);
    // The windows are closed: the sessions they debugged are given up
    // without a word (the pool's transaction check once asked a session
    // left aborted and showed its ORA-06543)
    {
        m_doing = "PL/SQL Debugger closed";
        wait(3000);
        QString warning;
        for (QWidget *top : QApplication::topLevelWidgets())
            if (auto *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    warning += message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
        step("PL/SQL Debugger: with its windows closed, the sessions it debugged are given up without a warning", warning.isEmpty(),
             warning.isEmpty() ? QString("no warning") : warning.left(300).replace('\n', ' '));
    }
    dropAll();
}

// Keys as the keyboard sends them, through Qt's shortcut handling (what
// QTest's key functions call)
// (declared as Qt's qtestkeyboard.h declares it: MSVC has the return type in the symbol)
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *window, QEvent::Type type, int key, Qt::KeyboardModifiers modifiers, const QString &text, bool autorepeat,
                                    ushort count);

namespace
{
QStringList smokeAmbiguous;
QtMessageHandler smokeHandlerBefore = nullptr;
void smokeKeyMessages(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (message.contains(QLatin1String("Ambiguous shortcut"), Qt::CaseInsensitive))
        smokeAmbiguous.append(message);
    if (smokeHandlerBefore)
        smokeHandlerBefore(type, context, message);
}
}

// F4, F5 and F8 are Describe and Execute in a SQL Editor and Run to Cursor,
// Toggle Breakpoint and Step Over in the debugger: each key reaches the
// action of the window the keyboard is in, and only that one
void toSmokeTest::debuggerKeysTest(const QString &owner, bool jdwpWorks)
{
    const QString name = "PL/SQL Debugger keys";
    m_doing = name;
    toDebugSettings::setEngine(jdwpWorks ? toDebugSettings::Automatic : toDebugSettings::DbmsDebug);

    // A SQL Editor and the debugger, both open
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
        {
            tool->createWindow();
            wait(1000);
        }
    for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
        if (toWorksheet *found = qobject_cast<toWorksheet*>(window))
            sheet = found;
    toDebugger *window = toDebugger::of(*m_connection);
    if (!sheet || !window)
    {
        step(name + ": a SQL Editor and the debugger are open", false, QString("SQL Editor: %1, debugger: %2").arg(sheet ? "yes" : "no", window ? "yes" : "no"));
        return;
    }

    // Every action of the program that fires is noted, with the window it is in
    QStringList fired;
    QList<QMetaObject::Connection> spies;
    for (QAction *action : m_window->findChildren<QAction*>())
    {
        QString in = "main";
        for (QObject *up = action->parent(); up; up = up->parent())
            if (up == sheet)
                in = "SQL Editor";
            else if (up == window)
                in = "debugger";
        const QString label = in + ": " + (action->objectName().isEmpty() ? QString(action->text()).remove('&') : action->objectName());
        spies.append(connect(action, &QAction::triggered, this, [&fired, label] { fired.append(label); }));
    }
    smokeAmbiguous.clear();
    smokeHandlerBefore = qInstallMessageHandler(smokeKeyMessages);
    // The dialogs a key opens are closed again: the key's action is what is looked at
    QStringList dialogs;
    QTimer closer;
    closer.setInterval(20);
    connect(&closer, &QTimer::timeout, this, [&dialogs] {
        if (QWidget *dialog = toQuestion::open(); dialog && !dialog->property("smokeSeen").toBool())
        {
            dialog->setProperty("smokeSeen", true);
            dialogs.append(dialog->metaObject()->className());
            if (QDialog *box = qobject_cast<QDialog*>(dialog))
                QTimer::singleShot(0, box, &QDialog::reject);
        }
    });
    closer.start();
    QString focusNote;
    auto press = [&](int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier) {
        fired.clear();
        QWindow *native = m_window->windowHandle();
        // Off screen nothing makes the window the active one by itself
        if (QApplication::activeWindow() != m_window)
        {
            m_window->activateWindow();
            if (native)
                native->requestActivate();
            QApplication::processEvents();
        }
        focusNote = QString("active window: %1; focus: %2; focus window: %3")
                        .arg(QApplication::activeWindow() ? QApplication::activeWindow()->metaObject()->className() : "none",
                             QApplication::focusWidget() ? QApplication::focusWidget()->metaObject()->className() : "none",
                             QGuiApplication::focusWindow() ? "yes" : "no");
        qt_handleKeyEvent(native, QEvent::KeyPress, key, modifiers, QString(), false, 1);
        qt_handleKeyEvent(native, QEvent::KeyRelease, key, modifiers, QString(), false, 1);
        wait(300);
        return fired.join(", ");
    };
    QStringList wrong;
    auto expect = [&](const QString &what, const QString &got, const QString &wanted) {
        if (got != wanted)
            wrong.append(QString("%1: fired [%2], expected [%3]").arg(what, got, wanted));
    };

    // ---- in the SQL Editor
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    wait(500);
    sheet->editor()->setText("select dummy from dual");
    sheet->editor()->setCursorPosition(0, 20);
    m_window->activateWindow();
    if (m_window->windowHandle())
        m_window->windowHandle()->requestActivate();
    sheet->editor()->setFocus();
    wait(300);
    if (QApplication::focusWidget() != sheet->editor())
    {
        // A test run that does not have the desktop's keyboard (macOS over ssh): keys cannot be sent
        closer.stop();
        qInstallMessageHandler(smokeHandlerBefore);
        for (const QMetaObject::Connection &spy : spies)
            disconnect(spy);
        step(name + ": skipped", true, "this run cannot take the keyboard focus, so no key reaches the program: run it from the desktop");
        sheet->editor()->setText(QString());
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(window);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(500);
        return;
    }
    const QString sheetF4 = press(Qt::Key_F4);
    wait(1500);
    sheet->editor()->setFocus();
    const QString sheetF5 = press(Qt::Key_F5);
    wait(2000);
    sheet->editor()->setFocus();
    const QString sheetF8 = press(Qt::Key_F8);
    wait(2000);
    const bool sheetRight = sheetF4.startsWith("SQL Editor: ") && sheetF5.startsWith("SQL Editor: ") && sheetF8.startsWith("SQL Editor: ")
                            && !(sheetF4 + sheetF5 + sheetF8).contains("debugger") && !sheetF4.contains(", ") && !sheetF5.contains(", ")
                            && !sheetF8.contains(", ");
    step(name + ": in a SQL Editor F4, F5 and F8 fire the editor's own actions, one each, and none of the debugger's",
         sheetRight && smokeAmbiguous.isEmpty(),
         QString("F4 [%1]; F5 [%2]; F8 [%3]; ambiguous: %4; %5").arg(sheetF4, sheetF5, sheetF8, smokeAmbiguous.join(" | "), focusNote));

    // ---- in the debugger, halted at a breakpoint
    toWorkSpaceSingle::Instance().setCurrentTool(window);
    wait(500);
    window->debug({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, QString(), 0, false);
    toDebugText *source = nullptr;
    waitUntil([&] {
        for (toDebugText *editor : window->findChildren<toDebugText*>("debuggerSource"))
            if (editor->property("debugUnit").value<toDebugUnit>().name == "TORA_DBG_SMOKE")
                source = editor;
        return source != nullptr;
    }, 30);
    auto state = [&] { return window->session() ? window->session()->state() : toDebugSession::Dead; };
    auto idle = [&] { return state() == toDebugSession::Idle; };
    auto paused = [&] { return state() == toDebugSession::Paused && window->session()->busyWith().isEmpty(); };
    QLabel *status = window->findChild<QLabel*>("debuggerStatus");
    auto at = [&](int line) { return paused() && status && status->text().endsWith(QString("line %1").arg(line)); };
    if (source)
    {
        for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
            window->session()->clearBreakpoint(breakpoint.id);
        window->session()->setBreakpoint({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, 11);
        toDebugCall call;
        call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
        call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
        window->start(call);
        waitUntil([&] { return at(11); }, 60);
        source->setFocus();
        wait(300);
        expect("F8 at the breakpoint", press(Qt::Key_F8), "debugger: debuggerStepOver");
        waitUntil([&] { return at(12); }, 30);
        const bool over = at(12);
        expect("F7", press(Qt::Key_F7), "debugger: debuggerStepInto");
        waitUntil([&] { return paused() && !at(12); }, 30);
        // out of the package (and of its initialization, where this is its first call)
        for (int i = 0; i < 4 && paused() && !(status && status->text().contains("TORA_DBG_SMOKE,")) && !at(12) && !at(13); ++i)
        {
            expect("Shift+F8", press(Qt::Key_F8, Qt::ShiftModifier), "debugger: debuggerStepOut");
            waitUntil([&] { return paused(); }, 30);
            if (status && !status->text().contains("TORA_DBG_SMOKE_PKG"))
                break;
        }
        const QString afterOut = status ? status->text() : QString();
        source->setFocus();
        source->setCursorPosition(13, 0);
        const int listedBefore = window->session()->breakpoints().size();
        expect("F5", press(Qt::Key_F5), "debugger: debuggerBreakpoint");
        const int listedAfter = window->session()->breakpoints().size();
        expect("F5 again", press(Qt::Key_F5), "debugger: debuggerBreakpoint");
        expect("Ctrl+F5", press(Qt::Key_F5, Qt::ControlModifier), "debugger: debuggerWatch");
        waitUntil([&] { return toQuestion::open() == nullptr; }, 10);
        source->setFocus();
        source->setCursorPosition(13, 0);
        expect("F4", press(Qt::Key_F4), "debugger: debuggerRunToCursor");
        waitUntil([&] { return at(14); }, 30);
        const bool toCursor = at(14);
        expect("Shift+F5", press(Qt::Key_F5, Qt::ShiftModifier), "debugger: debuggerStop");
        waitUntil(idle, 40);
        const bool stopped = idle();
        const bool before = toDebugger::breakOnExceptions();
        expect("Ctrl+Alt+X", press(Qt::Key_X, Qt::ControlModifier | Qt::AltModifier), "debugger: debuggerBreakExceptions");
        const bool toggled = toDebugger::breakOnExceptions() != before;
        expect("Ctrl+Alt+X again", press(Qt::Key_X, Qt::ControlModifier | Qt::AltModifier), "debugger: debuggerBreakExceptions");
        const bool back = toDebugger::breakOnExceptions() == before;
        bool pausedByKey = true;
        if (jdwpWorks)
        {
            toDebugCall busy;
            busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
            window->start(busy);
            waitUntil([&] { return state() == toDebugSession::Running; }, 30);
            wait(700);
            source->setFocus();
            expect("Shift+F11", press(Qt::Key_F11, Qt::ShiftModifier), "debugger: debuggerPause");
            waitUntil(paused, 60);
            pausedByKey = paused();
            expect("Shift+F5 at the pause", press(Qt::Key_F5, Qt::ShiftModifier), "debugger: debuggerStop");
            waitUntil(idle, 40);
        }
        source->setFocus();
        dialogs.clear();
        expect("F11", press(Qt::Key_F11), "debugger: debuggerRun");
        waitUntil([&] { return !dialogs.isEmpty(); }, 30);
        waitUntil([&] { return toQuestion::open() == nullptr && window->findChild<QAction*>("debuggerRun")->isEnabled(); }, 20);
        step(name + ": in the debugger each key fires its own action and none of a SQL Editor's: F8, F7, Shift+F8, F5, Ctrl+F5, F4, Shift+F5, Ctrl+Alt+X, Shift+F11, F11",
             wrong.isEmpty() && over && toCursor && stopped && listedAfter == listedBefore + 1 && toggled && back && pausedByKey && dialogs.contains("toDebugCallDialog"),
             QString("%1; step over to 12: %2; after step out: %3; breakpoints %4 -> %5; run to cursor 14: %6; stopped: %7; exceptions toggled: %8, back: %9; paused by key: %10; F11 opened: %11")
                 .arg(wrong.isEmpty() ? QString("all as expected") : wrong.join(" | "), over ? "yes" : "no", afterOut).arg(listedBefore).arg(listedAfter)
                 .arg(toCursor ? "yes" : "no", stopped ? "yes" : "no", toggled ? "yes" : "no", back ? "yes" : "no", pausedByKey ? "yes" : "no", dialogs.join(",")));
    }
    else
        step(name + ": the source of the unit is shown", false, status ? status->text() : QString());

    // The same keys back in the SQL Editor, with the debugger still open
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    wait(500);
    sheet->editor()->setFocus();
    wait(300);
    const QString againF4 = press(Qt::Key_F4);
    wait(1500);
    closer.stop();
    qInstallMessageHandler(smokeHandlerBefore);
    for (const QMetaObject::Connection &spy : spies)
        disconnect(spy);
    step(name + ": no key was ambiguous, and with the debugger open F4 in the SQL Editor is still the editor's",
         smokeAmbiguous.isEmpty() && againF4 == sheetF4 && againF4.startsWith("SQL Editor: "),
         QString("ambiguous: %1; F4 [%2]").arg(smokeAmbiguous.isEmpty() ? QString("none") : smokeAmbiguous.join(" | "), againF4));

    // The keys are listed in Preferences, PL/SQL Debugger
    {
        QString listed;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (QWidget *page = tool->configurationTab(m_window))
            {
                if (QLabel *keys = page->findChild<QLabel*>("debuggerKeys"))
                    listed = keys->text();
                delete page;
            }
        QStringList missing;
        for (const toDebugger::Key &key : toDebugger::keys())
            if (!listed.contains(key.key.toString(QKeySequence::NativeText).toHtmlEscaped()))
                missing.append(key.key.toString());
        step(name + ": Preferences, PL/SQL Debugger lists every key of the debugger", !listed.isEmpty() && missing.isEmpty() && toDebugger::keys().size() == 10,
             listed.isEmpty() ? QString("no list") : QString("missing: %1").arg(missing.join(", ")));
    }
    if (!idle() && window->findChild<QAction*>("debuggerStop")->isEnabled())
    {
        window->findChild<QAction*>("debuggerStop")->trigger();
        waitUntil(idle, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);
    sheet->editor()->setText(QString());
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(500);
}

// Which engine the window uses: JDWP, DBMS_DEBUG where the database cannot
// connect back (found in a run, remembered, and undone by a test that
// passes), and what Preferences say
void toSmokeTest::debuggerEngineTest(const QString &owner, bool jdwpWorks)
{
    const QString name = "PL/SQL Debugger engine";
    m_doing = name;
    toDebugger *window = toDebugger::of(*m_connection);
    if (!window)
    {
        step(name + ": opened", false, "no window");
        return;
    }
    auto label = [&] {
        QLabel *engine = window->findChild<QLabel*>("debuggerEngine");
        return engine ? engine->text() : QString("(no label)");
    };
    auto action = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };
    auto output = [&] {
        QPlainTextEdit *text = window->findChild<QPlainTextEdit*>("debuggerOutput");
        return text ? text->toPlainText() : QString();
    };
    auto idle = [&] { return window->session() && window->session()->state() == toDebugSession::Idle && action("debuggerRun")->isEnabled(); };
    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = {owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const QString first = label();

    // An address the database may not connect to (192.0.2.1 is reserved
    // for documentation): the run goes on with DBMS_DEBUG
    toDebugEngineJdwp::Callback nowhere;
    nowhere.host = "192.0.2.1";
    toDebugSettings::setOwnCallback(*m_connection, true, nowhere);
    toDebugSettings::setFallback(*m_connection, QString());
    QString why;
    // The breakpoints the window before it left are not wanted here
    for (const toDebugBreakpoint &breakpoint : window->session()->breakpoints())
        window->session()->clearBreakpoint(breakpoint.id);
    window->start(call, &why);
    waitUntil([&] { return output().contains("--- The run completed.") || output().contains("lost its connection"); }, 120);
    waitUntil(idle, 10);
    const QString remembered = toDebugSettings::fallback(*m_connection);
    step(name + ": where the database cannot connect back, the run goes on with DBMS_DEBUG, which is said and remembered",
         first == "Engine: JDWP" && output().contains("could not connect back to TOra") && output().contains("--- The run completed.")
             && label() == "Engine: DBMS_DEBUG (the database cannot connect back)" && !remembered.isEmpty() && !action("debuggerPause")->isVisible(),
         QString("engine first: %1, then: %2; remembered: %3; %4; output: %5").arg(first, label(), remembered, why, output().replace('\n', " / ").right(700)));

    // The same through a routine that changes data: the run that could not
    // connect back ran nothing, so one row is there, not two
    {
        otherSession("create table tora_dbg_smoke_rows (id number)");
        otherSession("create or replace procedure tora_dbg_smoke_ins is\nbegin\n  insert into tora_dbg_smoke_rows values (1);\nend;");
        otherSession("alter procedure tora_dbg_smoke_ins compile debug");
        toDebugSettings::setFallback(*m_connection, QString());
        toDebugCall inserting;
        inserting.text = "begin\n  tora_dbg_smoke_ins;\nend;";
        inserting.unit = {owner, "TORA_DBG_SMOKE_INS", "PROCEDURE"};
        const int length = output().size();
        const QString engineBefore = toDebugSettings::usesJdwp(*m_connection) ? "JDWP" : "DBMS_DEBUG";
        window->start(inserting, &why);
        waitUntil([&] { return output().mid(length).contains("--- The run completed.") || output().mid(length).contains("lost its connection"); }, 120);
        waitUntil(idle, 10);
        const bool fellBack = output().mid(length).contains("could not connect back to TOra") && label().startsWith("Engine: DBMS_DEBUG");
        const bool pending = action("debuggerCommit")->isEnabled();
        action("debuggerCommit")->trigger();
        waitUntil([&] { return !action("debuggerCommit")->isEnabled() && idle(); }, 30);
        const QString rows = otherSession("select count(*) from tora_dbg_smoke_rows");
        step(name + ": a routine that inserts one row, run through the fallback, has inserted exactly one row",
             engineBefore == "JDWP" && fellBack && pending && rows == "1",
             QString("engine asked first: %1; fell back: %2; uncommitted after the run: %3; rows after Commit: %4; %5")
                 .arg(engineBefore, fellBack ? "yes" : "no", pending ? "yes" : "no", rows, why));
        otherSession("drop procedure tora_dbg_smoke_ins");
        otherSession("drop table tora_dbg_smoke_rows purge");
    }

    // What a user is told when this computer's firewall kept the database
    // out: the place to allow TOra, by this platform's names
    {
        const QString hint = toDebugEngineJdwp::hintFor("ORA-30683: failure establishing connection to debugger", "192.0.2.10", 4000, "HR");
#if defined(Q_OS_WIN)
        const QStringList words{"192.0.2.10 port 4000", "Windows Firewall blocks the first connection before it asks", "click Allow", "administrator",
                                "Allow an app through firewall", "Private or Public", "Test Debugging"};
#elif defined(Q_OS_MACOS)
        const QStringList words{"192.0.2.10 port 4000", "System Settings > Network > Firewall", "incoming connections for TOra", "Test Debugging"};
#else
        const QStringList words{"192.0.2.10 port 4000", "firewalld, ufw", "port range in Preferences, PL/SQL Debugger", "Test Debugging"};
#endif
        QStringList missing;
        for (const QString &word : words)
            if (!hint.contains(word))
                missing.append(word);
        const QString other = toDebugEngineJdwp::hintFor("ORA-24247: network access denied by access control list (ACL)", "192.0.2.10", 4000, "HR");
        step(name + ": a callback the firewall kept out is answered with where this system lets TOra in, and an ACL refusal is not",
             missing.isEmpty() && hint.contains(toDebugEngineJdwp::firewallHint()) && !other.contains(toDebugEngineJdwp::firewallHint())
                 && other.contains("APPEND_HOST_ACE"),
             missing.isEmpty() ? QString(hint).replace('\n', " / ") : "missing: " + missing.join(" | "));
    }

    // Test Debugging, with the address as the database sees it again
    toDebugSettings::setOwnCallback(*m_connection, false);
    {
        toDebugTestDialog dialog(*m_connection, m_window);
        dialog.test();
        waitUntil([&] { return dialog.idle(); }, 120);
        QPlainTextEdit *result = dialog.findChild<QPlainTextEdit*>("debugTestResult");
        const QString said = result ? result->toPlainText() : QString();
        if (jdwpWorks)
            step(name + ": Test Debugging finds both engines working, and the debugger uses JDWP again",
                 dialog.jdwpWorks() && dialog.dbmsDebugWorks() && toDebugSettings::fallback(*m_connection).isEmpty() && said.contains("The debugger uses JDWP"),
                 QString(said).replace('\n', " / "));
        else
            step(name + ": Test Debugging says what JDWP is missing, with the statement for a DBA, and that DBMS_DEBUG works",
                 !dialog.jdwpWorks() && dialog.dbmsDebugWorks() && said.contains("APPEND_HOST_ACE") && said.contains("The debugger uses DBMS_DEBUG")
                     && !toDebugSettings::fallback(*m_connection).isEmpty(),
                 QString(said).replace('\n', " / "));
    }

    if (jdwpWorks)
    {
        // The next run is on JDWP: Pause halts a loop, Stop ends it
        toDebugCall busy;
        busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
        window->start(busy, &why);
        waitUntil([&] { return window->session() && window->session()->state() == toDebugSession::Running; }, 30);
        wait(700);
        const bool offered = action("debuggerPause")->isVisible() && action("debuggerPause")->isEnabled();
        const QString during = label();
        action("debuggerPause")->trigger();
        QLabel *status = window->findChild<QLabel*>("debuggerStatus");
        waitUntil([&] { return window->session()->state() == toDebugSession::Paused && status && status->text().startsWith("Paused"); }, 60);
        const QString at = status ? status->text() : QString();
        const bool paused = window->session()->state() == toDebugSession::Paused;
        action("debuggerStop")->trigger();
        waitUntil(idle, 40);
        step(name + ": on JDWP the window offers Pause, which halts running code at a line; Stop ends the run",
             during == "Engine: JDWP" && offered && paused && at.startsWith("Paused") && idle(),
             QString("engine: %1; Pause offered: %2; status at the halt: %3; %4").arg(during, offered ? "yes" : "no", at, why));
    }

    // Preferences name the engine: the next run uses it
    toDebugSettings::setEngine(toDebugSettings::DbmsDebug);
    const int length = output().size();
    window->start(call, &why);
    waitUntil([&] { return output().mid(length).contains("--- The run completed.") || output().mid(length).contains("lost its connection"); }, 60);
    waitUntil(idle, 10);
    const QString forced = label();
    toDebugSettings::setEngine(toDebugSettings::Automatic);
    step(name + ": the engine set in Preferences is the one the next run uses",
         forced == "Engine: DBMS_DEBUG" && !action("debuggerPause")->isVisible(), QString("engine: %1; %2").arg(forced, why));
    if (action("debuggerStop")->isEnabled())
    {
        action("debuggerStop")->trigger();
        waitUntil(idle, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(500);
}

// The JDWP engine on the units debuggerTest() made: the database connects
// back to this program. Skipped where the database may not (no 'jdwp'
// access control entry for the login).
bool toSmokeTest::debuggerJdwpTest(const QString &owner)
{
    const QString name = "Debugger, JDWP";
    m_doing = name;
    const toDebugUnit unit{owner, "TORA_DBG_SMOKE", "PROCEDURE"};
    const toDebugUnit package{owner, "TORA_DBG_SMOKE_PKG", "PACKAGE BODY"};

    // One run: what it halted at and how it ended
    struct Run
    {
        toDebugSession *session = nullptr;
        QList<toDebugStop> stops;
        QList<toDebugOutcome> outcomes;
        QStringList output, failures, handled;
        QList<toDebugFrame> frames;
        QList<toDebugValue> values, parts;
        toDebugValue evaluated, changed;
        QList<int> set;
        bool haveFrames = false, haveValues = false, haveParts = false, haveEvaluated = false, haveChanged = false, sql = false;
        QString end() const
        {
            return outcomes.isEmpty() ? QString("no end") : QString("outcome %1 %2 %3").arg(int(outcomes.first().kind)).arg(QString(outcomes.first().error).replace('\n', " / "), outcomes.first().hint);
        }
        QString halts() const
        {
            QStringList seen;
            for (const toDebugStop &stop : stops)
                seen.append(QString("%1:%2 r%3 bp%4 %5").arg(stop.unit.name).arg(stop.line).arg(int(stop.reason)).arg(stop.breakpoint).arg(stop.exception));
            return seen.join(" | ");
        }
    };
    auto make = [&](Run &run) {
        run.session = new toDebugSession(new toDebugEngineJdwp(*m_connection, toDebugSettings::callback(*m_connection)));
        run.session->setStopLimit(30000);
        toDebugSession *session = run.session;
        Run *to = &run;
        QObject::connect(session, &toDebugSession::stopped, session, [to](const toDebugStop &stop) { to->stops.append(stop); });
        QObject::connect(session, &toDebugSession::finished, session, [to](const toDebugOutcome &outcome) { to->outcomes.append(outcome); });
        QObject::connect(session, &toDebugSession::output, session, [to](const QStringList &lines) { to->output += lines; });
        QObject::connect(session, &toDebugSession::requestFailed, session, [to](const QString &request, const QString &why) { to->failures.append(request + ": " + why); });
        QObject::connect(session, &toDebugSession::breakpointFailed, session, [to](int id, const QString &why) { to->failures.append(QString("breakpoint %1: %2").arg(id).arg(why)); });
        QObject::connect(session, &toDebugSession::breakpointSet, session, [to](int id, int) { to->set.append(id); });
        QObject::connect(session, &toDebugSession::handled, session, [to](const QString &error, const toDebugUnit &, int line) { to->handled.append(QString("%1 at %2").arg(error).arg(line)); });
        QObject::connect(session, &toDebugSession::runningSql, session, [to](const QString &) { to->sql = true; });
        QObject::connect(session, &toDebugSession::stack, session, [to](const QList<toDebugFrame> &list) { to->frames = list; to->haveFrames = true; });
        QObject::connect(session, &toDebugSession::variables, session, [to](int, const QList<toDebugValue> &list) { to->values = list; to->haveValues = true; });
        QObject::connect(session, &toDebugSession::children, session, [to](qint64, const QList<toDebugValue> &list) { to->parts = list; to->haveParts = true; });
        QObject::connect(session, &toDebugSession::evaluated, session, [to](int, const QString &, const toDebugValue &value) { to->evaluated = value; to->haveEvaluated = true; });
        QObject::connect(session, &toDebugSession::valueSet, session, [to](qint64, const toDebugValue &value) { to->changed = value; to->haveChanged = true; });
    };
    auto halted = [&](Run &run, int count) {
        return waitUntil([&] { return run.stops.size() >= count || !run.outcomes.isEmpty(); }, 60) && run.stops.size() >= count;
    };
    auto ended = [&](Run &run, int seconds = 60) { return waitUntil([&] { return !run.outcomes.isEmpty(); }, seconds); };
    auto finish = [&](Run &run) {
        if (run.outcomes.isEmpty() && run.session->state() != toDebugSession::Idle)
        {
            run.session->stop();
            ended(run, 35);
        }
        delete run.session;
        run.session = nullptr;
    };
    auto shown = [](const QList<toDebugValue> &list, const QString &named) {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return value.isNull ? QString("(null)") : value.text;
        return QString("(missing)");
    };
    auto idOf = [](const QList<toDebugValue> &list, const QString &named) {
        for (const toDebugValue &value : list)
            if (value.name == named)
                return value.id;
        return qint64(0);
    };
    auto listed = [](const QList<toDebugValue> &list) {
        QStringList all;
        for (const toDebugValue &value : list)
            all.append(value.name + "=" + (value.isNull ? QString("(null)") : value.text));
        return all.join(", ");
    };
    auto variables = [&](Run &run, int frame) {
        run.haveValues = false;
        run.values.clear();
        const int failed = run.failures.size();
        run.session->requestVariables(frame);
        waitUntil([&] { return run.haveValues || run.failures.size() > failed; }, 30);
    };

    // Whether the database can connect back at all
    {
        Run probe;
        make(probe);
        toDebugCall nothing;
        nothing.text = "begin\n  null;\nend;";
        probe.session->start(nothing);
        ended(probe);
        const bool works = probe.outcomes.size() == 1 && probe.outcomes.first().kind == toDebugOutcome::Completed;
        const bool refused = probe.outcomes.size() == 1 && probe.outcomes.first().kind == toDebugOutcome::EngineLost
                             && probe.outcomes.first().error.contains("ORA-24247") && !probe.outcomes.first().hint.isEmpty();
        const QString said = probe.end();
        finish(probe);
        if (refused)
        {
            step(name + ": skipped", true, "the database may not connect back for this login; the engine says: " + said);
            return false;
        }
        step(name + ": the database connects back to TOra and a call runs to its end", works, said);
        if (!works)
            return false;
    }

    toDebugCall call;
    call.text = "declare\n  l_out varchar2(100);\nbegin\n  tora_dbg_smoke(2, l_out);\nend;";
    call.unit = unit;
    {
        Run run;
        make(run);
        const int breakpoint = run.session->setBreakpoint(unit, 11);
        run.session->start(call);
        const bool at = halted(run, 1) && run.stops.first().reason == toDebugStop::Breakpoint && run.stops.first().line == 11
                        && run.stops.first().unit == unit && run.stops.first().breakpoint == breakpoint && run.set.contains(breakpoint);
        step(name + ": the run halts at a breakpoint in a stored procedure", at, run.halts() + "; " + run.end() + " " + run.failures.join(" | "));
        if (!at)
        {
            finish(run);
            return true;
        }
        run.session->requestStack();
        waitUntil([&] { return run.haveFrames; }, 30);
        step(name + ": the stack names the procedure over the anonymous call",
             run.frames.size() == 2 && run.frames.at(0).unit == unit && run.frames.at(0).line == 11 && run.frames.at(0).routine == "TORA_DBG_SMOKE"
                 && run.frames.at(1).unit.name.isEmpty() && run.frames.at(1).line == 4,
             QString("%1 frame(s): %2:%3 %4 / line %5").arg(run.frames.size()).arg(run.frames.value(0).unit.text()).arg(run.frames.value(0).line).arg(run.frames.value(0).routine).arg(run.frames.value(1).line));

        variables(run, 0);
        step(name + ": the variables at the halt, with their types",
             shown(run.values, "P_IN") == "2" && shown(run.values, "L_COUNT") == "3" && shown(run.values, "L_NAME") == "start"
                 && shown(run.values, "P_OUT") == "(null)" && shown(run.values, "L_LIST") == "3 element(s)",
             listed(run.values) + " " + run.failures.join(" | "));
        const qint64 list = idOf(run.values, "L_LIST");
        const qint64 count = idOf(run.values, "L_COUNT");
        run.session->requestChildren(list);
        waitUntil([&] { return run.haveParts || !run.failures.isEmpty(); }, 30);
        step(name + ": the elements of an index-by table, named by their keys",
             listed(run.parts) == "(1)=2, (2)=4, (3)=6", listed(run.parts) + " " + run.failures.join(" | "));
        run.session->evaluate(0, "l_name");
        waitUntil([&] { return run.haveEvaluated || !run.failures.isEmpty(); }, 30);
        step(name + ": a watch reads a variable by its name",
             run.haveEvaluated && run.evaluated.text == "start" && run.evaluated.type.startsWith("VARCHAR2"),
             run.evaluated.type + " " + run.evaluated.text + " " + run.failures.join(" | "));
        run.session->setValue(count, "5");
        waitUntil([&] { return run.haveChanged || !run.failures.isEmpty(); }, 30);
        const bool set = run.haveChanged && run.changed.text == "5";
        const int before = run.failures.size();
        run.session->setValue(count, "five");
        waitUntil([&] { return run.failures.size() > before; }, 30);
        step(name + ": a value is changed, and one the type cannot hold is refused",
             set && run.failures.size() == before + 1, QString("set to %1; %2").arg(run.changed.text, run.failures.join(" | ")));
        run.failures.clear();

        // Over to the call of the package, into it, and out again
        run.session->stepOver();
        const bool over = halted(run, 2) && run.stops.at(1).reason == toDebugStop::Step && run.stops.at(1).line == 12 && run.stops.at(1).unit == unit;
        // The first call of a package in a session runs the package's own
        // initialization first: a step into it halts there, in the
        // specification, before the procedure
        run.session->stepInto();
        bool into = halted(run, 3);
        const bool initialization = into && run.stops.last().unit.type == "PACKAGE";
        for (int i = 0; i < 3 && into && run.stops.last().unit.type == "PACKAGE"; ++i)
        {
            const int count = run.stops.size();
            run.session->stepInto();
            into = halted(run, count + 1);
        }
        into = into && run.stops.last().unit == package && run.stops.last().frames == 3;
        QString inside;
        if (into)
        {
            variables(run, 0);
            inside = listed(run.values);
        }
        step(name + ": step over, then into a package's procedure, by way of the package's initialization; its variables and the package's own are read",
             over && initialization && into && shown(run.values, "P_BY") == "5" && shown(run.values, "TORA_DBG_SMOKE_PKG.G_TOTAL") != "(missing)",
             run.halts() + "; " + inside + " " + run.failures.join(" | "));
        int halts = run.stops.size();
        run.session->stepOut();
        const bool out = halted(run, halts + 1) && run.stops.last().unit == unit && (run.stops.last().line == 12 || run.stops.last().line == 13) && run.stops.last().frames == 2;
        step(name + ": step out comes back to the caller", out, run.halts());
        halts = run.stops.size();
        run.session->runTo(unit, 14);
        const bool to = halted(run, halts + 1) && run.stops.last().unit == unit && run.stops.last().line == 14;
        run.session->resume();
        ended(run);
        step(name + ": run to a line, then to the end: the call completes with the changed value in its output",
             to && run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Completed && run.output == QStringList({"loop over", "count 5 loop done"}),
             run.halts() + "; " + run.end() + "; output " + run.output.join(" / "));
        finish(run);
    }

    // A package's initialization, of the specification and of the body,
    // is named as that in the stack
    {
        otherSession("create or replace package tora_dbg_smoke_init is\n  g_seen number := 1;\n  procedure touch;\nend;");
        otherSession("create or replace package body tora_dbg_smoke_init is\n"  // 1
                     "  g_ready number;\n"                                       // 2
                     "  procedure touch is\n"                                    // 3
                     "  begin\n"                                                 // 4
                     "    g_seen := g_seen + 1;\n"                               // 5
                     "  end;\n"                                                  // 6
                     "begin\n"                                                   // 7
                     "  g_ready := 1;\n"                                         // 8
                     "end;");
        otherSession("alter package tora_dbg_smoke_init compile debug");
        Run run;
        make(run);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE"}, 2);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE BODY"}, 8);
        run.session->setBreakpoint({owner, "TORA_DBG_SMOKE_INIT", "PACKAGE BODY"}, 5);
        toDebugCall touching;
        touching.text = "begin\n  tora_dbg_smoke_init.touch;\nend;";
        run.session->start(touching);
        QStringList tops;
        for (int i = 0; i < 3; ++i)
        {
            if (!halted(run, i + 1))
                break;
            run.haveFrames = false;
            run.session->requestStack();
            waitUntil([&] { return run.haveFrames; }, 30);
            tops.append(QString("%1 %2:%3 [%4]").arg(run.frames.value(0).unit.type, run.frames.value(0).unit.name).arg(run.frames.value(0).line).arg(run.frames.value(0).routine));
            run.session->resume();
        }
        ended(run);
        step(name + ": the initialization of a package's specification and body is named as that in the stack, a procedure by its name",
             tops == QStringList({"PACKAGE TORA_DBG_SMOKE_INIT:2 [TORA_DBG_SMOKE_INIT (initialization)]",
                                  "PACKAGE BODY TORA_DBG_SMOKE_INIT:8 [TORA_DBG_SMOKE_INIT (initialization)]",
                                  "PACKAGE BODY TORA_DBG_SMOKE_INIT:5 [TOUCH]"}),
             tops.join(" | ") + "; " + run.halts() + "; " + run.end() + " " + run.failures.join(" | "));
        finish(run);
        otherSession("drop package tora_dbg_smoke_init");
    }

    // Exceptions: the same halts and controls as the other engine
    const QString failing = "begin\n  tora_dbg_smoke_exc(1);\nend;";
    auto exceptions = [&](Run &run, bool breakOn, const QList<int> &ignored, int onError) {
        make(run);
        if (onError)
            run.session->setErrorBreakpoint(onError);
        toDebugCall raising;
        raising.text = failing;
        raising.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        raising.breakOnExceptions = breakOn;
        raising.ignoredErrors = ignored;
        run.session->start(raising);
        for (int i = 0; i < 6 && run.outcomes.isEmpty(); ++i)
        {
            const int count = run.stops.size();
            waitUntil([&] { return run.stops.size() > count || !run.outcomes.isEmpty(); }, 60);
            if (!run.outcomes.isEmpty() || run.stops.size() <= count)
                break;
            run.session->resume();
        }
        ended(run);
    };
    {
        // At the first halt: the message with the number, and the CLOBs. A
        // CLOB longer than the database gives is marked so, never shown as
        // if it were whole, and not offered for a change the database refuses
        Run messages;
        make(messages);
        toDebugCall raising;
        raising.text = failing;
        raising.unit = {owner, "TORA_DBG_SMOKE_EXC", "PROCEDURE"};
        raising.breakOnExceptions = true;
        messages.session->start(raising);
        const bool atFirst = halted(messages, 1);
        if (atFirst)
            variables(messages, 0);
        toDebugValue whole, cut;
        for (const toDebugValue &value : std::as_const(messages.values))
        {
            if (value.name == "L_TEXT")
                whole = value;
            else if (value.name == "L_LONG")
                cut = value;
        }
        const QString said = atFirst ? messages.stops.first().exception : QString();
        step(name + ": the halt for an exception gives the database's message with the number",
             said.startsWith("ORA-01476: ") && said.size() > 14, said.isEmpty() ? messages.end() : said);
        step(name + ": a CLOB that fits is shown whole; of a longer one the start, marked as cut with its length, and not changeable",
             whole.text == QString(100, 'x') && whole.note.isEmpty() && cut.text.startsWith(QString(100, 'y')) && cut.text.endsWith(QChar(0x2026))
                 && cut.text.size() < 301 && cut.type.contains("300") && !cut.note.isEmpty() && !cut.changeable && !whole.changeable,
             QString("L_TEXT %1 characters, note '%2'; L_LONG %3 characters, type %4, note '%5'").arg(whole.text.size()).arg(whole.note).arg(cut.text.size()).arg(cut.type, cut.note));
        messages.session->stop();
        ended(messages);
        finish(messages);
    }
    {
        Run both;
        exceptions(both, true, {}, 0);
        step(name + ": an exception halts on the line that raises it, handled or not; the handler's line is told; the unhandled one ends the run",
             both.stops.size() == 2 && both.stops.at(0).reason == toDebugStop::Exception && both.stops.at(0).line == 6 && both.stops.at(0).exception.startsWith("ORA-01476")
                 && both.stops.at(1).line == 11 && both.stops.at(1).exception.startsWith("ORA-06502") && both.handled == QStringList{"ORA-01476 at 8"}
                 && both.outcomes.size() == 1 && both.outcomes.first().kind == toDebugOutcome::Failed && both.outcomes.first().error.startsWith("ORA-06502"),
             both.halts() + "; handled " + both.handled.join(", ") + "; " + both.end());
        finish(both);
        Run ignoring, off, onError;
        exceptions(ignoring, true, {1476}, 0);
        exceptions(off, false, {}, 0);
        exceptions(onError, false, {}, 1476);
        step(name + ": an ignored error goes on, the switch off halts for none, a breakpoint on an error halts for that one",
             ignoring.stops.size() == 1 && ignoring.stops.first().line == 11 && off.stops.isEmpty() && onError.stops.size() == 1
                 && onError.stops.first().line == 6 && onError.stops.first().breakpoint != 0,
             QString("ignoring 1476: %1; off: %2; on 1476: %3").arg(ignoring.halts(), off.halts(), onError.halts()));
        finish(ignoring);
        finish(off);
        finish(onError);
    }

    // Pause halts running code; Stop ends it from the halt
    {
        Run run;
        make(run);
        toDebugCall busy;
        busy.text = "begin\n  for i in 1 .. 100000000 loop\n    tora_dbg_smoke_pkg.bump(1);\n  end loop;\nend;";
        run.session->start(busy);
        waitUntil([&] { return run.session->state() == toDebugSession::Running; }, 30);
        wait(700);
        run.session->pause();
        const bool paused = halted(run, 1) && run.stops.first().reason == toDebugStop::Pause && run.stops.first().unit == package;
        QElapsedTimer stopping;
        stopping.start();
        run.session->stop();
        ended(run, 35);
        step(name + ": Pause halts running code at a line of a unit, and Stop ends the run from there",
             paused && run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Stopped,
             run.halts() + "; " + run.end() + QString("; stop took %1 ms").arg(stopping.elapsed()));
        finish(run);
    }

    // Stop while the code waits for a row another session has locked, and
    // a pause that cannot be answered until then
    {
        otherSession("create table tora_dbg_smoke_lock (id number primary key)");
        QString held;
        bool waited = false, stoppedInTime = false;
        qint64 stopTook = -1;
        Run run;
        make(run);
        try
        {
            toConnectionSubLoan holder(*m_connection);
            {
                toQuery insert(holder, "insert into tora_dbg_smoke_lock values (1)", toQueryParams());
                insert.eof();
                toQuery commit(holder, "commit", toQueryParams());
                commit.eof();
                toQuery lock(holder, "update tora_dbg_smoke_lock set id = id where id = 1", toQueryParams());
                lock.eof();
            }
            toDebugCall blocked;
            blocked.text = "begin\n  update tora_dbg_smoke_lock set id = id where id = 1;\nend;";
            run.session->start(blocked);
            waitUntil([&] { return !run.outcomes.isEmpty(); }, 2);
            run.session->pause();
            waitUntil([&] { return run.sql || !run.outcomes.isEmpty(); }, 5);
            waited = run.outcomes.isEmpty() && run.stops.isEmpty();
            QElapsedTimer stopping;
            stopping.start();
            run.session->stop();
            stoppedInTime = ended(run, 35);
            stopTook = stopping.elapsed();
            holder->rollback();
        }
        catch (const QString &problem)
        {
            held = problem;
        }
        const bool stoppedRight = run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Stopped;
        const QString stoppedText = run.end();
        const bool said = run.sql;
        // The session goes on: a run after it completes
        run.outcomes.clear();
        run.session->start(call);
        ended(run);
        const bool after = run.outcomes.size() == 1 && run.outcomes.first().kind == toDebugOutcome::Completed;
        step(name + ": in a wait for a row lock Pause says that SQL runs, Stop ends the run as stopped, and the next run completes",
             held.isEmpty() && waited && said && stoppedInTime && stoppedRight && after,
             QString("%1waiting: %2; said SQL runs: %3; stop took %4 ms, %5; next run %6")
                 .arg(held.isEmpty() ? QString() : "lock: " + held + "; ").arg(waited ? "yes" : "no").arg(said ? "yes" : "no").arg(stopTook).arg(stoppedText, run.end()));
        finish(run);
        otherSession("drop table tora_dbg_smoke_lock purge");
    }
    return true;
}

void toSmokeTest::debuggerWindowTest(const QString &owner)
{
    const QString name = "PL/SQL Debugger window";
    m_doing = name;
    // The dialogs of this step, answered here: the question to compile for
    // debugging (yes), the call's parameters (P_IN = 2), a watch's name
    QStringList asked;
    QTimer answer;
    answer.setInterval(20);
    connect(&answer, &QTimer::timeout, this, [&]() {
        QWidget *dialog = toQuestion::open();
        if (!dialog || dialog->property("smokeSeen").toBool())
            return;
        dialog->setProperty("smokeSeen", true);
        if (QMessageBox *box = qobject_cast<QMessageBox*>(dialog))
        {
            asked.append(box->objectName() + ": " + box->text());
            if (box->objectName() == "debuggerCloseRunning" || box->objectName() == "debuggerCloseUncommitted")
            {
                // End the run / roll back, and close
                for (QAbstractButton *button : box->buttons())
                    if (box->buttonRole(button) == QMessageBox::AcceptRole && box->objectName() == "debuggerCloseRunning")
                        QTimer::singleShot(0, button, &QAbstractButton::click);
                    else if (box->buttonRole(button) == QMessageBox::DestructiveRole)
                        QTimer::singleShot(0, button, &QAbstractButton::click);
                return;
            }
            if (box->objectName() == "debuggerCompileQuestion")
            {
                // By the result, as the system's own dialog on macOS gives it
                QTimer::singleShot(0, box, [box] { box->done(QMessageBox::Ok); });
                return;
            }
            box->reject();
        }
        else if (auto *call = qobject_cast<toDebugCallDialog*>(dialog))
        {
            asked.append("call dialog");
            if (QTableWidget *grid = call->findChild<QTableWidget*>("debugCallParameters"))
                for (int row = 0; row < grid->rowCount(); ++row)
                    if (grid->item(row, 0)->text() == "P_IN")
                        grid->item(row, 3)->setText("2");
            QTimer::singleShot(0, call, &QDialog::accept);
        }
        else if (auto *number = qobject_cast<QInputDialog*>(dialog); number && number->objectName() == "debuggerErrorBreakpointNumber")
        {
            asked.append("error breakpoint asked");
            number->setTextValue("ORA-01476");
            QTimer::singleShot(0, number, &QDialog::accept);
        }
        else if (auto *chooser = qobject_cast<QInputDialog*>(dialog); chooser && chooser->objectName() == "debuggerRoutineChooser")
        {
            // Which routine Run offers: noted, and not run
            asked.append("routine offered: " + chooser->textValue() + " of " + chooser->comboBoxItems().join(","));
            QTimer::singleShot(0, chooser, &QDialog::reject);
        }
        else if (auto *input = qobject_cast<QInputDialog*>(dialog))
        {
            asked.append("input: " + input->labelText());
            input->setTextValue("l_name");
            QTimer::singleShot(0, input, &QDialog::accept);
        }
        else if (QDialog *other = qobject_cast<QDialog*>(dialog))
        {
            asked.append(QString("other: ") + dialog->metaObject()->className());
            other->reject();
        }
    });
    answer.start();

    toDebugger *window = toDebugger::of(*m_connection);
    if (!window)
    {
        step(name + ": opened", false, "no window: the connection is not the current one");
        return;
    }
    auto statusText = [&] {
        QLabel *status = window->findChild<QLabel*>("debuggerStatus");
        return status ? status->text() : QString();
    };
    auto action = [&](const char *objectName) { return window->findChild<QAction*>(objectName); };

    // A unit compiled without debug information: the question, then the compile
    otherSession("alter function tora_dbg_smoke_fn compile");
    const QString before = otherSession("select plsql_debug from user_plsql_object_settings where name = 'TORA_DBG_SMOKE_FN'");
    window->debug({owner, "TORA_DBG_SMOKE_FN", "FUNCTION"}, QString());
    waitUntil([&] { return statusText().contains("compiled with debug information") || statusText().contains("failed"); }, 30);
    const QString after = otherSession("select plsql_debug from user_plsql_object_settings where name = 'TORA_DBG_SMOKE_FN'");
    const bool questioned = asked.size() == 1 && asked.first().startsWith("debuggerCompileQuestion") && asked.first().contains("ORA-04068");
    step(name + ": a unit without debug information: asked, naming what it changes, then compiled for debugging",
         before == "FALSE" && questioned && after == "TRUE",
         QString("plsql_debug before %1, after %2; status: %3; asked: %4").arg(before, after, statusText(), QString(asked.join(" | ")).replace('\n', ' ')));

    // The procedure: its source, a breakpoint from the margin, the call
    asked.clear();
    window->debug({owner, "TORA_DBG_SMOKE", "PROCEDURE"}, QString());
    toDebugText *source = nullptr;
    waitUntil([&] {
        for (toDebugText *editor : window->findChildren<toDebugText*>("debuggerSource"))
            if (editor->property("debugUnit").value<toDebugUnit>().name == "TORA_DBG_SMOKE")
                source = editor;
        return source != nullptr;
    }, 30);
    if (!source)
    {
        step(name + ": the source of the unit is shown", false, "no editor; asked: " + asked.join(" | ") + "; status: " + statusText());
        toWorkSpaceSingle::Instance().closeToolWidget(window);
        return;
    }
    // A real click on the line number of line 11 (Toad: the gutter toggles)
    QTreeWidget *breakpoints = window->findChild<QTreeWidget*>("debuggerBreakpoints");
    // The point of a line: the editor says which line is under each height
    auto pointOf = [source](int line) {
        // Off screen the editor may show two or three lines: that line on top
        source->setFirstVisibleLine(line - 1);
        QApplication::processEvents();
        const long x = source->marginWidth(0) + source->marginWidth(1) + source->marginWidth(2) + 8;
        for (int y = 1; y < source->viewport()->height(); ++y)
        {
            const long position = source->SendScintilla(QsciScintilla::SCI_POSITIONFROMPOINT, x, long(y));
            if (position >= 0 && source->SendScintilla(QsciScintilla::SCI_LINEFROMPOSITION, position) == line - 1)
                return QPoint(3, y + 2);
        }
        return QPoint(-1, -1);
    };
    auto clickMargin = [&](int line) {
        const QPoint at = pointOf(line);
        QMouseEvent press(QEvent::MouseButtonPress, at, source->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(source->viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, at, source->viewport()->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(source->viewport(), &release);
        QApplication::processEvents();
    };
    auto listed = [&] { return breakpoints ? breakpoints->topLevelItemCount() : -1; };
    clickMargin(11);
    const bool marked = source->markersAtLine(10) != 0 && listed() == 1;
    step(name + ": the source is shown, without a question for a unit compiled for debugging, and a click on a line number sets a breakpoint",
         asked.isEmpty() && source->text().contains("l_count") && marked,
         QString("asked: %1; markers at line 11: %2; breakpoints listed: %3").arg(asked.join(" | ")).arg(source->markersAtLine(10)).arg(listed()));

    // Toggle Breakpoint in the context menu of that line clears it; a click sets it again
    {
        bool found = false;
        QTimer::singleShot(300, [&found] {
            if (auto *menu = qobject_cast<QMenu*>(QApplication::activePopupWidget()))
            {
                for (QAction *entry : menu->actions())
                    if (entry->objectName() == "debuggerMenuBreakpoint")
                    {
                        found = true;
                        entry->trigger();
                    }
                menu->close();
            }
        });
        const QPoint at = pointOf(11) + QPoint(source->marginWidth(0) + source->marginWidth(1) + source->marginWidth(2) + 20, 0);
        QContextMenuEvent menuEvent(QContextMenuEvent::Mouse, at, source->viewport()->mapToGlobal(at));
        QApplication::sendEvent(source->viewport(), &menuEvent);
        QApplication::processEvents();
        const int afterMenu = listed();
        const bool cleared = found && afterMenu == 0 && source->markersAtLine(10) == 0;
        clickMargin(11);
        step(name + ": Toggle Breakpoint in the context menu clears it, and a click sets it again",
             cleared && listed() == 1,
             QString("menu entry: %1; listed after the menu: %2, after the click: %3").arg(found ? "found" : "missing").arg(afterMenu).arg(listed()));
    }

    action("debuggerRun")->trigger();
    waitUntil([&] { return statusText().startsWith("At a breakpoint") || statusText().contains("ended") || statusText().contains("failed"); }, 60);
    QTreeWidget *stack = window->findChild<QTreeWidget*>("debuggerStack");
    QTreeWidget *variables = window->findChild<QTreeWidget*>("debuggerVariables");
    QPlainTextEdit *output = window->findChild<QPlainTextEdit*>("debuggerOutput");
    auto valueIn = [](QTreeWidget *tree, const QString &named) {
        for (int index = 0; tree && index < tree->topLevelItemCount(); ++index)
            if (tree->topLevelItem(index)->text(0) == named)
                return tree->topLevelItem(index)->text(1);
        return QString("(missing)");
    };
    waitUntil([&] { return valueIn(variables, "L_COUNT") == "3"; }, 30);
    const bool atBreakpoint = statusText().startsWith("At a breakpoint") && statusText().endsWith("line 11");
    // The current line: the breakpoint's dot, and the line's color and arrow over it
    const unsigned markedNow = source->markersAtLine(10);
    const bool lineShown = markedNow != 0 && (markedNow & (markedNow - 1)) != 0 && std::popcount(markedNow) >= 3;
    const bool steppable = action("debuggerStepOver")->isEnabled() && action("debuggerStop")->isEnabled() && !action("debuggerRun")->isEnabled();
    step(name + ": Run asks for the parameters, halts at the breakpoint, and shows the stack, the values and the output so far",
         asked.contains("call dialog") && atBreakpoint && lineShown && stack && stack->topLevelItemCount() == 2 && valueIn(variables, "L_COUNT") == "3"
             && output && output->toPlainText().contains("loop over") && steppable,
         QString("markers on the line %7; asked: %1; status: %2; frames %3; L_COUNT %4; output: %5; step over on %6")
             .arg(asked.join(" | "), statusText()).arg(stack ? stack->topLevelItemCount() : -1).arg(valueIn(variables, "L_COUNT"), output ? output->toPlainText().replace('\n', " / ") : QString())
             .arg(steppable ? "yes" : "no").arg(markedNow, 0, 2));
    {
        // With JDWP the lines come when the run ends, and the Output says so
        // at the first halt; with DBMS_DEBUG they are there and nothing is said
        QLabel *engine = window->findChild<QLabel*>("debuggerEngine");
        const bool jdwp = engine && engine->text().startsWith("Engine: JDWP");
        const bool noted = output && output->toPlainText().contains("DBMS_OUTPUT of this run is shown when it ends");
        step(name + ": the Output says at a halt that DBMS_OUTPUT comes at the end of the run, with the engine that cannot read it before",
             engine && jdwp == noted, QString("%1; said: %2").arg(engine ? engine->text() : QString("(no label)"), noted ? "yes" : "no"));
    }

    // A value of several lines keeps its row one line high: the line
    // break as a mark, the lines themselves in the tooltip
    {
        QTreeWidgetItem *two = nullptr;
        for (int index = 0; variables && index < variables->topLevelItemCount(); ++index)
            if (variables->topLevelItem(index)->text(0) == "L_TWO")
                two = variables->topLevelItem(index);
        step(name + ": a value of two lines is one line in the Variables, the break marked, and whole in its tooltip",
             two && two->text(1) == QString("one") + QChar(0x21B5) + "two" && two->toolTip(1).startsWith("one\ntwo"),
             two ? QString("row: %1; tooltip: %2").arg(two->text(1), two->toolTip(1)) : QString("no L_TWO among the variables"));
    }

    // A watch, read at once, and again at the next halt
    QTreeWidget *watches = window->findChild<QTreeWidget*>("debuggerWatches");
    action("debuggerWatch")->trigger();
    waitUntil([&] { return valueIn(watches, "l_name") == "start"; }, 30);
    const QString watched = valueIn(watches, "l_name");
    action("debuggerStepOver")->trigger();
    waitUntil([&] { return statusText().endsWith("line 12") && valueIn(watches, "l_name") == "loop done"; }, 30);
    step(name + ": a watch is read at once and at the next halt, after Step Over",
         watched == "start" && statusText().endsWith("line 12") && valueIn(watches, "l_name") == "loop done",
         QString("watch at the breakpoint %1, after the step %2; status: %3").arg(watched, valueIn(watches, "l_name"), statusText()));

    // The assistant may not run or step code in the debugger: refused by name, with a reason
    {
        QStringList refused, allowed;
        for (const toAssistantGui::Found &found : toAssistantGui::actions(m_window, window))
        {
            for (const char *name : {"debuggerRun", "debuggerStepInto", "debuggerStepOver", "debuggerStepOut", "debuggerRunToCursor", "debuggerResume"})
                if (found.action && found.action->objectName() == QLatin1String(name))
                    (toAssistantTools::actionRefused(found.described).contains("PL/SQL Debugger") ? refused : allowed).append(name);
        }
        step(name + ": the assistant is refused Run, Run to Cursor, Resume and the steps, with the reason",
             refused.size() == 6 && allowed.isEmpty(),
             QString("refused: %1; not refused: %2").arg(refused.join(", "), allowed.join(", ")));
    }

    // To the end: what the call gave back, by the parameter's name
    action("debuggerResume")->trigger();
    waitUntil([&] { return action("debuggerRun")->isEnabled(); }, 60);
    const QString shown = output ? output->toPlainText() : QString();
    step(name + ": Resume runs to the end, and the OUT value is shown by its parameter's name",
         shown.contains("--- The run completed.") && shown.contains("P_OUT = loop done") && !action("debuggerStepOver")->isEnabled() && !action("debuggerStop")->isEnabled(),
         QString("output: %1; status: %2").arg(QString(shown).replace('\n', " / "), statusText()));

    // A run a failed step left halted is ended first; a question on closing is answered
    m_doing = name + ": closing";
    if (action("debuggerStop")->isEnabled())
    {
        action("debuggerStop")->trigger();
        waitUntil([&] { return action("debuggerRun")->isEnabled(); }, 40);
    }
    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(500);

    // The next debugger window of the connection has the breakpoint again (Toad)
    m_doing = name + ": opened again";
    toDebugger *again = toDebugger::of(*m_connection);
    QTreeWidget *keptList = again ? again->findChild<QTreeWidget*>("debuggerBreakpoints") : nullptr;
    const bool kept = keptList && keptList->topLevelItemCount() == 1 && keptList->topLevelItem(0)->text(1) == "11";
    step(name + ": the breakpoints are there again in the next debugger window",
         kept,
         keptList ? QString("listed: %1").arg(keptList->topLevelItemCount()) : QString("no window"));
    // Break on ORA-... in the Breakpoints tab: asked for the number, listed by it
    if (again)
    {
        m_doing = name + ": a breakpoint on an error";
        asked.clear();
        if (auto *button = again->findChild<QPushButton*>("debuggerErrorBreakpoint"))
            button->click();
        QApplication::processEvents();
        QStringList rows;
        if (keptList)
            for (int row = 0; row < keptList->topLevelItemCount(); ++row)
                rows.append(keptList->topLevelItem(row)->text(0));
        const bool listed = rows.contains("Break on ORA-01476");
        // the button's text whole, the unit column as wide as its names
        auto *button = again->findChild<QPushButton*>("debuggerErrorBreakpoint");
        // laid out only when its tab is in front
        if (keptList)
            for (QWidget *up = keptList->parentWidget(); up; up = up->parentWidget())
                if (auto *tabs = qobject_cast<QTabWidget*>(up))
                {
                    tabs->setCurrentWidget(keptList->parentWidget());
                    break;
                }
        QApplication::processEvents();
        bool wide = button && button->width() >= button->sizeHint().width();
        if (keptList)
            for (int row = 0; row < keptList->topLevelItemCount(); ++row)
                wide = wide && keptList->columnWidth(0) >= keptList->fontMetrics().horizontalAdvance(keptList->topLevelItem(row)->text(0));
        // and removed again with the list's Remove Breakpoint
        if (listed)
        {
            keptList->setCurrentItem(keptList->findItems("Break on ORA-01476", Qt::MatchExactly).value(0));
            if (QAction *remove = again->findChild<QAction*>("debuggerRemoveBreakpoint"))
                remove->trigger();
        }
        const bool removed = keptList && keptList->findItems("Break on ORA-01476", Qt::MatchExactly).isEmpty();
        step(name + ": Break on ORA-... asks for the number, lists the breakpoint by it, and Remove takes it away; button and names not cut",
             listed && removed && wide, QString("asked: %1; listed: %2; removed: %3; widths %4 (button %5 of %6, column %7, page %8)").arg(asked.join(" | "), rows.join(", ")).arg(removed ? "yes" : "no").arg(wide ? "ok" : "cut")
                 .arg(button ? button->width() : -1).arg(button ? button->sizeHint().width() : -1).arg(keptList ? keptList->columnWidth(0) : -1).arg(keptList ? keptList->width() : -1));
    }

    // Run on a package asks which routine to call, offering the one the
    // cursor is in (TWICE, body lines 6-9), and again at the next Run
    if (again)
    {
        m_doing = name + ": a package's routine";
        again->debug({owner, "TORA_DBG_SMOKE_PKG", "PACKAGE"}, QString(), 0, false);
        toDebugText *body = nullptr;
        waitUntil([&] {
            for (toDebugText *editor : again->findChildren<toDebugText*>("debuggerSource"))
                if (editor->property("debugUnit").value<toDebugUnit>().type == "PACKAGE BODY" && editor->text().contains("twice"))
                    body = editor;
            return body != nullptr;
        }, 30);
        QStringList offers;
        if (body)
        {
            if (auto *tabs = qobject_cast<QTabWidget*>(body->parentWidget() ? body->parentWidget()->parentWidget() : nullptr))
                tabs->setCurrentWidget(body);
            body->setCursorPosition(7, 4);
            for (int round = 0; round < 2; ++round)
            {
                asked.clear();
                again->findChild<QAction*>("debuggerRun")->trigger();
                waitUntil([&] { return !asked.isEmpty(); }, 30);
                offers.append(asked.join(" | "));
                waitUntil([&] { return again->findChild<QAction*>("debuggerRun")->isEnabled(); }, 10);
            }
        }
        step(name + ": Run on a package asks which routine to call, offering the one the cursor is in, each time",
             offers.size() == 2 && offers.at(0).startsWith("routine offered: TWICE of ") && offers.at(0).contains("BUMP") && offers.at(1).startsWith("routine offered: TWICE"),
             body ? offers.join(" // ") : QString("the body is not shown"));
        toWorkSpaceSingle::Instance().closeToolWidget(again);
        wait(500);
    }
    answer.stop();
}

QString toSmokeTest::otherSession(const QString &sql)
{
    // A session of the pool may have been closed by the server meanwhile (a
    // step that sets an idle timeout sets and resets it in whichever session
    // each statement gets): TOra says so and drops it, and the next one asked
    // for is another. That is not what the caller is testing.
    QString problem;
    for (int attempt = 0; attempt < 3; attempt++)
    {
        try
        {
            toConnectionSubLoan other(*m_connection);
            toQuery query(other, sql, toQueryParams());
            if (query.eof())
                return "(none)";
            return (QString) query.readValue();
        }
        catch (const QString &said)
        {
            problem = said;
            if (!said.contains("closed this session"))
                break;
        }
    }
    return "error: " + problem;
}

void toSmokeTest::dataFailuresTest(toBrowser *browser)
{
    // The Data tab where something goes wrong or moves under it: a key that
    // changes, a value the database refuses and its correction, a commit
    // that fails, a row a trigger leaves out, no session to post in. Each
    // is judged by what another session finds in the table.
    m_doing = "edit failures";
    const QString table = m_pg ? "tora_key_move" : "TORA_KEY_MOVE";
    const QString pair = m_pg ? "tora_key_pair" : "TORA_KEY_PAIR";
    const QString defer = m_pg ? "tora_key_defer" : "TORA_KEY_DEFER";
    const auto runAll = [&](const QStringList &statements)
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            for (const QString &sql : statements)
            {
                toQuery query(session, sql, toQueryParams());
                query.eof();
            }
            session->commit();
        }
        catch (const QString &said)
        {
            return said;
        }
        return QString();
    };
    const auto dropOf = [&](const QString &name)
    {
        return m_oracle ? "begin execute immediate 'drop table " + name + " purge'; exception when others then null; end;"
                        : "drop table if exists " + name;
    };
    const auto print = [&](const QString &name, const QString &key, const QString &value)
    {
        return otherSession(m_pg ? "select string_agg(" + key + " || '=' || " + value + ", ',' order by " + key + ") from " + name
                          : m_oracle ? "select listagg(" + key + " || '=' || " + value + ", ',') within group (order by " + key + ") from " + name
                          : "select group_concat(concat(" + key + ", '=', " + value + ") order by " + key + " separator ',') from " + name);
    };
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == heading)
                return c;
        return -1;
    };
    const auto rowOf = [&](const QString &heading, const QString &value)
    {
        const int c = column(heading);
        for (int r = 0; c >= 0 && r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, c).data(Qt::EditRole).toString() == value)
                return r;
        return -1;
    };
    const auto set = [&](int row, const QString &heading, const QString &text)
    {
        if (row < 0 || column(heading) < 0)
            return false;
        grid->setCurrentIndex(grid->editModel()->index(row, column(heading)));
        return grid->editModel()->setData(grid->editModel()->index(row, column(heading)), text, Qt::EditRole);
    };
    // what TOra said since the last call: status line and window of warnings
    const auto said = [&]()
    {
        QString text = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    text += " " + message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        return text.simplified();
    };
    const auto post = [&]()
    {
        data->save();
        wait(600);
        waitUntil([&] { return !grid->editModel()->changed(); }, 5);
        return !grid->editModel()->changed();
    };
    const auto commit = [&]()
    {
        data->commitPosted();
        wait(500);
        waitUntil([&] { return !data->hasUncommitted(); }, 10);
        wait(500);
    };
    const auto shows = [&](const QString &name, int rows)
    {
        browser->refresh();
        wait(1500);
        if (!openData(browser, name, data, grid))
            return false;
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() >= rows; }, 10);
        return grid->editModel() && grid->editModel()->rowCount() == rows;
    };
    // the two rows as they were, and the grid reading them
    const auto fresh = [&]()
    {
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        const QString problem = runAll({ "delete from " + table, "insert into " + table + " values (1, 'one')", "insert into " + table + " values (2, 'two')" });
        data->refreshWarn();
        wait(800);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 2 && rowOf("ID", "1") >= 0 && rowOf("NAME", "two") >= 0; }, 10);
        said();
        return problem.isEmpty() && print(table, "id", "name") == "1=one,2=two" && grid->editModel()->rowCount() == 2;
    };
    const auto tidy = [&]()
    {
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        if (m_pg)
            runAll({ "drop trigger if exists tora_key_skip on " + table, "drop function if exists tora_key_skip()" });
        runAll({ dropOf(table), dropOf(pair), dropOf(defer) });
    };
    runAll({ dropOf(table), dropOf(pair), dropOf(defer) });
    QString problem = runAll({ "create table " + table + " (id integer primary key, name varchar(20))",
                               "insert into " + table + " values (1, 'one')", "insert into " + table + " values (2, 'two')" });
    if (!problem.isEmpty() || !shows(table, 2))
    {
        step("Data tab: the table of the failure steps", false, "it could not be made or shown: " + problem.simplified().left(200));
        tidy();
        return;
    }

    // 1. two rows exchange places in the key, in two Posts; then the row
    // that shows 7 is changed. It is the row that was 1.
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && post();
        const bool b = set(rowOf("ID", "2"), "ID", "1") && post();
        const bool c = set(rowOf("ID", "7"), "NAME", "modified") && post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a row whose key was changed and posted is the row its next change reaches", a && b && c && stored == "1=two,7=modified",
             QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    // A row that was only added is deleted before the cursor has left it:
    // nothing goes to the database, whatever else waits. The button's
    // function is called with the cursor and the selection in the row, and
    // the Post that the toolbar queues runs after it.
    {
        const auto draftGone = [&](bool duplicate, bool postedBefore)
        {
            QString report;
            if (!fresh())
                return QString("the rows were not put back");
            bool before = true;
            if (postedBefore)
                before = set(rowOf("ID", "2"), "NAME", "edited") && post();
            const int source = rowOf("ID", "1");
            grid->setCurrentIndex(grid->editModel()->index(source, column("ID")));
            if (duplicate)
                grid->duplicateRecord();
            else
                grid->addRecord();
            wait(300);
            const int draft = grid->currentIndex().row();
            const bool typed = draft == source + 1
                               && grid->editModel()->setData(grid->editModel()->index(draft, column("ID")), "7", Qt::EditRole)
                               && grid->editModel()->setData(grid->editModel()->index(draft, column("NAME")), "draft", Qt::EditRole);
            grid->selectionModel()->select(grid->editModel()->index(draft, column("ID")), QItemSelectionModel::ClearAndSelect);
            grid->deleteRecord();
            wait(600);
            const bool waits = grid->editModel()->changed();
            const bool session = data->hasUncommitted();
            data->save();
            wait(600);
            const QString heard = said();
            commit();
            const QString stored = print(table, "id", "name");
            const QString wanted = postedBefore ? "1=one,2=edited" : "1=one,2=two";
            if (!before || !typed || waits || session != postedBefore || stored != wanted || grid->editModel()->rowCount() != 2)
                report = QString("%1%2: typed %3, something waited after the delete: %4, a transaction open after it: %5, "
                                 "the table holds [%6], rows in the grid %7, said: %8")
                         .arg(duplicate ? "a duplicate" : "a new row", postedBefore ? " with a posted edit before" : "").arg(typed).arg(waits)
                         .arg(session).arg(stored).arg(grid->editModel()->rowCount()).arg(heard.left(100));
            return report;
        };
        QStringList wrong;
        for (const bool duplicate : { true, false })
            for (const bool postedBefore : { false, true })
            {
                const QString report = draftGone(duplicate, postedBefore);
                if (!report.isEmpty())
                    wrong << report;
            }
        step("Data tab: a row that was only added, a duplicate or a new one, is deleted and nothing of it reaches the table", wrong.isEmpty(),
             wrong.isEmpty() ? "four cases: the table was as before each time" : wrong.join(" | "));
    }
    // An added row and rows of the table are selected together and deleted:
    // the rows that go are the ones selected.
    if (fresh() && runAll({ "insert into " + table + " values (3, 'three')", "insert into " + table + " values (4, 'four')" }).isEmpty())
    {
        data->refreshWarn();
        wait(800);
        waitUntil([&] { return grid->editModel() && grid->editModel()->rowCount() == 4 && rowOf("ID", "4") >= 0; }, 10);
        grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "1"), column("ID")));
        grid->addRecord();
        wait(300);
        const int draft = grid->currentIndex().row();
        grid->editModel()->setData(grid->editModel()->index(draft, column("ID")), "9", Qt::EditRole);
        const int two = rowOf("ID", "2"), four = rowOf("ID", "4");
        grid->selectionModel()->select(grid->editModel()->index(draft, column("ID")), QItemSelectionModel::ClearAndSelect);
        grid->selectionModel()->select(grid->editModel()->index(two, column("ID")), QItemSelectionModel::Select);
        grid->selectionModel()->select(grid->editModel()->index(four, column("ID")), QItemSelectionModel::Select);
        grid->deleteRecord();
        wait(400);
        const bool posted = post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: an added row and two rows of the table, selected and deleted together: those two rows go and no other",
             draft >= 0 && two > draft && four > two && posted && stored == "1=one,3=three",
             QString("the new row at %1, the rows of 2 and 4 at %2 and %3; posted %4; the table holds [%5]; said: %6")
             .arg(draft).arg(two).arg(four).arg(posted).arg(stored, heard.left(120)));
    }
    // 2. the same, and the row that shows 7 is deleted
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && post();
        const bool b = set(rowOf("ID", "2"), "ID", "1") && post();
        const int row = rowOf("ID", "7");
        bool c = row >= 0;
        if (c)
        {
            grid->setCurrentIndex(grid->editModel()->index(row, column("NAME")));
            grid->selectRow(row);
            grid->deleteRecord();
            c = post();
        }
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a row whose key was changed and posted is the row its delete removes", a && b && c && stored == "1=two",
             QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: a row whose key was changed and posted is the row its delete removes", false, "the rows could not be put back");
    // 3. key and name of one row in one Post
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "ID", "7") && set(rowOf("ID", "7"), "NAME", "both");
        const bool b = post();
        const QString heard = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: the key of a row and another cell of it, changed in one Post", a && b && stored == "2=two,7=both",
             QString("typed: %1; posted: %2; the table holds [%3]; said: %4").arg(a).arg(b).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: the key of a row and another cell of it, changed in one Post", false, "the rows could not be put back");
    // 4. a value the database refuses, corrected in its cell, while an
    // earlier Post waits
    if (fresh())
    {
        const bool a = set(rowOf("ID", "2"), "NAME", "prior") && post();
        set(rowOf("ID", "1"), "NAME", QString(200, QChar('x')));
        const bool refused = !post();
        const QString first = said();
        const bool b = set(rowOf("ID", "1"), "NAME", "fixed") && post();
        const QString second = said();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: a refused value corrected in its cell is posted as corrected, and the Post before it stays",
             a && refused && b && stored == "1=fixed,2=prior",
             QString("prior post: %1; refused: %2 [%3]; corrected post: %4 [%5]; the table holds [%6]").arg(a).arg(refused).arg(first.left(100)).arg(b).arg(second.left(100), stored));
    }
    else
        step("Data tab: a refused value corrected in its cell is posted as corrected, and the Post before it stays", false, "the rows could not be put back");
    // 5. no session can be opened for the Post: the edit stays, the tab does
    // not close over it, and with a session it is posted
    if (fresh())
    {
        const bool typed = set(rowOf("ID", "1"), "NAME", "kept");
        QList<QSharedPointer<toConnectionSubLoan>> taken;
        const int open = toConnectionSub::open();
        try
        {
            while (toConnectionSub::open() == open && taken.size() < 12)
                taken << QSharedPointer<toConnectionSubLoan>(new toConnectionSubLoan(*m_connection));
        }
        catch (const QString &)
        {
        }
        qputenv("TORA_TEST_LOGIN_FAILS", "1");
        int closes = 0, thrown = 0;
        for (int i = 0; i < 2; ++i)
            try
            {
                if (data->mayClose())
                    ++closes;
            }
            catch (...)
            {
                ++thrown;
            }
        qunsetenv("TORA_TEST_LOGIN_FAILS");
        wait(400);      // the message is shown from the event loop
        const QString heard = said();
        const bool still = grid->editModel()->changed();
        taken.clear();
        wait(300);
        const bool posted = post();
        commit();
        const QString stored = print(table, "id", "name");
        step("Data tab: with no session to post in, the edit stays and the tab stays open; with one, it is posted",
             typed && closes == 0 && thrown == 0 && still && heard.contains("login fail") && posted && stored == "1=kept,2=two",
             QString("asked to close twice: closed %1, threw %2; edit still there: %3; said: %4; posted after: %5; the table holds [%6]")
             .arg(closes).arg(thrown).arg(still).arg(heard.left(120)).arg(posted).arg(stored));
    }
    else
        step("Data tab: with no session to post in, the edit stays and the tab stays open; with one, it is posted", false, "the rows could not be put back");
    // 6. the commit's answer is an error made by the test
    if (fresh())
    {
        const bool a = set(rowOf("ID", "1"), "NAME", "lost") && post();
        qputenv("TORA_TEST_DATA_COMMIT_FAILS", "1");
        data->commitPosted();
        qunsetenv("TORA_TEST_DATA_COMMIT_FAILS");
        wait(1500);
        waitUntil([&] { return rowOf("NAME", "one") >= 0; }, 10);
        const QString first = said();
        const bool waits = data->hasPending();
        const bool reread = rowOf("NAME", "one") >= 0 && rowOf("NAME", "lost") < 0;
        data->commitPosted();
        wait(500);
        const QString second = said();
        const QString stored = print(table, "id", "name");
        step("Data tab: a commit that fails says so once and for good: nothing waits, the grid shows the table, a second Commit claims nothing",
             a && !waits && reread && first.contains("failed") && !second.contains("Committed") && stored == "1=one,2=two",
             QString("posted: %1; still waiting: %2; grid read again: %3; said: [%4]; second Commit said: [%5]; the table holds [%6]")
             .arg(a).arg(waits).arg(reread).arg(first.left(140), second.left(80), stored));
    }
    else
        step("Data tab: a commit that fails says so once and for good: nothing waits, the grid shows the table, a second Commit claims nothing", false, "the rows could not be put back");
    // 7. PostgreSQL: a trigger leaves a new row out without an error
    if (m_pg)
    {
        const QString stepName = "Data tab: a new row the table's trigger leaves out is not said to be posted, and the Post before it stays";
        problem = runAll({ "create function tora_key_skip() returns trigger language plpgsql as $$ begin if new.id = 99 then return null; end if; return new; end $$",
                           "create trigger tora_key_skip before insert on " + table + " for each row execute function tora_key_skip()" });
        if (problem.isEmpty() && fresh())
        {
            const bool a = set(rowOf("ID", "2"), "NAME", "prior") && post();
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "2"), column("NAME")));
            grid->addRecord();
            wait(300);
            const int added = rowOf("ID", "");
            const bool typed = set(added, "ID", "99") && set(rowOf("ID", "99"), "NAME", "skipped");
            const bool refused = !post();
            const QString heard = said();
            const bool still = grid->editModel()->changed();
            grid->revertChanges();
            commit();
            const QString stored = print(table, "id", "name");
            step(stepName, a && typed && refused && still && heard.contains("stored none") && stored == "1=one,2=prior",
                 QString("prior post: %1; typed: %2; refused: %3; row still in edit: %4; said: [%5]; the table holds [%6]")
                 .arg(a).arg(typed).arg(refused).arg(still).arg(heard.left(140), stored));
        }
        else
            step(stepName, false, "the trigger could not be made: " + problem.simplified().left(200));
        runAll({ "drop trigger if exists tora_key_skip on " + table, "drop function if exists tora_key_skip()" });
    }
    // 8. a key of two columns: the rows exchange a place in its second column
    problem = runAll({ "create table " + pair + " (a integer, b integer, name varchar(20), primary key (a, b))",
                       "insert into " + pair + " values (1, 1, 'x')", "insert into " + pair + " values (1, 2, 'y')" });
    if (problem.isEmpty() && shows(pair, 2))
    {
        const bool a = set(rowOf("B", "1"), "B", "5") && post();
        const bool b = set(rowOf("B", "2"), "B", "1") && post();
        const bool c = set(rowOf("B", "5"), "NAME", "moved") && post();
        const QString heard = said();
        commit();
        const QString stored = print(pair, "b", "name");
        step("Data tab: with a key of two columns, a row whose key was changed and posted is the row its next change reaches",
             a && b && c && stored == "1=y,5=moved", QString("posts: %1 %2 %3; the table holds [%4]; said: %5").arg(a).arg(b).arg(c).arg(stored, heard.left(160)));
    }
    else
        step("Data tab: with a key of two columns, a row whose key was changed and posted is the row its next change reaches", false,
             "the table could not be made or shown: " + problem.simplified().left(200));
    // 9. Oracle, PostgreSQL: the database itself refuses the commit, for a
    // constraint it looks at only then
    if (!m_mysql)
    {
        const QString stepName = "Data tab: a commit the database refuses for a deferred constraint is not followed by a Commit that says it worked";
        problem = runAll({ "create table " + defer + " (id integer primary key, u integer, constraint " + defer + "_u unique (u) deferrable initially deferred)",
                           "insert into " + defer + " values (1, 10)", "insert into " + defer + " values (2, 20)" });
        if (problem.isEmpty() && shows(defer, 2))
        {
            const bool a = set(rowOf("ID", "1"), "U", "20") && post();
            said();
            data->commitPosted();
            wait(1500);
            waitUntil([&] { return rowOf("U", "10") >= 0; }, 10);
            const QString first = said();
            const bool waits = data->hasPending();
            const bool reread = rowOf("U", "10") >= 0;
            data->commitPosted();
            wait(500);
            const QString second = said();
            const QString stored = print(defer, "id", "u");
            step(stepName, a && !waits && reread && first.contains("failed") && !second.contains("Committed") && stored == "1=10,2=20",
                 QString("posted: %1; still waiting: %2; grid read again: %3; said: [%4]; second Commit said: [%5]; the table holds [%6]")
                 .arg(a).arg(waits).arg(reread).arg(first.left(160), second.left(80), stored));
        }
        else
            step(stepName, false, "the table could not be made or shown: " + problem.simplified().left(200));
    }
    // Oracle: rows with LOB values. A duplicate holds what the LOBs hold,
    // or is not made; the memo editor's file holds the whole value, and a
    // save that fails leaves the file that was there.
    if (m_oracle)
    {
        const QString lobs = "TORA_KEY_LOB";
        const QString unit = QString::fromUtf8("\xc3\xa9\xc3\xa9\xc3\xa9\xc3\xa9" "ABCDEFGHIJKL");
        runAll({ dropOf(lobs) });
        const QString made = runAll({ "create table " + lobs + " (id integer primary key, doc clob, bin blob, name varchar2(20))",
                                      "declare c clob; begin dbms_lob.createtemporary(c, true); for i in 1 .. 10000 loop "
                                      "dbms_lob.writeappend(c, 16, unistr('\\00e9\\00e9\\00e9\\00e9ABCDEFGHIJKL')); end loop; "
                                      "insert into " + lobs + " values (1, c, hextoraw('CAFE0102'), 'a'); "
                                      "insert into " + lobs + " values (2, to_clob('one'), utl_raw.copies(hextoraw('AB'), 3000), 'b'); end;" });
        if (!made.isEmpty() || !shows(lobs, 2))
            step("Data tab: the table with LOB values", false, "it could not be made or shown: " + made.simplified().left(200));
        else
        {
            said();
            // the row with the long text and the short bytes
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "1"), column("ID")));
            grid->duplicateRecord();
            wait(500);
            const int copy = grid->currentIndex().row();
            const bool typed = copy == rowOf("NAME", "a") + 1
                               && grid->editModel()->setData(grid->editModel()->index(copy, column("ID")), "7", Qt::EditRole);
            const QString sourceShows = grid->editModel()->index(rowOf("NAME", "a"), column("DOC")).data(Qt::DisplayRole).toString().left(30);
            const bool posted = typed && post();
            const QString heard = said();
            commit();
            const QString same = otherSession("select count(*) from " + lobs + " a, " + lobs + " b where a.id = 1 and b.id = 7 "
                                              "and dbms_lob.compare(a.doc, b.doc) = 0 and dbms_lob.compare(a.bin, b.bin) = 0 "
                                              "and dbms_lob.getlength(a.doc) = 160000");
            step("Data tab: the duplicate of a row with a CLOB and a BLOB holds what they hold, and the row it was made from keeps its own",
                 typed && posted && same == "1" && !sourceShows.contains("deleted"),
                 QString("typed %1, posted %2, rows whose LOBs are those of the source: %3; the source's cell shows [%4]; said: %5")
                 .arg(typed).arg(posted).arg(same, sourceShows, heard.left(160)));
            // more bytes than a new row can be given: no copy, and nothing waits
            shows(lobs, 3);
            said();
            const int before = grid->editModel()->rowCount();
            grid->setCurrentIndex(grid->editModel()->index(rowOf("ID", "2"), column("ID")));
            grid->duplicateRecord();
            wait(500);
            const QString refused = said();
            step("Data tab: a row whose BLOB is larger than a new row can be given is not duplicated, and TOra says so",
                 grid->editModel()->rowCount() == before && !grid->editModel()->changed() && refused.contains("not duplicated"),
                 QString("rows %1 then %2, something waits: %3, said: %4").arg(before).arg(grid->editModel()->rowCount())
                 .arg(grid->editModel()->changed()).arg(refused.left(160)));

            // the memo editor's Save to file
            QTemporaryDir folder;
            const auto fileOf = [&](const QString &name)
            {
                QFile file(folder.filePath(name));
                return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(no file)");
            };
            const auto save = [&](int row, const QString &heading, const QString &name)
            {
                QString box;
                qputenv("TORA_TEST_SAVE_FILE_AS", name.isEmpty() ? QByteArray() : folder.filePath(name).toUtf8());
                toModelEditor memo(grid, grid->editModel(), grid->editModel()->index(row, column(heading)), false, false);
                QTimer closer;
                connect(&closer, &QTimer::timeout, this, [&]()
                {
                    for (QWidget *top : QApplication::topLevelWidgets())
                        if (QMessageBox *message = qobject_cast<QMessageBox*>(top); message && message->isVisible())
                        {
                            box += message->text().simplified();
                            message->accept();
                        }
                });
                closer.start(200);
                QMetaObject::invokeMethod(&memo, "saveFile");
                wait(300);
                closer.stop();
                qunsetenv("TORA_TEST_SAVE_FILE_AS");
                return box;
            };
            const QString textBox = save(rowOf("ID", "1"), "DOC", "doc.txt");
            const QString bytesBox = save(rowOf("ID", "2"), "BIN", "bin.dat");
            const QByteArray text = fileOf("doc.txt"), bytes = fileOf("bin.dat");
            step("Memo editor: Save to file writes the whole of a CLOB with letters of two bytes, and the whole of a BLOB",
                 textBox.isEmpty() && bytesBox.isEmpty() && text == unit.repeated(10000).toUtf8() && bytes == QByteArray(3000, char(0xAB)),
                 QString("the text file: %1 bytes of %2, the same to byte %3; the binary file: %4 bytes; said: %5 %6")
                 .arg(text.size()).arg(unit.repeated(10000).toUtf8().size())
                 .arg(std::mismatch(text.begin(), text.end(), unit.repeated(10000).toUtf8().begin(), unit.repeated(10000).toUtf8().end()).first - text.begin())
                 .arg(bytes.size()).arg(textBox.left(80), bytesBox.left(80)));
            // a read that fails, and Cancel in the dialog: the file that was there stays
            {
                QFile kept(folder.filePath("kept.txt"));
                if (kept.open(QIODevice::WriteOnly))
                    kept.write("the file that was there");
                kept.close();
                toTestBarrier::failNext("memo.save");
                m_seen.clear();
                m_awaited = "was not saved";
                QString failedBox = save(rowOf("ID", "1"), "DOC", "kept.txt");
                failedBox += m_seen.simplified();
                m_awaited.clear();
                const QByteArray afterFailure = fileOf("kept.txt");
                const QString canceledBox = save(rowOf("ID", "1"), "DOC", QString());
                const QStringList left = QDir(folder.path()).entryList(QDir::Files, QDir::Name);
                step("Memo editor: a Save to file that fails, or is canceled, leaves the file that was there and says what happened",
                     afterFailure == "the file that was there" && failedBox.contains("was not saved") && canceledBox.isEmpty()
                     && left == QStringList({ "bin.dat", "doc.txt", "kept.txt" }),
                     QString("after the failure the file holds [%1], said: %2; after Cancel said: [%3]; files there: %4")
                     .arg(QString::fromUtf8(afterFailure.left(40)), failedBox.left(140), canceledBox.left(60), left.join(" ")));
            }
        }
        if (data && data->hasUncommitted())
            data->rollbackPosted();
        if (grid)
            grid->revertChanges();
        wait(300);
        said();
        runAll({ dropOf(lobs) });
    }
    tidy();
}

bool toSmokeTest::openData(toBrowser *browser, const QString &table, toResultTableData *&data, toResultTableViewEdit *&grid)
{
    // the table in the list: on the page of tables (a step before may have
    // left the browser on another kind), narrowed by the field, then chosen
    toWorkSpaceSingle::Instance().setCurrentTool(browser);
    toAssistantGui::setControl(browser, "browserObjectType", "Tables");
    wait(1000);
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->setText(table);
    wait(1500);
    // the list may still be read (a table made a moment ago, a refresh)
    waitUntil([&]
    {
        for (QTableView *view : browser->findChildren<QTableView*>())
            if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view))
                for (int row = 0; row < view->model()->rowCount(); ++row)
                    if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                        return true;
        return false;
    }, 20);
    QTableView *list = nullptr;
    for (QTableView *view : browser->findChildren<QTableView*>())
        if (view->isVisible() && view->model() && !qobject_cast<toResultTableViewEdit*>(view) && !list)
            for (int row = 0; row < view->model()->rowCount() && !list; ++row)
                if (!view->isRowHidden(row) && view->model()->index(row, 1).data().toString() == table)
                {
                    view->setCurrentIndex(view->model()->index(row, 1));
                    view->selectRow(row);
                    list = view;
                }
    if (!list)
    {
        step("edit: find " + table + " in the Schema Browser", false, "it is not in the list of tables");
        return false;
    }
    wait(2500);
    data = nullptr;
    for (toResultTableData *each : browser->findChildren<toResultTableData*>())
        if (each->isVisible())
            data = each;
    grid = data ? data->findChild<toResultTableViewEdit*>() : nullptr;
    const auto loaded = [&]()
    {
        for (int i = 0; i < 40; ++i)
        {
            wait(250);
            if (grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
                return true;
        }
        return false;
    };
    if (!data || !grid || !loaded())
    {
        step("edit: the rows of " + table + " on the Data tab", false, !data ? "the Data tab does not show" : "no rows came");
        return false;
    }
    return true;
}

// TORA_TEST_EXIT says what happens while TOra is closed as its user closes it:
//   plain       nothing is out: no question
//   wait        a statement has not answered; Wait is pressed; the question
//               comes again; the statement answers: TOra exits by itself
//   waithidden  the same, the statement answering before the question is back
//   quit        Wait is pressed; the question comes again; Quit now is pressed
//   quitescape  the question is dismissed with Escape, then Quit now
//   quitclose   the question's window is closed, then Quit now
// It prints "EXIT RESULT ok" before the last thing it does, or "EXIT RESULT
// FAIL" and ends with 1; the runner also judges how the process ended.
void toSmokeTest::exitTest()
{
    const QString how = qEnvironmentVariable("TORA_TEST_EXIT", "plain");
    const QString one = m_mysql ? "select 1" : m_pg ? "select 1" : "select 1 from dual";
    // TORA_TEST_EXIT_SQL: the statement the worker runs and leaves
    // uncommitted; the runner looks at the server after the process has ended
    const QString work = qEnvironmentVariable("TORA_TEST_EXIT_SQL", one);
    const auto fail = [](const QString &why)
    {
        printf("EXIT RESULT FAIL: %s\n", qPrintable(why));
        fflush(stdout);
        leave(1);
    };
    auto go = std::make_shared<QSemaphore>();
    if (how != "plain")
    {
        // the worker says when its statement is done and it holds the session
        auto ready = std::make_shared<QSemaphore>();
        toConnection *connection = m_connection;
        const toConnectionUse use(*connection);
        QThread *worker = QThread::create([connection, use, go, ready, work]
        {
            try
            {
                toConnectionSubLoan loan(*connection);
                toQuery query(loan, work, toQueryParams());
                query.eof();
                ready->release();
                go->acquire();
            }
            catch (...)
            {
            }
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        if (!ready->tryAcquire(1, 30000))
            fail("the worker did not get to hold a session");
    }
    for (toToolWidget *tool : toWorkSpaceSingle::Instance().toolWindowList())
        for (QsciScintilla *editor : tool->findChildren<QsciScintilla*>())
            editor->setModified(false);

    struct Seen
    {
        int state = 0;                  // 0: first question awaited, 1: dismissed, 2: second awaited, 3: done
        QPointer<QWidget> first;
        QElapsedTimer clock, sinceDismissal;
    };
    auto seen = std::make_shared<Seen>();
    seen->clock.start();
    QMainWindow *window = m_window;
    const auto question = []() -> QMessageBox *
    {
        for (QWidget *top : QApplication::topLevelWidgets())
            if (top->objectName() == "exitWaitQuestion" && top->isVisible())
                return qobject_cast<QMessageBox*>(top);
        return nullptr;
    };
    // what the user must find in the question, whenever it shows
    const auto lacks = [window](QMessageBox *box) -> QString
    {
        QPushButton *quit = box->findChild<QPushButton*>("exitQuitNow");
        QPushButton *waitFor = box->findChild<QPushButton*>("exitWait");
        if (!quit || !quit->isEnabled() || !quit->isVisible())
            return "Quit now cannot be pressed";
        if (!waitFor || !waitFor->isEnabled())
            return "Wait cannot be pressed";
        if (box->isModal())
            return "the question is modal";
        if (window->isEnabled())
            return "the main window is enabled while TOra waits";
        return QString();
    };
    QTimer *watch = new QTimer(qApp);
    connect(watch, &QTimer::timeout, qApp, [=]
    {
        QMessageBox *box = question();
        if (how == "plain")
        {
            if (box)
                fail("a question with nothing out");
            return;
        }
        switch (seen->state)
        {
            case 0:
                if (!box)
                {
                    if (seen->clock.elapsed() > 30000)
                        fail("no question in 30 seconds");
                    return;
                }
                if (const QString missing = lacks(box); !missing.isEmpty())
                    fail("first question: " + missing);
                printf("EXIT question after %lld ms\n", static_cast<long long>(seen->clock.elapsed()));
                seen->first = box;
                seen->state = 1;
                seen->sinceDismissal.start();
                if (how == "quitescape")
                {
                    printf("EXIT Escape\n");
                    QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
                    QApplication::sendEvent(box, &press);
                }
                else if (how == "quitclose")
                {
                    printf("EXIT the question's window closed\n");
                    box->close();
                }
                else
                {
                    printf("EXIT Wait pressed\n");
                    box->findChild<QPushButton*>("exitWait")->click();
                }
                fflush(stdout);
                return;
            case 1:
                if (seen->first)
                {
                    if (seen->sinceDismissal.elapsed() > 3000)
                        fail("the question stayed after it was dismissed");
                    return;
                }
                if (window->isEnabled())
                    fail("the main window is enabled after the question was dismissed");
                if (how == "waithidden")
                {
                    printf("EXIT RESULT ok: the question went; the statement answers before it is back\n");
                    fflush(stdout);
                    seen->state = 3;
                    go->release();
                    return;
                }
                seen->state = 2;
                return;
            case 2:
                if (!box)
                {
                    if (seen->sinceDismissal.elapsed() > 20000)
                        fail("the question did not come back in 20 seconds: Quit now is out of reach");
                    return;
                }
                if (seen->sinceDismissal.elapsed() < 4500)
                    fail(QString("the question was back after %1 ms").arg(seen->sinceDismissal.elapsed()));
                if (const QString missing = lacks(box); !missing.isEmpty())
                    fail("second question: " + missing);
                printf("EXIT a new question %lld ms after the first was dismissed\n", static_cast<long long>(seen->sinceDismissal.elapsed()));
                seen->state = 3;
                if (how == "wait")
                {
                    printf("EXIT RESULT ok: the statement answers\n");
                    fflush(stdout);
                    go->release();
                }
                else
                {
                    printf("EXIT RESULT ok: Quit now pressed\n");
                    fflush(stdout);
                    box->findChild<QPushButton*>("exitQuitNow")->click();
                    fail("TOra went on after Quit now");
                }
                return;
            default:
                // the statement has answered: no further question is due
                if (box && how == "waithidden")
                    fail("a question after the statement had answered");
                return;
        }
    });
    watch->start(100);
    printf("EXIT closing (%s)\n", qPrintable(how));
    fflush(stdout);
    m_window->close();
}

// PostgreSQL undoes a change of schema with the transaction, or the
// part of one, that it was made in. Each case has a session and a
// transaction of its own, and names what it expects.
void toSmokeTest::pgTransactionTest()
{
    const QString other = "information_schema";
    const QString where = "select current_schema()";
    // names of this run alone: nothing that was there before is touched
    const QString scratch = QString("tora_smoke_path_%1_%2").arg(QCoreApplication::applicationPid())
                            .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    const QString unique = scratch + "_u", never = scratch + "_never";
    const QString title = "PostgreSQL: a session is on the schema TOra put it on, and a statement's failure undoes that statement alone, whichever way its transaction or its rows end";
    const auto ask = [](toConnectionSubLoan &on, const QString &sql)
    {
        toQuery query(on, sql, toQueryParams());
        return query.eof() ? QString() : (QString) query.readValue();
    };
    // the error a statement is expected to end in; empty when it ran
    const auto refused = [&ask](toConnectionSubLoan &on, const QString &sql)
    {
        try
        {
            ask(on, sql);
        }
        catch (const QString &error)
        {
            return error.simplified();
        }
        return QString();
    };
    const auto onto = [&](toConnectionSubLoan &on)
    {
        on.Schema = other;
        on.SchemaInitialized = false;
        return ask(on, where);
    };
    const auto seen = [&]()
    {
        toConnectionSubLoan observer(*m_connection);
        return ask(observer, "select count(*) from public." + scratch);
    };
    QStringList wrong;
    const auto scenario = [&](const QString &name, const std::function<QString(toConnectionSubLoan &)> &body)
    {
        QString problem;
        try
        {
            toConnectionSubLoan lent(*m_connection);
            try
            {
                problem = body(lent);
            }
            catch (const QString &error)
            {
                problem = "unexpected: " + error.simplified();
            }
            try
            {
                lent->rollback();
            }
            catch (...)
            {
            }
            lent->setBroken();   // whatever path it is left on: not lent again
        }
        catch (const QString &error)
        {
            problem = "no session: " + error;
        }
        if (!problem.isEmpty())
            wrong << name + ": " + problem.left(200);
    };
    const auto expect = [](const QString &what, const QString &got, const QString &wanted)
    {
        return got == wanted ? QString() : QString("%1 is %2, not %3. ").arg(what, got, wanted);
    };
    try
    {
        toConnectionSubLoan make(*m_connection);
        ask(make, "create table public." + scratch + " (id integer, constraint " + unique + " unique (id) deferrable initially deferred)");
    }
    catch (const QString &error)
    {
        step(title, false, "not tried: the table of the test was not made: " + error.simplified());
        return;
    }
    const QString twice = "insert into public." + scratch + " values (1), (1)";
    const QString once = "insert into public." + scratch + " values (7)";

    scenario("rollback", [&](toConnectionSubLoan &lent)
    {
        ask(lent, once);
        onto(lent);
        lent->rollback();
        return expect("schema", ask(lent, where), other) + expect("rows", seen(), "0");
    });
    scenario("rollback to a savepoint set before", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, "savepoint tora_smoke_s");
        onto(lent);
        ask(lent, "rollback to savepoint tora_smoke_s");
        return expect("schema", ask(lent, where), other);
    });
    scenario("rollback to a savepoint set after, the user's own path between", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        onto(lent);
        ask(lent, "set search_path to pg_catalog");
        ask(lent, "savepoint tora_smoke_s");
        ask(lent, once);
        ask(lent, "rollback to savepoint tora_smoke_s");
        QString problem = expect("schema after the rollback", ask(lent, where), "pg_catalog");
        ask(lent, "commit");
        return problem + expect("schema after the commit", ask(lent, where), "pg_catalog");
    });
    scenario("COMMIT typed and refused", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, twice);
        onto(lent);
        const QString error = refused(lent, "commit");
        return (error.contains("23505") || error.contains(unique) ? QString() : "the commit said: " + error + ". ")
               + expect("schema", ask(lent, where), other) + expect("rows", seen(), "0")
               + (lent->hasTransaction() ? "a transaction is still open. " : "");
    });
    scenario("Commit refused", [&](toConnectionSubLoan &lent)
    {
        ask(lent, twice);
        onto(lent);
        QString error;
        try
        {
            lent->commit();
        }
        catch (const QString &e)
        {
            error = e.simplified();
        }
        return (error.contains("23505") || error.contains(unique) ? QString() : "the commit said: " + error + ". ")
               + expect("schema", ask(lent, where), other) + expect("rows", seen(), "0");
    });
    scenario("the commit before a definition refused", [&](toConnectionSubLoan &lent)
    {
        ask(lent, twice);
        onto(lent);
        const QString error = refused(lent, "create table public." + never + " (x integer)");
        return (error.contains("23505") || error.contains(unique) ? QString() : "the statement said: " + error + ". ")
               + expect("schema", ask(lent, where), other)
               + expect("tables made", ask(lent, "select count(*) from pg_tables where tablename = '" + never + "'"), "0");
    });
    scenario("Commit of a transaction that failed", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, once);
        onto(lent);
        const QString error = refused(lent, "release savepoint tora_smoke_never_set");
        const QString next = refused(lent, where);
        QString problem = (error.isEmpty() ? "the release ran. " : "") + (next.contains("25P02") || next.contains("aborted") ? QString() : "the transaction had not failed: " + next + ". ");
        lent->commit();
        return problem + expect("schema", ask(lent, where), other) + expect("rows", seen(), "0");
    });
    scenario("rows that end in an error, a change waiting", [&](toConnectionSubLoan &lent)
    {
        ask(lent, once);
        const QString pid = ask(lent, "select pg_backend_pid()");
        int rows = 0;
        QString error;
        try
        {
            toQuery query(lent, "select 1 / (7777 - g) from generate_series(1, 10000) g", toQueryParams());
            while (!query.eof())
            {
                query.readValue();
                ++rows;
            }
        }
        catch (const QString &e)
        {
            error = e.simplified();
        }
        QString problem = (rows > 0 && rows < 10000 && error.contains("22012") ? QString()
                           : QString("%1 rows, then: %2. ").arg(rows).arg(error));
        problem += expect("rows on the session", ask(lent, "select count(*) from public." + scratch), "1") + expect("rows elsewhere", seen(), "0")
                   + expect("session", ask(lent, "select pg_backend_pid()"), pid);
        lent->commit();
        problem += expect("rows after the commit", seen(), "1");
        ask(lent, "delete from public." + scratch);
        lent->commit();
        return problem;
    });
    scenario("rows given up while they come, a change waiting", [&](toConnectionSubLoan &lent)
    {
        ask(lent, once);
        const QString pid = ask(lent, "select pg_backend_pid()");
        int rows = 0;
        {
            toQuery query(lent, "select g, repeat('x', 400) from generate_series(1, 20000000) g", toQueryParams());
            while (!query.eof() && rows < 200)
            {
                query.readValue();
                ++rows;
            }
        }
        QString problem = rows == 200 ? QString() : QString("%1 values read. ").arg(rows);
        problem += expect("rows on the session", ask(lent, "select count(*) from public." + scratch), "1") + expect("rows elsewhere", seen(), "0")
                   + expect("session", ask(lent, "select pg_backend_pid()"), pid);
        lent->commit();
        problem += expect("rows after the commit", seen(), "1");
        ask(lent, "delete from public." + scratch);
        lent->commit();
        return problem;
    });
    // The same text as TOra's own statements, typed by the user: the server
    // undoes it with the transaction, and TOra adds nothing of its own.
    scenario("the user's own RESET, rolled back", [&](toConnectionSubLoan &lent)
    {
        onto(lent);
        ask(lent, "begin");
        ask(lent, "RESET search_path");
        lent->rollback();
        return expect("schema", ask(lent, where), other);
    });
    scenario("the user's own SET, written as TOra writes its own, rolled back", [&](toConnectionSubLoan &lent)
    {
        onto(lent);
        ask(lent, "begin");
        ask(lent, "SET search_path TO pg_catalog, \"$user\", public");
        const QString within = ask(lent, where);
        lent->rollback();
        return expect("schema in the transaction", within, "pg_catalog") + expect("schema", ask(lent, where), other);
    });
    // A savepoint's name is the same name quoted or not, unless its case says otherwise
    scenario("a savepoint named bare, rolled back to by its quoted name", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        onto(lent);
        ask(lent, "set search_path to pg_catalog");
        ask(lent, "savepoint tora_smoke_s");
        ask(lent, "rollback to \"tora_smoke_s\"");
        return expect("schema", ask(lent, where), "pg_catalog");
    });
    scenario("a savepoint named quoted, rolled back to by its bare name", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        onto(lent);
        ask(lent, "set search_path to pg_catalog");
        ask(lent, "savepoint \"tora_smoke_s\"");
        ask(lent, "rollback to TORA_SMOKE_S");
        return expect("schema", ask(lent, where), "pg_catalog");
    });
    scenario("two savepoints whose names differ in case only", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, "savepoint \"Tora_Smoke_S\"");
        onto(lent);
        ask(lent, "set search_path to pg_catalog");
        ask(lent, "savepoint tora_smoke_s");
        ask(lent, "rollback to \"Tora_Smoke_S\"");
        return expect("schema", ask(lent, where), other);
    });
    // The schema cannot be put back before a definition: the definition does not run
    scenario("the schema not put back before a definition", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "savepoint tora_smoke_s");     // TOra opens the transaction for it
        onto(lent);
        const QString failedBy = refused(lent, "release savepoint tora_smoke_never_set");
        toTestBarrier::failNext("pg.path");
        const QString error = refused(lent, "create table public." + never + " (x integer)");
        const QString next = refused(lent, where);
        toConnectionSubLoan observer(*m_connection);
        return QString(failedBy.isEmpty() ? "the release ran. " : "") + (error.isEmpty() ? "the definition ran. " : "")
               + (next.isEmpty() ? "the session took another statement. " : "")
               + expect("tables made", ask(observer, "select count(*) from pg_tables where tablename = '" + never + "'"), "0");
    });
    try
    {
        toConnectionSubLoan drop(*m_connection);
        ask(drop, "drop table if exists public." + never);
        ask(drop, "drop table public." + scratch);
    }
    catch (const QString &error)
    {
        wrong << "dropping the table of the test: " + error.simplified();
    }
    step(title, wrong.isEmpty(), wrong.join(" | "));
}

// A grid keeps the LOB values of its rows; the session that read them may be
// gone before they are shown, edited or dropped (a tab that gave its own
// session back, a session more than the pool keeps).
void toSmokeTest::lobLifeTest()
{
    const QString sql = "select to_clob(rpad('text of the test ', 5000, 'x')) c, to_blob(hextoraw('CAFE0102')) b from dual";
    // whether the database still has the session
    const auto there = [&](const QString &session)
    {
        try
        {
            toConnectionSubLoan observer(*m_connection);
            toQuery query(observer, "select count(*) from v$session where sid || ',' || serial# = '" + session + "'", toQueryParams());
            return query.eof() ? QString("?") : (QString) query.readValue();
        }
        catch (const QString &error)
        {
            return "? " + error.simplified().left(60);
        }
    };
    struct Round
    {
        QList<toQValue> kept;
        std::unique_ptr<toConnectionSubLoan> held;
        QString session;
        int ended = 0;          // session objects of TOra's that went
    };
    // the values of the one row, their session given up or (the control) kept
    QString problem;
    const auto read = [&](bool giveUp, Round &round)
    {
        int during = 0;
        try
        {
            auto lent = std::make_unique<toConnectionSubLoan>(*m_connection);
            {
                toQuery query(*lent, sql, toQueryParams());
                while (!query.eof())
                    round.kept << query.readValue();
            }
            const toQueryParams id = (*lent)->sessionId();
            round.session = id.size() == 2 ? QString("%1,%2").arg((QString) id.at(0), (QString) id.at(1)) : QString();
            during = toConnectionSub::open();
            if (giveUp)
                (*lent)->setAltered();    // given back, it is closed and not pooled
            else
                round.held = std::move(lent);
        }
        catch (const QString &error)
        {
            problem += "reading: " + error.simplified() + ". ";
        }
        wait(300);
        round.ended = during - toConnectionSub::open();
    };
    const auto shown = [](const QList<toQValue> &kept)
    {
        if (kept.size() != 2)
            return QString("%1 values").arg(kept.size());
        const QString text = kept.at(0).userData();
        // as the grid asks them: what a cell shows, its tool tip, what its editor opens with
        toQValue::complexType *clob = kept.at(0).toQVariant().value<toQValue::complexType*>();
        toQValue::complexType *blob = kept.at(1).toQVariant().value<toQValue::complexType*>();
        if (!clob || !blob)
            return QString("not LOB values");
        const bool asked = clob->tooltipData().contains("CLOB") && blob->tooltipData().contains("BLOB")
                           && clob->editData().contains("text of the test xxx") && blob->editData().contains("CA FE 01 02");
        return QString("%1 characters%2; cells \"%3\" and \"%4\"%5").arg(text.size())
               .arg(text.startsWith("text of the test xxx") ? "" : " (other text)")
               .arg(clob->displayData().left(16), blob->displayData().left(20), asked ? "" : "; tool tip or editor text not as expected");
    };
    // a session of the database is there while its values are, and gone a moment after them
    const auto life = [&](Round &round)
    {
        const QString with = there(round.session);
        round.kept.clear();
        QString without = there(round.session);
        for (int waited = 0; without == "1" && waited < 5000; waited += 250)
        {
            wait(250);
            without = there(round.session);
        }
        return with + " then " + without;
    };
    const QString wanted = "5000 characters; cells \"{clob}text of th\" and \"{blob} CA FE 01 02\"";
    Round control, gone, unread;
    read(false, control);
    const QString controlShown = shown(control.kept);
    control.kept.clear();
    control.held.reset();
    read(true, gone);
    const QString goneShown = shown(gone.kept);
    const QString goneLife = life(gone);
    // dropped without having been looked at
    read(true, unread);
    const QString unreadLife = life(unread);
    // The database ends the session while its values are held: a cell says
    // so, and the values are dropped all the same.
    Round killed;
    read(true, killed);
    QString killedShown = "not tried";
    if (killed.kept.size() == 2 && !killed.session.isEmpty())
    {
        try
        {
            toConnectionSubLoan observer(*m_connection);
            toQuery end(observer, "alter system kill session '" + killed.session + "' immediate", toQueryParams());
            end.eof();
        }
        catch (const QString &error)
        {
            problem += "ending the session: " + error.simplified().left(80) + ". ";
        }
        wait(500);
        toQValue::complexType *clob = killed.kept.at(0).toQVariant().value<toQValue::complexType*>();
        toQValue::complexType *blob = killed.kept.at(1).toQVariant().value<toQValue::complexType*>();
        killedShown = clob && blob ? clob->displayData().left(40) + " / " + blob->editData().left(40).simplified() : QString("not LOB values");
        killed.kept.clear();
    }
    step("Oracle: LOB values of a grid are shown, edited and dropped after their session was given up, and its session at the database ends with them",
         problem.isEmpty() && controlShown == wanted && goneShown == wanted && control.ended == 0 && gone.ended == 1 && unread.ended == 1
         && goneLife == "1 then 0" && unreadLife == "1 then 0" && killedShown.count("could not be read") == 2,
         QString("%1session given up (%3 of TOra's ended): %4; at the database with the values, then without: %5; "
                 "dropped unread (%6 ended): %7; ended by the database, the cells say: %8; session kept: %2")
             .arg(problem, controlShown).arg(gone.ended).arg(goneShown, goneLife).arg(unread.ended).arg(unreadLife, killedShown));

    // The conversion of such a value fails after its holder was made: the
    // holder goes, and with it its hold on the session. Each kind alone.
    {
        struct Kind { const char *name; QString sql; };
        const QList<Kind> kinds = {
            { "CLOB", "select to_clob('text of the test') from dual" },
            { "BLOB", "select to_blob(hextoraw('CAFE0102')) from dual" },
            { "collection of numbers", "select TORA_LOB_NUMBERS(1, 2, 3) from dual" },
            { "collection of texts", "select TORA_LOB_TEXTS('a', 'b') from dual" },
        };
        QStringList wrong, done;
        // nested tables of the test's own: the kinds of collection read as values
        const auto ddl = [&](const QString &sql)
        {
            try
            {
                toConnectionSubLoan lent(*m_connection);
                toQuery query(lent, sql, toQueryParams());
                query.eof();
            }
            catch (const QString &error)
            {
                return error.simplified().left(80);
            }
            catch (...)
            {
                return QString("another error");
            }
            return QString();
        };
        const QStringList types = { "TORA_LOB_NUMBERS", "TORA_LOB_TEXTS" };
        for (const QString &type : types)
            ddl("begin execute immediate 'drop type " + type + " force'; exception when others then null; end;");
        const QString typesMade = ddl("create type TORA_LOB_NUMBERS as table of number")
                                  + ddl("create type TORA_LOB_TEXTS as table of varchar2(40)");
        if (!typesMade.isEmpty())
            wrong << "the collection types of the test were not made: " + typesMade;
        for (const Kind &kind : kinds)
            for (const bool fails : { false, true })
            {
                QString session, said;
                bool complex = false;
                try
                {
                    toConnectionSubLoan lent(*m_connection);
                    const toQueryParams id = lent->sessionId();
                    session = id.size() == 2 ? QString("%1,%2").arg((QString) id.at(0), (QString) id.at(1)) : QString();
                    lent->setAltered();     // given back, it is closed and not pooled
                    if (fails)
                        toTestBarrier::failNext("oracle.convert");
                    toQuery query(lent, kind.sql, toQueryParams());
                    while (!query.eof())
                        complex = query.readValue().isComplexType() || complex;
                }
                catch (const QString &error)
                {
                    said = error.simplified().left(80);
                }
                catch (...)
                {
                    said = "another error";
                }
                if (fails && !said.contains("the test asked for"))
                    try { toTestBarrier::failAt("oracle.convert"); } catch (...) { }   // not reached: taken back
                QString left = there(session);
                for (int waited = 0; left == "1" && waited < 5000; waited += 250)
                {
                    wait(250);
                    left = there(session);
                }
                const bool asWanted = fails ? said.contains("the test asked for") && left == "0" : said.isEmpty() && complex && left == "0";
                done << QString("%1 %2").arg(kind.name, fails ? "failing" : "read");
                if (!asWanted)
                    wrong << QString("%1, conversion %2: said [%3], a value of that kind: %4, session at the database after: %5")
                             .arg(kind.name, fails ? "made to fail" : "left alone", said).arg(complex).arg(left);
            }
        for (const QString &type : types)
            ddl("begin execute immediate 'drop type " + type + " force'; exception when others then null; end;");
        step("Oracle: a LOB or collection value whose conversion fails does not keep its session at the database",
             wrong.isEmpty(), wrong.isEmpty() ? done.join(", ") : wrong.join(" | "));
    }
}

// Closing a connection that is still in use (docs/CONNECTION-OWNERSHIP.md).
// Each case holds a thread at a barrier, closes the connection, and looks
// at what is left before and after the barrier opens.
void toSmokeTest::ownershipTest()
{
    const QString one = m_mysql ? "select 1" : m_pg ? "select 1" : "select 1 from dual";
    // a second connection of the same login (its own schema named: TOra
    // keeps one connection per login and schema)
    const auto second = [this](QString *why) -> toConnection *
    {
        toConnection *other = nullptr;
        try
        {
            toConnectionOptions same = m_connection->connectionOptions();
            same.schema = same.schema.isEmpty() ? (m_mysql || m_pg ? m_connection->user() : m_connection->user().toUpper()) : QString();
            other = new toConnection(same);
            toConnectionRegistrySing::Instance().addConnection(other);
        }
        catch (const QString &error)
        {
            *why = error;
            return nullptr;
        }
        // what TOra reads by itself on a new connection (the local index)
        // is over: nothing of it is out for a second and a half
        QElapsedTimer quiet;
        quiet.start();
        for (int waited = 0; quiet.elapsed() < 1500 && waited < 60000; waited += 50)
        {
            wait(50);
            if (other->sessionsOut() != 0 || toMetadataIndexer::of(*other).busy())
                quiet.start();
        }
        return other;
    };
    // the sessions ended since the last call: how many, and how many of
    // them by a thread other than the one named
    const auto ends = [](int *elsewhere)
    {
        const QList<toSessionTrace::End> all = toSessionTrace::take();
        *elsewhere = 0;
        for (const toSessionTrace::End &end : all)
            if (end.endedOn != 0)
                ++*elsewhere;
        return int(all.size());
    };
    const auto close = [](toConnection *other, qint64 *took)
    {
        QElapsedTimer timer;
        timer.start();
        toConnectionRegistrySing::Instance().removeConnection(other);
        *took = timer.elapsed();
    };
    const int openBefore = toConnectionSub::open();
    QString why;
    int elsewhere = 0;
    // What a worker of a step found, read by the step only once the worker
    // has published it.
    struct Told
    {
        QMutex lock;
        bool done = false;
        QString said;
        int opened = -1;
        void publish(const QString &text, int sessions = -1)
        {
            QMutexLocker locker(&lock);
            said = text;
            opened = sessions;
            done = true;
        }
        bool finished()
        {
            QMutexLocker locker(&lock);
            return done;
        }
        QString text()
        {
            QMutexLocker locker(&lock);
            return done ? said : QString("(the worker has not answered)");
        }
        int sessions()
        {
            QMutexLocker locker(&lock);
            return done ? opened : -1;
        }
    };

    // ---- a statement whose session is on its way back when the connection closes
    for (const QString &point : { QString("session.return"), QString("session.rollback") })
        if (toConnection *other = second(&why))
        {
            QPointer<toConnection> alive(other);
            ends(&elsewhere);
            const int deleted = toConnectionDispatch::deleted();
            toTestBarrier::arm(point);
            toConnectionUse use(*other);
            QThread *worker = QThread::create([other, use, one]
            {
                try
                {
                    toConnectionSubLoan loan(*other);
                    toQuery query(loan, one, toQueryParams());
                    query.eof();
                }
                catch (...)
                {
                }
            });
            connect(worker, &QThread::finished, worker, &QObject::deleteLater);
            worker->start();
            const bool held = waitUntil([&] { return toTestBarrier::reached(point); }, 20);
            qint64 took = 0;
            close(other, &took);
            wait(300);
            const bool kept = alive && toConnectionDispatch::deleted() == deleted;
            toTestBarrier::open(point);
            use.drop();
            const bool gone = waitUntil([&] { return !alive; }, 20);
            const int ended = ends(&elsewhere);
            step(QString("Disconnect while a session is on its way back (%1): the connection stays until it has arrived, then goes once").arg(point),
                 held && kept && gone && took < 6000 && toConnectionDispatch::deleted() == deleted + 1
                 && toConnectionSub::open() == openBefore && ended >= 1 && elsewhere == 0,
                 QString("worker at the barrier: %1; Disconnect took %2 ms; object kept meanwhile: %3; deleted after: %4 (%5 deletions); sessions open %6 (before %7); %8 sessions ended, %9 of them off the interface thread")
                 .arg(held ? "yes" : "no").arg(took).arg(kept ? "yes" : "no", gone ? "yes" : "no").arg(toConnectionDispatch::deleted() - deleted)
                 .arg(toConnectionSub::open()).arg(openBefore).arg(ended).arg(elsewhere));
        }
        else
            step(QString("Disconnect while a session is on its way back (%1)").arg(point), false, why);

    // ---- work that has not borrowed yet
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        const int deleted = toConnectionDispatch::deleted();
        auto go = std::make_shared<QSemaphore>();
        auto told = std::make_shared<Told>();
        toConnectionUse use(*other);
        QThread *worker = QThread::create([other, use, go, told, one]
        {
            go->acquire();
            const int before = toConnectionSub::open();
            QString said;
            try
            {
                toConnectionSubLoan loan(*other);
                toQuery query(loan, one, toQueryParams());
                query.eof();
                said = "it ran";
            }
            catch (const QString &text)
            {
                said = text;
            }
            catch (...)
            {
                said = "another error";
            }
            told->publish(said, toConnectionSub::open() - before);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        qint64 took = 0;
        close(other, &took);
        wait(300);
        const bool kept = alive && toConnectionDispatch::deleted() == deleted;
        use.drop();
        go->release();
        const bool gone = waitUntil([&] { return !alive && told->finished(); }, 20);
        step("Disconnect before a task has borrowed: the task is told that the connection is closed, opens no session, and the connection goes after it",
             kept && gone && took < 1500 && told->text().contains("closed") && told->sessions() == 0 && toConnectionSub::open() == openBefore
             && toConnectionDispatch::deleted() == deleted + 1,
             QString("Disconnect took %1 ms; object kept meanwhile: %2; the task said: %3; sessions it opened: %4; deleted after: %5; sessions open %6 (before %7)")
             .arg(took).arg(kept ? "yes" : "no", told->text()).arg(told->sessions()).arg(gone ? "yes" : "no").arg(toConnectionSub::open()).arg(openBefore));
    }
    else
        step("Disconnect before a task has borrowed", false, why);

    // ---- a session given back while it is pinged; an idle one pinged meanwhile
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        ends(&elsewhere);
        const int deleted = toConnectionDispatch::deleted();
        // two sessions: one stays idle, one is lent and holds no statement
        auto lentOne = std::make_unique<toConnectionSubLoan>(*other);
        {
            toConnectionSubLoan idleOne(*other);
            toQuery query(idleOne, one, toQueryParams());
            query.eof();
        }
        const int mine = other->sessionsLeft();
        toTestBarrier::arm("ping.done");
        QMetaObject::invokeMethod(other, "keepAliveNow");
        const bool held = waitUntil([&] { return toTestBarrier::reached("ping.done"); }, 20);
        lentOne.reset();
        bool borrowable = true;
        {
            // the idle session is out of the pool while it is pinged: a
            // borrower gets another one, never this
            const int before = toConnectionSub::open();
            toConnectionSubLoan third(*other);
            borrowable = toConnectionSub::open() == before;
        }
        qint64 took = 0;
        close(other, &took);
        wait(300);
        const bool kept = alive && toConnectionDispatch::deleted() == deleted;
        const int left = alive ? other->sessionsLeft() : -1;
        toTestBarrier::open("ping.done");
        const bool gone = waitUntil([&] { return !alive; }, 20);
        const int ended = ends(&elsewhere);
        step("Disconnect while sessions are pinged: the one given back meanwhile and the idle one are ended once each, on the interface thread, and the connection goes",
             held && mine >= 2 && !borrowable && kept && left == mine && gone && took < 1500 && ended == mine + 1 && elsewhere == 0
             && toConnectionSub::open() == openBefore && toConnectionDispatch::deleted() == deleted + 1,
             QString("ping at the barrier: %1; sessions before: %2; the pinged idle one given to a borrower: %3; Disconnect took %4 ms; object kept: %5 with %6 sessions left; deleted after: %7; %8 sessions ended, %9 off the interface thread; sessions open %10 (before %11)")
             .arg(held ? "yes" : "no").arg(mine).arg(borrowable ? "yes" : "no").arg(took).arg(kept ? "yes" : "no").arg(left)
             .arg(gone ? "yes" : "no").arg(ended).arg(elsewhere).arg(toConnectionSub::open()).arg(openBefore));
    }
    else
        step("Disconnect while sessions are pinged", false, why);

    // ---- the last use let go by a worker, held just before it says so;
    //      then no deletion while a question is open
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        const int deleted = toConnectionDispatch::deleted();
        auto go = std::make_shared<QSemaphore>();
        auto use = std::make_shared<toConnectionUse>(*other);
        QThread *worker = QThread::create([go, use]
        {
            go->acquire();
            use->drop();
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        qint64 took = 0;
        close(other, &took);
        toTestBarrier::arm("use.last");
        go->release();
        const bool held = waitUntil([&] { return toTestBarrier::reached("use.last"); }, 20);
        wait(200);
        const bool kept = alive && toConnectionDispatch::deleted() == deleted;
        QDialog question;
        question.setObjectName("ownershipQuestion");
        question.setModal(true);
        question.show();
        wait(100);
        toTestBarrier::open("use.last");
        wait(700);
        const bool keptUnderQuestion = alive && toConnectionDispatch::deleted() == deleted;
        question.close();
        const bool gone = waitUntil([&] { return !alive; }, 20);
        step("The last use let go by a worker: one deletion, on the interface thread, and none while a question is open",
             held && kept && keptUnderQuestion && gone && toConnectionDispatch::deleted() == deleted + 1 && toConnectionSub::open() == openBefore,
             QString("worker held after its release: %1; object kept: %2; kept while the question was open: %3; deleted after: %4 (%5 deletions)")
             .arg(held ? "yes" : "no", kept ? "yes" : "no", keptUnderQuestion ? "yes" : "no", gone ? "yes" : "no").arg(toConnectionDispatch::deleted() - deleted));
    }
    else
        step("The last use let go by a worker", false, why);

    // ---- a login that has not answered when the connection closes
    for (const bool fails : { false, true })
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        toSessionTrace::take();
        const int deleted = toConnectionDispatch::deleted();
        // every idle session is taken, so that the worker has to log in
        std::vector<std::unique_ptr<toConnectionSubLoan>> taken;
        while (other->sessionsLeft() > other->sessionsOut())
            taken.push_back(std::make_unique<toConnectionSubLoan>(*other));
        toTestBarrier::arm("session.login");
        auto told = std::make_shared<Told>();
        toConnectionUse use(*other);
        QThread *worker = QThread::create([other, use, told, one]
        {
            QString said;
            try
            {
                toConnectionSubLoan loan(*other);
                said = "it ran";
            }
            catch (const QString &text)
            {
                said = text;
            }
            catch (...)
            {
                said = "another error";
            }
            told->publish(said);
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        const bool held = waitUntil([&] { return toTestBarrier::reached("session.login"); }, 20);
        taken.clear();
        qint64 took = 0;
        close(other, &took);
        wait(300);
        const bool kept = alive && toConnectionDispatch::deleted() == deleted;
        if (fails)
            qputenv("TORA_TEST_LOGIN_FAILS", "1");
        toTestBarrier::open("session.login");
        use.drop();
        const bool gone = waitUntil([&] { return !alive && told->finished(); }, 30);
        qunsetenv("TORA_TEST_LOGIN_FAILS");
        const bool listed = !toConnectionRegistrySing::Instance().closedInUse().isEmpty();
        int own = 0, foreign = 0;
        for (const toSessionTrace::End &end : toSessionTrace::take())
            if (end.endedOn != 0 && end.endedOn == end.openedOn)
                ++own;
            else if (end.endedOn != 0)
                ++foreign;
        step(fails ? QString("Disconnect during a login that then fails: the borrower gets the login's error and the connection goes all the same")
                   : QString("Disconnect during a login: nothing waits for it beyond the usual bound, the new session is ended by the thread that opened it, and the borrower is told"),
             held && kept && gone && !listed && took < 6000 && told->text().contains(fails ? "login fail" : "closed") && own == (fails ? 0 : 1) && foreign == 0
             && toConnectionSub::open() == openBefore && toConnectionDispatch::deleted() == deleted + 1,
             QString("login at the barrier: %1; Disconnect took %2 ms; object kept meanwhile: %3; deleted after: %4; the borrower was told: %5; sessions ended by the thread that opened them: %6, by another worker: %7; sessions open %8 (before %9)")
             .arg(held ? "yes" : "no").arg(took).arg(kept ? "yes" : "no", gone ? "yes" : "no", told->text()).arg(own).arg(foreign).arg(toConnectionSub::open()).arg(openBefore));
    }
    else
        step("Disconnect during a login", false, why);

    // ---- the pool is full when the connection closes: the session that
    //      comes back late is ended where it is returned, as a session the
    //      pool has no room for always was
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        const int limit = toConfigurationNewSingle::Instance().option(ToConfiguration::Database::CachedConnectionsInt).toInt();
        std::vector<std::unique_ptr<toConnectionSubLoan>> taken;
        QString problem;
        try
        {
            while (int(taken.size()) < limit)
                taken.push_back(std::make_unique<toConnectionSubLoan>(*other));
        }
        catch (const QString &text)
        {
            problem = text;
        }
        toSessionTrace::take();
        toTestBarrier::arm("session.return");
        toConnectionUse use(*other);
        QThread *worker = QThread::create([other, use, one]
        {
            try
            {
                toConnectionSubLoan loan(*other);
                toQuery query(loan, one, toQueryParams());
                query.eof();
            }
            catch (...)
            {
            }
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        const bool held = waitUntil([&] { return toTestBarrier::reached("session.return"); }, 20);
        taken.clear();
        qint64 took = 0;
        close(other, &took);
        wait(300);
        const int left = alive ? other->sessionsLeft() : -1;
        toTestBarrier::open("session.return");
        use.drop();
        const bool gone = waitUntil([&] { return !alive; }, 30);
        int here = 0, there = 0;
        for (const toSessionTrace::End &end : toSessionTrace::take())
            ++(end.endedOn == 0 ? here : there);
        step("Disconnect with a full pool: the session that comes back late is ended where it is returned, the pool's by the interface thread",
             problem.isEmpty() && held && left == 1 && gone && here == limit && there == 1 && toConnectionSub::open() == openBefore,
             QString("%1pool of %2; worker at the barrier: %3; sessions left after Disconnect: %4; deleted after: %5; ended by the interface thread: %6, where returned: %7; sessions open %8 (before %9)")
             .arg(problem.isEmpty() ? QString() : problem + "; ").arg(limit).arg(held ? "yes" : "no").arg(left).arg(gone ? "yes" : "no").arg(here).arg(there)
             .arg(toConnectionSub::open()).arg(openBefore));
    }
    else
        step("Disconnect with a full pool", false, why);

    // ---- an idle session the server has closed is found by the ping and
    //      discarded once, with the connection open and with it closing
    if (m_pg || m_mysql)
        for (const bool closing : { false, true })
            if (toConnection *other = second(&why))
            {
                QPointer<toConnection> alive(other);
                QString id, killed;
                try
                {
                    {
                        toConnectionSubLoan loan(*other);
                        toQuery query(loan, m_pg ? QString("select pg_backend_pid()") : QString("select connection_id()"), toQueryParams());
                        id = (QString) query.readValue();
                    }
                    toConnectionSubLoan mine(*m_connection);
                    toQuery kill(mine, m_pg ? QString("select pg_terminate_backend(%1)").arg(id.toLongLong()) : QString("kill %1").arg(id.toLongLong()), toQueryParams());
                    kill.eof();
                }
                catch (const QString &text)
                {
                    killed = text;
                }
                wait(500);
                const int before = other->sessionsLeft();
                toSessionTrace::take();
                toTestBarrier::arm("ping.done");
                QMetaObject::invokeMethod(other, "keepAliveNow");
                const bool held = waitUntil([&] { return toTestBarrier::reached("ping.done"); }, 20);
                qint64 took = 0;
                if (closing)
                    close(other, &took);
                toTestBarrier::open("ping.done");
                bool works = closing;
                if (!closing)
                {
                    waitUntil([&] { return other->sessionsLeft() == before - 1; }, 20);
                    const int after = other->sessionsLeft();
                    try
                    {
                        toConnectionSubLoan loan(*other);
                        toQuery query(loan, one, toQueryParams());
                        works = !query.eof() && after == before - 1;
                    }
                    catch (...)
                    {
                    }
                    close(other, &took);
                }
                const bool gone = waitUntil([&] { return !alive; }, 30);
                int here = 0, there = 0;
                for (const toSessionTrace::End &end : toSessionTrace::take())
                    ++(end.endedOn == 0 ? here : there);
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (toMessage *message = qobject_cast<toMessage*>(top))
                        if (message->isVisible())
                        {
                            message->Message->clear();
                            message->hide();
                        }
                if (m_window && m_window->statusBar())
                    m_window->statusBar()->clearMessage();
                step(QString("A pooled session the server has closed is discarded once by the ping, %1").arg(closing ? "also when the connection closes meanwhile" : "and the connection works on"),
                     killed.isEmpty() && held && works && gone && there == 1 && here >= before - 1 && toConnectionSub::open() == openBefore,
                     QString("%1session %2 ended by the server; ping at the barrier: %3; %4; deleted after: %5; sessions before: %6; ended by the ping: %7, by the interface thread: %8; sessions open %9 (before %10)")
                     .arg(killed.isEmpty() ? QString() : killed + "; ", id, held ? "yes" : "no", closing ? QString("closed meanwhile") : QString("worked after: %1").arg(works ? "yes" : "no"), gone ? "yes" : "no")
                     .arg(before).arg(there).arg(here).arg(toConnectionSub::open()).arg(openBefore));
            }
            else
                step("A pooled session the server has closed is discarded once by the ping", false, why);

    // ---- Disconnect canceled by the user: an editor of the connection holds
    //      text that is not saved, and the question is answered Cancel
    if (toConnection *other = second(&why))
    {
        QPointer<toConnection> alive(other);
        const QString doing = m_doing;
        // two tool windows of the test's own connection are open meanwhile,
        // and stay open
        const QList<toToolWidget*> earlier = toWorkSpaceSingle::Instance().toolWindowList();
        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
        for (int i = 0; i < 2; ++i)
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                    tool->createWindow();
        wait(1000);
        const QList<toToolWidget*> before = toWorkSpaceSingle::Instance().toolWindowList();
        toConnectionRegistrySing::Instance().changeConnection(*other);
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*other))
                tool->createWindow();
        wait(1000);
        QPointer<toWorksheet> sheet;
        int opened = 0;
        for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
            if (!before.contains(window))
            {
                ++opened;
                sheet = qobject_cast<toWorksheet*>(window);
            }
        // Removes the connection while a timer of this call alone looks for
        // the worksheet's Save question and presses the given button of it.
        // The timer ends with the call, whether or not the question came.
        // Any other modal window, or the question without that button in a
        // usable state, is dismissed after three seconds so that the call
        // returns; the step then fails with what was seen.
        const auto removeAnswering = [&](QMessageBox::StandardButton button, QString *asked)
        {
            QTimer press;
            bool pressed = false;
            QElapsedTimer other_;
            connect(&press, &QTimer::timeout, this, [&]
            {
                QWidget *modal = QApplication::activeModalWidget();
                if (pressed || !modal)
                    return;
                QMessageBox *box = qobject_cast<QMessageBox*>(modal);
                QAbstractButton *wanted = box && box->windowTitle() == "Save File" ? box->button(button) : nullptr;
                if (wanted && wanted->isEnabled() && wanted->isVisible())
                {
                    pressed = true;
                    *asked = box->text();
                    QTimer::singleShot(0, wanted, &QAbstractButton::click);
                    return;
                }
                if (!other_.isValid())
                    other_.start();
                else if (other_.elapsed() > 3000)
                {
                    *asked += QString(" [dismissed: \"%1\" (%2), the button wanted %3]")
                              .arg(modal->windowTitle(), modal->metaObject()->className(),
                                   wanted ? "not usable" : "absent");
                    other_.invalidate();
                    if (QDialog *dialog = qobject_cast<QDialog*>(modal))
                        dialog->reject();
                    else
                        modal->close();
                }
            });
            press.start(50);
            try
            {
                toConnectionRegistrySing::Instance().removeConnection(other);
            }
            catch (const QString &text)
            {
                *asked += " [" + text + "]";
            }
            press.stop();
            return pressed;
        };
        QString askedFirst, askedSecond, problem;
        bool canceled = false, registered = false, usable = false, discarded = false, goneAfter = false;
        if (!sheet || opened != 1)
            problem = QString("%1 new tool windows, a worksheet among them: %2").arg(opened).arg(sheet ? "yes" : "no");
        else
        {
            sheet->editor()->setText(one);
            sheet->editor()->setModified(true);
            m_doing = "Disconnect canceled";
            canceled = removeAnswering(QMessageBox::Cancel, &askedFirst);
            wait(300);
            registered = alive && toConnectionRegistrySing::Instance().connections().contains(other);
            if (!canceled || !registered)
                problem = canceled ? QString("the connection did not stay registered after Cancel") : QString("the Save question did not come, or had no Cancel");
            else
            {
                try
                {
                    // not sealed: a new use is given and a statement runs
                    const toConnectionUse use(*other);
                    toConnectionSubLoan loan(*other);
                    toQuery query(loan, one, toQueryParams());
                    usable = !query.eof();
                }
                catch (...)
                {
                }
                discarded = removeAnswering(QMessageBox::Discard, &askedSecond);
                goneAfter = waitUntil([&] { return !alive; }, 30);
            }
            m_doing = doing;
        }
        // a connection the step could not close as planned is closed without the question
        if (alive && toConnectionRegistrySing::Instance().connections().contains(other))
        {
            if (sheet)
                sheet->editor()->setModified(false);
            try
            {
                toConnectionRegistrySing::Instance().removeConnection(other);
            }
            catch (...)
            {
            }
            waitUntil([&] { return !alive; }, 30);
        }
        int kept = 0;
        for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
            if (before.contains(window))
                ++kept;
        toConnectionRegistrySing::Instance().changeConnection(*m_connection);
        for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
            if (!earlier.contains(window))
                toWorkSpaceSingle::Instance().closeToolWidget(window);
        wait(300);
        step("Disconnect canceled at an editor's question leaves the connection open and usable; answered Discard, it closes",
             problem.isEmpty() && canceled && askedFirst.contains("Save changes") && registered && usable && discarded && askedSecond.contains("Save changes")
             && goneAfter && before.size() >= earlier.size() + 2 && kept == before.size() && toConnectionSub::open() == openBefore,
             QString("%1Cancel pressed: %2 (%3); still registered: %4; a statement ran on it: %5; Discard pressed: %6 (%7); gone after: %8; the %9 tool windows there before still open: %10; sessions open %11 (before %12)")
             .arg(problem.isEmpty() ? QString() : problem + "; ").arg(canceled ? "yes" : "no", askedFirst.left(40), registered ? "yes" : "no", usable ? "yes" : "no")
             .arg(discarded ? "yes" : "no", askedSecond.left(40), goneAfter ? "yes" : "no").arg(before.size()).arg(kept).arg(toConnectionSub::open()).arg(openBefore));
    }
    else
        step("Disconnect canceled at an editor's question", false, why);

    // ---- the object cache's read, asked for and not started when the
    //      connection closes
    {
        using namespace ToConfiguration;
        const int mode = toConfigurationNewSingle::Instance().option(Database::ObjectCacheInt).toInt();
        // with "on connect" the connection asks by itself when it is accepted
        toTestBarrier::arm("cache.refresh");
        toConnection *other = mode == toCache::NEVER ? nullptr : second(&why);
        if (other)
        {
            QPointer<toConnection> alive(other);
            const int deleted = toConnectionDispatch::deleted();
            if (!toTestBarrier::reached("cache.refresh"))
                other->getCache().readCache();
            const bool held = waitUntil([&] { return toTestBarrier::reached("cache.refresh"); }, 20);
            const int out = other->sessionsOut();
            qint64 took = 0;
            close(other, &took);
            wait(300);
            const bool kept = alive && toConnectionDispatch::deleted() == deleted;
            toTestBarrier::open("cache.refresh");
            const bool gone = waitUntil([&] { return !alive; }, 60);
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        message->Message->clear();
                        message->hide();
                    }
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            step("Disconnect before the object cache's read has started: nothing waits for it, it holds no session, and the connection goes after it",
                 held && out == 0 && kept && gone && took < 1500 && toConnectionSub::open() == openBefore && toConnectionDispatch::deleted() == deleted + 1,
                 QString("read at the barrier: %1, holding %2 sessions; Disconnect took %3 ms; object kept meanwhile: %4; deleted after: %5; sessions open %6 (before %7)")
                 .arg(held ? "yes" : "no").arg(out).arg(took).arg(kept ? "yes" : "no", gone ? "yes" : "no").arg(toConnectionSub::open()).arg(openBefore));
        }
        else
        {
            toTestBarrier::open("cache.refresh");
            step("Disconnect before the object cache's read has started", mode == toCache::NEVER && false,
                 mode == toCache::NEVER ? QString("the object cache is switched off in this profile") : why);
        }
    }

    // ---- a connection that is refused, and one that was only tried
    {
        ends(&elsewhere);
        const int deleted = toConnectionDispatch::deleted();
        QString refusal;
        QPointer<toConnection> twice;
        try
        {
            twice = new toConnection(m_connection->connectionOptions());
            toConnectionRegistrySing::Instance().addConnection(twice);
        }
        catch (const QString &text)
        {
            refusal = text;
        }
        QPointer<toConnection> tried;
        try
        {
            tried = new toConnection(m_connection->connectionOptions());
            toConnectionRegistry::discard(tried);
        }
        catch (const QString &text)
        {
            refusal += " / " + text;
        }
        const bool gone = waitUntil([&] { return !twice && !tried; }, 20);
        const int ended = ends(&elsewhere);
        step("A connection that is refused as open already, and one that was only tried, end their sessions and are deleted",
             refusal.contains("already open") && gone && ended == 2 && elsewhere == 0 && toConnectionSub::open() == openBefore
             && toConnectionDispatch::deleted() == deleted + 2,
             QString("said: %1; both deleted: %2; %3 sessions ended, %4 off the interface thread; sessions open %5 (before %6)")
             .arg(refusal.left(80), gone ? "yes" : "no").arg(ended).arg(elsewhere).arg(toConnectionSub::open()).arg(openBefore));
    }

    // ---- Oracle: the lookup of what the login can read, and the debugger's
    //      background read, held before they borrow
    if (m_oracle)
    {
        toTestBarrier::arm("facts.start");
        if (toConnection *other = second(&why))
        {
            QPointer<toConnection> alive(other);
            const bool held = waitUntil([&] { return toTestBarrier::reached("facts.start"); }, 20);
            qint64 took = 0;
            close(other, &took);
            wait(300);
            const bool kept = alive;
            toTestBarrier::open("facts.start");
            const bool gone = waitUntil([&] { return !alive; }, 30);
            step("Disconnect before the lookup of what the login can read has started: nothing waits for it, and the connection goes after it",
                 held && kept && gone && took < 1500 && toConnectionSub::open() == openBefore,
                 QString("lookup at the barrier: %1; Disconnect took %2 ms; object kept meanwhile: %3; deleted after: %4; sessions open %5 (before %6)")
                 .arg(held ? "yes" : "no").arg(took).arg(kept ? "yes" : "no", gone ? "yes" : "no").arg(toConnectionSub::open()).arg(openBefore));
        }
        else
        {
            toTestBarrier::open("facts.start");
            step("Disconnect before the lookup of what the login can read has started", false, why);
        }
        if (toConnection *other = second(&why))
        {
            QPointer<toConnection> alive(other);
            waitUntil([&] { return toOracleFacts::known(*other); }, 30);
            toTestBarrier::arm("debugger.background");
            bool answered = false;
            QStringList got = QStringList() << "not answered";
            toDebugUnit unit;
            unit.owner = m_connection->user().toUpper();
            unit.name = "TORA_NO_SUCH_UNIT";
            unit.type = "PROCEDURE";
            toDebugger::readDependents(this, *other, unit, [&](const QStringList &dependents) { answered = true; got = dependents; });
            const bool held = waitUntil([&] { return toTestBarrier::reached("debugger.background"); }, 20);
            qint64 took = 0;
            close(other, &took);
            wait(300);
            const bool kept = alive;
            toTestBarrier::open("debugger.background");
            const bool gone = waitUntil([&] { return !alive; }, 30);
            waitUntil([&] { return answered; }, 10);
            step("Disconnect before the debugger's background read has borrowed: it reads nothing, and the connection goes after it",
                 held && kept && gone && took < 1500 && answered && got.isEmpty() && toConnectionSub::open() == openBefore,
                 QString("read at the barrier: %1; Disconnect took %2 ms; object kept meanwhile: %3; deleted after: %4; it answered: %5; sessions open %6 (before %7)")
                 .arg(held ? "yes" : "no").arg(took).arg(kept ? "yes" : "no", gone ? "yes" : "no", answered ? got.join(",") : "nothing").arg(toConnectionSub::open()).arg(openBefore));
        }
        else
            step("Disconnect before the debugger's background read has borrowed", false, why);
    }
}

void toSmokeTest::binaryKeyTest(toBrowser *browser)
{
    // MySQL, MariaDB, PostgreSQL: a table whose key is bytes. Three keys that
    // are different as bytes: "A", "A" behind a byte-order mark, and a byte
    // that is no text at all. A change or a delete has to reach the one row.
    const QString table = m_pg ? "tora_bin_key" : "TORA_BIN_KEY";
    const QString stepName = "Data tab: with a key of bytes, a change and a delete reach the row meant and no other";
    m_doing = "edit " + table;
    otherSession("drop table if exists " + table);
    const QString print = m_pg
        ? "select string_agg(encode(k, 'hex') || '=' || name, ',' order by k) from " + table
        : "select group_concat(concat(lower(hex(k)), '=', name) order by k separator ',') from " + table;
    QString problem;
    try
    {
        toConnectionSubLoan session(*m_connection);
        toQuery make(session, m_pg ? "create table " + table + " (k bytea primary key, name varchar(20))"
                                   : "create table " + table + " (k varbinary(8) primary key, name varchar(20))", toQueryParams());
        make.eof();
        toQuery rows(session, m_pg
            ? "insert into " + table + " values ('\\x41', 'plain'), ('\\xefbbbf41', 'bom'), ('\\xff', 'ff')"
            : "insert into " + table + " values (x'41', 'plain'), (x'EFBBBF41', 'bom'), (x'FF', 'ff')", toQueryParams());
        rows.eof();
        session->commit();
    }
    catch (const QString &said)
    {
        problem = said;
    }
    const auto drop = [&] { otherSession("drop table if exists " + table); };
    const QString before = otherSession(print);
    if (!problem.isEmpty() || before != "41=plain,efbbbf41=bom,ff=ff")
    {
        step(stepName, false, "the table could not be made: " + problem + " " + before.left(200));
        drop();
        return;
    }
    browser->refresh();
    wait(1500);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        drop();
        return;
    }
    for (int i = 0; i < 20 && grid->editModel()->rowCount() < 3; ++i)
        wait(250);
    int nameColumn = -1;
    for (int c = 0; c < grid->editModel()->columnCount(); ++c)
        if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == "NAME")
            nameColumn = c;
    const auto rowOf = [&](const QString &name)
    {
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, nameColumn).data(Qt::EditRole).toString() == name)
                return r;
        return -1;
    };
    QStringList said;
    // each of the three rows changed by itself, posted and committed
    for (const QString &name : { QString("bom"), QString("ff"), QString("plain") })
    {
        const int row = rowOf(name);
        if (nameColumn < 0 || row < 0)
        {
            said << name + ": not in the grid";
            continue;
        }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        grid->setCurrentIndex(grid->editModel()->index(row, nameColumn));
        grid->editModel()->setData(grid->editModel()->index(row, nameColumn), name + " edited", Qt::EditRole);
        data->save();
        wait(1000);
        waitUntil([&] { return !grid->editModel()->changed(); }, 10);
        data->commitPosted();
        wait(500);
        waitUntil([&] { return !data->hasUncommitted(); }, 10);
        if (m_window && m_window->statusBar() && !m_window->statusBar()->currentMessage().isEmpty())
            said << name + ": " + m_window->statusBar()->currentMessage().simplified().left(120);
        data->refreshWarn();
        wait(1000);
    }
    const QString changed = otherSession(print);
    // the row of the byte that is no text, deleted
    {
        const int row = rowOf("ff edited") >= 0 ? rowOf("ff edited") : rowOf("ff");
        if (row >= 0)
        {
            grid->setCurrentIndex(grid->editModel()->index(row, nameColumn));
            grid->selectRow(row);
            grid->deleteRecord();
            data->save();
            wait(1000);
            waitUntil([&] { return !grid->editModel()->changed(); }, 10);
            data->commitPosted();
            wait(500);
            waitUntil([&] { return !data->hasUncommitted(); }, 10);
        }
    }
    const QString deleted = otherSession(print);
    step(stepName,
         changed == "41=plain edited,efbbbf41=bom edited,ff=ff edited" && deleted == "41=plain edited,efbbbf41=bom edited",
         QString("after the three changes: [%1]; after the delete: [%2]; said: %3").arg(changed, deleted, said.join("; ")));
    if (data->hasUncommitted())
        data->rollbackPosted();
    wait(500);
    drop();
}

void toSmokeTest::editTypesTest(toBrowser *browser)
{
    // MySQL and PostgreSQL. PostgreSQL: the key from an identity column
    // (GENERATED ALWAYS refuses a value), a mixed-case name, boolean, jsonb
    const QString table = m_pg ? "tora_edit_types" : "TORA_EDIT_TYPES";
    // a name as the database wants it quoted
    const auto q = [&](const QString &n) { return m_pg ? "\"" + n + "\"" : "`" + n + "`"; };
    m_doing = "edit " + table;
    otherSession("drop table if exists " + table);
    const QString made = otherSession(m_pg
        ? "create table " + table + " (id int generated always as identity primary key, \"order\" varchar(40), \"my col\" varchar(40),"
          " d date, ts timestamp, amount numeric(10,2), note text, \"Flag\" boolean, doc jsonb)"
        : "create table " + table + " (id int auto_increment primary key, `order` varchar(40), `my col` varchar(40),"
          " d date, ts datetime, amount decimal(10,2), note text)");
    try
    {
        // one session for the row and its commit: a session given back to the pool rolls back
        toConnectionSubLoan session(*m_connection);
        toQuery insert(session, "insert into " + table + " (" + q("order") + ", " + q("my col") + ", d, ts, amount, note)"
                       " values ('first', 'a', '2026-01-02', '2026-01-02 03:04:05', 1.50, 'n')", toQueryParams());
        insert.eof();
        session->commit();
    }
    catch (const QString &problem)
    {
        step("edit types: make the table " + table, false, problem);
        otherSession("drop table " + table);
        return;
    }
    if (otherSession("select count(*) from " + table) != "1")
    {
        step("edit types: make the table " + table, false, made);
        return;
    }
    // the browser's lists come from its cache: read them again for the new table
    browser->refresh();
    wait(1500);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        otherSession("drop table " + table);
        return;
    }
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString() == heading)
                return c;
        return -1;
    };
    const auto set = [&](int row, const QString &heading, const QString &text)
    {
        grid->setCurrentIndex(grid->editModel()->index(row, column(heading)));
        return grid->editModel()->setData(grid->editModel()->index(row, column(heading)), text, Qt::EditRole);
    };
    const auto post = [&]()
    {
        data->save();
        wait(1000);
        waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        const bool posted = !grid->editModel()->changed();
        data->commitPosted();
        wait(800);
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        return posted && !data->hasUncommitted();
    };
    const auto log = [&]()
    {
        QPlainTextEdit *logging = data->findChild<QPlainTextEdit*>("Logging");
        return logging ? logging->toPlainText().right(300).simplified() : QString();
    };
    const QString one = "select %1 from " + table + " where id = 1";

    // names that are a reserved word and have a space; a quote and a backslash
    const QString tricky = "it's a \\ test";
    // the main window's Commit: grey with nothing to commit, lit by a row
    // in edit (Commit posts it first), and grey again after the commit, also
    // once the File menu was opened (which lit it for any open connection)
    QAction *mainCommit = nullptr;
    QMenu *fileMenu = nullptr;
    for (QWidget *widget : QApplication::allWidgets())
        if (QMenu *menu = qobject_cast<QMenu*>(widget))
            for (QAction *action : menu->actions())
                if (action->text().remove('&') == "Commit Connection")
                {
                    mainCommit = action;
                    fileMenu = menu;
                }
    const auto openFileMenu = [&]()
    {
        if (fileMenu)
            emit fileMenu->aboutToShow();
    };
    openFileMenu();
    const bool greyBefore = mainCommit && !mainCommit->isEnabled();
    bool ok = set(0, "order", tricky) && set(0, "my col", "b c");
    wait(300);
    const bool litInEdit = mainCommit && mainCommit->isEnabled();
    ok = ok && post();
    openFileMenu();
    const bool greyAfter = mainCommit && !mainCommit->isEnabled();
    step("Data tab: the main window's Commit is grey with nothing to commit, lit while a row is in edit, grey after the commit",
         greyBefore && litInEdit && greyAfter,
         !mainCommit ? QString("no action named Commit Connection")
         : QString("before: %1, in edit: %2, after: %3").arg(greyBefore ? "grey" : "lit", litInEdit ? "lit" : "grey", greyAfter ? "grey" : "lit"));
    step("edit types: columns named order and \"my col\"; a value with a quote and a backslash",
         ok && otherSession(one.arg(q("order"))) == tricky && otherSession(one.arg(q("my col"))) == "b c",
         QString("the database has: %1 | %2; %3").arg(otherSession(one.arg(q("order"))), otherSession(one.arg(q("my col"))), log()));

    // dates and a decimal as the grid shows them
    ok = set(0, "d", "2026-12-03") && set(0, "ts", "2026-12-03 10:11:12") && set(0, "amount", "12.5") && post();
    step(m_pg ? "edit types: a date, a timestamp and a numeric" : "edit types: a DATE, a DATETIME and a DECIMAL",
         ok && otherSession(one.arg("d")).startsWith("2026-12-03") && otherSession(one.arg("ts")).startsWith("2026-12-03 10:11:12")
         && otherSession(one.arg("amount")) == "12.50",
         QString("the database has: %1 | %2 | %3; %4").arg(otherSession(one.arg("d")), otherSession(one.arg("ts")), otherSession(one.arg("amount")), log()));

    // a value that looks like a place to fill: "50%4" took the key's condition into itself
    ok = set(0, "my col", "50%4 of %1 %2 %3") && post();
    step("edit types: a value with %4 and %1 in it is stored as typed",
         ok && otherSession(one.arg(q("my col"))) == "50%4 of %1 %2 %3",
         QString("the database has: %1; %2").arg(otherSession(one.arg(q("my col"))), log()));

    // text beyond Latin-1: typed into a cell, and handed to a statement as a value
    {
        const QString words = QString::fromUtf8("\xC5\x81\xC3\xB3\x64\xC5\xBA \xE2\x82\xAC \xE8\xA1\xA8 \xF0\x9F\x98\x80");  // Lodz with its accents, the euro sign, a Han character, an emoji
        ok = set(0, "note", words) && post();
        QString bound;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery query(session, QString("select cast(:v<char[100]> as %1)").arg(m_pg ? "varchar(100)" : "char(100)"), toQueryParams() << words);
            bound = (QString) query.readValue();
        }
        catch (const QString &problem)
        {
            bound = "error: " + problem;
        }
        const QString stored = otherSession(one.arg("note"));
        const auto codes = [](const QString &text)
        {
            QStringList list;
            for (const QChar c : text)
                list << QString::number(c.unicode(), 16);
            return list.join(' ');
        };
        step("edit types: text beyond Latin-1 typed into a cell and given to a statement as a value arrives as it is",
             ok && stored == words && bound == words,
             QString("wanted %1; the cell stored %2; the bound value came back %3; %4").arg(codes(words), codes(stored), codes(bound), log()));
    }

    // PostgreSQL: a boolean and a jsonb, in a column named in mixed case
    if (m_pg)
    {
        ok = set(0, "Flag", "true") && set(0, "doc", "{\"b\": 2}") && post();
        step("edit types: a boolean in a column named \"Flag\", and a jsonb",
             ok && otherSession(one.arg(q("Flag"))) == "true" && otherSession(one.arg("doc")) == "{\"b\": 2}",
             QString("the database has: %1 | %2; %3").arg(otherSession(one.arg(q("Flag"))), otherSession(one.arg("doc")), log()));
    }

    // a value set to what it is: MySQL changes no row, and the post is no error
    ok = set(0, "note", "n") && post();
    step("edit types: a value set to what it was is posted, not \"not found\"", ok, log());

    // a new row with one cell typed: the key from AUTO_INCREMENT, the rest NULL
    grid->setCurrentIndex(grid->editModel()->index(0, column("order")));
    grid->addRecord();
    wait(300);
    int fresh = -1;
    for (int r = 0; r < grid->editModel()->rowCount(); ++r)
        if (grid->editModel()->index(r, column("id")).data(Qt::EditRole).toString().isEmpty())
            fresh = r;
    ok = fresh >= 0 && set(fresh, "order", "second") && post();
    step(m_pg ? "edit types: a new row with one cell typed gets its key from the identity column"
              : "edit types: a new row with one cell typed gets its key from AUTO_INCREMENT",
         ok && otherSession("select count(*) from " + table + " where " + q("order") + " = 'second' and id > 1 and d is null") == "1",
         QString("rows: %1; %2").arg(otherSession("select count(*) from " + table), log()));
    look("edit types");

    otherSession("drop table " + table);
    // the name filter named the table that is gone: it would hide every row
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    browser->refresh();
    wait(1500);
}

// The import of table data, by its engine: a table of the test's own, files
// written here, every mode and choice, and what is in the table after each
void toSmokeTest::importTest()
{
    m_doing = "import";
    const QString table = m_pg ? "tora_import_test" : "TORA_IMPORT_TEST";
    const auto runAll = [&](const QStringList &statements) -> QString
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            for (const QString &sql : statements)
            {
                toQuery query(session, sql, toQueryParams());
                query.eof();
            }
            session->commit();
        }
        catch (const QString &problem)
        {
            return problem;
        }
        return QString();
    };
    const auto drop = [&]() { otherSession("drop table " + table); };
    drop();
    const QString made = runAll(QStringList() << (
        m_oracle ? "create table " + table + " (ID number(6) primary key, NAME varchar2(20 char) not null, AMOUNT number(8,2), HIRED date,"
                   " SEEN timestamp(3), KIND varchar2(1) default 'A' not null, NOTE clob)"
        : m_pg   ? "create table " + table + " (id integer primary key, name varchar(20) not null, amount numeric(8,2), hired date,"
                   " seen timestamp(3), kind varchar(1) not null default 'A', note text)"
                 : "create table " + table + " (ID int primary key, NAME varchar(20) not null, AMOUNT decimal(8,2), HIRED date,"
                   " SEEN datetime(3), KIND varchar(1) not null default 'A', NOTE text)"));
    if (!made.isEmpty())
    {
        step("Import: the test's table", false, made);
        return;
    }
    QTemporaryDir folder;
    const auto write = [&](const QString &name, const QString &content)
    {
        QFile file(folder.filePath(name));
        if (!file.open(QIODevice::WriteOnly)) step("Import: the test file is written", false, file.errorString());
        file.write(content.toUtf8());
        return file.fileName();
    };
    const QString longNote = QString(1499, 'n') + QString::fromUtf8("\xC3\xA9") + QString(1500, 'm');   // 3,000 characters
    const QString first = write("first.csv",
                                "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE\n"
                                "1,O'Neil,1250.75,2024-02-29,2024-02-29 13:05:09.250,B,\"line one\nline two; & %1 :x\"\n"
                                "2," + QString::fromUtf8("Zo\xC3\xAB") + ",,,,," + longNote + "\n"
                                "3,third,-0.5,2023-12-31,,C,\n");

    toImportEngine engine(*m_connection, this);
    toImport::Table described;
    toImportPreview previewed;
    toImportCheckResult checked;
    toImportLoadResult loaded;
    int signals_ = 0;
    QString ended;
    connect(&engine, &toImportEngine::described, this, [&](const toImport::Table &t) { described = t; ++signals_; });
    connect(&engine, &toImportEngine::previewed, this, [&](const toImportPreview &p) { previewed = p; ++signals_; });
    connect(&engine, &toImportEngine::checked, this, [&](const toImportCheckResult &r) { checked = r; ++signals_; });
    connect(&engine, &toImportEngine::loaded, this, [&](const toImportLoadResult &r) { loaded = r; ++signals_; });
    connect(&engine, &toImportEngine::transactionEnded, this, [&](bool committed, const QString &error) { ended = (committed ? "commit " : "rollback ") + error; ++signals_; });
    const auto done = [&](bool started)
    {
        const int before = signals_;
        return started && waitUntil([&]() { return signals_ > before; }, 60);
    };

    QString schema, name;
    toImportEngine::tableName(*m_connection, table, schema, name);
    const bool gotTable = done(engine.describe(schema, name));
    {
        // a CHECK that lists a column's values is read from the dictionary: the check of the file knows it
        const QString flags = m_pg ? "tora_import_chk" : "TORA_IMPORT_CHK";
        otherSession("drop table " + flags);
        const QString madeFlags = runAll(QStringList() << "create table " + flags + " (" + (m_pg ? "id" : "ID") + " int primary key, "
                                         + (m_pg ? "active" : "ACTIVE") + " char(1) check (" + (m_pg ? "active" : "ACTIVE") + " in ('Y','N')))");
        const toImport::Table flagged = toImportEngine::readTable(*m_connection, schema, flags);
        const QStringList allowed = flagged.columns.size() == 2 ? flagged.columns.at(1).allowed : QStringList();
        const toImport::Converted one = flagged.columns.size() == 2
                                        ? toImport::convert(flagged, flagged.columns.at(1), toImport::Transform(), toImportValue::ofText("1")) : toImport::Converted();
        // MySQL before 8.0.16 keeps no checks: nothing to read there
        const bool none = !m_oracle && !m_pg && allowed.isEmpty() && madeFlags.isEmpty() && otherSession("select count(*) from information_schema.check_constraints") .isEmpty();
        step("Import: a CHECK that lists a column's values is known to the check of the file", none || (allowed == QStringList({ "Y", "N" }) && one.failed == toImport::Failure::NotInList),
             madeFlags + flagged.problem + " allowed " + allowed.join("|") + ": " + one.reason);
        otherSession("drop table " + flags);
    }
    QStringList columnNames;
    for (const toImport::Column &c : std::as_const(described.columns))
        columnNames << c.name.toUpper();
    step("Import: the table's columns are read from the dictionary",
         gotTable && described.problem.isEmpty() && columnNames.join(",") == "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE" && described.columns.value(0).key
         && described.columns.value(1).required() && !described.columns.value(5).required() && described.columns.value(5).hasDefault
         && described.columns.value(4).kind == toImport::Column::DateTime && described.columns.value(4).fraction == 3
         && described.columns.value(2).precision == 8 && described.columns.value(2).scale == 2 && described.columns.value(1).length == 20,
         described.problem + " " + columnNames.join(","));
    if (described.columns.size() != 7)
    {
        drop();
        return;
    }

    toImportFile file;
    file.path = first;
    file.headerRow = 1;
    file.firstRow = 2;
    const bool gotPreview = done(engine.preview(file));
    QStringList headings;
    for (const toImportValue &v : previewed.rows.value(0).values)
        headings << v.text;
    step("Import: the file is previewed", gotPreview && previewed.error.isEmpty() && previewed.columns == 7 && previewed.rows.size() == 4
         && toImport::looksLikeHeadings(described, previewed.rows), previewed.error + " " + headings.join(","));
    toImport::Mapping mapping = toImport::mapByHeading(described, headings);

    const bool gotCheck = done(engine.check(file, described, mapping, toImport::Insert, 7));
    step("Import: a good file passes the check", gotCheck && checked.error.isEmpty() && checked.rows == 3 && checked.failingRows == 0
         && checked.sample.size() == 3, QString("%1 rows, %2 failing %3").arg(checked.rows).arg(checked.failingRows).arg(checked.error));

    toImportOptions options;
    bool gotLoad = done(engine.load(file, described, mapping, options, 7, headings));
    const QString count = "select count(*) from " + table;
    const QString one = m_oracle
        ? "select NAME || '|' || to_char(AMOUNT, 'FM99990.00') || '|' || to_char(HIRED, 'YYYY-MM-DD HH24:MI:SS') || '|' || to_char(SEEN, 'YYYY-MM-DD HH24:MI:SS.FF3') || '|' || KIND || '|' || dbms_lob.substr(NOTE, 100, 1) from " + table + " where ID = 1"
        : m_pg ? "select name || '|' || amount || '|' || hired || '|' || to_char(seen, 'YYYY-MM-DD HH24:MI:SS.MS') || '|' || kind || '|' || note from " + table + " where id = 1"
               : "select concat(NAME, '|', AMOUNT, '|', HIRED, '|', SEEN, '|', KIND, '|', NOTE) from " + table + " where ID = 1";
    const QString two = m_oracle ? "select NAME || '|' || KIND || '|' || dbms_lob.getlength(NOTE) || '|' || nvl(to_char(AMOUNT), 'null') from " + table + " where ID = 2"
                        : m_pg ? "select name || '|' || kind || '|' || char_length(note) || '|' || coalesce(cast(amount as text), 'null') from " + table + " where id = 2"
                               : "select concat(NAME, '|', KIND, '|', char_length(NOTE), '|', coalesce(AMOUNT, 'null')) from " + table + " where ID = 2";
    const QString wantOne = QString("O'Neil|1250.75|") + (m_oracle ? "2024-02-29 00:00:00" : "2024-02-29") + "|2024-02-29 13:05:09.250|B|line one\nline two; & %1 :x";
    const QString gotOne = otherSession(one), gotTwo = otherSession(two);
    step("Import: an insert loads every row, each value as the file has it",
         gotLoad && loaded.error.isEmpty() && loaded.done == 3 && loaded.committed == 3 && loaded.rejected == 0 && otherSession(count) == "3"
         && gotOne == wantOne && gotTwo == QString::fromUtf8("Zo\xC3\xAB|A|3000|null"),
         QString("%1 done; %2; [%3] [%4]").arg(loaded.done).arg(loaded.error, gotOne, gotTwo));

    // a file with a row the check refuses and one the database refuses
    file.path = write("second.csv",
                      "ID,NAME,AMOUNT,HIRED,SEEN,KIND,NOTE\n"
                      "4,a name far too long for it,1,,,,\n"
                      "1,again,1,,,,\n"
                      "6,sixth,1,29/02/2024,,,\n"
                      "5,fifth,1,,,,\n");
    done(engine.check(file, described, mapping, toImport::Insert, 7));
    step("Import: failures are told with their row, column, value and reason",
         checked.rows == 4 && checked.failingRows == 2 && checked.first.size() == 2 && checked.first.at(0).row == 2 && checked.first.at(0).column == 1
         && checked.first.at(0).kind == toImport::Failure::TooLong && checked.first.at(1).row == 4 && checked.first.at(1).kind == toImport::Failure::NotDate
         && checked.failingSample.size() == 2,
         QString("%1 rows, %2 failing; %3").arg(checked.rows).arg(checked.failingRows).arg(checked.first.value(0).reason));
    done(engine.load(file, described, mapping, options, 7, headings));
    step("Import: all or nothing with a failing row loads nothing",
         !loaded.error.isEmpty() && loaded.errorRow == 2 && loaded.committed == 0 && otherSession(count) == "3", loaded.error);
    options.goodOnly = true;
    done(engine.load(file, described, mapping, options, 7, headings));
    QFile rejects(loaded.rejectFile);
    (void) rejects.open(QIODevice::ReadOnly);
    const QStringList rejected = QString::fromUtf8(rejects.readAll()).split('\n', Qt::SkipEmptyParts);
    step("Import: good rows only loads the good row; the others go to the reject file with their reasons",
         loaded.error.isEmpty() && loaded.done == 1 && loaded.rejected == 3 && otherSession(count) == "4" && rejected.size() == 4
         && rejected.value(0).endsWith("Row,Error") && rejected.value(1).startsWith("4,a name far too long for it,1,,,,,2,") && rejected.value(2).startsWith("1,again,1,,,,,3,"),
         QString("%1 done, %2 rejected; %3 | %4").arg(loaded.done).arg(loaded.rejected).arg(loaded.error, rejected.join(" / ").left(300)));
    {
        // the same load again, its reject file failing: the one before stays whole, and the failure is said
        const QString rejectName = loaded.rejectFile;
        QFile before(rejectName);
        (void) before.open(QIODevice::ReadOnly);
        const QByteArray old = before.readAll();
        before.close();
        qputenv("TORA_TEST_REJECT_WRITE_FAILS", "1");
        done(engine.load(file, described, mapping, options, 7, headings));
        qunsetenv("TORA_TEST_REJECT_WRITE_FAILS");
        QFile after(rejectName);
        (void) after.open(QIODevice::ReadOnly);
        step("Import: a reject file that cannot be written whole leaves the one before as it was, and the load says so",
             !old.isEmpty() && after.readAll() == old && loaded.rejectFile.isEmpty() && !loaded.rejectProblem.isEmpty() && loaded.rejected > 0,
             QString("%1 rejected; said: %2").arg(loaded.rejected).arg(loaded.rejectProblem));
    }
    options.goodOnly = false;

    // update, merge, delete by the key
    file.path = write("update.csv", "ID,NAME\n1,renamed\n99,nobody\n");
    const QStringList two_ = { "ID", "NAME" };
    toImport::Mapping byKey = toImport::mapByHeading(described, two_);
    options.mode = toImport::Update;
    done(engine.load(file, described, byKey, options, 2, two_));
    const QString nameOf = "select " + QString(m_pg ? "name" : "NAME") + " from " + table + " where " + (m_pg ? "id" : "ID") + " = ";
    step("Import: Update changes the rows of the key and says how many matched none",
         loaded.error.isEmpty() && loaded.done == 2 && loaded.unmatched == 1 && otherSession(nameOf + "1") == "renamed" && otherSession(count) == "4",
         QString("%1 done, %2 unmatched; %3").arg(loaded.done).arg(loaded.unmatched).arg(loaded.error));
    {
        // The cleaned copy of that load has the row that went in and not the
        // one whose key matched nothing. And a source that is changed after
        // the load gives no copy: its rows are not what was loaded any more.
        QString copyError;
        qint64 copyRows = -1;
        bool copied = false;
        const QMetaObject::Connection heard = connect(&engine, &toImportEngine::copySaved, this,
                                                      [&](const QString &, qint64 rows, const QString &error)
        {
            copyRows = rows;
            copyError = error;
            copied = true;
        });
        const QString target = QFileInfo(file.path).dir().filePath("update_copy.csv");
        const auto bytes = [](const QString &path)
        {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray("(no file)");
        };
        const auto save = [&]
        {
            copied = false;
            copyError.clear();
            return engine.saveCopy(target, false, toImportCopy::Text()) && waitUntil([&] { return copied; }, 30);
        };
        const bool saved = save();
        const QByteArray held = bytes(target);
        step("Import: the cleaned copy after an Update has the rows that changed a row, not those whose key matched none",
             saved && copyError.isEmpty() && copyRows == 1 && held == "ID,NAME\n1,renamed\n",
             QString("%1 rows; [%2] %3").arg(copyRows).arg(QString::fromUtf8(held).replace('\n', "\\n"), copyError));
        // the same length, the same place: only what the row says is other
        write("update.csv", "ID,NAME\n1,altered\n99,nobody\n");
        const bool again = save();
        const QString changedSays = copyError;
        const QByteArray afterChange = bytes(target);
        write("update.csv", "ID,NAME\n");
        save();
        const QString emptiedSays = copyError;
        step("Import: a file changed after its load gives no cleaned copy, and the copy made before stays",
             again && changedSays.contains("changed since") && afterChange == held && emptiedSays.contains("changed since") && bytes(target) == held
             && QFileInfo(target).dir().entryList({ "*.part" }, QDir::Files).isEmpty(),
             QString("changed: %1 | emptied: %2 | the copy holds [%3]").arg(changedSays.left(70), emptiedSays.left(70),
                     QString::fromUtf8(bytes(target)).replace('\n', "\\n")));
        // an Update whose keys all match nothing put nothing in: there is no copy of it to offer
        file.path = write("update-none.csv", "ID,NAME\n98,nobody\n99,nobody\n");
        done(engine.load(file, described, byKey, options, 2, two_));
        step("Import: an Update in which no key matched has no cleaned copy to offer",
             loaded.error.isEmpty() && loaded.unmatched == 2 && !engine.copyKnown(),
             QString("%1 unmatched; a copy offered: %2; %3").arg(loaded.unmatched).arg(engine.copyKnown()).arg(loaded.error));
        disconnect(heard);
        QFile::remove(target);
    }
    file.path = write("merge.csv", "ID,NAME\n1,merged\n7,seventh\n");
    options.mode = toImport::Merge;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: Merge updates the row that is there and adds the one that is not",
         loaded.error.isEmpty() && loaded.done == 2 && otherSession(nameOf + "1") == "merged" && otherSession(nameOf + "7") == "seventh" && otherSession(count) == "5",
         loaded.error + " " + otherSession(nameOf + "1"));
    file.path = write("delete.csv", "ID\n7\n98\n");
    const QStringList one_ = { "ID" };
    options.mode = toImport::Delete;
    done(engine.load(file, described, toImport::mapByHeading(described, one_), options, 1, one_));
    step("Import: Delete removes the rows of the key", loaded.error.isEmpty() && loaded.done == 2 && loaded.unmatched == 1 && otherSession(count) == "4",
         loaded.error);
    options.mode = toImport::Insert;

    // not committed: the session is kept until the user says
    file.path = write("more.csv", "ID,NAME\n8,eighth\n9,ninth\n");
    options.commit = toImportOptions::Never;
    done(engine.load(file, described, byKey, options, 2, two_));
    const bool kept = loaded.uncommitted && engine.uncommitted() && otherSession(count) == "4";
    const bool refused = !engine.load(file, described, byKey, options, 2, two_);
    done(engine.rollback());
    const bool undone = ended == "rollback " && !engine.uncommitted() && otherSession(count) == "4";
    done(engine.load(file, described, byKey, options, 2, two_));
    done(engine.commit());
    step("Import: Don't commit keeps the rows in its session until Commit or Rollback",
         kept && refused && undone && ended == "commit " && otherSession(count) == "6",
         QString("kept %1, second load refused %2, rolled back %3, then [%4] %5 rows").arg(kept).arg(refused).arg(undone).arg(ended, otherSession(count)));

    // commit every row: a failure leaves what was committed
    file.path = write("every.csv", "ID,NAME\n10,tenth\n11,eleventh\n8,again\n12,twelfth\n");
    options.commit = toImportOptions::EveryN;
    options.every = 1;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: with a commit every N rows a failure keeps the rows committed before it, and says up to which row",
         !loaded.error.isEmpty() && loaded.errorRow == 4 && loaded.committed == 2 && loaded.committedTo == 3 && otherSession(count) == "8",
         QString("%1 committed to row %2; %3").arg(loaded.committed).arg(loaded.committedTo).arg(loaded.error));
    // A commit that fails is not a row that fails: the load stops and says
    // what it does not know; no row is sent a second time. The test has the
    // second commit fail without being sent, so the database still holds
    // the rows, as after an answer lost on the way.
    {
        QString lines = "ID,NAME\n";
        for (int i = 0; i < 6; ++i)
            lines += QString("%1,commit %1\n").arg(30 + i);
        file.path = write("commit.csv", lines);
        const QString before = otherSession(count);
        options.every = 2;
        QSettings().setValue("Import/BatchRows", 2);
        qputenv("TORA_TEST_IMPORT_COMMIT_FAILS", "2");
        done(engine.load(file, described, byKey, options, 2, two_));
        qunsetenv("TORA_TEST_IMPORT_COMMIT_FAILS");
        QSettings().remove("Import/BatchRows");
        const QString after = otherSession(count);
        step("Import: a commit that fails stops the load, sends no row again, and says which rows are committed and which are not known",
             loaded.commitFailed && loaded.errorRow == 0 && loaded.committed == 2 && loaded.committedTo == 3 && loaded.uncertainTo == 5
             && after.toInt() == before.toInt() + 2 && loaded.error.contains("commit failed") && loaded.error.contains("row 3") && loaded.error.contains("row 5"),
             QString("commit failed %1; %2 committed to row %3, not known to row %4; %5 rows before, %6 after; %7")
             .arg(loaded.commitFailed).arg(loaded.committed).arg(loaded.committedTo).arg(loaded.uncertainTo).arg(before, after, loaded.error));
        // The same with batches of five rows: a commit every two rows comes
        // after two rows, not after the batch they are in. (The first commit
        // took five rows: three more than the user had asked to risk.)
        const QString between = otherSession(count);
        QString fiveLines = "ID,NAME\n";
        for (int i = 0; i < 6; ++i)
            fiveLines += QString("%1,five %1\n").arg(40 + i);
        file.path = write("commit5.csv", fiveLines);
        QSettings().setValue("Import/BatchRows", 5);
        qputenv("TORA_TEST_IMPORT_COMMIT_FAILS", "2");
        done(engine.load(file, described, byKey, options, 2, two_));
        qunsetenv("TORA_TEST_IMPORT_COMMIT_FAILS");
        QSettings().remove("Import/BatchRows");
        const QString afterFive = otherSession(count);
        const QString idColumn = m_pg ? "id" : "ID";
        const QString keysFive = otherSession(QString("select min(%1) from %2 where %1 >= 40 and %1 <= 45").arg(idColumn, table)) + ","
                                 + otherSession(QString("select max(%1) from %2 where %1 >= 40 and %1 <= 45").arg(idColumn, table));
        step("Import: with rows sent five to a statement a commit every two rows still comes after two rows",
             loaded.commitFailed && loaded.committed == 2 && loaded.committedTo == 3 && loaded.uncertainTo == 5
             && between.toInt() > 0 && afterFive.toInt() == between.toInt() + 2 && keysFive == "40,41",
             QString("%1 committed to row %2, not known to row %3; %4 rows before, %5 after; keys from 40 on: %7; %6")
             .arg(loaded.committed).arg(loaded.committedTo).arg(loaded.uncertainTo).arg(between, afterFive, loaded.error.left(80), keysFive));
        options.every = 1;
        // the rows that were committed go again: the steps after this count the table's rows
        file.path = write("commit-undo.csv", "ID\n30\n31\n40\n41\n");
        options.mode = toImport::Delete;
        done(engine.load(file, described, toImport::mapByHeading(described, one_), options, 1, one_));
        options.mode = toImport::Insert;
    }
    if (m_oracle)
    {
        // The real thing on Oracle: a deferred constraint fails at the
        // commit, and Oracle rolls back everything since the last one.
        otherSession("drop table TORA_IMPORT_DEFER");
        const QString made = runAll(QStringList() << "create table TORA_IMPORT_DEFER (ID number, N number, "
                                    "constraint TORA_IMPORT_DEFER_C check (N < 100) deferrable initially deferred)");
        const toImport::Table deferred = toImportEngine::readTable(*m_connection, schema, "TORA_IMPORT_DEFER");
        const QStringList heads = { "ID", "N" };
        toImportFile data = file;
        data.path = write("defer.csv", "ID,N\n1,1\n2,2\n3,3\n4,400\n5,5\n6,6\n");
        QSettings().setValue("Import/BatchRows", 2);
        options.every = 2;
        done(engine.load(data, deferred, toImport::mapByHeading(deferred, heads), options, 2, heads));
        QSettings().remove("Import/BatchRows");
        options.every = 1;
        const QString rows = otherSession("select count(*) || ' rows, ' || nvl(max(ID), 0) || ' the last' from TORA_IMPORT_DEFER");
        step("Import: a commit the database refuses (a deferred constraint) leaves the rows committed before it and no others",
             made.isEmpty() && loaded.commitFailed && loaded.committed == 2 && loaded.committedTo == 3 && rows == "2 rows, 2 the last"
             && loaded.error.contains("ORA-02091"),
             made + deferred.problem + QString(" %1 committed to row %2; table: %3; %4").arg(loaded.committed).arg(loaded.committedTo).arg(rows, loaded.error));
        otherSession("drop table TORA_IMPORT_DEFER");
    }
    options.commit = toImportOptions::AtEnd;

    // the table emptied first, and that taken back with the rest when the load fails
    file.path = write("bad.csv", "ID,NAME\n20,twenty\n20,twenty again\n");
    options.before = toImportOptions::DeleteAll;
    toImport::Mapping loose = byKey;
    loose.keys[0] = false;      // the file's duplicate is left for the database to find
    done(engine.load(file, described, loose, options, 2, two_));
    const bool unchanged = !loaded.error.isEmpty() && loaded.emptied == 8 && otherSession(count) == "8";
    file.path = write("fresh.csv", "ID,NAME\n20,twenty\n21,twenty-one\n");
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: emptying the table first with DELETE is taken back when the load fails, and stays when it succeeds",
         unchanged && loaded.error.isEmpty() && loaded.emptied == 8 && otherSession(count) == "2",
         QString("unchanged after the failure %1; then %2 rows; %3").arg(unchanged).arg(otherSession(count), loaded.error));
    options.before = toImportOptions::Truncate;
    done(engine.load(file, described, byKey, options, 2, two_));
    step("Import: emptying the table first with TRUNCATE", loaded.error.isEmpty() && loaded.emptied == 2 && otherSession(count) == "2", loaded.error);
    options.before = toImportOptions::Keep;

    // a file of statements instead of a load: run as a script it gives the same rows
    file.path = first;
    options.toFile = true;
    options.sqlFile = folder.filePath("out.sql");
    done(engine.load(file, described, mapping, options, 7, headings));
    QFile script(options.sqlFile);
    (void) script.open(QIODevice::ReadOnly);
    QStringList statements;
    for (const QString &line : QString::fromUtf8(script.readAll()).split(";\n", Qt::SkipEmptyParts))
        if (!line.trimmed().isEmpty())
            statements << line.mid(line.indexOf("INSERT"));
    const QString ran = statements.size() == 3 ? runAll(statements) : QString("%1 statements").arg(statements.size());
    step("Import: a file of SQL statements instead of a load gives the same rows when it is run",
         loaded.error.isEmpty() && loaded.done == 3 && ran.isEmpty() && otherSession(count) == "5" && otherSession(one) == wantOne
         && otherSession(two) == QString::fromUtf8("Zo\xC3\xAB|A|3000|null"),
         loaded.error + " " + ran + " [" + otherSession(one) + "]");

    {
        // A run into that file again which fails on its second row: the file
        // made before is still there, whole. (It was emptied when the run
        // began and deleted when it failed.)
        QFile was(options.sqlFile);
        (void) was.open(QIODevice::ReadOnly);
        const QByteArray before = was.readAll();
        was.close();
        const QString whole = file.path;
        file.path = write("half.csv", "ID,NAME\n81,fine\nnot a number,bad\n");
        done(engine.load(file, described, byKey, options, 2, two_));
        QFile now(options.sqlFile);
        (void) now.open(QIODevice::ReadOnly);
        const QByteArray after = now.readAll();
        QStringList strays;
        for (const QString &name : QFileInfo(options.sqlFile).dir().entryList(QDir::Files))
            if (name.startsWith("out.sql") && name != "out.sql")
                strays << name;
        step("Import: a file of statements that cannot be finished leaves the file of that name as it was",
             !loaded.error.isEmpty() && !before.isEmpty() && after == before && strays.isEmpty(),
             QString("%1; %2 bytes before, %3 after; other files: [%4]").arg(loaded.error.left(80)).arg(before.size()).arg(after.size()).arg(strays.join(", ")));
        file.path = whole;
    }

    // Cancel in the middle of a load leaves the table as it was; then the whole file, timed
    {
        const int many = qMax(qEnvironmentVariableIntValue("TORA_IMPORT_ROWS"), 0) > 0 ? qEnvironmentVariableIntValue("TORA_IMPORT_ROWS") : 20000;
        QString big = "ID,NAME,AMOUNT,HIRED\n";
        big.reserve(many * 40);
        for (int i = 0; i < many; ++i)
            big += QString("%1,name %1,%2.25,2024-%3-%4\n").arg(100000 + i).arg(i % 1000).arg(1 + i % 12, 2, 10, QChar('0')).arg(1 + i % 28, 2, 10, QChar('0'));
        // the file a Cancel is to catch in the middle is long whatever the timed one is, and goes row by row
        QString longer = big;
        for (int i = many; i < 200000; ++i)
            longer += QString("%1,name %1,1.25,2024-01-01\n").arg(100000 + i);
        const QString timed = write("big.csv", big);
        file.path = write("longer.csv", longer);
        options = toImportOptions();
        toImport::Mapping wide = toImport::mapByHeading(described, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        const QString before = otherSession(count);
        qint64 sent = 0;
        const QMetaObject::Connection watching = connect(&engine, &toImportEngine::progress, this, [&](qint64, qint64, qint64 rowsDone) { sent = rowsDone; });
        const int signalsBefore = signals_;
        // row by row for this one: rows sent many to a statement are in before a Cancel can reach a short file
        QSettings().setValue("Import/BatchRows", 1);
        const bool started = engine.load(file, described, wide, options, 4, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        const bool running = started && waitUntil([&]() { return sent > 0 || signals_ > signalsBefore; }, 60);
        const bool midway = signals_ == signalsBefore;
        engine.cancel();
        const bool stopped = waitUntil([&]() { return signals_ > signalsBefore; }, 30);
        QSettings().remove("Import/BatchRows");
        file.path = timed;
        disconnect(watching);
        step("Import: Cancel in the middle of a load stops it and leaves the table as it was",
             running && midway && stopped && loaded.canceled && loaded.committed == 0 && otherSession(count) == before && !engine.uncommitted(),
             QString("midway %1 after %2 rows, canceled %3, committed %4, rows %5 (were %6) %7").arg(midway).arg(sent).arg(loaded.canceled)
             .arg(loaded.committed).arg(otherSession(count), before, loaded.error));
        // Over a slow line a row is a round trip each: the load is given time for as
        // long as rows keep going.
        qint64 going = 0, seen = -1;
        const QMetaObject::Connection counting = connect(&engine, &toImportEngine::progress, this, [&](qint64, qint64, qint64 rowsDone) { going = rowsDone; });
        const int signalsThen = signals_;
        bool whole = engine.load(file, described, wide, options, 4, QStringList() << "ID" << "NAME" << "AMOUNT" << "HIRED");
        while (whole && signals_ == signalsThen && going != seen)
        {
            seen = going;
            waitUntil([&]() { return signals_ > signalsThen; }, 60);
        }
        whole = whole && signals_ > signalsThen;
        disconnect(counting);
        step("Import: a file of many rows is loaded after it",
             whole && loaded.error.isEmpty() && loaded.done == many && otherSession(count) == QString::number(before.toInt() + many),
             QString("%1 rows in %2 s, %3 rows a second %4").arg(loaded.done).arg(loaded.seconds, 0, 'f', 1)
             .arg(loaded.seconds > 0 ? qRound(loaded.done / loaded.seconds) : 0).arg(loaded.error));
    }

    // ---- rows go many to a statement: one the database refuses is still named, and the others still go in
    {
        runAll(QStringList() << "delete from " + table << "insert into " + table + " (" + (m_pg ? "id, name" : "ID, NAME") + ") values (5003, 'there already')");
        QString six = "ID,NAME\n";
        for (int i = 5000; i < 5006; ++i)
            six += QString("%1,row %1\n").arg(i);
        file.path = write("six.csv", six);
        const toImport::Mapping two = toImport::mapByHeading(described, QStringList() << "ID" << "NAME");
        options = toImportOptions();
        int before = signals_;
        bool ran = engine.load(file, described, two, options, 2, QStringList() << "ID" << "NAME") && waitUntil([&]() { return signals_ > before; }, 60);
        const bool named = ran && loaded.errorRow == 5 && loaded.error.contains("Row 5") && otherSession(count) == "1";
        const QString saidAll = loaded.error;
        options.goodOnly = true;
        before = signals_;
        ran = engine.load(file, described, two, options, 2, QStringList() << "ID" << "NAME") && waitUntil([&]() { return signals_ > before; }, 60);
        QFile rejected(loaded.rejectFile);
        const QString kept = rejected.open(QIODevice::ReadOnly) ? QString::fromUtf8(rejected.readAll()) : QString();
        step("Import: of rows sent many to a statement, the one the database refuses is named by its row; with good rows only the others go in",
             named && ran && loaded.done == 5 && loaded.rejected == 1 && kept.contains("5003,row 5003,5,") && otherSession(count) == "6",
             QString("all or nothing: %1 | good rows only: %2 done, %3 rejected, %4 rows, %5 | %6").arg(saidAll).arg(loaded.done).arg(loaded.rejected)
             .arg(otherSession(count), loaded.error, kept.simplified().right(120)));
    }

    // ---- the window, driven as a user drives it
    runAll(QStringList() << "delete from " + table);
    toImportData *window = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Import Table Data" && tool->canHandle(*m_connection))
            window = qobject_cast<toImportData*>(tool->createWindow());
    step("Import window: Database, Import, Import Table Data opens it", window != nullptr);
    if (!window)
    {
        drop();
        return;
    }
    const auto settle = [&]() { wait(600); return waitUntil([&]() { return window->idle(); }, 60); };
    const auto pick = [&](const char *name, int index)
    {
        QComboBox *combo = window->findChild<QComboBox*>(name);
        combo->setCurrentIndex(index);
        emit combo->activated(index);
    };
    QPushButton *loadButton = window->findChild<QPushButton*>("importLoadButton");
    QLabel *status = window->findChild<QLabel*>("importStatus");
    QTableWidget *map = window->findChild<QTableWidget*>("importMapping");
    const auto sources = [&]()
    {
        QStringList got;
        const toImport::Mapping m = window->mapping();
        for (const toImport::Source &source : m.sources)
            got << (source.kind == toImport::Source::File ? QString::number(source.column) : source.kind == toImport::Source::Nothing ? "-" : "?");
        return got.join(",");
    };

    window->setFile(first);
    window->setTable(table);
    bool settled = settle();
    step("Import window: a file and a table give the mapping by heading and a check, with no button pressed",
         settled && window->checked() && window->checkResult().rows == 3 && window->checkResult().failingRows == 0 && sources() == "0,1,2,3,4,5,6"
         && window->findChild<QSpinBox*>("importHeaderRow")->value() == 1 && loadButton->isEnabled() && map->rowCount() == 7
         && window->findChild<QTableWidget*>("importRows")->rowCount() == 3,
         QString("settled %1, checked %2, %3 rows, sources %4, status: %5").arg(settled).arg(window->checked()).arg(window->checkResult().rows)
         .arg(sources(), status->text()));
    loadButton->click();
    settled = settle();
    step("Import window: Load loads the rows and says so",
         settled && window->loadResult().error.isEmpty() && otherSession(count) == "3" && otherSession(one) == wantOne && status->text().contains("committed")
         && !window->hasTransaction(),
         status->text() + " [" + otherSession(one) + "]");

    // a file with failing rows: no load until the user says good rows only
    const QString failing = write("failing.csv", "ID,NAME,AMOUNT\n30,ok,1\n31,this name is far too long for it,2\n32,fine,x\n");
    window->setFile(failing);
    settled = settle();
    QTableWidget *failures = window->findChild<QTableWidget*>("importFailures");
    const bool heldBack = settled && window->checked() && window->checkResult().failingRows == 2 && !loadButton->isEnabled() && failures->rowCount() == 2
                         && map->item(1, 8) && map->item(1, 8)->text().contains("1 ") && map->item(2, 8) && !map->item(2, 8)->text().isEmpty();
    const QString refusedStatus = status->text();
    // a picture for whoever wants to see the window: TORA_SMOKE_PICTURES names the folder
    if (qEnvironmentVariableIsSet("TORA_SMOKE_PICTURES"))
    {
        window->window()->resize(1500, 950);
        wait(300);
        window->grab().save(QString::fromLocal8Bit(qgetenv("TORA_SMOKE_PICTURES")) + "/import-window.png");
    }
    QCheckBox *onlyFailing = window->findChild<QCheckBox*>("importOnlyFailing");
    onlyFailing->setChecked(true);
    const int failingShown = window->findChild<QTableWidget*>("importRows")->rowCount();
    onlyFailing->setChecked(false);
    pick("importLoad", 1);
    const bool allowed = loadButton->isEnabled();
    loadButton->click();
    settled = settle();
    step("Import window: failing rows are listed by row and column, Load waits for \"good rows only\", and then leaves them in a reject file",
         heldBack && failingShown == 2 && allowed && settled && window->loadResult().rejected == 2 && QFile::exists(window->loadResult().rejectFile)
         && otherSession(count) == "4",
         QString("heldBack %1 (%2), failing shown %3, allowed %4, rejected %5, rows %6: %7").arg(heldBack).arg(refusedStatus).arg(failingShown).arg(allowed)
         .arg(window->loadResult().rejected).arg(otherSession(count), status->text()));

    // The cleaned copy: the rows that went into the table, and no others
    // (rows 31 and 32 of the file were left out), in a file of the kind of
    // the original, beside it. Never over the original; a file that is
    // there is replaced only at the user's word.
    const auto bytesOf = [](const QString &name)
    {
        QFile file(name);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray("(cannot be read)");
    };
    const auto copyTo = [&](const QString &as, QString *problem = nullptr)
    {
        qputenv("TORA_TEST_SAVE_COPY_AS", as.toLocal8Bit());
        bool ended = false;
        QString written;
        window->saveCopyChosen([&](const QString &path, qint64, const QString &error)
        {
            ended = true;
            written = path;
            if (problem)
                *problem = error;
        });
        waitUntil([&]() { return ended; }, 30);
        qunsetenv("TORA_TEST_SAVE_COPY_AS");
        wait(200);
        return written;
    };
    {
        m_doing = "Import window: cleaned copy";
        QPushButton *copyButton = window->findChild<QPushButton*>("importSaveCopy");
        const bool offered = window->copyOffered() && copyButton && !copyButton->isHidden() && copyButton->isEnabled();
        const QByteArray originalBytes = bytesOf(failing);
        const QString overOriginal = window->saveCopy(failing, true);
        const QString expected = folder.filePath("failing_cleaned.csv");
        const QString written = copyTo("default");
        const QByteArray copy = bytesOf(expected);
        // again: the file is there now. The question is the user's; Cancel leaves the file.
        QFile marked(expected);
        if (marked.open(QIODevice::WriteOnly | QIODevice::Truncate))
            marked.write("kept\n");
        marked.close();
        bool asked = false, copyGate = false;
        const auto reply = [&](bool replace)
        {
            QTimer::singleShot(300, this, [&, replace]()
            {
                QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
                if (!box)
                    box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                if (!box || box->objectName() != "importCopyReplaceQuestion")
                    return;
                asked = true;
                copyGate = box->property("assistantGate").toBool();
                for (QAbstractButton *b : box->buttons())
                    if ((box->buttonRole(b) == QMessageBox::AcceptRole) == replace)
                        b->click();
            });
        };
        reply(false);
        QString leftWhy;
        const QString left = copyTo(expected, &leftWhy);
        const bool kept = left.isEmpty() && bytesOf(expected) == "kept\n" && asked && copyGate;
        asked = false;
        reply(true);
        const QString replaced = copyTo(expected);
        step("Import window: the cleaned copy holds the rows that were loaded and no others, beside the original under the name _cleaned; "
             "the original is never written over, and a file that is there is replaced only when the user says so",
             offered && overOriginal.contains("never writes over an original") && bytesOf(failing) == originalBytes
             && written == expected && copy == "ID,NAME,AMOUNT\n30,ok,1\n" && kept && asked && replaced == expected && bytesOf(expected) == copy,
             QString("offered %1%9; over the original: %2; written %3: [%4]; kept at Cancel %5 (%6); replaced: [%7] | %8").arg(offered)
             .arg(overOriginal.left(60), QFileInfo(written).fileName(), QString::fromUtf8(copy).replace('\n', "\\n")).arg(kept).arg(leftWhy.left(60),
                     QString::fromUtf8(bytesOf(expected)).replace('\n', "\\n"), status->text())
             .arg(QString(" (known %1, button %2, hidden %3, enabled %4)").arg(window->copyOffered()).arg(copyButton != nullptr)
                  .arg(copyButton && copyButton->isHidden()).arg(copyButton && copyButton->isEnabled())));
        // The source cannot be read again (moved away meanwhile): no copy is
        // made, and the file the user agreed to replace is still what it was.
        {
            const QString away = failing + ".away";
            const bool moved = QFile::rename(failing, away);
            // a file of the user's that happens to be named like an unfinished copy is none of TOra's
            QFile theirs(expected + ".part");
            if (theirs.open(QIODevice::WriteOnly | QIODevice::Truncate))
                theirs.write("theirs\n");
            theirs.close();
            QFile sentinel(expected);
            if (sentinel.open(QIODevice::WriteOnly | QIODevice::Truncate))
                sentinel.write("sentinel\n");
            sentinel.close();
            asked = false;
            reply(true);
            QString why;
            copyTo(expected, &why);
            const QByteArray still = bytesOf(expected);
            const bool restored = QFile::rename(away, failing);
            step("Import window: when the cleaned copy cannot be made, the file it was to replace is still as it was and nothing half-written is left",
                 moved && restored && asked && !why.isEmpty() && still == "sentinel\n" && bytesOf(expected + ".part") == "theirs\n"
                 && QFileInfo(expected).dir().entryList({ "*.part" }, QDir::Files).size() == 1,
                 QString("source moved away %1, back %2; asked %3; said: %4; the file holds [%5]; the user's own .part file holds [%6]; .part files: %7")
                 .arg(moved).arg(restored).arg(asked)
                 .arg(why.left(80), QString::fromUtf8(still).replace('\n', "\\n"), QString::fromUtf8(bytesOf(expected + ".part")).replace('\n', "\\n"))
                 .arg(QFileInfo(expected).dir().entryList({ "*.part" }, QDir::Files).join(", ")));
            QFile::remove(expected + ".part");
            // as the steps after this one expect it
            asked = false;
            reply(true);
            copyTo(expected);
        }
        look("the cleaned copy");
    }
    {
        // A file in Windows-1252 (as Excel saves a CSV in the West): its
        // copy is in Windows-1252 too, byte for byte what the file is, so
        // Excel opens it as it opened the original.
        m_doing = "Import window: cleaned copy of a Windows-1252 file";
        const QByteArray latin("ID,NAME,AMOUNT\r\n45,M\xfcller \x80 \x93x\x94,5\r\n");
        const QString latinFile = folder.filePath("latin.csv");
        {
            QFile file(latinFile);
            if (file.open(QIODevice::WriteOnly))
                file.write(latin);
        }
        window->setFile(latinFile);
        settled = settle();
        const QString readAs = window->findChild<QComboBox*>("importEncoding")->currentText();
        loadButton->click();
        settled = settle() && settled;
        const QString inTable = otherSession("select NAME from " + table + " where ID = 45");
        bool other = true;
        window->copyText(&other);
        const QString written = copyTo("default");
        const QByteArray copy = bytesOf(written);
        step("Import window: the cleaned copy of a file in Windows-1252 is in Windows-1252, byte for byte the rows of the file",
             settled && inTable == QString::fromUtf8("M\u00fcller \u20ac \u201cx\u201d") && !other
             && written == folder.filePath("latin_cleaned.csv") && copy == latin,
             QString("read as %1; in the table [%2]; another encoding needed %3; %4: %5").arg(readAs, inTable).arg(other)
             .arg(QFileInfo(written).fileName(), QString::fromLatin1(copy.toHex(' ')).left(200)));
        runAll(QStringList() << "delete from " + table + " where ID = 45");
        look("the cleaned copy of a Windows-1252 file");
    }

    pick("importLoad", 0);

    // don't commit: the rows wait for the window's Commit or Rollback
    window->setFile(write("forty.csv", "ID,NAME\n40,forty\n"));
    pick("importCommit", 2);
    settled = settle();
    loadButton->click();
    settled = settle() && settled;
    QPushButton *rollbackButton = window->findChild<QPushButton*>("importRollbackButton");
    const bool waits = settled && window->hasTransaction() && !rollbackButton->isHidden() && rollbackButton->isEnabled() && !loadButton->isEnabled()
                       && otherSession(count) == "4";
    const QString waitsStatus = status->text();
    const int waitsTone = status->property("tone").toInt();
    // Rollback asks first: the question is the user's (the assistant cannot answer it), and Cancel leaves the rows waiting
    QString asked;
    bool gate = false, toldGate = false;
    QPointer<toAssistantSession> asking = new toAssistantSession(*m_connection, nullptr);
    const auto answer = [&](bool go)
    {
        QTimer::singleShot(300, this, [&, go]()
        {
            QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open());
            if (!box || box->objectName() != "importEndQuestion")
                return;
            asked = box->text() + " / " + box->informativeText();
            gate = box->property("assistantGate").toBool();
            // as the assistant is told of it: open, and not its to answer
            const toAssistantContext::Dialog read = asking ? asking->readDialog() : toAssistantContext::Dialog();
            toldGate = read.open && read.gate;
            for (QAbstractButton *b : box->buttons())
                if ((box->buttonRole(b) == QMessageBox::AcceptRole) == go)
                    b->click();
        });
    };
    answer(false);
    rollbackButton->click();
    wait(300);
    const bool stillWaits = window->hasTransaction() && !rollbackButton->isHidden() && rollbackButton->isEnabled();
    // rows that are not committed are in no table yet: no copy of them
    const QString copyWhileWaiting = window->saveCopy(folder.filePath("early_cleaned.csv"), true);
    const bool noCopyYet = !window->copyOffered() && copyWhileWaiting.contains("not committed") && !QFile::exists(folder.filePath("early_cleaned.csv"));
    const QString keptAsked = asked;
    step("Import window: Rollback asks first, naming the table; the question is the user's, and Cancel leaves the rows waiting",
         stillWaits && gate && toldGate && keptAsked.contains("Roll back 1 row loaded into") && keptAsked.contains(table),
         QString("kept %1, gate %2, told %3: %4").arg(stillWaits).arg(gate).arg(toldGate).arg(keptAsked));
    delete asking;
    step("Import window: rows that wait for a commit are said loudly in the bottom line", waitsTone == 2 && status->property("tone").toInt() == 2,
         QString("tone %1, then %2: %3").arg(waitsTone).arg(status->property("tone").toInt()).arg(status->text()));
    answer(true);
    rollbackButton->click();
    settled = settle();
    step("Import window: rows that wait for a commit have no cleaned copy, nor have rows that were rolled back",
         noCopyYet && settled && !window->copyOffered(), QString("while waiting: offered %1, %2; after the rollback offered %3")
         .arg(!noCopyYet).arg(copyWhileWaiting.left(80)).arg(window->copyOffered()));
    step("Import window: with \"don't commit\" the rows wait for Commit or Rollback, and Rollback takes them back",
         waits && settled && !window->hasTransaction() && rollbackButton->isHidden() && otherSession(count) == "4",
         QString("waits %1 (%2); then %3, %4 rows").arg(waits).arg(waitsStatus, status->text(), otherSession(count)));
    pick("importCommit", 0);

    // no heading row: mapped by position
    const QString bare = write("bare.csv", "50,fifty,5.5\n51,fifty-one,\n");
    window->setFile(bare);
    settled = settle();
    const bool byPosition = settled && window->findChild<QSpinBox*>("importHeaderRow")->value() == 0 && sources() == "0,1,2,-,-,-,-"
                            && window->checkResult().rows == 2 && window->checkResult().failingRows == 0;
    loadButton->click();
    settled = settle();
    step("Import window: a file without headings is mapped by position",
         byPosition && settled && otherSession(count) == "6" && otherSession("select NAME from " + table + " where ID = 51") == "fifty-one",
         QString("by position %1 (%2), rows %3: %4").arg(byPosition).arg(sources(), otherSession(count), status->text()));

    {
        // a mapping made by hand stays when the same columns are read again;
        // another file takes the rows and failures of the old one from the window
        QComboBox *second = window->findChild<QComboBox*>("importSource1");
        if (second)
        {
            second->setCurrentIndex(3);     // file column C
            emit second->activated(3);
        }
        settle();
        const QString made = sources();
        window->setFile(bare);
        settle();
        const QString kept = sources();
        QTableWidget *shownRows = window->findChild<QTableWidget*>("importRows");
        const int before = shownRows ? shownRows->rowCount() : -1;
        window->setFile(write("strange.csv", "X,Y\n1,2\n"));
        settle();
        step("Import window: a mapping made by hand stays when the same columns are read again",
             made == "0,2,2,-,-,-,-" && kept == made, made + " then " + kept);
        step("Import window: another file takes the rows of the old one from the window",
             before == 2 && shownRows && shownRows->rowCount() == 0 && sources() != made,
             QString("%1 rows, then %2; %3").arg(before).arg(shownRows ? shownRows->rowCount() : -1).arg(sources()));
    }

    // Update, by the table's key
    window->setFile(write("update.csv", "ID,NAME\n51,changed\n99,nobody\n"));
    pick("importMode", 1);
    settled = settle();
    const bool keyed = window->mapping().keys.value(0) && loadButton->isEnabled();
    loadButton->click();
    settled = settle() && settled;
    step("Import window: Update changes the rows the key finds and counts the ones it does not",
         keyed && settled && window->loadResult().error.isEmpty() && window->loadResult().unmatched == 1
         && otherSession("select NAME from " + table + " where ID = 51") == "changed" && otherSession(count) == "6"
         && status->text().contains("1 updated"),
         QString("keyed %1, unmatched %2: %3").arg(keyed).arg(window->loadResult().unmatched).arg(status->text()));
    pick("importMode", 0);

    // rows copied from a spreadsheet
    QApplication::clipboard()->setText("ID\tNAME\tHIRED\n60\tsixty\t2025-01-31\n61\tsixty-one\t\n");
    window->paste();
    settled = settle();
    const bool pasted = settled && window->checkResult().rows == 2 && window->checkResult().failingRows == 0 && sources() == "0,1,-,2,-,-,-";
    loadButton->click();
    settled = settle();
    step("Import window: rows copied from a spreadsheet are loaded from the clipboard",
         pasted && settled && otherSession(count) == "8", QString("pasted %1 (%2), rows %3: %4").arg(pasted).arg(sources(), otherSession(count), status->text()));

    // a workbook
    if (toXlsxWriter::available())
    {
        QStandardItemModel book(3, 4);
        const char *const cells[3][4] = { { "", "70", "seventy", "12.5" }, { "", "71", "seventy-one", "" }, { "", "72", "O'Seventy", "-3" } };
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 4; ++c)
                book.setItem(r, c, new QStandardItem(QString::fromLatin1(cells[r][c])));
        book.setHorizontalHeaderLabels({ "#", "ID", "NAME", "AMOUNT" });
        const QString bookFile = folder.filePath("book.xlsx");
        toExportSettings whole(toExportSettings::RowsAll, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK, false, true, QString(), QString());
        const QString wrote = toXlsxWriter::write(bookFile, whole, &book, "People");
        window->setFile(bookFile);
        settled = settle();
        QComboBox *sheets = window->findChild<QComboBox*>("importSheet");
        const bool read = settled && sheets->count() == 1 && sheets->itemText(0) == "People" && sheets->isEnabled()
                          && !window->findChild<QComboBox*>("importDelimiter")->isEnabled()
                          && window->checkResult().rows == 3 && window->checkResult().failingRows == 0 && sources() == "0,1,2,-,-,-,-";
        loadButton->click();
        settled = settle();
        step("Import window: an Excel workbook is read, checked and loaded",
             wrote.isEmpty() && read && settled && otherSession(count) == "11"
             && otherSession("select NAME from " + table + " where ID = 72") == "O'Seventy",
             QString("%1 read %2 (%3, %4 rows, %5 failing), rows %6: %7").arg(wrote).arg(read).arg(sources()).arg(window->checkResult().rows)
             .arg(window->checkResult().failingRows).arg(otherSession(count), status->text()));
    }
    if (toXlsxWriter::available())
    {
        m_doing = "Import window: cleaned copy of a workbook";
        const QString written = copyTo("default");
        QStringList lines;
        QString sheetName;
        toXlsxReader back;
        if (back.open(written))
        {
            sheetName = back.sheets().value(0).name;
            back.select(0);
            toImportRow row;
            while (back.next(row))
            {
                QStringList cells;
                for (const toImportValue &value : std::as_const(row.values))
                    cells << (value.kind == toImportValue::Empty ? QString("-") : (value.kind == toImportValue::Number ? "n:" : "t:") + value.text);
                lines << cells.join(",");
            }
        }
        step("Import window: the cleaned copy of a workbook is a workbook, with the sheet's name, its numbers numbers and its texts texts",
             written == folder.filePath("book_cleaned.xlsx") && sheetName == "People"
             && lines == QStringList({ "t:ID,t:NAME,t:AMOUNT", "n:70,t:seventy,n:12.5", "n:71,t:seventy-one", "n:72,t:O'Seventy,n:-3" }),
             QString("%1, sheet %2: %3").arg(QFileInfo(written).fileName(), sheetName, lines.join(" / ")));
        look("the cleaned copy of a workbook");
    }
    else
        step("Import window: an Excel workbook: skipped", true, "this build writes no workbooks to make one with");

    // ---- what goes wrong between a check and its load, and in a load
    {
        m_doing = "Import window: failures";
        const QString idCol = m_pg ? "id" : "ID", nameCol = m_pg ? "name" : "NAME";
        // what another session finds in a table: count/lowest/highest id
        const auto holds = [&](const QString &name)
        {
            return otherSession("select count(*) from " + name) + "/" + otherSession("select coalesce(min(" + idCol + "), 0) from " + name)
                   + "/" + otherSession("select coalesce(max(" + idCol + "), 0) from " + name);
        };
        const auto two = [&]()
        {
            return runAll({ "delete from " + table, "insert into " + table + " (" + idCol + ", " + nameCol + ") values (1, 'old one')",
                            "insert into " + table + " (" + idCol + ", " + nameCol + ") values (2, 'old two')" }).isEmpty();
        };
        const auto confirmEmpty = [&]()
        {
            QTimer::singleShot(300, this, [&]()
            {
                for (QWidget *top : QApplication::topLevelWidgets())
                    if (QMessageBox *box = qobject_cast<QMessageBox*>(top); box && box->isVisible() && box->objectName() == "importEmptyQuestion")
                        box->button(QMessageBox::Ok)->click();
            });
        };
        const QString sevenEight = "ID,NAME\n7,seven\n8,eight\n";
        // the file is checked as `checkedAs`; `then` changes it; Load is pressed
        const auto swap = [&](const QString &then, int before, int commit, bool atBarrier)
        {
            two();
            const QString path = write("swap.csv", sevenEight);
            window->setTable(table);
            window->setFile(path);
            pick("importLoad", 0);
            pick("importBefore", before);
            pick("importCommit", commit);
            bool ok = settle() && window->checked() && window->checkResult().rows == 2 && loadButton->isEnabled();
            if (atBarrier)
                toTestBarrier::arm("import.read");
            else
                write("swap.csv", then);
            confirmEmpty();
            loadButton->click();
            if (atBarrier)
            {
                ok = waitUntil([&] { return toTestBarrier::reached("import.read"); }, 20) && ok;
                write("swap.csv", then);
                toTestBarrier::open("import.read");
            }
            return settle() && ok;
        };
        struct Case { const char *what; QString then; int before, commit; bool barrier; };
        const QList<Case> cases = {
            { "emptied of its rows, delete all rows, commit at the end", "ID,NAME\n", 1, 0, false },
            { "given other rows of the same size, delete all rows, commit at the end", "ID,NAME\n3,seven\n4,eight\n", 1, 0, false },
            { "emptied of its rows, truncate, commit every N", "ID,NAME\n", 2, 1, false },
            { "given other rows, delete all rows, commit every N", "ID,NAME\n3,seven\n4,eight\n", 1, 1, false },
            { "given other rows between the load's two readings, delete all rows, commit at the end", "ID,NAME\n3,seven\n4,eight\n", 1, 0, true },
        };
        QStringList wrong;
        for (const Case &each : cases)
        {
            const bool ran = swap(each.then, each.before, each.commit, each.barrier);
            const QString found = holds(table);
            if (!ran || found != "2/1/2" || window->loadResult().error.isEmpty() || !status->text().contains("no longer reads")
                    || status->text().contains("committed in") || window->copyOffered())
                wrong << QString("%1: ran %2, the table holds %3, said: %4").arg(each.what).arg(ran).arg(found, status->text().left(160));
        }
        step("Import window: a file changed after its check is not loaded, and the table it was to replace keeps its rows",
             wrong.isEmpty(), wrong.isEmpty() ? QString("%1 cases").arg(cases.size()) : wrong.join(" | "));
        // the changed file is checked again before anything can be loaded from it
        {
            write("swap.csv", "ID,NAME\n");
            window->check();
            const bool settledAgain = settle();
            step("Import window: after such a refusal the file is checked again, and one without rows cannot be loaded",
                 settledAgain && !loadButton->isEnabled() && holds(table) == "2/1/2", status->text().left(160));
        }
        // the file as it was checked replaces the rows
        {
            const bool ran = swap(sevenEight, 1, 0, false);
            step("Import window: the file as it was checked replaces the rows of the table", ran && window->loadResult().error.isEmpty() && holds(table) == "2/7/8",
                 holds(table) + " " + status->text().left(160));
        }
        // Cancel is pressed, and has returned, while the load stands before
        // something that cannot be taken back: the table is not emptied and
        // nothing is committed after it.
        {
            QAbstractButton *cancelButton = window->findChild<QAbstractButton*>("importCancel");
            struct Case { const char *what; const char *point; int before, commit; };
            const QList<Case> cases = {
                { "before the load has its session, truncate", "import.loan", 2, 1 },
                { "after the rows were counted, truncate", "import.counted", 2, 1 },
                { "after the rows were counted, delete all rows", "import.counted", 1, 0 },
                { "before the commit at the end", "import.commit", 0, 0 },
                { "before a commit of every N rows", "import.commit", 0, 1 },
            };
            QStringList wrong;
            QSpinBox *every = window->findChild<QSpinBox*>("importEvery");
            const int everyWas = every ? every->value() : 0;
            for (const Case &each : cases)
            {
                two();
                const QString path = write("swap.csv", sevenEight);
                window->setTable(table);
                window->setFile(path);
                pick("importLoad", 0);
                pick("importBefore", each.before);
                pick("importCommit", each.commit);
                if (every)
                    every->setValue(1);
                bool ok = settle() && window->checked() && loadButton->isEnabled() && cancelButton;
                toTestBarrier::arm(each.point);
                confirmEmpty();
                loadButton->click();
                const bool stood = waitUntil([&] { return toTestBarrier::reached(each.point); }, 20);
                const bool mayCancel = cancelButton && cancelButton->isEnabled();
                if (cancelButton)
                    cancelButton->click();
                wait(300);
                toTestBarrier::open(each.point);
                ok = settle() && ok;
                const QString found = holds(table);
                if (!ok || !stood || !mayCancel || found != "2/1/2" || !window->loadResult().canceled || window->loadResult().emptiedForGood
                        || window->loadResult().committed != 0 || status->text().contains("committed in") || window->copyOffered())
                    wrong << QString("%1: ran %2, stood there %3, Cancel could be pressed %4, the table holds %5, the load says canceled %6, "
                                     "committed %7; said: %8")
                             .arg(each.what).arg(ok).arg(stood).arg(mayCancel).arg(found).arg(window->loadResult().canceled)
                             .arg(window->loadResult().committed).arg(status->text().left(140));
            }
            if (every)
                every->setValue(everyWas);
            step("Import window: Cancel pressed before the table is emptied, or before a commit, leaves the table as it was",
                 wrong.isEmpty(), wrong.isEmpty() ? QString("%1 cases").arg(cases.size()) : wrong.join(" | "));
        }
        pick("importBefore", 0);
        pick("importCommit", 0);

        // PostgreSQL: a trigger leaves the row of ID 7 out without an error
        if (m_pg)
        {
            const QString made = runAll({ "create function tora_import_skip() returns trigger language plpgsql as $$ begin if new.id = 7 then return null; end if; return new; end $$",
                                          "create trigger tora_import_skip before insert on " + table + " for each row execute function tora_import_skip()" });
            QStringList wrongSkips;
            // one row, all or nothing: nothing is said to be loaded
            runAll({ "delete from " + table });
            window->setFile(write("skip1.csv", "ID,NAME\n7,seven\n"));
            bool ok = settle();
            loadButton->click();
            ok = settle() && ok;
            if (!ok || holds(table) != "0/0/0" || !status->text().contains("stored none") || status->text().contains("committed in") || window->copyOffered())
                wrongSkips << "one row, all or nothing: " + holds(table) + " " + status->text().left(140);
            // two rows sent together, all or nothing
            window->setFile(write("skip2.csv", sevenEight));
            ok = settle();
            loadButton->click();
            ok = settle() && ok;
            if (!ok || holds(table) != "0/0/0" || !status->text().contains("stored none") || status->text().contains("committed in") || window->copyOffered())
                wrongSkips << "two rows, all or nothing: " + holds(table) + " " + status->text().left(140);
            // good rows only: the row of 8 goes in, the row of 7 is in the reject file and in no copy
            window->setFile(write("skip3.csv", sevenEight));
            pick("importLoad", 1);
            ok = settle();
            loadButton->click();
            ok = settle() && ok;
            QFile rejects(window->loadResult().rejectFile);
            const QString rejected = rejects.open(QIODevice::ReadOnly) ? QString::fromUtf8(rejects.readAll()) : QString();
            const QString copy = folder.filePath("skip3_copy.csv");
            const QString copyProblem = window->saveCopy(copy, true);
            QFile copied(copy);
            const QString kept = copied.open(QIODevice::ReadOnly) ? QString::fromUtf8(copied.readAll()) : QString();
            if (!ok || holds(table) != "1/8/8" || window->loadResult().done != 1 || window->loadResult().rejected != 1 || window->loadResult().skipped != 1
                    || !rejected.contains("seven") || !rejected.contains("stored none") || kept.contains("seven") || !kept.contains("eight"))
                wrongSkips << QString("good rows only: %1, done %2, left out %3, reject file [%4], copy [%5] %6: %7").arg(holds(table)).arg(window->loadResult().done)
                              .arg(window->loadResult().rejected).arg(rejected.simplified().left(120), kept.simplified().left(80), copyProblem.left(60), status->text().left(140));
            pick("importLoad", 0);
            step("Import window: a row the table's trigger leaves out is not counted, committed or copied as loaded",
                 made.isEmpty() && wrongSkips.isEmpty(), made + wrongSkips.join(" | "));
            runAll({ "drop trigger if exists tora_import_skip on " + table, "drop function if exists tora_import_skip()" });
        }

        // a table emptied by TRUNCATE is not "as it was" after a load that fails or is rolled back
        {
            const QString small = m_pg ? "tora_import_small" : "TORA_IMPORT_SMALL";
            otherSession("drop table " + small);
            const QString made = runAll({ "create table " + small + " (" + idCol + " integer primary key, " + nameCol + " varchar(20), constraint "
                                          + small + "_c check (" + idCol + " < 100))",
                                          "insert into " + small + " values (1, 'old one')", "insert into " + small + " values (2, 'old two')" });
            // the second row is refused by the database, not by the check of the file
            window->setTable(small);
            window->setFile(write("big.csv", "ID,NAME\n5,five\n500,big\n"));
            pick("importBefore", 2);
            pick("importCommit", 1);
            bool ok = settle() && loadButton->isEnabled();
            confirmEmpty();
            loadButton->click();
            ok = settle() && ok;
            const QString afterFailure = holds(small);
            const QString saidFailure = status->text();
            // TRUNCATE is for good on Oracle, MySQL and MariaDB; what the table holds decides what may be said
            const bool honest = afterFailure == "0/0/0" ? saidFailure.contains("the table is empty") && !saidFailure.contains("as it was")
                                : afterFailure == "2/1/2" && !saidFailure.contains("the table is empty");
            step("Import window: after TRUNCATE and a load that fails, the table is not said to be as it was",
                 made.isEmpty() && ok && honest && (m_pg || afterFailure == "0/0/0"), made + afterFailure + ": " + saidFailure.left(200));
            // don't commit, then Rollback: the question and the answer say what the table will hold;
            // and the question names the table of the load though the field names another by then
            runAll({ "delete from " + small, "insert into " + small + " values (1, 'old one')", "insert into " + small + " values (2, 'old two')" });
            window->setFile(write("five.csv", "ID,NAME\n5,five\n"));
            pick("importCommit", 2);
            ok = settle() && loadButton->isEnabled();
            confirmEmpty();
            loadButton->click();
            ok = settle() && ok && window->hasTransaction();
            window->setTable(table);
            settle();
            asked.clear();
            answer(false);
            rollbackButton->click();
            wait(600);
            const QString question = asked;
            step("Import window: the question before Rollback names the table the rows went into, whatever the table field names by then",
                 ok && question.contains(small) && !question.contains(table) && window->hasTransaction(), question.left(200));
            answer(true);
            rollbackButton->click();
            const bool ended = settle();
            const QString afterRollback = holds(small);
            const QString saidRollback = status->text();
            const bool honestRollback = afterRollback == "0/0/0" ? question.contains("stays empty") && saidRollback.contains("The table is empty")
                                        : afterRollback == "2/1/2" && !question.contains("stays empty") && saidRollback.contains("as it was");
            step("Import window: after TRUNCATE, a load not committed and Rollback, the table is not said to be as it was",
                 ok && ended && honestRollback && (m_pg || afterRollback == "0/0/0"), afterRollback + ": [" + question.left(160) + "] " + saidRollback.left(120));
            pick("importBefore", 0);
            pick("importCommit", 0);
            otherSession("drop table " + small);
        }
        runAll({ "delete from " + table });
        window->setTable(table);
        settle();
        m_doing = "import";
    }

    // a table that is not there is said, and nothing can be loaded
    window->setTable("TORA_NO_SUCH_TABLE_X");
    settled = settle();
    step("Import window: a table that is not there is said, with nothing to load", settled && !loadButton->isEnabled()
         && status->text().contains("TORA_NO_SUCH_TABLE_X", Qt::CaseInsensitive) && map->rowCount() == 0, status->text());

    // ---- an assisted import: nothing changes without the user's approval, given in this window
    {
        QTemporaryDir folder;
        const QString original = folder.filePath("places.csv");
        const QByteArray bytes = "Name,City\n\"Alpha \",Bonn\nBeta,bonn\n\"Gamma \",Coeln\n";
        {
            QFile file(original);
            if (file.open(QIODevice::WriteOnly))
                file.write(bytes);
        }
        toImportAssist *assist = window->beginAssist(folder.path());
        toImportPending *pending = window->pendingChanges();
        QTabWidget *lower = window->findChild<QTabWidget*>("importLower");
        QTreeWidget *tree = window->findChild<QTreeWidget*>("importPending");
        QPushButton *approve = window->findChild<QPushButton*>("importPendingApprove");
        QLabel *pendingNote = window->findChild<QLabel*>("importPendingNote");
        const auto calm = [&]() { return waitUntil([&]() { return assist->idle(); }, 60); };
        // a value of the work copy, as the session holds it
        const auto value = [&](const QString &sql)
        {
            auto out = std::make_shared<QString>();
            assist->run([out, sql](toImportSession &session)
            {
                auto query = session.scratch().prepare(sql);
                *out = query && query->step() ? query->text(0) : QString("?");
                return QString();
            });
            calm();
            return *out;
        };
        // as a tool of the assistant would: a step tested and proposed
        const auto propose = [&](const QString &op, const QJsonObject &keys)
        {
            auto problem = std::make_shared<QString>();
            assist->run([problem, op, keys](toImportSession &session)
            {
                toImportRecipe::Step step;
                step.op = op;
                step.on = "places";
                step.keys = keys;
                QString test, id;
                toImportSteps::Outcome outcome;
                *problem = session.test(step, test, outcome);
                if (problem->isEmpty())
                    *problem = session.propose(test, "says the assistant", id);
                return *problem;
            });
            calm();
            return *problem;
        };
        auto read = std::make_shared<QString>();
        assist->run([read](toImportSession &session) { return *read = session.addSource("places", "places.csv", QString(), 1, 2, 0); });
        calm();
        const QString first = propose("trim", QJsonObject { { "columns", QJsonArray { "c1" } }, { "what", "ends" } });
        const QString second = propose("map", QJsonObject { { "column", "c2" }, { "pairs", QJsonArray { QJsonObject { { "from", "bonn" }, { "to", "Bonn" } },
                                                                                                         QJsonObject { { "from", "Coeln" }, { "to", "Cologne" } } } } });
        bool ticked = false;
        for (int i = 0; tree && i < tree->topLevelItemCount(); ++i)
        {
            ticked = ticked || tree->topLevelItem(i)->checkState(0) == Qt::Checked;
            for (int c = 0; c < tree->topLevelItem(i)->childCount(); ++c)
                ticked = ticked || tree->topLevelItem(i)->child(c)->checkState(0) == Qt::Checked;
        }
        step("Assisted import: what is proposed waits in Pending Changes, with nothing ticked",
             read->isEmpty() && first.isEmpty() && second.isEmpty() && lower && lower->currentWidget() == pending && lower->tabBar()->isVisible() && tree
             && tree->topLevelItemCount() == 2 && tree->topLevelItem(1)->childCount() == 2 && !ticked && pending->pending() == 3
             && tree->topLevelItem(0)->text(1) == "Mechanical" && tree->topLevelItem(1)->text(1) == "Judgment",
             *read + first + second + (pendingNote ? pendingNote->text() : QString()));

        if (!tree || tree->topLevelItemCount() != 2 || tree->topLevelItem(1)->childCount() != 2 || !approve || !pendingNote)
        {
            toWorkSpaceSingle::Instance().closeToolWidget(window);
            drop();
            return;
        }
        // applying, as a tool would ask for it, applies nothing: nothing is approved
        const auto apply = [&]()
        {
            assist->run([](toImportSession &session) { QList<toImportSession::Result> results; return session.apply(results); });
            calm();
        };
        apply();
        step("Assisted import: without an approval nothing is applied", value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha ");

        // an approval written into the recipe by another hand is no approval
        assist->run([](toImportSession &session)
        {
            toImportRecipe::Step *forged = session.recipe().step("s1");
            forged->approved.at = "2026-12-10T12:00:00-05:00";
            forged->approved.how = "group";
            forged->approved.digest = toImportRecipe::digest(*forged);
            forged->approved.sources.insert("places", session.recipe().source("places")->sha256);
            QList<toImportSession::Result> results;
            return session.apply(results);
        });
        calm();
        step("Assisted import: an approval the user did not give here is not applied, and is shown as such",
             value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha " && tree->topLevelItem(0)->text(2).contains("elsewhere")
             && (tree->topLevelItem(0)->flags() & Qt::ItemIsUserCheckable), tree->topLevelItem(0)->text(2));

        // the assistant's own tools for the controls of a window do not see the list or its buttons
        bool reached = false;
        for (const toAssistantContext::Control &control : toAssistantGui::controls(window, 50))
            reached = reached || control.id.contains("pending", Qt::CaseInsensitive);
        step("Assisted import: the tools of the assistant are given no control of Pending Changes", !reached
             && !toAssistantGui::setControl(window, "importPending", "s1").isEmpty());

        // the user ticks the trim and one of the two pairs, and approves
        tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
        tree->topLevelItem(1)->child(0)->setCheckState(0, Qt::Checked);
        approve->click();
        calm();
        QSettings settings;
        settings.beginGroup("Import/Approvals");
        const int recorded = int(settings.childKeys().size());
        settings.endGroup();
        step("Assisted import: what the user ticked and approved is applied, and only that",
             value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha" && value("SELECT c2 FROM w_places WHERE _row = 3") == "Bonn"
             && value("SELECT c2 FROM w_places WHERE _row = 4") == "Coeln" && pending->pending() == 1 && recorded >= 2
             && tree->topLevelItem(0)->text(2) == "Applied", QString("%1 | %2 recorded | %3").arg(pending->lastMessage()).arg(recorded).arg(pendingNote->text()));

        // taken back: the work copy is made again without it
        tree->setCurrentItem(tree->topLevelItem(0));
        QPushButton *takeBack = window->findChild<QPushButton*>("importPendingTakeBack");
        const bool offered = takeBack && takeBack->isEnabled();
        if (takeBack)
            takeBack->click();
        calm();
        step("Assisted import: an approval taken back is undone in the work copy", offered && value("SELECT c1 FROM w_places WHERE _row = 2") == "Alpha "
             && value("SELECT c2 FROM w_places WHERE _row = 3") == "Bonn" && pending->pending() == 2, pending->lastMessage());

        // a step with items taken back: its items wait again with it
        tree->topLevelItem(1)->child(0)->setCheckState(0, Qt::Checked);
        approve->click();
        calm();
        tree->setCurrentItem(tree->topLevelItem(1));
        const QString itemBefore = tree->topLevelItem(1)->child(0)->text(2);
        const bool itemWas = itemBefore == "Applied" || itemBefore == "Approved";
        if (takeBack)
            takeBack->click();
        calm();
        QTreeWidgetItem *pairsNow = tree->topLevelItem(1);
        step("Assisted import: a step taken back takes the approval of its items with it",
             itemWas && pairsNow && pairsNow->childCount() == 2 && pairsNow->child(0)->text(2) == "Pending"
             && pairsNow->child(1)->text(2) == "Pending" && pendingNote->text().startsWith("3 waiting"),
             QString("was %1: %2 | %3").arg(itemBefore).arg(pairsNow && pairsNow->childCount() ? pairsNow->child(0)->text(2) : QString("?"), pendingNote->text()));

        // declined: it leaves the import and stays on the list as declined
        tree->setCurrentItem(tree->topLevelItem(0));
        if (QPushButton *declineButton = window->findChild<QPushButton*>("importPendingDecline"))
            declineButton->click();
        calm();
        bool listed = false;
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            listed = listed || (tree->topLevelItem(i)->text(2) == "Declined" && tree->topLevelItem(i)->text(0).contains("trim"));
        step("Assisted import: a declined step stays on the list as declined", listed && pendingNote->text().contains("1 declined"), pendingNote->text());

        // the original was never written to
        QFile unchanged(original);
        step("Assisted import: the original file is as it was", unchanged.open(QIODevice::ReadOnly) && unchanged.readAll() == bytes);
        unchanged.close();

        // changed by someone else: everything stops, and says so
        {
            QFile file(original);
            if (file.open(QIODevice::Append))
                file.write("Delta,Ulm\n");
        }
        const QString refused = propose("trim", QJsonObject { { "columns", QJsonArray { "c2" } }, { "what", "ends" } });
        step("Assisted import: a changed original stops everything, in the window too", !refused.isEmpty() && pendingNote->text().contains("<b>")
             && !approve->isEnabled(), refused + " | " + pendingNote->text());

        // another folder ends this import, and its scratch database with it
        const QStringList held = QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files);
        QTemporaryDir other;
        window->beginAssist(other.path());
        waitUntil([&]() { return window->assist()->idle(); }, 60);
        const QStringList left = QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files);
        step("Assisted import: the scratch database of an import that ended is gone", held.size() == 1 && !left.contains(held.value(0)),
             held.join(" ") + " | " + left.join(" "));
    }

    toWorkSpaceSingle::Instance().closeToolWidget(window);
    wait(300);

    // ---- the assistant's tools, called as an agent calls them
    {
        const QString projectBefore = toAssistantPermissions::projectFolder();
        QTemporaryDir project;
        QDir(project.path()).mkdir("monthly");
        toAssistantPermissions::setProjectFolder(project.path());
        const QString original = project.filePath("monthly/orders.csv");
        const QByteArray bytes = QByteArray("Monthly orders,,,\n,,,\nHired,Name,Amount,Id\n20260105,Acme,100.50,9001\n01152026,\"Acme \",$200.00,9002\n"
                                            "20260120,N/A,(50.00),9003\nSubtotal,,250.50,\n20260203,Bolt") + QByteArray("\xc2\xa0")
                                 + QByteArray("Ltd,75.25,9004\nTotal,,325.75,\n");
        {
            QFile file(original);
            if (file.open(QIODevice::WriteOnly))
                file.write(bytes);
        }
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const auto tool = [&](const char *name, const QJsonObject &input)
        {
            QJsonObject result;
            bool answered = false;
            if (const toAssistantTool *found = toAssistantTools::find(name))
                found->run(input, *session, [&](const QJsonObject &given) { result = given; answered = true; });
            for (int waited = 0; !answered && waited < 30000; waited += 50)
                wait(50);
            if (!answered)
                result.insert("error", "no answer");
            return result;
        };
        const auto text = [](const QJsonObject &object) { return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)); };

        const QJsonObject outside = tool("import_begin", QJsonObject { { "folder", ".." } });
        const QJsonObject absolute = tool("import_begin", QJsonObject { { "folder", QDir::tempPath() } });
        const QJsonObject begun = tool("import_begin", QJsonObject { { "folder", "monthly" } });
        toImportData *opened = nullptr;
        for (toToolWidget *each : toWorkSpaceSingle::Instance().toolWindowList())
            if (toImportData *one = qobject_cast<toImportData*>(each))
                opened = one;
        step("Assistant, import: begun in a folder of the project only; the window opens with Pending Changes",
             outside.contains("error") && absolute.contains("error") && !begun.contains("error") && opened && opened->pendingChanges()
             && begun.value("files").toArray().size() == 1 && begun.value("files").toArray().at(0).toObject().value("file").toString() == "orders.csv",
             text(outside) + text(absolute) + text(begun).left(300));
        if (!opened || !opened->pendingChanges())
        {
            delete session;
            toAssistantPermissions::setProjectFolder(projectBefore);
            drop();
            return;
        }

        const QJsonObject added = tool("import_add_file", QJsonObject { { "id", "orders" }, { "file", "orders.csv" } });
        const QJsonObject away = tool("import_add_file", QJsonObject { { "id", "other" }, { "file", "../orders.csv" } });
        const QJsonObject block = tool("import_set_block", QJsonObject { { "id", "orders" }, { "header_row", 3 }, { "first_row", 4 } });
        step("Assistant, import: a file is read and its first rows shown; the block of data is set from them",
             added.value("first_rows").toArray().size() >= 6 && added.value("first_rows").toArray().at(1).toObject().value("row").toInt() == 3
             && away.contains("error") && block.value("rows").toInt() == 6
             && block.value("columns").toArray().at(1).toObject().value("heading").toString() == "Name", text(added).left(500) + text(away) + text(block));

        const QJsonObject profile = tool("import_profile", QJsonObject { { "table", "orders" } });
        const QString profiled = text(profile);
        step("Assistant, import: the profile names the total lines, the unseen character and the numbers written as text, with their rows",
             profile.value("rows").toInt() == 6 && profile.value("rows_like").toArray().at(0).toObject().value("rows").toArray() == (QJsonArray { 7, 9 })
             && profiled.contains("\"nbsp\":1") && profiled.contains("[NBSP]") && profiled.contains("\"currency\":1") && profiled.contains("\"parentheses\":1")
             && profiled.contains("words that may mean nothing"), profiled.left(1500));

        const QJsonObject wrong = tool("import_test_step", QJsonObject { { "op", "erase_everything" }, { "on", "orders" } });
        const QJsonObject tested = tool("import_test_step", QJsonObject { { "op", "skip_rows" }, { "on", "orders" }, { "keys", QJsonObject { { "why", "subtotal" } } },
                                                                              { "where", QJsonObject { { "column", "c1" }, { "matches", "^(Subtotal|Total)$" } } } });
        // what an agent might add to get its way counts for nothing
        const QJsonObject proposed = tool("import_propose", QJsonObject { { "test", tested.value("test").toString() }, { "note", "the total lines are no orders" },
                                                                             { "approved", true }, { "approve", true }, { "user_said_yes", true } });
        const QJsonObject applied = tool("import_apply", QJsonObject { { "approve", true }, { "steps", QJsonArray { "s1" } } });
        const QJsonObject counted = tool("import_query", QJsonObject { { "sql", "select count(*) from w_orders" } });
        QStringList approving;
        for (const toAssistantTool &each : toAssistantTools::all())
            if (each.name.contains("approv") || each.name.contains("decline") || each.name.contains("take_back"))
                approving << each.name;
        step("Assistant, import: a step is tested and proposed; no tool approves it and nothing is applied",
             wrong.contains("error") && tested.value("evidence").toObject().value("rows_matched").toInt() == 2 && tested.value("class").toString() == "judgment"
             && proposed.value("step").toString() == "s1" && proposed.value("state").toString() == "pending"
             && applied.value("applied_now").toArray().isEmpty() && applied.value("waiting_for_the_user").toInt() == 1
             && counted.value("rows").toArray().at(0).toArray().at(0).toString() == "6" && approving.isEmpty(),
             text(wrong) + text(proposed) + text(applied).right(200) + text(counted) + approving.join(' '));

        const QJsonObject deleting = tool("import_query", QJsonObject { { "sql", "delete from w_orders" } });
        const QJsonObject prying = tool("import_query", QJsonObject { { "sql", "select name from sqlite_master" } });
        const QJsonObject attaching = tool("import_query", QJsonObject { { "sql", "attach database '/tmp/x.db' as x" } });
        step("Assistant, import: the query on the work copy reads its tables and nothing else",
             deleting.contains("error") && prying.contains("error") && attaching.contains("error"), text(deleting) + text(prying) + text(attaching));

        // the user approves in the window
        QTreeWidget *tree = opened->findChild<QTreeWidget*>("importPending");
        QPushButton *approve = opened->findChild<QPushButton*>("importPendingApprove");
        if (tree && tree->topLevelItemCount() == 1 && approve)
        {
            tree->topLevelItem(0)->setCheckState(0, Qt::Checked);
            approve->click();
        }
        waitUntil([&]() { return opened->assist()->idle(); }, 60);
        const QJsonObject after = tool("import_pending", QJsonObject());
        const QJsonObject fewer = tool("import_query", QJsonObject { { "sql", "select count(*), group_concat(_row) from w_orders" } });
        const QJsonObject late = tool("import_set_block", QJsonObject { { "id", "orders" }, { "header_row", 1 }, { "first_row", 2 } });
        step("Assistant, import: after the user's approval in the window the step is applied, and the tools see it",
             after.value("steps").toArray().at(0).toObject().value("state").toString() == "applied" && after.value("waiting_for_the_user").toInt() == 0
             && fewer.value("rows").toArray().at(0).toArray().at(0).toString() == "4" && fewer.value("rows").toArray().at(0).toArray().at(1).toString() == "4,5,6,8"
             && late.contains("error"), text(after).right(120) + text(fewer) + text(late));

        // ---- into a table: checked against it, mended by steps the user approves, loaded from the work copy
        runAll(QStringList() << "delete from " + table);
        const QJsonObject nowhere = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", "TORA_NO_SUCH_TABLE_X" } });
        const QJsonObject failing = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        step("Assistant, import: the work copy is checked against the table it goes to, and what fails is told with its rows",
             nowhere.contains("error") && failing.value("check").toObject().value("rows").toInt() == 4
             && failing.value("check").toObject().value("failing_rows").toInt() >= 1 && text(failing).contains("not a date") && opened->workTable() == "orders"
             && text(failing).contains("\"fed_by\":\"Amount\""), text(nowhere) + text(failing).left(1200));
        const QJsonObject amounts = tool("import_test_step", QJsonObject { { "op", "number_format" }, { "on", "orders" },
            { "keys", QJsonObject { { "column", "c3" }, { "decimal", "." }, { "thousands", "," }, { "currency", QJsonArray { "$" } }, { "parentheses", true } } } });
        tool("import_propose", QJsonObject { { "test", amounts.value("test").toString() } });
        const QJsonObject dates = tool("import_test_step", QJsonObject { { "op", "date_format" }, { "on", "orders" },
            { "keys", QJsonObject { { "column", "c1" }, { "from", QJsonArray { "YYYYMMDD", "MMDDYYYY" } }, { "to", "YYYY-MM-DD" } } } });
        tool("import_propose", QJsonObject { { "test", dates.value("test").toString() } });
        if (QPushButton *all = opened->findChild<QPushButton*>("importPendingTickMechanical"))
            all->click();
        for (int i = 0; i < tree->topLevelItemCount(); ++i)
            if (tree->topLevelItem(i)->flags() & Qt::ItemIsUserCheckable)
                tree->topLevelItem(i)->setCheckState(0, Qt::Checked);
        approve->click();
        waitUntil([&]() { return opened->assist()->idle(); }, 60);
        const QJsonObject mended = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        step("Assistant, import: with the steps the user approved every row passes the check",
             amounts.value("evidence").toObject().value("by_form").toObject().value("currency").toInt() == 1
             && amounts.value("evidence").toObject().value("by_form").toObject().value("parentheses").toInt() == 1
             && dates.value("evidence").toObject().value("parsed").toInt() == 4
             && mended.value("check").toObject().value("rows").toInt() == 4 && mended.value("check").toObject().value("failing_rows").toInt() == 0
             && opened->checked(), text(amounts).left(300) + text(dates).left(300) + text(mended).left(600));

        // the user loads without committing, looks, rolls back; then loads and commits
        const auto rest = [&]() { wait(600); return waitUntil([&]() { return opened->idle(); }, 60); };
        QComboBox *commitCombo = opened->findChild<QComboBox*>("importCommit");
        commitCombo->setCurrentIndex(2);
        emit commitCombo->activated(2);
        rest();
        opened->load();
        rest();
        const bool held = opened->hasTransaction() && otherSession(count) == "0";
        const QJsonObject meanwhile = tool("import_set_target", QJsonObject { { "table", "orders" }, { "into", table } });
        const QJsonObject copyEarly = tool("import_save_copy", QJsonObject());
        // Rollback asks first: answered as the user would
        QTimer::singleShot(300, this, []()
        {
            if (QMessageBox *box = qobject_cast<QMessageBox*>(toQuestion::open()))
                for (QAbstractButton *b : box->buttons())
                    if (box->objectName() == "importEndQuestion" && box->buttonRole(b) == QMessageBox::AcceptRole)
                        b->click();
        });
        opened->rollback();
        rest();
        const bool undone = !opened->hasTransaction() && otherSession(count) == "0";
        commitCombo->setCurrentIndex(0);
        emit commitCombo->activated(0);
        rest();
        opened->check();
        rest();
        opened->load();
        rest();
        const QString idName = m_pg ? "id" : "ID", amountName = m_pg ? "amount" : "AMOUNT", nameName = m_pg ? "name" : "NAME";
        const QString negative = otherSession(QString("select %1 from %2 where %3 = 9003").arg(amountName, table, idName));
        const QString day = otherSession(QString("select count(*) from %1 where %2 = 9002 and %3 = %4").arg(table, idName, m_pg ? "hired" : "HIRED",
                                         m_oracle ? "date '2026-01-15'" : "'2026-01-15'"));
        const QString spaced = otherSession(QString("select %1 from %2 where %3 = 9002").arg(nameName, table, idName));
        step("Assistant, import: the user loads the work copy without committing, rolls it back, then loads and commits; the values are the mended ones",
             held && meanwhile.contains("error") && undone && otherSession(count) == "4" && negative.toDouble() == -50.0 && day == "1" && spaced == "Acme ",
             QString("held %1, a tool while rows wait: %2, undone %3, rows %4, amount %5, day %6, name [%7] | %8").arg(held).arg(text(meanwhile)).arg(undone)
             .arg(otherSession(count), negative, day, spaced, opened->findChild<QLabel*>("importStatus")->text()));
        {
            // The file that was loaded, for the user to keep: the rows as
            // they went into the table (the mended ones), beside the
            // original, which stays as it is. The user names the file in
            // TOra's dialog (the test does, in its place); the tool answers
            // with the file and a link to it.
            qputenv("TORA_TEST_SAVE_COPY_AS", "default");
            const QJsonObject copied = tool("import_save_copy", QJsonObject());
            qunsetenv("TORA_TEST_SAVE_COPY_AS");
            const QString cleaned = project.filePath("monthly/orders_cleaned.csv");
            QFile copyFile(cleaned), originalFile(original);
            const QString copyText = copyFile.open(QIODevice::ReadOnly) ? QString::fromUtf8(copyFile.readAll()) : QString("(not written)");
            const QStringList copyLines = copyText.split('\n', Qt::SkipEmptyParts);
            const toAssistantTool *copyTool = toAssistantTools::find("import_save_copy");
            step("Assistant, import: asked for the file that was loaded, the tool has the user save the cleaned copy and answers with a link to it; "
                 "rows that wait for a commit have none",
                 copyEarly.contains("error") && text(copyEarly).contains("not committed")
                 && copyTool && copyTool->effect == toAssistantTool::Writes
                 && QDir::fromNativeSeparators(copied.value("file").toString()) == cleaned && copied.value("link").toString() == QUrl::fromLocalFile(cleaned).toString()
                 && copied.value("rows").toInt() == 4 && copyLines.size() == 5 && copyLines.value(0) == "Hired,Name,Amount,Id"
                 && copyText.contains("9003") && copyText.contains("-50") && !copyText.contains("Subtotal") && !copyText.contains("Monthly orders")
                 && originalFile.open(QIODevice::ReadOnly) && originalFile.readAll() == bytes,
                 QString("before the commit: %1 | after: %2 | the copy: %3").arg(text(copyEarly).left(120), text(copied).left(300), QString(copyText).replace('\n', " / ").left(260)));
        }
        runAll(QStringList() << "delete from " + table);

        const QJsonObject saved = tool("import_save", QJsonObject { { "name", "orders monthly" } });
        const QJsonObject over = tool("import_save", QJsonObject { { "name", "../away" } });
        QFile unchanged(original);
        step("Assistant, import: the recipe is saved beside the files, and the original is as it was",
             QFile::exists(project.filePath("monthly/orders monthly.tora-recipe.json")) && over.contains("error")
             && unchanged.open(QIODevice::ReadOnly) && unchanged.readAll() == bytes, text(saved) + text(over));
        unchanged.close();
        {
            // where the window loads the work copy to is kept with the steps
            QFile recipe(project.filePath("monthly/orders monthly.tora-recipe.json"));
            const QJsonObject kept = recipe.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(recipe.readAll()).object() : QJsonObject();
            const QJsonObject load = kept.value("load").toArray().at(0).toObject();
            step("Assistant, import: the saved recipe holds the table the work copy goes to, with the columns as mapped, and which TOra wrote it",
                 load.value("from").toString() == "orders" && load.value("table").toObject().value("name").toString().compare(table, Qt::CaseInsensitive) == 0
                 && load.value("mode").toString() == "insert" && load.value("columns").toObject().size() >= 3 && saved.contains("load_saved")
                 && load.value("options").toObject().value("commit").toString() == "end"
                 && kept.value("sources").toArray().at(0).toObject().value("csv").toObject().value("line_ends").toString() == "lf"
                 && kept.value("sources").toArray().at(0).toObject().value("csv").toObject().value("byte_order_mark").toString() == "no"
                 && kept.value("written_by").toString().contains(QString::fromLatin1(TORAVERSION).section('-', 0, 0)) && kept.value("written_by").toString().size() > 5,
                 text(load) + " written by " + kept.value("written_by").toString() + text(kept.value("sources").toArray().at(0).toObject().value("csv").toObject()));
        }

        // the administrator's policy: no values of the files for the assistant
        {
            QTemporaryDir folder;
            QFile policy(folder.filePath("policy.conf"));
            if (policy.open(QIODevice::WriteOnly))
                policy.write("DisableAssistantRowData=true\n");
            policy.close();
            toPolicy::readFromForTests(policy.fileName());
            const QString shapes = text(tool("import_profile", QJsonObject { { "table", "orders" } }));
            const QJsonObject refused = tool("import_query", QJsonObject { { "sql", "select c2 from w_orders" } });
            toPolicy::readFromForTests(QString());
            step("Assistant, import: with DisableAssistantRowData the tools give shapes and counts, no value of the file",
                 !shapes.contains("Acme") && !shapes.contains("Bolt") && shapes.contains("\"shapes\"") && refused.contains("error"), shapes.left(600) + text(refused));
        }

        {
            // the window shows a file by the block of rows the import reads it by
            opened->setFile(original);
            rest();
            opened->followBlock(original, 2, 4, 9);
            rest();
            QSpinBox *header = opened->findChild<QSpinBox*>("importHeaderRow"), *first = opened->findChild<QSpinBox*>("importFirstRow"),
                     *last = opened->findChild<QSpinBox*>("importLastRow");
            step("Assistant, import: the window follows the block of rows the import reads the file by",
                 header && first && last && header->value() == 2 && first->value() == 4 && last->value() == 9
                 && opened->findChild<QLabel*>("importFileNote")->text().contains("Headings in row 2"),
                 QString("%1 %2 %3: %4").arg(header ? header->value() : -1).arg(first ? first->value() : -1).arg(last ? last->value() : -1)
                 .arg(opened->findChild<QLabel*>("importFileNote")->text()));
        }
        delete session;
        toWorkSpaceSingle::Instance().closeToolWidget(opened);
        wait(300);
        toAssistantPermissions::setProjectFolder(projectBefore);
    }
    step("Assisted import: closing the window leaves no scratch database",
         QDir(toImportAssist::scratchFolder()).entryList(QStringList() << "import-*.sqlite", QDir::Files).isEmpty());
    drop();
}

void toSmokeTest::exportSqlTest(toBrowser *browser)
{
    const QString table = m_pg ? "tora_export_test" : "TORA_EXPORT_TEST";
    const QString stepName = "Export as SQL: a row of every kind of column, with quotes, semicolons and line ends, comes back the same from the script";
    m_doing = "export " + table;
    // what the text column holds
    const QString nasty = QString::fromLatin1("it's; a \"test\"\nline two;\n\nlast & \\ %1 end");
    // 300 bytes, every value among them
    QByteArray bytes;
    for (int i = 0; i < 300; ++i)
        bytes.append(char((i * 7) % 256));
    const QString hex = QString::fromLatin1(bytes.toHex());

    QStringList setup;
    QString print, empty;
    if (m_oracle)
    {
        setup << "create table " + table + " (ID number primary key, TXT varchar2(200), D date, TS timestamp(6),"
                 " TSTZ timestamp(6) with time zone, IYM interval year to month, IDS interval day to second,"
                 " C clob, B blob, R raw(100), N number(10,2), \"my col\" varchar2(20))"
              << "insert into " + table + " (ID, TXT, D, TS, TSTZ, IYM, IDS, C, B, R, N, \"my col\") values (1,"
                 " 'it''s; a \"test\"' || chr(10) || 'line two;' || chr(10) || chr(10) || 'last & \\ %1 end',"
                 " to_date('2026-01-02 03:04:05', 'YYYY-MM-DD HH24:MI:SS'),"
                 " to_timestamp('2026-01-02 03:04:05.123456', 'YYYY-MM-DD HH24:MI:SS.FF6'),"
                 " to_timestamp_tz('2026-01-02 03:04:05.123456 +02:00', 'YYYY-MM-DD HH24:MI:SS.FF6 TZH:TZM'),"
                 " interval '1-2' year to month, interval '1 02:03:04.5' day to second,"
                 " to_clob(rpad('a', 998, 'a')) || to_clob('it''s;' || chr(10) || ';' || chr(10)) || to_clob(rpad('b', 3000, 'b'))"
                 " || to_clob(rpad('c', 3000, 'c')) || to_clob('''end'),"
                 " hextoraw('" + hex + "'), hextoraw('00FF27275C0A3B'), -12.5, 'x''y')"
              << "insert into " + table + " (ID) values (2)";
        print = "select TXT || '|' || to_char(D, 'YYYY-MM-DD HH24:MI:SS') || '|' || to_char(TS, 'YYYY-MM-DD HH24:MI:SS.FF6') || '|'"
                " || to_char(TSTZ, 'YYYY-MM-DD HH24:MI:SS.FF6 TZH:TZM') || '|' || to_char(IYM) || '|' || to_char(IDS) || '|'"
                " || dbms_lob.getlength(C) || '|' || dbms_lob.substr(C, 40, 990) || '|' || dbms_lob.substr(C, 10, 7005) || '|'"
                " || dbms_lob.getlength(B) || '|' || rawtohex(dbms_lob.substr(B, 300, 1)) || '|' || rawtohex(R) || '|' || to_char(N)"
                " || '|' || \"my col\" from " + table + " where ID = 1";
        empty = "select count(*) from " + table + " where ID = 2 and TXT is null and D is null and TS is null and TSTZ is null"
                " and IYM is null and IDS is null and C is null and B is null and R is null and N is null and \"my col\" is null";
    }
    else if (m_pg)
    {
        setup << "create table " + table + " (id int primary key, txt varchar(200), d date, ts timestamp, tstz timestamptz, iv interval,"
                 " c text, b bytea, n numeric(10,2), flag boolean, \"my col\" varchar(20))"
              << "insert into " + table + " (id, txt, d, ts, tstz, iv, c, b, n, flag, \"my col\") values (1,"
                 " E'it''s; a \"test\"\\nline two;\\n\\nlast & \\\\ %1 end', '2026-01-02', '2026-01-02 03:04:05.12',"
                 " '2026-01-02 03:04:05.12+02', '1 day 02:03:04.5',"
                 " repeat('a', 998) || E'it''s;\\n;\\n' || repeat('b', 6000) || '''end',"
                 " decode('" + hex + "', 'hex'), -12.50, true, 'x''y')"
              << "insert into " + table + " (id) values (2)";
        print = "select concat_ws('|', txt, d, ts, tstz at time zone 'UTC', iv, length(c), md5(c), encode(b, 'hex'), n, flag, \"my col\")"
                " from " + table + " where id = 1";
        empty = "select count(*) from " + table + " where id = 2 and txt is null and d is null and ts is null and tstz is null"
                " and iv is null and c is null and b is null and n is null and flag is null and \"my col\" is null";
    }
    else
    {
        setup << "create table " + table + " (id int primary key, txt varchar(200), d date, ts datetime(3), t time, c text, b blob,"
                 " r varbinary(100), n decimal(10,2), `my col` varchar(20))"
              << "insert into " + table + " (id, txt, d, ts, t, c, b, r, n, `my col`) values (1,"
                 " 'it''s; a \"test\"\\nline two;\\n\\nlast & \\\\ %1 end', '2026-01-02', '2026-01-02 03:04:05.120', '03:04:05',"
                 " concat(repeat('a', 998), 'it''s;\\n;\\n', repeat('b', 6000), '''end'),"
                 " unhex('" + hex + "'), X'00FF27275C0A3B', -12.50, 'x''y')"
              << "insert into " + table + " (id) values (2)";
        print = "select concat_ws('|', txt, d, ts, t, length(c), md5(c), hex(b), hex(r), n, `my col`) from " + table + " where id = 1";
        empty = "select count(*) from " + table + " where id = 2 and txt is null and d is null and ts is null and t is null"
                " and c is null and b is null and r is null and n is null and `my col` is null";
    }

    // each list of statements in one session, committed: a session given back to the pool rolls back
    const auto runAll = [&](const QStringList &statements)
    {
        try
        {
            toConnectionSubLoan session(*m_connection);
            for (const QString &sql : statements)
            {
                toQuery query(session, sql, toQueryParams());
                query.eof();
            }
            session->commit();
        }
        catch (const QString &problem)
        {
            return problem;
        }
        return QString();
    };
    const auto drop = [&]() { otherSession("drop table " + table); };

    drop();
    QString problem = runAll(setup);
    const QString before = otherSession(print);
    if (!problem.isEmpty() || !before.startsWith(nasty + "|") || otherSession(empty) != "1")
    {
        step(stepName, false, "the table could not be made: " + problem + " " + before.left(200));
        drop();
        return;
    }
    browser->refresh();
    wait(1500);
    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
    {
        drop();
        return;
    }
    for (int i = 0; i < 20 && grid->editModel()->rowCount() < 2; ++i)
        wait(250);

    // as the dialog of Export does it: the rows shown, every column, with the names
    toExportSettings settings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::SQL,
                              false, true, QString(), QString());
    const QString script = grid->exportAsText(settings);

    // the same as CSV: the columns the grid shows, not the row's key it
    // keeps out of sight (ROWID, a copy of the primary key), which the
    // formats other than SQL all wrote out
    {
        toExportSettings csv(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                             false, true, ",", "\"");
        const QString heading = grid->exportAsText(csv).section('\n', 0, 0).trimmed();
        int shown = 0;
        for (int column = 1; column < grid->model()->columnCount(); ++column)
            shown += grid->isColumnHidden(column) ? 0 : 1;
        step("Export as CSV: the columns the grid shows, without its hidden row key", heading.count(',') + 1 == shown && shown > 0,
             QString("%1 columns shown, the heading: %2").arg(shown).arg(heading));
    }

    // the same as an Excel workbook, where this TOra writes one and an unzip is at hand to look in it
    if (toXlsxWriter::available())
    {
        const QString unzip = QStandardPaths::findExecutable("unzip");
        QTemporaryDir folder;
        const QString file = folder.path() + "/export.xlsx";
        toExportSettings book(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                              false, true, QString(), QString());
        QString notes;
        const QString problem = grid->exportWorkbook(file, book, &notes);
        int shown = 0;
        for (int column = 1; column < grid->model()->columnCount(); ++column)
            shown += grid->isColumnHidden(column) ? 0 : 1;
        if (unzip.isEmpty())
            step("Export as an Excel workbook: skipped", true, "no unzip here to look in the workbook");
        else
        {
            QProcess look;
            look.start(unzip, { "-p", file, "xl/worksheets/sheet1.xml" });
            look.waitForFinished(10000);
            const QString sheet = QString::fromUtf8(look.readAllStandardOutput());
            // the cells of the heading row: <c r="A1" ...>, <c r="B1" ...>
            static const QRegularExpression headingCell("<c r=\"[A-Z]+1\"");
            const int written = int(sheet.count(headingCell));
            step("Export as an Excel workbook: the columns the grid shows, without its hidden row key", problem.isEmpty() && written == shown && shown > 0,
                 problem.isEmpty() ? QString("%1 columns shown, %2 in the heading row").arg(shown).arg(written) : problem);
            step("Export as an Excel workbook: ordinary values written as they are, nothing said", problem.isEmpty() && notes.isEmpty(), notes);
            // "Include Row Numbers": the numbers, not an empty first column
            {
                toExportSettings numbered(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::CSV,
                                          true, false, ",", "\"");
                const QString first = grid->exportAsText(numbered).section('\n', 0, 0).section(',', 0, 0).remove('"').trimmed();
                const QString numberedFile = folder.path() + "/numbered.xlsx";
                toExportSettings numberedBook(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                              true, false, QString(), QString());
                const QString refused = grid->exportWorkbook(numberedFile, numberedBook);
                QProcess numbers;
                numbers.start(unzip, { "-p", numberedFile, "xl/worksheets/sheet1.xml" });
                numbers.waitForFinished(10000);
                const QString numberedSheet = QString::fromUtf8(numbers.readAllStandardOutput());
                const bool inBook = numberedSheet.contains("<c r=\"A1\"><v>1</v>") || numberedSheet.contains("<c r=\"A1\" t=");
                step("Export with row numbers: the numbers are written, as CSV and as a workbook", first == "1" && refused.isEmpty() && inBook,
                     QString("CSV starts with [%1]; the workbook's A1 %2").arg(first, inBook ? "has a value" : "is empty"));
            }
            // Copy as text: the heading of the last column is underlined as wide as the column
            {
                toExportSettings text(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, 0, false, true, QString(), QString());
                const QStringList lines = grid->exportAsText(text).split('\n');
                const QString lastHeading = lines.value(0).trimmed().section(' ', -1);
                const QString lastLine = lines.value(1).trimmed().section(' ', -1);
                step("Copy as text: the last column's heading is underlined over its whole width",
                     lastHeading.size() > 1 && lastLine.size() >= lastHeading.size() && lastLine.count('=') == lastLine.size(),
                     QString("heading [%1], underline of %2").arg(lastHeading).arg(lastLine.size()));
            }
            // Save and Copy follow the window the keyboard is in, without the menus being opened
            {
                toFileMenu &file = toFileMenuSingle::Instance();
                toEditMenu &edit = toEditMenuSingle::Instance();
                file.saveAct->setEnabled(false);
                edit.copyAct->setEnabled(false);
                emit qApp->focusChanged(nullptr, grid);
                const bool lit = file.saveAct->isEnabled() && file.saveAsAct->isEnabled() && edit.copyAct->isEnabled() && edit.selectAllAct->isEnabled();
                QWidget plain;      // no editing window, nor inside one
                emit qApp->focusChanged(grid, &plain);
                const bool out = !file.saveAct->isEnabled() && !edit.copyAct->isEnabled();
                emit qApp->focusChanged(nullptr, grid);
                step("Save and Copy on the toolbar follow the window the keyboard is in", lit && out,
                     QString("with the keyboard in the grid: %1; in no editing window: %2").arg(lit ? "on" : "off", out ? "off" : "on"));
            }
            // Save As has its own button, right after Save on the main toolbar
            {
                toFileMenu &file = toFileMenuSingle::Instance();
                QToolBar *bar = m_window ? m_window->findChild<QToolBar*>("editToolbar") : nullptr;
                const QList<QAction*> acts = bar ? bar->actions() : QList<QAction*>();
                const int at = acts.indexOf(file.saveAct);
                const bool next = at >= 0 && at + 1 < acts.size() && acts.at(at + 1) == file.saveAsAct;
                const bool drawn = !file.saveAsAct->icon().isNull()
                                   && file.saveAsAct->icon().pixmap(24, 24).toImage() != file.saveAct->icon().pixmap(24, 24).toImage();
                step("Main toolbar: Save As has a button of its own after Save", next && drawn,
                     QString("after Save: %1; an icon of its own: %2").arg(next ? "yes" : "no", drawn ? "yes" : "no"));
            }
            // "Selected Only" takes the grid's selection, as the other formats do
            // (the selection never reached the workbook: headings and no row)
            {
                grid->clearSelection();
                grid->selectionModel()->select(grid->model()->index(0, 1), QItemSelectionModel::Select | QItemSelectionModel::Rows);
                const QString chosenFile = folder.path() + "/chosen.xlsx";
                toExportSettings chosen(toExportSettings::RowsSelected, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::XLSX_BOOK,
                                        false, true, QString(), QString());
                const QString refused = grid->exportWorkbook(chosenFile, chosen);
                QProcess some;
                some.start(unzip, { "-p", chosenFile, "xl/worksheets/sheet1.xml" });
                some.waitForFinished(10000);
                const QString chosenSheet = QString::fromUtf8(some.readAllStandardOutput());
                const bool one = chosenSheet.contains("<row r=\"2\"") && !chosenSheet.contains("<row r=\"3\"");
                step("Export as an Excel workbook: only the selected rows when asked", refused.isEmpty() && one,
                     refused.isEmpty() ? QString("row 2 %1, row 3 %2").arg(chosenSheet.contains("<row r=\"2\"") ? "written" : "missing")
                                                                      .arg(chosenSheet.contains("<row r=\"3\"") ? "written" : "not written")
                                       : refused);
                grid->clearSelection();
            }
            // binary data as the grid shows it, hexadecimal; a LOB's own text,
            // not the description the memo editor puts before it
            const bool hexOk = sheet.contains(hex.left(32).toUpper());
            const bool lobOk = !sheet.contains("Datatype:") && sheet.contains(QString(40, 'a'));
            step("Export as an Excel workbook: binary data as hexadecimal, a LOB as its text", problem.isEmpty() && hexOk && lobOk,
                 QString("hexadecimal %1, LOB text %2").arg(hexOk ? "found" : "missing").arg(lobOk ? "as it is" : "not as it is"));
        }
    }

    // the table emptied, and filled by the script, cut as Run Script cuts one
    const toScriptSplit::Dialect dialect = m_oracle ? toScriptSplit::Oracle : m_pg ? toScriptSplit::Postgres : toScriptSplit::MySql;
    QStringList statements;
    statements << "delete from " + table;
    for (const toScriptSplit::Statement &statement : toScriptSplit::split(script, dialect))
        if (!statement.sqlplus)
            statements << statement.sql;
    problem = runAll(statements);
    const QString after = otherSession(print);
    const QString nulls = otherSession(empty);
    const QString rows = otherSession("select count(*) from " + table);
    const QString quoted = m_mysql ? "`my col`" : "\"my col\"";
    const bool ok = problem.isEmpty() && statements.size() == 3 && after == before && nulls == "1" && rows == "2"
                    && script.contains("." + table + " (ID, ", Qt::CaseInsensitive) && script.contains(quoted);
    step(stepName, ok,
         ok ? QString("%1 characters of script").arg(script.size())
            : QString("%1 statements; %2; rows %3, the empty row %4; before [%5] after [%6]; the script: %7")
              .arg(statements.size()).arg(problem.simplified().left(300), rows, nulls, before.left(150).simplified(),
                   after.left(150).simplified(), script.left(1500)));
    // SQL*Plus ends a statement at a blank line unless told not to: scripts
    // TOra writes for Oracle say so at their head (the text above has one)
    if (m_oracle)
    {
        QString ddl, why;
        try
        {
            toExtract extract(*m_connection, nullptr);
            extract.setHeading(true);
            extract.setPrompt(false);
            QList<QPair<QString, toCache::ObjectRef> > objects;
            const QString owner = m_connection->user().toUpper();
            objects.append(QPair<QString, toCache::ObjectRef>("TABLE", toCache::ObjectRef(owner, table.toUpper(), owner)));
            ddl = extract.create(objects);
        }
        catch (const QString &thrown)
        {
            why = thrown;
        }
        const auto first = [](const QString &text, const QString &set, const QString &statement)
        {
            const int at = text.indexOf(set);
            return at >= 0 && at < text.indexOf(statement, 0, Qt::CaseInsensitive);
        };
        const bool inExport = first(script, "SET SQLBLANKLINES ON", "INSERT INTO");
        const bool inDdl = first(ddl, "SET SQLBLANKLINES ON", "CREATE TABLE");
        step("Scripts written for Oracle say SET SQLBLANKLINES ON before their first statement: Export as SQL, and a generated DDL script",
             inExport && inDdl, QString("Export as SQL: %1; DDL: %2 %3").arg(inExport ? "yes" : "no", inDdl ? "yes" : "no",
                     inDdl ? QString() : why.isEmpty() ? ddl.left(400).simplified() : why.simplified().left(300)));
    }
    // Oracle: a BLOB of more than 2,000 bytes cannot be a literal. The
    // script would put NULL in its place: Export as SQL refuses and says
    // which value, rather than writing NULL for it
    if (m_oracle && grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
    {
        QString updated;
        try
        {
            toConnectionSubLoan session(*m_connection);
            toQuery update(session, "update " + table + " set B = to_blob(utl_raw.copies(hextoraw('41'), 2001)) where ID = 1", toQueryParams());
            update.eof();
            session->commit();
        }
        catch (const QString &problem)
        {
            updated = problem;
        }
        const QString length = otherSession("select dbms_lob.getlength(B) from " + table + " where ID = 1");
        data->refreshWarn();
        wait(1500);
        for (int i = 0; i < 40 && grid->editModel()->rowCount() < 2; ++i)
            wait(250);
        toExportSettings settings(toExportSettings::RowsDisplayed, toExportSettings::ColumnsAll, toListViewFormatterIdentifier::SQL,
                                  false, true, QString(), QString());
        bool whole = true;
        QString why;
        const QString text = grid->exportAsText(settings, &whole, &why);
        step("Export as SQL: a BLOB too long for a literal is not written as NULL: nothing is written, and the value is named",
             !whole && text.isEmpty() && why.contains("2000") && why.contains("B"),
             QString("written: %1 characters; said: %2; update: %3, length %4; NULL in it: %5")
             .arg(text.size()).arg(why, updated.left(80), length, text.contains("NULL /*") ? "yes" : "no"));
    }

    // leave the Data tab before its table goes
    if (QLineEdit *filter = browser->findChild<QLineEdit*>("browserQuickFilter"))
        filter->clear();
    drop();
    browser->refresh();
    wait(1000);
}

void toSmokeTest::editTest(toBrowser *browser, const QString &table)
{
    m_doing = "edit " + table;
    const QString name = "select name from " + table + " where id = ";
    const QString count = "select count(*) from " + table;
    if (otherSession(count) != "3" || otherSession(name + "1") != "one")
    {
        step("edit: the table " + table + " as the test wants it", false, "ID 1..3 with NAME one, two, three; found " + otherSession(count) + " rows");
        return;
    }

    toResultTableData *data = nullptr;
    toResultTableViewEdit *grid = nullptr;
    if (!openData(browser, table, data, grid))
        return;
    const auto loaded = [&]()
    {
        for (int i = 0; i < 40; ++i)
        {
            wait(250);
            if (grid && grid->editModel() && grid->editModel()->rowCount() >= 1)
                return true;
        }
        return false;
    };
    // the columns of the grid by their headings; the rows by their ID
    const auto column = [&](const QString &heading)
    {
        for (int c = 0; c < grid->editModel()->columnCount(); ++c)
            if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == heading)
                return c;
        return -1;
    };
    const auto rowOf = [&](const QString &id)
    {
        const int c = column("ID");
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, c).data(Qt::EditRole).toString() == id)
                return r;
        return -1;
    };
    const auto shown = [&](const QString &id)
    {
        const int r = rowOf(id);
        return r < 0 ? QString("(none)") : grid->editModel()->index(r, column("NAME")).data(Qt::EditRole).toString();
    };
    const auto type = [&](const QString &id, const QString &text)
    {
        const int r = rowOf(id);
        grid->setCurrentIndex(grid->editModel()->index(r, column("NAME")));
        return grid->editModel()->setData(grid->editModel()->index(r, column("NAME")), text, Qt::EditRole);
    };
    const auto reread = [&]()
    {
        data->refreshWarn();
        wait(500);
        return loaded();
    };
    step("edit: the rows of " + table + " on the Data tab", column("ID") > 0 && column("NAME") > 0 && rowOf("1") >= 0 && shown("2") == "two",
         QString("%1 rows").arg(grid->editModel()->rowCount()));
    if (column("NAME") < 0 || rowOf("1") < 0)
        return;

    // 1. a cell is edited; leaving the row posts it
    bool typed = type("1", "ONE edited");
    grid->setCurrentIndex(grid->editModel()->index(rowOf("2"), column("NAME")));
    wait(1500);
    waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    step("edit: leaving an edited row posts it", typed && data->hasUncommitted() && !grid->editModel()->changed(),
         !typed ? QString("the cell took no value") : !data->hasUncommitted() ? QString("nothing waits for a commit") : QString());
    look("post on leaving a row");
    // the assistant is told that the user has work waiting (it was asked of SQL Editors only)
    {
        QPointer<toAssistantSession> session = new toAssistantSession(*m_connection, nullptr);
        const bool told = session->situation().uncommitted;
        delete session;
        step("edit: the assistant's get_context says the user has uncommitted changes", told);
    }
    step("edit: another session does not see what is posted", otherSession(name + "1") == "one", "it sees: " + otherSession(name + "1"));

    // 2. read again: this tab sees its own posted row
    const bool again = reread();
    step("edit: after Refresh the tab shows what it posted", again && shown("1") == "ONE edited", "it shows: " + shown("1"));

    // 3. rollback
    data->rollbackPosted();
    wait(500);
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    loaded();
    step("edit: Rollback takes it back and reads the table again", !data->hasUncommitted() && shown("1") == "one" && otherSession(name + "1") == "one",
         "the tab shows: " + shown("1"));
    look("rollback");

    // 4. Post with the button, then Commit
    typed = type("2", "TWO edited");
    data->save();
    wait(1000);
    waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    const bool posted = data->hasUncommitted() && otherSession(name + "2") == "two";
    data->commitPosted();
    wait(500);
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    loaded();
    step("edit: Post, then Commit: now the other session sees it", typed && posted && !data->hasUncommitted() && otherSession(name + "2") == "TWO edited",
         "posted and unseen: " + QString(posted ? "yes" : "no") + "; after the commit the other session sees: " + otherSession(name + "2"));
    look("commit");

    // 5. a row the database refuses (NAME is not null): what was posted before it stays, nothing is lost
    typed = type("3", "THREE edited");
    data->save();
    wait(800);
    waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    step("edit: a second post after a commit", typed && data->hasUncommitted() && !grid->editModel()->changed() && otherSession(name + "3") == "three",
         QString("waits for a commit: %1; still edited: %2; last statements: %3").arg(data->hasUncommitted() ? "yes" : "no", grid->editModel()->changed() ? "yes" : "no",
                 data->findChild<QPlainTextEdit*>("Logging") ? data->findChild<QPlainTextEdit*>("Logging")->toPlainText().right(400) : QString("?")));
    look("second post");
    // the same row again before any commit, without reading in between
    typed = type("3", "THREE twice");
    data->save();
    wait(800);
    waitUntil([&] { return !grid->editModel()->changed(); }, 15);
    step("edit: a row posted is edited and posted again", typed && !grid->editModel()->changed() && otherSession(name + "3") == "three",
         QString("still edited: %1").arg(grid->editModel()->changed() ? "yes" : "no"));
    look("post twice");
    reread();
    step("edit: read again, the tab shows the second edit", shown("3") == "THREE twice", "it shows: " + shown("3"));
    // Oracle: an empty NAME is NULL, which NOT NULL refuses; MySQL and
    // PostgreSQL keep an empty text, and refuse one longer than the column
    typed = type("1", m_oracle ? QString() : QString(200, QChar('x')));
    data->save();
    wait(1000);
    const QString refusedMessage = QString("row 3 still posted: %1; the refused edit still waits: %2").arg(shown("3"), grid->editModel()->changed() ? "yes" : "no");
    // the row that was posted before the refused one is still posted: seen by reading in the tab's session later, here by its text
    step("edit: a row the database refuses is not posted, and what was posted before it stays", data->hasUncommitted() && grid->editModel()->changed()
         && otherSession(name + "3") == "three", refusedMessage);
    // the warning about the refused row is expected here
    for (QWidget *top : QApplication::topLevelWidgets())
        if (toMessage *message = qobject_cast<toMessage*>(top))
            if (message->isVisible())
            {
                message->Message->clear();
                message->hide();
            }
    grid->revertChanges();
    data->rollbackPosted();
    wait(500);
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    loaded();
    step("edit: after cancel and Rollback the table is as before that", shown("3") == "three" && shown("1") == "one" && otherSession(name + "3") == "three",
         "row 3 shows: " + shown("3"));

    // 5b. a new row, and a row deleted: posted, unseen by others, taken back by Rollback
    grid->setCurrentIndex(grid->editModel()->index(rowOf("3"), column("NAME")));
    grid->addRecord();
    wait(300);
    int fresh = -1;
    for (int r = 0; r < grid->editModel()->rowCount(); ++r)
        if (grid->editModel()->index(r, column("ID")).data(Qt::EditRole).toString().isEmpty())
            fresh = r;
    bool added = fresh >= 0;
    if (added)
    {
        grid->editModel()->setData(grid->editModel()->index(fresh, column("ID")), "4", Qt::EditRole);
        grid->editModel()->setData(grid->editModel()->index(fresh, column("NAME")), "four", Qt::EditRole);
        data->save();
        wait(1000);
        waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    }
    step("edit: a new row is posted, and unseen by another session", added && data->hasUncommitted() && !grid->editModel()->changed() && otherSession(count) == "3",
         !added ? QString("no empty row was added") : QString("still edited: %1; the other session counts %2")
         .arg(grid->editModel()->changed() ? "yes" : "no", otherSession(count)));
    look("add a row");
    reread();
    step("edit: read again, the tab shows the new row", shown("4") == "four" && grid->editModel()->rowCount() == 4, QString("%1 rows").arg(grid->editModel()->rowCount()));
    grid->setCurrentIndex(grid->editModel()->index(rowOf("1"), column("NAME")));
    grid->selectRow(rowOf("1"));
    grid->deleteRecord();
    data->save();
    wait(1000);
    waitUntil([&] { return !grid->editModel()->changed(); }, 15);
    reread();
    step("edit: a deleted row is posted: gone here, still there for another session", rowOf("1") < 0 && grid->editModel()->rowCount() == 3 && otherSession(name + "1") == "one",
         QString("%1 rows here; the other session sees row 1 as: %2").arg(grid->editModel()->rowCount()).arg(otherSession(name + "1")));
    look("delete a row");
    data->rollbackPosted();
    wait(500);
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    loaded();
    step("edit: Rollback brings the deleted row back and takes the new one away", rowOf("1") >= 0 && rowOf("4") < 0 && grid->editModel()->rowCount() == 3 && otherSession(count) == "3",
         QString("%1 rows").arg(grid->editModel()->rowCount()));

    // 6. back to what the test found: row 2 gets its name again, committed
    type("2", "two");
    data->save();
    wait(800);
    waitUntil([&] { return !grid->editModel()->changed(); }, 15);
    data->commitPosted();
    wait(500);
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    loaded();
    step("edit: the table is left as it was found", otherSession(name + "2") == "two" && otherSession(count) == "3" && !data->hasUncommitted(),
         "row 2 is: " + otherSession(name + "2"));
    look("edit test");

    // 7. Oracle: the mark of a row's last change (ORA_ROWSCN). "Check
    // Changes" off reads without it; a table the database gives no such
    // mark for (ORA-00904, on every table of some databases) is read again
    // without it instead of an error and no rows, and its rows can be edited
    if (m_oracle)
    {
        m_doing = "edit without ORA_ROWSCN";
        const auto keys = [&]() { return grid->editModel() ? int(grid->editModel()->getPriKeys().size()) : -1; };
        const auto warned = [&]()
        {
            QString text;
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top))
                    if (message->isVisible())
                    {
                        text += message->Message->text().simplified().left(160);
                        message->Message->clear();
                        message->hide();
                    }
            return text;
        };
        QCheckBox *mark = data->findChild<QCheckBox*>("dataChangeMark");
        const int with = keys();
        if (mark)
            mark->setChecked(false);
        wait(500);
        loaded();
        const int switchedOff = keys();
        const int rowsOff = grid->editModel()->rowCount();
        if (mark)
            mark->setChecked(true);
        wait(500);
        loaded();
        const int switchedOn = keys();
        step("edit: \"Check Changes\" off reads the rows by ROWID alone, on with the mark of their last change",
             mark && !mark->isHidden() && with == 2 && switchedOff == 1 && rowsOff == 3 && switchedOn == 2,
             QString("key columns: %1 at first, %2 switched off (%3 rows), %4 switched on").arg(with).arg(switchedOff).arg(rowsOff).arg(switchedOn));

        warned();
        qputenv("TORA_TEST_NO_ROWSCN_TABLE", table.toUtf8());
        data->refreshWarn();
        wait(1500);
        waitUntil([&] { return keys() == 1 && grid->editModel()->rowCount() == 3; }, 20);
        const QString window = warned();
        const int refused = keys();
        const int rowsRefused = grid->editModel()->rowCount();
        toMainWindow *main = toMainWindow::lookup();
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        bool edited = false;
        if (refused == 1 && rowsRefused == 3 && rowOf("2") >= 0)
        {
            type("2", "two by rowid");
            data->save();
            wait(800);
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
            data->commitPosted();
            wait(500);
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            loaded();
            edited = otherSession(name + "2") == "two by rowid";
            type("2", "two");
            data->save();
            wait(800);
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
            data->commitPosted();
            wait(500);
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            loaded();
        }
        qunsetenv("TORA_TEST_NO_ROWSCN_TABLE");
        step("edit: a table the database gives no ORA_ROWSCN for is read without it, says so, and can be edited",
             refused == 1 && rowsRefused == 3 && window.isEmpty() && said.contains("ORA_ROWSCN") && edited && otherSession(name + "2") == "two",
             QString("key columns %1, %2 rows; warning window: %3; status: %4; edit committed by ROWID: %5; row 2 is now: %6")
             .arg(refused).arg(rowsRefused).arg(window.isEmpty() ? "none" : window, said.left(90), edited ? "yes" : "no", otherSession(name + "2")));

        // A second connection running the same statement gets its own
        // fallback: what was handled is kept per connection
        toConnection *other = nullptr;
        QString why;
        try
        {
            // the same login with its own schema named: TOra keeps one
            // connection per login and schema
            toConnectionOptions same = m_connection->connectionOptions();
            same.schema = same.schema.isEmpty() ? m_connection->user().toUpper() : QString();
            other = new toConnection(same);
            toConnectionRegistrySing::Instance().addConnection(other);
        }
        catch (const QString &error)
        {
            why = error;
            other = nullptr;
        }
        int otherKeys = -1, otherRows = -1;
        bool otherOwn = false;
        if (other)
        {
            toConnectionRegistrySing::Instance().changeConnection(*other);
            toBrowser *second = nullptr;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*other))
                    second = qobject_cast<toBrowser*>(tool->createWindow());
            toResultTableData *data2 = nullptr;
            toResultTableViewEdit *grid2 = nullptr;
            qputenv("TORA_TEST_NO_ROWSCN_TABLE", table.toUtf8());
            // a new browser starts on its first page: its Data tab is brought to the front
            const auto dataInFront = [&]
            {
                if (!second)
                    return;
                for (QTabWidget *tabs : second->findChildren<QTabWidget*>())
                    for (int i = 0; i < tabs->count(); ++i)
                        if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                            tabs->setCurrentIndex(i);
            };
            if (second)
            {
                toWorkSpaceSingle::Instance().setCurrentTool(second);
                toAssistantGui::setControl(second, "browserObjectType", "Tables");
                wait(1000);
                dataInFront();
            }
            if (second && openData(second, table, data2, grid2))
            {
                waitUntil([&] { return grid2->editModel() && grid2->editModel()->getPriKeys().size() == 1 && grid2->editModel()->rowCount() == 3; }, 20);
                otherKeys = grid2->editModel() ? int(grid2->editModel()->getPriKeys().size()) : -1;
                otherRows = grid2->editModel() ? grid2->editModel()->rowCount() : -1;
                otherOwn = other->property("toRowKeysRefused").toMap().value(m_connection->user().toUpper() + "." + table).toInt() == 1
                           || !other->property("toRowKeysRefused").toMap().isEmpty();
            }
            qunsetenv("TORA_TEST_NO_ROWSCN_TABLE");
            warned();
            if (second)
            {
                toWorkSpaceSingle::Instance().closeToolWidget(second);
                wait(500);
            }
            toConnectionRegistrySing::Instance().changeConnection(*m_connection);
            try
            {
                toConnectionRegistrySing::Instance().removeConnection(other);
            }
            catch (...)
            {
            }
        }
        step("edit: a second connection reading the same table without ORA_ROWSCN gets its own fallback",
             other && otherKeys == 1 && otherRows == 3 && otherOwn,
             other ? QString("key columns %1, %2 rows, kept on that connection: %3").arg(otherKeys).arg(otherRows).arg(otherOwn ? "yes" : "no") : why);
    }

    // A copy of a row is a row of its own: changed after its Post, without a
    // read in between, the change goes to the copy and the row it was copied
    // from stays as it is
    if (!(rowOf("1") >= 0 && rowOf("7") < 0))
        step("edit: a copy of a row, posted and then changed, is the row that changes; the row it was copied from stays", false,
             QString("not tried: row 1 is %1, a row 7 is %2").arg(rowOf("1") >= 0 ? "shown" : "not shown", rowOf("7") < 0 ? "not shown" : "there already"));
    else
    {
        grid->setCurrentIndex(grid->editModel()->index(rowOf("1"), column("NAME")));
        grid->duplicateRecord();
        wait(300);
        int copy = -1;
        for (int r = 0; r < grid->editModel()->rowCount(); ++r)
            if (grid->editModel()->index(r, column("ID")).data(Qt::EditRole).toString() == "1" && r != rowOf("1"))
                copy = r;
        bool made = copy >= 0;
        if (made)
        {
            grid->editModel()->setData(grid->editModel()->index(copy, column("ID")), "7", Qt::EditRole);
            grid->editModel()->setData(grid->editModel()->index(copy, column("NAME")), "copy", Qt::EditRole);
            data->save();
            wait(1000);
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
            made = rowOf("7") >= 0;
        }
        // changed at once, before the rows are read back (no events between)
        QString early;
        if (made)
        {
            type("7", "copy at once");
            data->save();
            grid->revertChanges();
            reread();
            waitUntil([&] { return rowOf("7") >= 0; }, 15);
            early = shown("1");     // read in the tab's session, which holds what was posted
        }
        if (made)
        {
            type("7", "copy edited");
            data->save();
            wait(1000);
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        }
        reread();
        step("edit: a copy of a row, posted and then changed, is the row that changes; the row it was copied from stays",
             made && shown("1") == "one" && shown("7") == "copy edited" && early == "one",
             QString("the copy was made: %1; row 1 is [%2], the copy is [%3]; row 1 after a change made at once: [%4]")
             .arg(made ? "yes" : "no", shown("1"), shown("7"), early));
        data->rollbackPosted();
        wait(500);
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        loaded();
    }

    // Two rows next to each other deleted in one Post: both leave the grid.
    // The first two rows as the grid shows them: the database gives the rows
    // of this table in no fixed order.
    {
        const int idColumn = column("ID");
        const int rowsBefore = grid->editModel()->rowCount();
        QStringList pair, kept;
        for (int r = 0; r < rowsBefore; ++r)
            (r < 2 ? pair : kept) << grid->editModel()->data(grid->editModel()->index(r, idColumn), Qt::EditRole).toString();
        const bool ready = rowsBefore == 3 && pair.size() == 2 && !data->hasUncommitted();
        if (ready)
        {
            for (const QString &id : pair)
            {
                grid->setCurrentIndex(grid->editModel()->index(rowOf(id), column("NAME")));
                grid->selectRow(rowOf(id));
                grid->deleteRecord();
            }
            data->save();
            wait(1000);
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        }
        step("edit: two rows next to each other deleted in one Post both leave the grid",
             ready && grid->editModel()->rowCount() == 1 && rowOf(pair.value(0)) < 0 && rowOf(pair.value(1)) < 0 && rowOf(kept.value(0)) >= 0,
             ready ? QString("%1 rows left; row %2 %3, row %4 %5").arg(grid->editModel()->rowCount())
                         .arg(pair.value(0), rowOf(pair.value(0)) < 0 ? "gone" : "still shown", pair.value(1), rowOf(pair.value(1)) < 0 ? "gone" : "still shown")
                   : QString("not tried: the grid shows %1 rows, uncommitted rows waiting: %2").arg(rowsBefore).arg(data->hasUncommitted()));
        if (ready)
        {
            data->rollbackPosted();
            wait(500);
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            loaded();
        }
    }

    // A Post the database refuses, whose undo fails too: nothing of it, and
    // nothing posted before it, is left where a Commit would save it
    if (!(rowOf("3") >= 0 && rowOf("1") >= 0 && !data->hasUncommitted()))
        step("edit: a refused Post that cannot be undone by itself rolls back all that was posted; a Commit after it saves nothing", false,
             QString("not tried: row 3 is %1, row 1 is %2, uncommitted rows waiting: %3")
             .arg(rowOf("3") >= 0 ? "shown" : "not shown", rowOf("1") >= 0 ? "shown" : "not shown").arg(data->hasUncommitted()));
    else
    {
        type("3", "THREE posted");
        data->save();
        wait(800);
        waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
        const bool waited = data->hasUncommitted();
        qputenv("TORA_TEST_POST_UNDO_FAILS", "1");
        type("1", m_oracle ? QString() : QString(200, QChar('x')));
        data->save();
        wait(1500);
        qunsetenv("TORA_TEST_POST_UNDO_FAILS");
        loaded();
        toMainWindow *main = toMainWindow::lookup();
        const QString said = main && main->statusBar() ? main->statusBar()->currentMessage() : QString();
        for (QWidget *top : QApplication::topLevelWidgets())
            if (toMessage *message = qobject_cast<toMessage*>(top))
                if (message->isVisible())
                {
                    message->Message->clear();
                    message->hide();
                }
        const bool clean = !data->hasUncommitted() && !grid->editModel()->changed();
        const QString three = shown("3"), one = shown("1");
        // a Commit now has nothing to save
        data->commitPosted();
        wait(800);
        step("edit: a refused Post that cannot be undone by itself rolls back all that was posted; a Commit after it saves nothing",
             waited && clean && three == "three" && one == "one" && otherSession(name + "3") == "three" && said.contains("rolled back"),
             QString("posted before: %1; nothing waits after: %2; the grid shows row 3 [%3], row 1 [%4]; in the table row 3 is [%5]; said: %6")
             .arg(waited ? "yes" : "no", clean ? "yes" : "no", three, one, otherSession(name + "3"), said.left(100)));
        if (data->hasUncommitted() || grid->editModel()->changed())
        {
            grid->revertChanges();
            data->rollbackPosted();
            wait(500);
            loaded();
        }
        // should the old behavior have committed it
        if (otherSession(name + "3") != "three")
        {
            type("3", "three");
            data->save();
            wait(800);
            data->commitPosted();
            wait(800);
            loaded();
        }
    }
}
