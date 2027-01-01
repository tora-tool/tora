// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toglobalevent.h"
#include "views/tosqltextview.h"
#include <QtCore/QAbstractListModel>
#include <QtCore/QElapsedTimer>
#include "main/tosmoketestparts.h"
#include "tools/toworksheettrace.h"
#include "flow/toflowshell.h"
#include "core/toconnectionsubloan.h"
#include <QThreadPool>
#include <QSplitter>
#include <QToolButton>
#include <QtCore/QDateTime>

toSmokeTest::toSmokeTest(QMainWindow *window)
    : QObject(window)
    , m_window(window)
{
}

// With TORA_TEST_TIMES set each step's line is followed by how long it took
// and how much of that was a fixed wait: where the time of a run goes.
static qint64 FixedWaited = 0;
static QMap<QString, int> WaitedAt;
static bool InCondition = false;

void toSmokeTest::step(const QString &what, bool ok, const QString &detail)
{
    ++m_steps;
    if (!ok)
        ++m_failed;
    printf("%s  %s%s\n", ok ? "ok  " : "FAIL", qPrintable(what), detail.isEmpty() ? "" : qPrintable("  - " + detail.simplified().left(qEnvironmentVariableIsSet("TORA_TEST_FULL_DETAIL") ? -1 : 300)));
    if (qEnvironmentVariableIsSet("TORA_TEST_TIMES"))
    {
        static QElapsedTimer since;
        printf("      time: %lld ms, %lld of them fixed waits\n", since.isValid() ? since.restart() : (since.start(), 0LL), FixedWaited);
        FixedWaited = 0;
        for (auto at = WaitedAt.cbegin(); at != WaitedAt.cend(); ++at)
            printf("      wait: %s %d\n", qPrintable(at.key()), at.value());
        WaitedAt.clear();
    }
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

void toSmokeTest::stepOnServerState(const QString &what, bool ok, const QString &detail)
{
    if (!ok && m_mysql && m_connection)
    {
        if (m_stateTold < 0)
        {
            // (a session names its schema from what the server told the library)
            try
            {
                toConnectionSubLoan session(*m_connection);
                m_stateTold = session->schemaNow(false).isEmpty() ? 0 : 1;
            }
            catch (...)
            {
                m_stateTold = 1;
            }
        }
        if (m_stateTold == 0)
        {
            step(what, true, "not tested: the driver's client library does not tell the server's state, and TOra goes the careful way (" + detail.simplified().left(200) + ")");
            return;
        }
    }
    step(what, ok, detail);
}

static void pause(int milliseconds)
{
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

void toSmokeTest::wait(int milliseconds, const std::source_location &from)
{
    if (!InCondition)
    {
        FixedWaited += milliseconds;
        static const bool times = qEnvironmentVariableIsSet("TORA_TEST_TIMES");
        if (times)
            WaitedAt[QString("%1:%2").arg(QString(from.file_name()).section('/', -1)).arg(from.line())] += milliseconds;
    }
    pause(milliseconds);
}

// Waits for what a step is about to read, and no longer: a fixed wait is
// too short on a slow line (a package body of 7,000 lines through a tunnel
// took more than its three seconds) and too long everywhere else.
bool toSmokeTest::waitUntil(const std::function<bool()> &there, int seconds)
{
    QElapsedTimer waited;
    waited.start();
    const bool outer = !InCondition;
    InCondition = true;
    bool reached = true;
    while (!there())
    {
        if (waited.elapsed() >= qint64(seconds) * 1000)
        {
            reached = false;
            break;
        }
        pause(50);
    }
    if (outer)
        InCondition = false;
    return reached;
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

// After a statement was started in a tool: until it is over, and what the
// tool does with its end (the transaction's state, the list of messages)
// has been through the event loop. A worksheet lights Stop before the call
// that starts a statement returns, so nothing has to pass before this.
bool toSmokeTest::waitRan(toToolWidget *tool, int seconds)
{
    const bool over = waitIdle(tool, seconds);
    pause(100);
    return over;
}

// Until the connection under test runs no query: what a tool reads when it
// opens, when an object is chosen in it or when it is refreshed. Asked
// twice, since one reading often starts the next.
void toSmokeTest::readGridsToEnd()
{
    QElapsedTimer timer;
    timer.start();
    bool more = true;
    while (more && timer.elapsed() < 30000)
    {
        more = false;
        for (QWidget *top : QApplication::topLevelWidgets())
            for (QAbstractItemView *view : top->findChildren<QAbstractItemView*>())
                if (view->model() && view->model()->canFetchMore(QModelIndex()))
                {
                    view->model()->fetchMore(QModelIndex());
                    more = true;
                }
        if (more)
            wait(100);
    }
    waitQuiet();
}

bool toSmokeTest::waitQuiet(int seconds)
{
    int calm = 0;
    return waitUntil([&]
    {
        calm = m_connection && !toEventQuery::running(*m_connection).isEmpty() ? 0 : calm + 1;
        return calm > 2;
    }, seconds);
}

// A dialog runs a loop of its own, inside whatever the test is waiting in:
// so dialogs are seen to from a timer, which goes on in that loop. One that
// asks or tells something is noted against the step under way and backed
// out of.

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
    // the SQL Editor's question on Commit while a choice waits: its step answers it
    if (dialog->objectName() == "worksheetEndQuestion")
        return;
    // the import window's question about formula results the workbook does not confirm: its step answers it
    if (dialog->objectName() == "importFormulaQuestion")
        return;
    // and its question before the table is emptied, in the steps that empty it
    if ((dialog->objectName() == "importEmptyQuestion" || dialog->objectName() == "importCloseQuestion") && m_doing == "Import window: failures")
        return;
    // the question about a file that is there: the DB Extraction step answers it
    // (known by its text: a message box on macOS has no title)
    if (m_doing == "DB Extraction")
        if (const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog); box && box->text().contains("already exists"))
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
    // a step that presses the buttons of its questions itself; one it has
    // left open for 15 seconds is not its own, and would hold the run
    if (m_answersOwn)
    {
        if (!dialog->property("smokeSince").isValid())
            dialog->setProperty("smokeSince", QDateTime::currentMSecsSinceEpoch());
        if (QDateTime::currentMSecsSinceEpoch() - dialog->property("smokeSince").toLongLong() < 15000)
            return;
    }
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
    else if (says.contains("tables doesn't exist", Qt::CaseInsensitive) || says.contains("tables do not exist", Qt::CaseInsensitive) || says.contains("table doesn't exist", Qt::CaseInsensitive))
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
    if (folder.isEmpty() || !m_window)
        return;
    // On a desktop the compositor answers the first size asked for with
    // one of its own: ask again until the window has it
    const QStringList size = qEnvironmentVariable("TORA_TEST_SHOT_SIZE").split('x');
    if (size.size() == 2) {
        const QSize wanted(size.at(0).toInt(), size.at(1).toInt());
        waitUntil([&] {
            if (m_window->size() != wanted)
                m_window->resize(wanted);
            return m_window->size() == wanted;
        }, 3);
    }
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
            // Execute and its like, right behind a change of the text, wait
            // for the editor's statements: begun when that is over
            QPointer<toWorksheet> sheet = qobject_cast<toWorksheet*>(tool);
            if (sheet && sheet->editor()->waitsForStatements())
                waitUntil([&]() { return !sheet || !sheet->editor()->waitsForStatements(); }, 10);
            return true;
        }
    return false;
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

// An error that leaves a step ends the run as a failure: the application
// object would say it in the status line, and TOra would wait for a user
void toSmokeTest::runGuarded()
{
    QString thrown;
    try
    {
        run();
        return;
    }
    catch (const QString &text)
    {
        thrown = text;
    }
    catch (const std::exception &error)
    {
        thrown = QString::fromLocal8Bit(error.what());
    }
    catch (...)
    {
        thrown = "an exception of an unknown kind";
    }
    m_thrown = true;
    step(m_doing + ": the step threw", false, thrown);
    printf("%d of %d steps failed\n", m_failed, m_steps);
    fflush(stdout);
    leave(1);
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
    const bool traceOnly = qEnvironmentVariable("TORA_SMOKE_ONLY") == "sqltrace";
    if (traceOnly && !m_oracle)
    {
        leave(77);
        return;
    }
    if (!traceOnly)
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
    if (!traceOnly)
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
        // it was and the user is told. Off screen only: the limit holds for
        // the whole process, and on a desktop the display thread's shared
        // buffers made meanwhile fail too and end the connection to it.
        if (QGuiApplication::platformName() == QLatin1String("offscreen")) {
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
    if (!traceOnly)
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
            // a picked connection saved with another address: Save changes it and
            // takes its password along; Save as New adds one beside it
            {
                QStringList told;
                const auto hosts = [] {
                    QStringList found;
                    QSettings settings;
                    settings.beginGroup("connections/history");
                    for (const auto groups = settings.childGroups(); const QString &group : groups)
                        if (settings.value(group + "/username").toString() == "tora_smoke_user")
                            found << settings.value(group + "/host").toString();
                    found.sort();
                    return found.join(",");
                };
                const auto saveAs = [&](const QString &host, const char *answer) {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    for (int row = 0; row < dialog.Previous->model()->rowCount(); ++row)
                    {
                        dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(row, 1));
                        if (dialog.Username->text() == "tora_smoke_user" && dialog.Host->currentText() != "smoke-new.example.com")
                            break;
                    }
                    waitUntil([&] { return !dialog.Password->text().isEmpty(); }, 60);
                    dialog.Host->setCurrentText(host);
                    QPushButton *asNew = dialog.findChild<QPushButton*>("saveAsNewButton");
                    if (QLatin1String(answer) == QLatin1String("new") && asNew)
                        asNew->click();
                    else
                        dialog.saveConnectionButton->click();
                    wait(300);
                    const QString moved = toSavedPasswords::key(dialog.Provider->currentText(), dialog.Username->text(), host,
                                                                dialog.Port->value(), dialog.Database->currentText());
                    dialog.reject();
                    return moved;
                };
                const QString movedKey = saveAs("smoke-moved.example.com", "update");
                const bool one = hosts() == "smoke-moved.example.com";
                const bool withIt = ask(movedKey).password == secret && ask(key).missing;
                told << "after Update: " + hosts() << (withIt ? "password moved" : "password not moved");
                const bool untouched = true;
                const QString backKey = saveAs("smoke.example.com", "update");
                const bool back = hosts() == "smoke.example.com" && backKey == key && ask(key).password == secret;
                const QString newKey = saveAs("smoke-new.example.com", "new");
                const bool two = hosts() == "smoke-new.example.com,smoke.example.com" && ask(key).password == secret;
                told << "after Save as New: " + hosts();
                // the added one leaves again, for what follows
                {
                    toNewConnection dialog(m_window);
                    dialog.show();
                    wait(200);
                    for (int row = 0; row < dialog.Previous->model()->rowCount(); ++row)
                    {
                        dialog.Previous->setCurrentIndex(dialog.Previous->model()->index(row, 1));
                        if (dialog.Host->currentText() == "smoke-new.example.com")
                        {
                            QMetaObject::invokeMethod(&dialog, "historyDelete");
                            break;
                        }
                    }
                    wait(200);
                    dialog.reject();
                }
                toPasswordStore::instance().remove(newKey, {});
                step("Connection dialog: Save changes the picked connection, its address too, and takes its password along; Save as New adds one",
                     one && withIt && untouched && back && two && hosts() == "smoke.example.com", told.join("; "));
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
        if (traceOnly && qEnvironmentVariableIsSet("TORA_TEST_PICTURES"))
            m_connection->setName("HR@FREEPDB1");
        toConnectionRegistrySing::Instance().addConnection(m_connection);
        step("connect", true, m_connection->version());
        // a development database: else every step of the assistant would wait
        // for a question that production asks
        if (!toAssistantPermissions::of(*m_connection).known)
        {
            toAssistantPermissions development;
            development.type = toAssistantContext::Development;
            development.store(*m_connection);
        }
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

    if (traceOnly)
    {
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "SQL Editor" && tool->canHandle(*m_connection))
            {
                sheet = qobject_cast<toWorksheet *>(tool->createWindow());
                break;
            }
        auto *page = sheet ? sheet->findChild<toWorksheetTrace *>() : nullptr;
        step("SQL Trace page", page && page->pageAction->isVisible());
        if (page)
        {
            m_window->resize(1920, 1200);
            waitQuiet(10);
            const QString scenario = qEnvironmentVariable("TORA_TEST_TRACE_CLOSE");
            if (!scenario.isEmpty())
            {
                sqlTraceClose(sheet, scenario);
                return;
            }
            page->pageAction->trigger();
            auto *split = sheet->EditSplitter;
            if (split)
                split->setSizes({210, 790});
            const QString folder = qEnvironmentVariable("TORA_TEST_PICTURES");
            const auto picture = [&](QString name)
            {
                if (folder.isEmpty())
                    return;
                const QString saved = page->identity->text();
                page->identity->setText("SQL Trace · HR@FREEPDB1 · SQL Editor");
                const QSignalBlocker blocked(sheet->Schema);
                const int index = sheet->Schema->currentIndex();
                const auto schema = sheet->Schema->currentText();
                sheet->Schema->setItemText(index, "HR");
                auto *box = m_window->findChild<QComboBox *>("mainSchemaBox");
                auto *shell = m_window->findChild<toFlowShell *>();
                const auto display = [&](const QString &text) {
                    if (box)
                    {
                        const QSignalBlocker quiet(box);
                        box->setItemText(box->currentIndex(), text);
                    }
                    if (shell)
                        shell->refresh();
                };
                const auto prior = box ? box->currentText() : QString();
                display("HR");
                if (auto *tree = m_window->findChild<QTreeWidget *>("flowConnectionsTree"))
                    tree->collapseAll();
                // Background indexing can put the real schema in the status line.
                m_window->statusBar()->clearMessage();
                m_window->grab().save(QDir(folder).filePath(name + ".png"));
                display(prior);
                sheet->Schema->setItemText(index, schema);
                page->identity->setText(saved);
            };
            const auto diagnostic = [&] {
                const QString text = page->status->text();
                const auto match = QRegularExpression("ORA-[0-9]+").match(text);
                return match.hasMatch() ? match.captured()
                     : text.contains("boundaries") ? QString("unverified boundaries")
                     : text.contains("No complete SQL") ? QString("no statements")
                     : QString("state %1").arg(int(page->state));
            };
            // Only the new smoke worksheet uses this savepoint. No rows or
            // objects are needed to detect a commit or a lost transaction.
            const auto savepoint = [&](bool verify)
            {
                auto loan = sheet->assistantLoan();
                if (!loan)
                    return false;
                auto result = std::make_shared<std::atomic<int>>(0);
                QThreadPool::globalInstance()->start([loan = std::move(loan), result, verify]() mutable {
                    bool ok = true;
                    try
                    {
                        loan->execute(verify ? QStringLiteral("rollback to tora_trace_guard")
                                             : QStringLiteral("savepoint tora_trace_guard"));
                    }
                    catch (...)
                    {
                        ok = false;
                    }
                    if (verify)
                    {
                        try { (*loan)->rollback(); }
                        catch (...) { ok = false; }
                    }
                    loan.clear();
                    result->store(ok ? 1 : -1);
                });
                return waitUntil([&] { return result->load() != 0; }, 30) && result->load() == 1;
            };
            const auto toolbarStop = [&]() -> QToolButton * {
                for (auto *button : sheet->findChildren<QToolButton *>("traceStop"))
                    if (button != page->bannerStop && button->isVisible() && button->defaultAction() == page->stop)
                        return button;
                return nullptr;
            };
            if (!folder.isEmpty())
            {
                sheet->editor()->setText("select level as tora_trace_sample\n  from dual\nconnect by level <= 3;");
                sheet->editor()->setModified(false);
            }
            picture("start");
            using Phase = toWorksheetTrace::State;
            const bool restricted = qEnvironmentVariableIsSet("TORA_TEST_TRACE_RESTRICTED");
            for (bool locked : {false, true})
            {
                if (locked)
                {
                    if (page->state != Phase::Ready)
                        break;
                    if (!page->reportPane->isHidden())
                        page->start->click();
                    QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, true));
                    step("SQL Trace test savepoint", savepoint(false));
                    page->pageAction->trigger();
                }
                const auto prior = sheet->work().session;
                page->start->click();
                waitUntil([&] { return !page->busy(); }, 90);
                if (restricted && locked)
                {
                    step("SQL Trace restricted login keeps an unverifiable locked session",
                         page->state == Phase::Ready && page->newTab->isVisible()
                         && page->status->text().contains("Cannot read V$SESSION")
                         && sheet->keepsSession() && sheet->work().session == prior, diagnostic());
                    step("SQL Trace restricted refusal preserves the savepoint", savepoint(true));
                    QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, false));
                    break;
                }
                if (restricted)
                    step("SQL Trace restricted login announces a fresh session",
                         page->status->text().contains("Cannot read V$SESSION. Tracing a fresh session"));
                bool started = page->state == Phase::Recording && !sheet->work().session.isEmpty();
                step("SQL Trace start", started, diagnostic());
                if (!started)
                    break;
                const auto ids = sheet->work().session;
                if (!locked)
                    picture("tracing");
                step("SQL Trace uses worksheet session", !locked || prior == ids);
                step("SQL Trace Stop is on the banner only", page->bannerStop->isVisible()
                     && page->bannerStop->defaultAction() == page->stop && !toolbarStop());
                const QString sampleSql = "select level as tora_trace_sample from dual connect by level <= 3";
                sheet->editor()->setText(locked ? "select 42 as tora_trace_first from dual;\n" + sampleSql + ";" : sampleSql);
                sheet->editor()->selectAll();
                QMetaObject::invokeMethod(sheet, locked ? "slotExecuteAll" : "slotExecute");
                if (locked)
                {
                    page->pageAction->trigger();
                    page->bannerStop->click();
                }
                bool ended = waitRan(sheet, 25);
                if (!locked)
                {
                    auto *button = toolbarStop();
                    step("SQL Trace Stop moved to toolbar", !page->bannerStop->isVisible()
                         && sheet->work().session == ids && page->stop->isEnabled()
                         && button && button->isVisible() && button->defaultAction() == page->stop);
                    if (button)
                    {
                        if (!folder.isEmpty())
                            button->grab().save(QDir(folder).filePath("toolbar-stop.png"));
                        button->click();
                    }
                    else
                        page->stop->trigger();
                }
                bool ready = waitUntil([&] { return page->state == Phase::Ready; }, 40);
                step("SQL Trace stopped", ended && ready && page->isVisible()
                     && !page->bannerStop->isVisible() && !toolbarStop(), diagnostic());
                if (!ready)
                    break;
                bool found = false, first = false;
                for (const auto &s : page->report.statements)
                {
                    if (s.sql.contains("tora_trace_first", Qt::CaseInsensitive))
                        first = s.calls[toSqlTrace::Fetch].rows == 1;
                    if (s.sql.contains("tora_trace_sample", Qt::CaseInsensitive))
                        found = !s.sqlId.isEmpty() && s.calls[toSqlTrace::Fetch].rows == 3 && !s.plans.isEmpty();
                }
                step("SQL Trace automatic report with SQL ID, rows and plan", found && !page->report.partial() && !page->reportPane->isHidden(),
                     diagnostic() + QString(" statements %1 skipped %2").arg(page->report.statements.size()).arg(page->report.skipped));
                step("SQL Trace independent session lock", sheet->keepsSession() == locked
                     && (locked ? sheet->work().session == ids : sheet->work().session.isEmpty()));
                if (locked)
                {
                    step("SQL Trace Run Script includes first SELECT", first);
                    step("SQL Trace savepoint survives Stop", savepoint(true));
                    toTestBarrier::arm("session.return");
                    QMetaObject::invokeMethod(sheet, "slotLockConnection", Q_ARG(bool, false));
                    const bool background = waitUntil([] { return toTestBarrier::reached("session.return"); }, 5);
                    toTestBarrier::open("session.return");
                    step("SQL Trace retained session returns off the UI thread", background && !sheet->LockedConnection);
                }
            }
            sheet->editor()->setModified(false);
            const QString sample = qEnvironmentVariable("TORA_TEST_TRACE_SAMPLE");
            if (page->state == Phase::Ready && !sample.isEmpty())
            {
                page->readLocalFile(sample);
                waitUntil([&] { return page->state == Phase::Ready; }, 10);
                step("SQL Trace local sample", page->events->topLevelItemCount() == 3
                     && page->events->topLevelItem(1)->text(0) == "db file scattered read"
                     && page->events->topLevelItem(1)->text(1) == "5"
                     && page->events->topLevelItem(1)->text(2).toDouble() == 90
                     && page->operations->model()->rowCount() == 5
                     && page->other->topLevelItemCount() == 1 && page->summary->text().contains("77%"));
                if (!folder.isEmpty() && !page->report.statements.isEmpty())
                {
                    sheet->editor()->setText(page->report.statements.first().sql);
                    sheet->editor()->setModified(false);
                    sheet->editor()->setCursorPosition(0, 0);
                    wait(150);
                }
                auto *model = page->statements->model();
                const auto first = model->index(0, 0);
                step("SQL Trace single-line SQL with the full text on hover",
                     first.isValid() && !first.data().toString().contains('\n')
                     && first.data().toString().contains("ORDER BY")
                     && first.data(Qt::ToolTipRole).toString().contains(page->report.statements.first().sql.toHtmlEscaped()));
                step("SQL Trace aligned numeric headings and grouped numbers",
                     model->index(0, 7).data().toString() == "12,418"
                     && page->other->topLevelItemCount() && page->other->topLevelItem(0)->text(2) == "16,400"
                     && (model->headerData(7, Qt::Horizontal, Qt::TextAlignmentRole).toInt() & Qt::AlignRight)
                     && (page->events->headerItem()->textAlignment(2) & Qt::AlignRight));
                const auto last = page->operations->model()->index(4, 0);
                step("SQL Trace five plan steps fit", last.isValid()
                     && page->operations->viewport()->rect().contains(page->operations->visualRect(last)));
                picture("report");
            }
            if (qEnvironmentVariableIsSet("TORA_TEST_TRACE_LARGE") && page->state == Phase::Ready)
            {
                toSqlTrace::Report large;
                toSqlTrace::Statement sql;
                sql.sql = "select 1 from dual";
                sql.sqlId = "1234567890123";
                large.statements.fill(sql, 100000);
                toSqlTrace::Plan plan{};
                plan.operations.fill({1, 0, 1000, 1000, "TABLE ACCESS FULL"}, 250000);
                large.statements.first().plans << std::move(plan);
                QElapsedTimer elapsed;
                elapsed.start();
                page->showReport(std::move(large));
                const auto rendered = elapsed.elapsed();
                step("SQL Trace large statement list and plan",
                     page->statements->model()->rowCount() == 100000 && page->operations->model()->rowCount() == 250000
                     && page->operations->model()->index(249999, 0).data().toString().contains("TABLE ACCESS FULL"),
                     QString("initial display %1 ms").arg(rendered));
            }

            if (page->state == Phase::Ready && qEnvironmentVariableIsSet("TORA_TEST_TRACE_EDGES"))
                sqlTraceEdges(sheet);
        }
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }


    // Exercise the actual editors in isolation. The only DDL is in pg_temp.
    if (m_pg && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("pgdisplay"))
    {
        toBrowser *browser = nullptr;
        toWorksheet *sheet = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
        {
            if (!tool->menuItem() || !tool->canHandle(*m_connection))
                continue;
            const QString name = QString::fromLatin1(tool->menuItem());
            if (name == "Schema Browser")
                browser = qobject_cast<toBrowser*>(tool->createWindow());
            if (name == "SQL Editor")
                sheet = qobject_cast<toWorksheet*>(tool->createWindow());
        }
        waitQuiet(10);
        postgresBodyTest(browser);
        postgresEditorTest(sheet);
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    // TORA_SMOKE_ONLY=look: what a new user sees, and nothing else: the main
    // window of a new profile with a connection and a SQL Editor that has
    // run a query, as a picture in the folder TORA_TEST_PICTURES names
    // TORA_SMOKE_ONLY=shot: no step at all, pictures of the SQL Editor workspace
    // for the comparison with its design
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("shot"))
    {
        shot();
        // with TORA_TEST_SHELL_TOOLS it also judges
        if (m_steps)
        {
            printf("%d of %d steps failed\n", m_failed, m_steps);
            fflush(stdout);
        }
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=loss: the questions about what the assistant could lose,
    // alone. losscleanup: drops what a run of it that was ended left behind,
    // the objects named after TORA_TEST_LOSS_TAG
    if (const QString only = qEnvironmentVariable("TORA_SMOKE_ONLY"); only == QLatin1String("loss") || only == QLatin1String("losscleanup"))
    {
        if (only == QLatin1String("loss"))
            assistantLossTest();
        else
        {
            QStringList there;
            try
            {
                there = lossObjects();
            }
            catch (const QString &)
            {
                // the clean-up says why
            }
            const QString left = lossCleanUp();
            step("what the ended run left behind is dropped", left.isEmpty(), left.isEmpty() ? QString("%1: %2").arg(there.size()).arg(there.join(", ")) : left);
        }
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=sessionpages: the Sessions window with the pages of one session, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("sessionpages"))
    {
        sessionPagesTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=stopatend: Stop of a statement that has just ended by itself, and what Stop says, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("stopatend"))
    {
        stopAtEndTest();
        stopWordsTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=debugclose: the debugger's window closed with Commit at its question, alone
    if (m_oracle && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("debugclose"))
    {
        debuggerTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=typing: the assistant's tools while the user types into the SQL Editor, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("typing"))
    {
        assistantTypingTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=onestatement: what the assistant reads with is one statement, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("onestatement"))
    {
        assistantOneStatementTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=planguard: the assistant's plan of a statement whose function writes, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("planguard"))
    {
        assistantPlanGuardTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=extractrows: the rows of an extracted script, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("extractrows"))
    {
        extractRowsTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=storagefile: the Storage Manager's dialogs for a tablespace and its file, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("storagefile"))
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()) == "Storage Manager" && tool->canHandle(*m_connection))
                tool->createWindow();
        storageDialogTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=readback: a posted row read back by its key, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("readback"))
    {
        readBackAlone();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=remarks: what the server remarks on a statement that worked, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("remarks"))
    {
        remarksTest();
        loggedPasswordTest();
        postWarningsAlone();
        importModeTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=schemaearly: a statement sent before the list of schemas is read, alone
    // TORA_SMOKE_ONLY=schemaheld: the schema of a session the tab holds, alone
    if (const QString only = qEnvironmentVariable("TORA_SMOKE_ONLY"); only == QLatin1String("schemaearly") || only == QLatin1String("schemaheld"))
    {
        if (only == QLatin1String("schemaearly"))
        {
            schemaBeforeListTest();
            schemaWhileListTest();
        }
        schemaHeldTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=leftcolumn: what the left column opens for an object of another schema, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("leftcolumn"))
    {
        leftColumnSchemaTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=plsheet: the schema a new sheet of the PL/SQL Editor is compiled into, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("plsheet"))
    {
        if (m_oracle)
            plsqlSheetSchemaTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=undoguard: the assistant's compile with and without a copy, and its undo, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("undoguard"))
    {
        if (m_oracle)
            assistantCopyTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=quota: the quotas of the Security Manager, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("quota"))
    {
        if (m_oracle)
            securityQuotaTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=mysqlwork: what TOra says of the work that waits in a MySQL or MariaDB session, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("mysqlwork"))
    {
        mysqlOpenWorkTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=scriptend: what comes off the end of a statement before it is sent, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("scriptend"))
    {
        scriptEndTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=xmltogether: XMLTYPE documents read by several sessions at once, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("xmltogether"))
    {
        xmlTogetherTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=leaveconn: a SQL Editor and a Schema Browser given another connection, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("leaveconn"))
    {
        leaveConnectionTest();
        leaveConnectionDataTest();
        describeOwnConnectionTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=assistasks: what the assistant does only with the user's yes, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("assistasks"))
    {
        assistantAsksTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=ownfiles: the files the assistant's tools may not write, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("ownfiles"))
    {
        assistantOwnFilesTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=question: what keys and clicks do to a question that comes up while the user types, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("question"))
    {
        questionKeysTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=type: the type of a connection and the question for it, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("type"))
    {
        connectionTypeTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=compilekeep: what the assistant's compile and Undo keep of a trigger, alone
    if (m_oracle && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("compilekeep"))
    {
        assistantTriggerUndoTest();
        assistantViewTriggerTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=pgzone: the time zone of a PostgreSQL session, alone
    if (m_pg && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("pgzone"))
    {
        pgZoneTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=importtypes: the import's keys of a type that reads a bound text otherwise, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("importtypes"))
    {
        importTypesTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=importstale: an import whose file or table was changed while its window is open, alone
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("importstale"))
    {
        importSourceChangedTest();
        importFileMendedTest();
        importTableChangedTest();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // TORA_SMOKE_ONLY=recordform: the Data tab's single record view, alone
    // TORA_SMOKE_ONLY=chosen: that the Data tab changes no row and no cell nobody chose, alone
    if (const QString only = qEnvironmentVariable("TORA_SMOKE_ONLY"); only == QLatin1String("recordform") || only == QLatin1String("chosen") || only == QLatin1String("keymoved")
            || only == QLatin1String("slashmode") || only == QLatin1String("postfail") || only == QLatin1String("exactnames") || only == QLatin1String("copynull")
            || only == QLatin1String("rulerows") || only == QLatin1String("keykinds"))
    {
        recordFormAlone(only == QLatin1String("chosen"));
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }
    // what a new profile looks like, and the ways back and forth
    lookTest();
    connectionsPanelTest();
    filesPanelTest();
    connectionTypeTest();
    questionKeysTest();
    if (m_oracle)
        assistantCopyTest();
    if (m_oracle)
        assistantTriggerUndoTest();
    if (m_oracle)
        assistantViewTriggerTest();
    scriptEndTest();
    leaveConnectionTest();
    leaveConnectionDataTest();
    describeOwnConnectionTest();
    xmlTogetherTest();
    assistantQueryTest();
    assistantOneStatementTest();
    assistantPlanGuardTest();
    assistantOwnFilesTest();
    assistantAsksTest();
    mysqlOpenWorkTest();
    schemaBeforeListTest();
    schemaWhileListTest();
    schemaHeldTest();
    leftColumnSchemaTest();
    if (m_oracle)
        plsqlSheetSchemaTest();
    if (m_oracle)
        securityQuotaTest();
    remarksTest();
    loggedPasswordTest();
    if (m_pg)
        pgZoneTest();
    assistantStopTest();
    assistantLossTest();
    assistantTypingTest();
    if (m_oracle)
        expiredPasswordTest();
    everyLookViewsTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("look"))
    {
        lookPictures();
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    // TORA_SMOKE_ONLY=statusbar: the standing words of the status bar alone
    statusBarTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("statusbar"))
    {
        printf("%d of %d steps failed\n", m_failed, m_steps);
        fflush(stdout);
        leave(m_failed ? 1 : 0);
        return;
    }

    // TORA_SMOKE_ONLY=terminal: the Assistant panel's terminal alone
    terminalTest();
    if (qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("terminal"))
    {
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
                // another provider, and back: the list goes, and comes again
                for (int i = 0; i < dialog.Provider->count(); ++i)
                    if (dialog.Provider->itemText(i) != PGSQL_PROVIDER)
                    {
                        dialog.Provider->setCurrentIndex(i);
                        break;
                    }
                const bool gone = !dialog.OptionGroup->findChild<QComboBox*>("option_sslmode");
                dialog.Provider->setCurrentIndex(dialog.Provider->findText(PGSQL_PROVIDER));
                const bool back = dialog.OptionGroup->findChild<QComboBox*>("option_sslmode");
                if (!gone || !back)
                    chosen = false;
                shown += QString("; after another provider: gone %1, back %2").arg(gone).arg(back);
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
        // Its lines are long: it is docked under the tools, across the
        // window, and one that a profile kept at a side is put there
        if (QMainWindow *window = m_window)
        {
            const bool onlyUnder = logging->isAreaAllowed(Qt::BottomDockWidgetArea) && !logging->isAreaAllowed(Qt::LeftDockWidgetArea)
                                   && !logging->isAreaAllowed(Qt::RightDockWidgetArea);
            const Qt::DockWidgetArea opened = window->dockWidgetArea(logging);
            const QSize there = logging->size();
            // as an older profile had it
            window->addDockWidget(Qt::LeftDockWidgetArea, logging);
            wait(300);
            const Qt::DockWidgetArea aside = window->dockWidgetArea(logging);
            if (toMainWindow *main = toMainWindow::lookup())
            {
                main->showDocklet(logging, false);
                wait(300);
                main->showDocklet(logging, true);
            }
            wait(500);
            const Qt::DockWidgetArea again = window->dockWidgetArea(logging);
            step("Logging docklet: it is docked under the tools, also one kept at a side",
                 onlyUnder && opened == Qt::BottomDockWidgetArea && there.width() > 2 * there.height() && aside == Qt::LeftDockWidgetArea
                     && again == Qt::BottomDockWidgetArea && !logging->isFloating() && logging->isVisible(),
                 QString("only under %1; opened in area %2, %3 by %4; put at area %5, shown again in area %6, floating %7")
                 .arg(onlyUnder).arg(int(opened)).arg(there.width()).arg(there.height()).arg(int(aside)).arg(int(again)).arg(logging->isFloating()));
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
    m_alive = look("connect");
    bool &alive = m_alive;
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
            waitQuiet(15);
            QString result = "no editor";
            for (toToolWidget *window : toWorkSpaceSingle::Instance().toolWindowList())
                if (toWorksheet *sheet = qobject_cast<toWorksheet*>(window); sheet && !known.contains(window))
                {
                    result = QString::number(int(sheet->editor()->highlighter()));
                    if (m_pg && preference == 0)
                        postgresEditorTest(sheet);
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

        // Debug in the SQL Editor: only where the PL/SQL Debugger works
        m_doing = "SQL Editor: Debug offered";
        QString offered = "no editor";
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                if (auto *sheet = qobject_cast<toWorksheet*>(tool->createWindow()))
                {
                    waitQuiet(15);
                    QAction *debug = sheet->findChild<QAction*>("worksheetDebug");
                    offered = !debug ? QString("no action") : debug->isVisible() ? QString("shown") : QString("hidden");
                    sheet->editor()->setModified(false);
                    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                    wait(300);
                }
        step(QString("SQL Editor: Debug is offered on Oracle only (here %1)").arg(m_oracle ? "Oracle" : "not Oracle"),
             offered == (m_oracle ? "shown" : "hidden"), offered);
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
            waitQuiet(15);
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
        // the source of a package as the Schema Browser's Body pane takes it:
        // rows of a model, one for each line
        m_doing = "Source pane filled from rows";
        struct Lines : QAbstractListModel
        {
            QStringList held;
            int rowCount(const QModelIndex &parent = QModelIndex()) const override { return parent.isValid() ? 0 : int(held.size()); }
            QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override
            {
                return role == Qt::DisplayRole && index.row() < held.size() ? QVariant(held.at(index.row())) : QVariant();
            }
            void add(const QStringList &more)
            {
                beginInsertRows(QModelIndex(), int(held.size()), int(held.size() + more.size()) - 1);
                held += more;
                endInsertRows();
            }
        } lines;
        Views::toSqlTextView pane(nullptr);
        pane.resize(700, 400);
        pane.show();
        wait(100);
        toSqlText *shown = pane.findChild<toSqlText*>();
        if (shown)
            shown->setHighlighter(toSqlText::Oracle);
        pane.setModel(&lines);
        QStringList source("create or replace package body p is\n");
        for (int i = 0; i < 6000; ++i)
            source << QString("  procedure p%1 is begin l_total := l_total + %1; end; -- line %1\n").arg(i);
        source << "end p;\n";
        QElapsedTimer took;
        took.start();
        // as a query delivers them: some hundred rows at a time
        for (int from = 0; from < source.size(); from += 500)
            lines.add(source.mid(from, 500));
        const qint64 filled = took.elapsed();
        const bool whole = shown && shown->text() == source.join(QString());
        step("Schema Browser: the source pane takes a package of 6,000 lines in well under a second",
             whole && filled < 600, QString("%1 ms; the text is the source: %2").arg(filled).arg(whole));
        pane.hide();
    }
    if (alive)
    {
        // a copy from the top of a long package body: the rich copy styles
        // what it writes, not the whole text (with the native lexer that took
        // seconds per thousand lines, on every Ctrl+C)
        m_doing = "Editor copy from a long text";
        toSqlText editor(nullptr);
        editor.resize(700, 400);
        editor.show();
        wait(100);
        // after the first showing, which picks the highlighter of the connection
        editor.setHighlighter(toSqlText::Oracle);
        QString body = "create or replace package body p is\n  /* a comment\n     over lines */\n  l_total number;\n";
        for (int i = 0; i < 4000; ++i)
            body += QString("  procedure p%1 is begin l_total := l_total + %1; end;\n").arg(i);
        body += "end p;\n";
        editor.setText(body);
        editor.setReadOnly(true);
        wait(300);
        const QString lexer = editor.lexer() ? editor.lexer()->metaObject()->className() : "none";
        const long length = editor.SendScintilla(QsciScintilla::SCI_GETLENGTH);
        const long before = editor.SendScintilla(QsciScintilla::SCI_GETENDSTYLED);
        editor.setSelection(3, 2, 3, 9);
        // how far the copy asks the lexer to style: the furthest position
        // Scintilla asks styling for, none when all it copies is styled
        long asked = 0;
        const QMetaObject::Connection counting = QObject::connect(&editor, &QsciScintillaBase::SCN_STYLENEEDED, &editor, [&](int position)
        {
            asked = std::max<long>(asked, position);
        });
        editor.copy();
        QObject::disconnect(counting);
        const long after = editor.SendScintilla(QsciScintilla::SCI_GETENDSTYLED);
        const QMimeData *copied = QApplication::clipboard()->mimeData();
        const bool rich = copied && (copied->hasHtml() || copied->hasFormat("text/rtf"));
        step("Editor: a copy from the top of a 4,000-line package styles what it copies, not the whole text, and keeps its colors",
             lexer == "toLexerOracle" && asked < length / 10 && rich && QApplication::clipboard()->text() == "l_total"
                 && (!copied->hasHtml() || copied->html().contains("l_total")),
             QString("%7: styling asked up to %1 of %2 for the copy (styled through %3 before, %4 after); text \"%5\", %6")
                 .arg(asked).arg(length).arg(before).arg(after).arg(QApplication::clipboard()->text(), rich ? "with colors" : "no colors", lexer));
        // a selection far below what is shown is styled before it is copied:
        // the word carries the color of its style, a keyword's, not the text's
        editor.setSelection(4003, 2, 4003, 11);
        editor.copy();
        const QMimeData *below = QApplication::clipboard()->mimeData();
        const QString html = below && below->hasHtml() ? below->html() : QString();
        const long at = editor.SendScintilla(QsciScintilla::SCI_GETSELECTIONSTART);
        const int style = int(editor.SendScintilla(QsciScintilla::SCI_GETSTYLEAT, at)) & 0x1f;
        const QColor color = editor.lexer() ? editor.lexer()->color(style) : QColor();
        const QString rgb = QString("rgb(%1,%2,%3)").arg(color.red()).arg(color.green()).arg(color.blue());
        step("Editor: a copy far below what is shown is styled first, so its words keep their colors",
             QApplication::clipboard()->text() == "procedure" && style != 0 && (!below || !below->hasHtml() || html.contains("color: " + rgb)),
             QString("text \"%1\", style %2 (%3), styled through %4 of %5")
                 .arg(QApplication::clipboard()->text()).arg(style).arg(rgb)
                 .arg(editor.SendScintilla(QsciScintilla::SCI_GETENDSTYLED)).arg(length));
        editor.hide();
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
        waitQuiet(15);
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
                    // the workspace marks the statement with a bracket: no second column of numbers there
                    const bool bracket = toLook::theme() == toLook::Theme::Flow;
                    step("Editor: the file's line numbers and the statement's line numbers each say which they are",
                         file.contains("file") && (bracket ? editor->marginWidth(2) == 0 : statement.contains("statement") && editor->marginWidth(2) > 0),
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
    // TORA_SMOKE_ONLY=storeexport: exports of all rows from the kept rows, alone
    if (m_pg && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("storeexport"))
    {
        storeExportTest();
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
    {
        stopAtEndTest();
        stopWordsTest();
        ownershipTest();
    }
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

    if (alive && m_oracle && qEnvironmentVariable("TORA_SMOKE_ONLY") != QLatin1String("package"))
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
    // TORA_SMOKE_ONLY=package: the steps up to here (start, saved passwords,
    // connect, the look) and a query with an export: the release's
    // packaging check
    if (alive && qEnvironmentVariable("TORA_SMOKE_ONLY") == QLatin1String("package"))
    {
        packageTest();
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
    // the rest of the steps, in their order: each part is a file of its own
    runPart2();
    runPart3();
    runPart8();
    runPart4();
    runPart5();
    runPart6();
    runPart7();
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
        waitQuiet(15);
        return loaded();
    };
    step("edit: the rows of " + table + " on the Data tab", column("ID") > 0 && column("NAME") > 0 && rowOf("1") >= 0 && shown("2") == "two",
         QString("%1 rows").arg(grid->editModel()->rowCount()));
    if (column("NAME") < 0 || rowOf("1") < 0)
        return;

    // 1. a cell is edited; leaving the row posts it
    bool typed = type("1", "ONE edited");
    grid->setCurrentIndex(grid->editModel()->index(rowOf("2"), column("NAME")));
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
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    loaded();
    step("edit: Rollback takes it back and reads the table again", !data->hasUncommitted() && shown("1") == "one" && otherSession(name + "1") == "one",
         "the tab shows: " + shown("1"));
    look("rollback");

    // 4. Post with the button, then Commit
    typed = type("2", "TWO edited");
    data->save();
    waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    const bool posted = data->hasUncommitted() && otherSession(name + "2") == "two";
    data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    loaded();
    step("edit: Post, then Commit: now the other session sees it", typed && posted && !data->hasUncommitted() && otherSession(name + "2") == "TWO edited",
         "posted and unseen: " + QString(posted ? "yes" : "no") + "; after the commit the other session sees: " + otherSession(name + "2"));
    look("commit");

    // 5. a row the database refuses (NAME is not null): what was posted before it stays, nothing is lost
    typed = type("3", "THREE edited");
    data->save();
    waitUntil([&] { return data->hasUncommitted() && !grid->editModel()->changed(); }, 15);
    step("edit: a second post after a commit", typed && data->hasUncommitted() && !grid->editModel()->changed() && otherSession(name + "3") == "three",
         QString("waits for a commit: %1; still edited: %2; last statements: %3").arg(data->hasUncommitted() ? "yes" : "no", grid->editModel()->changed() ? "yes" : "no",
                 data->findChild<QPlainTextEdit*>("Logging") ? data->findChild<QPlainTextEdit*>("Logging")->toPlainText().right(400) : QString("?")));
    look("second post");
    // the same row again before any commit, without reading in between
    typed = type("3", "THREE twice");
    data->save();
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
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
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
    waitUntil([&] { return !grid->editModel()->changed(); }, 15);
    reread();
    step("edit: a deleted row is posted: gone here, still there for another session", rowOf("1") < 0 && grid->editModel()->rowCount() == 3 && otherSession(name + "1") == "one",
         QString("%1 rows here; the other session sees row 1 as: %2").arg(grid->editModel()->rowCount()).arg(otherSession(name + "1")));
    look("delete a row");
    data->rollbackPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    loaded();
    step("edit: Rollback brings the deleted row back and takes the new one away", rowOf("1") >= 0 && rowOf("4") < 0 && grid->editModel()->rowCount() == 3 && otherSession(count) == "3",
         QString("%1 rows").arg(grid->editModel()->rowCount()));

    // 6. back to what the test found: row 2 gets its name again, committed
    type("2", "two");
    data->save();
    waitUntil([&] { return !grid->editModel()->changed(); }, 15);
    data->commitPosted();
    waitUntil([&] { return !data->hasUncommitted(); }, 15);
    waitQuiet(15);
    loaded();
    step("edit: the table is left as it was found", otherSession(name + "2") == "two" && otherSession(count) == "3" && !data->hasUncommitted(),
         "row 2 is: " + otherSession(name + "2"));
    look("edit test");

    // 7. Oracle: a row is found by its ROWID alone, whatever "Check Changes"
    // says, and the switch reads nothing again
    if (m_oracle)
    {
        m_doing = "edit, Check Changes switched";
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
        const QPointer<toResultModelEdit> reading = grid->editModel();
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
        step("edit: \"Check Changes\" is there; on or off the rows are found by ROWID alone, and switching it reads nothing again",
             mark && !mark->isHidden() && with == 1 && switchedOff == 1 && rowsOff == 3 && switchedOn == 1 && reading && reading == grid->editModel(),
             QString("key columns: %1 at first, %2 switched off (%3 rows), %4 switched on; the same reading: %5")
             .arg(with).arg(switchedOff).arg(rowsOff).arg(switchedOn).arg(reading && reading == grid->editModel()));

        // A second connection of the same login reads the table in a Schema
        // Browser of its own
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
        if (other)
        {
            toConnectionRegistrySing::Instance().changeConnection(*other);
            toBrowser *second = nullptr;
            for (toTool *tool : ToolsRegistrySing::Instance())
                if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*other))
                    second = qobject_cast<toBrowser*>(tool->createWindow());
            toResultTableData *data2 = nullptr;
            toResultTableViewEdit *grid2 = nullptr;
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
            }
            warned();
            // Commit and Rollback are for the connection in front: work that
            // waits on the first connection does not light them for this one
            if (second && browser)
            {
                toFileMenu &menu = toFileMenuSingle::Instance();
                // (a tab says what it holds when it comes to the front: the
                // waiting work is told once it is there)
                toWorkSpaceSingle::Instance().setCurrentTool(browser);
                wait(300);
                toGlobalEventSingle::Instance().setNeedCommit(browser, true);
                wait(100);
                const bool own = menu.commitAct->isEnabled() && menu.rollbackAct->isEnabled();
                toWorkSpaceSingle::Instance().setCurrentTool(second);
                wait(300);
                const bool others = menu.commitAct->isEnabled() || menu.rollbackAct->isEnabled();
                toGlobalEventSingle::Instance().setNeedCommit(browser, false);
                wait(100);
                step("Commit and Rollback follow the connection of the tab in front: work waiting on one connection does not light them for another",
                     own && !others,
                     QString("lit with the connection's own tab in front: %1; with the other connection's: %2").arg(own).arg(others));
            }
            if (second)
            {
                toWorkSpaceSingle::Instance().closeToolWidget(second);
                wait(500);
            }
            toConnectionRegistrySing::Instance().changeConnection(*m_connection);
            // A connection's own row ends that connection, whichever tab is in
            // front: the other connection and its tabs stay
            bool ended = false;
            QTreeWidget *tree = nullptr;
            for (QWidget *widget : QApplication::allWidgets())
                if (QMenu *menu = qobject_cast<QMenu*>(widget); menu && menu->property("assistantMenu").toString().startsWith("Connections tree"))
                    tree = qobject_cast<QTreeWidget*>(menu->parentWidget());
            if (!tree && qEnvironmentVariable("TORA_TEST_THEME") == "flow")
                step("Connections tree: Disconnect on a connection's row ends that connection alone, and is not the assistant's to trigger", false,
                     QString("not tried: the workspace has no connections tree; named like it: %1")
                     .arg([] { QStringList n; for (QWidget *w : QApplication::allWidgets()) if (w->objectName().contains("onnection")) n << w->objectName() + "/" + w->metaObject()->className(); return n.join(", "); }()));
            if (tree)
            {
                const QPointer<toConnection> there(other);
                other->setName("smoke second");
                QMenu *rowMenu = nullptr;
                for (QMenu *menu : tree->findChildren<QMenu*>())
                    if (menu->property("assistantMenu").isValid())
                        rowMenu = menu;
                const auto rows = [&]
                {
                    int open = 0;
                    for (int i = 0; i < tree->topLevelItemCount(); ++i)
                        if (tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() == 1)
                            ++open;
                    return open;
                };
                waitUntil([&] { return rows() == 2; }, 10);
                const int before = rows();
                int offered = 0;
                QAction *its = nullptr;
                QString refusal;
                for (int i = 0; rowMenu && i < tree->topLevelItemCount(); ++i)
                {
                    if (tree->topLevelItem(i)->data(0, Qt::UserRole).toInt() != 1)
                        continue;
                    tree->setCurrentItem(tree->topLevelItem(i));
                    emit rowMenu->aboutToShow();
                    for (QAction *action : rowMenu->actions())
                        if (action->objectName() == "flowTreeDisconnect")
                        {
                            ++offered;
                            if (action->text().contains("smoke second"))
                            {
                                its = action;
                                toAssistantContext::GuiAction described;
                                described.id = "connections_tree.disconnect";
                                described.text = action->text().remove(QChar('&'));
                                refusal = toAssistantTools::actionRefused(described);
                            }
                        }
                    if (its)
                        break;
                }
                const bool mineOpen = browser && browser->isVisible();
                // File, Close Connection names the connection in front, in whichever menu it shows
                toFileMenu &files = toFileMenuSingle::Instance();
                toConnectionRegistrySing::Instance().changeConnection(*other);
                wait(200);
                const QString closesOther = files.closeConnAct->text().remove(QChar('&'));
                toConnectionRegistrySing::Instance().changeConnection(*m_connection);
                wait(200);
                const QString closesMine = files.closeConnAct->text().remove(QChar('&'));
                step("File, Close Connection names the connection it closes, as soon as another connection comes to the front",
                     closesOther == "Close Connection smoke second" && closesMine == "Close Connection " + m_connection->label(),
                     QString("with the second in front: \"%1\"; with the first: \"%2\"").arg(closesOther, closesMine.left(20) + "..."));
                if (its)
                    its->trigger();
                waitUntil([&] { return rows() == 1; }, 15);
                bool mineLeft = false;
                try
                {
                    mineLeft = &toConnectionRegistrySing::Instance().currentConnection() == m_connection;
                }
                catch (...)
                {
                }
                ended = its && rows() == 1;
                step("Connections tree: Disconnect on a connection's row ends that connection alone, and is not the assistant's to trigger",
                     before == 2 && its && ended && mineLeft && mineOpen && browser && browser->isVisible() && refusal.contains("the user's to do"),
                     QString("rows of open connections before: %1, with the entry: %2; after: %3; the first connection is still the one in front: %4, "
                             "its Schema Browser open: %5; for the assistant: %6")
                     .arg(before).arg(offered).arg(rows()).arg(mineLeft).arg(browser && browser->isVisible()).arg(refusal.left(70)));
                Q_UNUSED(there);
            }
            if (!ended)
                try
                {
                    toConnectionRegistrySing::Instance().removeConnection(other);
                }
                catch (...)
                {
                }
        }
        step("edit: a second connection of the same login reads the same table in its own Schema Browser",
             other && otherKeys == 1 && otherRows == 3,
             other ? QString("key columns %1, %2 rows").arg(otherKeys).arg(otherRows) : why);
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
            waitUntil([&] { return !grid->editModel()->changed(); }, 15);
        }
        reread();
        step("edit: a copy of a row, posted and then changed, is the row that changes; the row it was copied from stays",
             made && shown("1") == "one" && shown("7") == "copy edited" && early == "one",
             QString("the copy was made: %1; row 1 is [%2], the copy is [%3]; row 1 after a change made at once: [%4]")
             .arg(made ? "yes" : "no", shown("1"), shown("7"), early));
        data->rollbackPosted();
        waitUntil([&] { return !data->hasUncommitted(); }, 15);
        waitQuiet(15);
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
            waitUntil([&] { return !data->hasUncommitted(); }, 15);
            waitQuiet(15);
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
