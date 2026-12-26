// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: an Oracle password that has expired. See
// tosmoketest.cpp.

#include "main/tosmoketestparts.h"
#include <QtCore/QDirIterator>
#include <QtCore/QRandomGenerator>
#include <QtWidgets/QStatusBar>
#include <atomic>
#include <mutex>
#include <thread>

// TORA_TEST_EXPIRED_USER names an account that may log in and need do no
// more; the login of the test must be able to alter it. The steps give it
// passwords of their own, which are never printed.
void toSmokeTest::expiredPasswordTest()
{
    const QString user = qEnvironmentVariable("TORA_TEST_EXPIRED_USER");
    if (user.isEmpty())
        return;
    m_doing = "an expired password";
    m_answersOwn = true;
    QStringList used;
    // every line logged from here on: the Logging window keeps the last ones only
    std::mutex logLock;
    QString logged;
    const auto logging = connect(&toLog::instance(), &toLog::lineAdded, this, [&](const QString &line)
    {
        const std::lock_guard<std::mutex> guard(logLock);
        logged += line + '\n';
    }, Qt::DirectConnection);
    const auto made = [&used]
    {
        QString word = "T";
        for (int i = 0; i < 4; ++i)
            word += QString::number(QRandomGenerator::system()->generate(), 36);
        return used << word.left(20) + "a1", used.last();
    };
    const auto alter = [this, &user](const QString &what)
    {
        toConnectionSubLoan loan(*m_connection);
        toQuery(loan, QString("alter user \"%1\" %2").arg(user, what), toQueryParams());
    };
    const auto give = [&alter](const QString &password)
    {
        alter(QString("identified by \"%1\" account unlock").arg(password));
    };
    const auto sessions = [this, &user]
    {
        return otherSession(QString("select count(*) from v$session where username = '%1'").arg(user)).toInt();
    };
    toPasswordStore &store = toPasswordStore::instance();
    const auto inKeychain = [this, &store](const QString &key)
    {
        toPasswordStore::Outcome got;
        bool answered = false;
        store.read(key, [&](const toPasswordStore::Outcome &outcome) { got = outcome; answered = true; });
        waitUntil([&] { return answered; }, 60);
        return got;
    };
    const auto keep = [this, &store](const QString &key, const QString &password)
    {
        bool answered = false;
        const auto done = [&](const toPasswordStore::Outcome &) { answered = true; };
        password.isEmpty() ? store.remove(key, done) : store.write(key, password, done);
        waitUntil([&] { return answered; }, 60);
    };
    const auto yes = [](bool is) { return QString(is ? "yes" : "no"); };

    // answers TOra's questions for the new password with the words given,
    // an empty one with Cancel; without words the question stays open
    const QString cancel = "";
    QStringList words;
    int asked = 0, together = 0;
    bool elsewhere = false;     // a window that is not the interface thread's
    QString told;               // the other windows
    // The question is above the code that waits for it: what is done while
    // it is open is done from here, once ready says so
    std::function<bool()> ready;
    std::function<void()> meanwhile;
    QTimer answer;
    connect(&answer, &QTimer::timeout, this, [&]
    {
        QInputDialog *question = nullptr;
        int open = 0;
        for (QWidget *each : QApplication::topLevelWidgets())
        {
            if (!each->isVisible())
                continue;
            if (each->thread() != thread())
                elsewhere = true;
            if (QInputDialog *box = qobject_cast<QInputDialog*>(each); box && box->windowTitle() == "Password expired")
                ++open, question = box;
            else if (QMessageBox *box = qobject_cast<QMessageBox*>(each); box && !box->text().contains("local index"))
            {
                told += box->text().simplified() + " ";
                box->reject();
            }
        }
        together = std::max(together, open);
        if (!question || (ready && !ready()))
            return;
        if (meanwhile)
            return std::exchange(meanwhile, nullptr)();
        if (words.isEmpty())
            return;
        ++asked;
        const QString word = words.takeFirst();
        question->setTextValue(word);
        word == cancel ? question->reject() : question->accept();
    });
    answer.start(50);
    const auto start = [&](const QStringList &answers)
    {
        words = answers;
        asked = together = 0;
        elsewhere = false;
        told.clear();
        ready = nullptr;
        meanwhile = nullptr;
    };
    const auto questionOpen = [&]
    {
        for (QWidget *each : QApplication::topLevelWidgets())
            if (each->isVisible() && qobject_cast<QInputDialog*>(each))
                return true;
        return false;
    };

    // threads that open a session themselves, as the Data tab, Import and
    // the debugger do; what each came to
    struct Workers
    {
        std::mutex lock;
        QStringList results;
        std::atomic<int> over { 0 };
        std::vector<std::thread> threads;
        void start(toConnection &connection, int many)
        {
            for (int i = 0; i < many; ++i)
                threads.emplace_back([this, use = toConnectionUse(connection), &connection]
                {
                    QString result;
                    try
                    {
                        toConnectionSubLoan loan(connection);
                        toQuery query(loan, "select user from dual", toQueryParams());
                        result = (QString) query.readValue();
                    }
                    catch (const QString &problem)
                    {
                        result = problem.simplified();
                    }
                    const std::lock_guard<std::mutex> guard(lock);
                    results << result;
                    ++over;
                });
        }
        ~Workers()
        {
            for (std::thread &each : threads)
                each.join();
        }
    };
    // every idle session of the pool taken: the next one has to log in
    const auto occupy = [this](toConnection &connection)
    {
        std::vector<std::unique_ptr<toConnectionSubLoan>> taken;
        // (one that TOra still used comes back a little later)
        for (int quiet = 0; quiet < 5 && taken.size() < 20;)
        {
            waitQuiet(15);
            quiet = connection.sessionsWhere().startsWith("idle 0,") ? quiet + 1 : 0;
            while (!connection.sessionsWhere().startsWith("idle 0,") && taken.size() < 20)
                taken.emplace_back(new toConnectionSubLoan(connection));
            wait(100);
        }
        return taken;
    };

    toConnectionOptions options = m_connection->connectionOptions();
    options.username = user;
    options.schema.clear();
    const QString entry = "smoke:expired-password", entry2 = "smoke:expired-password, its other connection";
    toConnection *open = nullptr, *second = nullptr;
    try
    {
        // ---- the login
        {
            const QString old = made(), fresh = made();
            give(old);
            alter("password expire");
            start({ fresh, fresh });
            options.password = old;
            std::unique_ptr<toConnection> other(new toConnection(options));
            const QString version = other->version();
            QString text, who;
            try
            {
                text = toSQL::string("Global:Now", *other);
                toConnectionSubLoan loan(*other);
                toQuery query(loan, "select user from dual", toQueryParams());
                who = (QString) query.readValue();
            }
            catch (const QString &problem)
            {
                text = problem;
            }
            const int during = sessions();
            const bool kept = other->password() == fresh;
            toConnectionRegistry::discard(other.release());
            waitUntil([&] { return sessions() == 0; }, 10);
            const int after = sessions();
            step("Expired password: the new one is asked for twice at login, and the connection knows the database's version as any other",
                 asked == 2 && kept && version == m_connection->version() && text == toSQL::string("Global:Now", *m_connection)
                 && who == user && during == 1 && after == 0,
                 QString("asked %1 times, version %2 and %3 with a login that has not expired, TOra's statement: %4, logged in as %5, "
                         "sessions %6 and after closing %7")
                 .arg(asked).arg(version, m_connection->version(), text.simplified().left(60), who).arg(during).arg(after));
        }

        // ---- the connection dialog, with a password the keychain holds: Test, then Connect
        {
            const QString address = QString(m_connection->database()).remove(QRegularExpression("^//"));
            const QString old = made(), second = made(), third = made();
            give(old);
            alter("password expire");
            QString key, by[2];
            bool changed[2] = { false, false };
            for (const bool test : { true, false })
            {
                toNewConnection dialog(m_window);
                dialog.show();
                wait(200);
                dialog.Provider->setCurrentIndex(dialog.Provider->findData(m_connection->provider()));
                wait(100);
                dialog.Host->setCurrentText(address.section('/', 0, 0).section(':', 0, 0));
                if (const int port = address.section('/', 0, 0).section(':', 1).toInt())
                    dialog.Port->setValue(port);
                dialog.Database->setCurrentText(address.section('/', 1));
                dialog.Username->setText(user);
                dialog.Password->setText(test ? old : second);
                key = toSavedPasswords::key(dialog.Provider->currentText(), user, dialog.Host->currentText(), dialog.Port->value(),
                                            dialog.Database->currentText());
                if (test)
                    keep(key, old);
                else
                    alter("password expire");
                const QString wanted = test ? second : third;
                start({ wanted, wanted });
                if (test)
                    dialog.testConnectionButton->click();
                else
                    dialog.accept();
                wait(300);
                const toPasswordStore::Outcome kept = inKeychain(key);
                changed[test ? 0 : 1] = kept.ok && kept.password == wanted && asked == 2 && dialog.Password->text() == wanted;
                by[test ? 0 : 1] = QString("asked %1 times, the keychain has the new one: %2, the form: %3")
                                   .arg(asked).arg(yes(kept.password == wanted), yes(dialog.Password->text() == wanted));
                if (test)
                    dialog.reject();
                else if (toConnection *made = dialog.connection())
                    toConnectionRegistry::discard(made);
            }
            keep(key, QString());
            step("Expired password: changed in the connection dialog, with Test as with Connect, it is the new one in the keychain",
                 changed[0] && changed[1], QString("Test: %1; Connect: %2").arg(by[0], by[1]));
        }

        // ---- it expires while TOra is connected, a row edited on the Data tab
        QString now = made();
        give(now);
        options.password = now;
        options.schema = "SYS";
        options.savedAs = entry;
        keep(entry, now);
        open = new toConnection(options);
        toConnectionRegistrySing::Instance().addConnection(open);
        // the same login once more, with its own schema
        toConnectionOptions its2 = options;
        its2.schema = user;
        its2.savedAs = entry2;
        keep(entry2, now);
        second = new toConnection(its2);
        toConnectionRegistrySing::Instance().addConnection(second);
        toConnectionRegistrySing::Instance().changeConnection(*open);
        // (the rows of a temporary table have no ORA_ROWSCN)
        qputenv("TORA_TEST_NO_ROWSCN_TABLE", "PLAN_TABLE$");
        toBrowser *browser = nullptr;
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QString::fromLatin1(tool->menuItem()).remove(QChar('&')) == "Schema Browser" && tool->canHandle(*open))
                browser = qobject_cast<toBrowser*>(tool->createWindow());
        if (browser)
        {
            toWorkSpaceSingle::Instance().setCurrentTool(browser);
            toAssistantGui::setControl(browser, "browserObjectType", "Tables");
            wait(1000);
            for (QTabWidget *tabs : browser->findChildren<QTabWidget*>())
                for (int i = 0; i < tabs->count(); ++i)
                    if (tabs->isVisible() && tabs->tabText(i).remove('&') == "Data")
                        tabs->setCurrentIndex(i);
        }
        waitQuiet(15);
        // PLAN_TABLE$ is every login's to change, and holds only the rows of
        // the session: each session of the pool gets one, with its number
        {
            auto all = occupy(*open);
            for (size_t i = 0; i < all.size(); ++i)
            {
                toQuery query(*all[i], QString("insert into sys.plan_table$ (statement_id, remarks) values ('%1', 'as it was')").arg(i), toQueryParams());
                query.eof();
                (*all[i])->commit();
            }
        }
        toResultTableData *data = nullptr;
        toResultTableViewEdit *grid = nullptr;
        if (browser && openData(browser, "PLAN_TABLE$", data, grid))
        {
            const auto column = [&](const QString &heading)
            {
                for (int c = 0; c < grid->editModel()->columnCount(); ++c)
                    if (!grid->isColumnHidden(c) && grid->editModel()->headerData(c, Qt::Horizontal).toString().toUpper() == heading)
                        return c;
                return -1;
            };
            const auto cell = [&](int row, const QString &heading) { return grid->editModel()->index(row, column(heading)).data(Qt::EditRole).toString(); };
            // (without going to the row: leaving one posts it)
            const auto set = [&](int row, const QString &text)
            {
                return grid->editModel()->setData(grid->editModel()->index(row, column("REMARKS")), text, Qt::EditRole);
            };
            const auto rows = [&]
            {
                QStringList all;
                for (int r = 0; r < grid->editModel()->rowCount(); ++r)
                    all << cell(r, "REMARKS");
                all.sort();
                return all.join(",");
            };
            const QString number = cell(0, "STATEMENT_ID");
            grid->addRecord();
            wait(500);
            bool added = false, typed = false;
            for (int r = 0; r < grid->editModel()->rowCount(); ++r)
                (cell(r, "STATEMENT_ID").isEmpty() ? added : typed) = set(r, cell(r, "STATEMENT_ID").isEmpty() ? "added" : "edited");
            const QString before = rows();
            const bool early = data->hasUncommitted();

            auto busy = occupy(*open);
            alter("password expire");
            const QString fresh = made();
            start({ fresh, fresh });
            // the user takes longer to answer than a Post may take
            QElapsedTimer thinking;
            thinking.start();
            ready = [&] { return thinking.elapsed() > 8000; };
            if (m_window && m_window->statusBar())
                m_window->statusBar()->clearMessage();
            data->save();
            wait(500);
            ready = nullptr;
            QString said = told;
            if (m_window && m_window->statusBar())
                said += m_window->statusBar()->currentMessage();
            for (QWidget *top : QApplication::topLevelWidgets())
                if (toMessage *message = qobject_cast<toMessage*>(top); message && message->isVisible())
                {
                    said += " " + message->Message->text();
                    message->Message->clear();
                    message->hide();
                }
            const bool still = grid->editModel()->changed() && rows() == before && !data->hasUncommitted();
            const bool kept = inKeychain(entry).password == fresh && open->password() == fresh;
            const bool both = inKeychain(entry2).password == fresh && second->password() == fresh;
            step("Expired password: a Post that needs a new session says so, the rows edited and added stay as they were, "
                 "and the new password is asked for in the interface thread and saved, for the login's other connection too",
                 typed && added && before == "added,edited" && !early && still && asked == 2 && together == 1 && !elsewhere && kept && both
                 && said.contains("has expired") && said.contains("Nothing was done"),
                 QString("typed %1, added %2, the grid before [%3] and after [%4], still to be posted %5; asked %6 times, %7 at once, "
                         "on another thread %8; the connection and the keychain have the new one: %9, those of the login's other connection: %10; said: %11")
                 .arg(yes(typed), yes(added), before, rows(), yes(grid->editModel()->changed())).arg(asked).arg(together)
                 .arg(yes(elsewhere), yes(kept), yes(both), said.simplified().left(200)));

            // the same Post again, in the session that has the row
            int its = 0;
            for (auto &each : busy)
            {
                bool holds = false;
                {
                    toQuery query(*each, "select max(statement_id) from sys.plan_table$", toQueryParams());
                    holds = (QString) query.readValue() == number;
                }
                if (holds && !its++)
                    each.reset();
            }
            wait(300);
            data->save();
            waitUntil([&] { return !grid->editModel()->changed(); }, 10);
            const bool posted = !grid->editModel()->changed() && data->hasUncommitted();
            data->commitPosted();
            waitUntil([&] { return !data->hasUncommitted(); }, 10);
            waitQuiet(15);
            const QString after = rows();
            step("Expired password: the same Post goes through afterwards, with the row edited and the row added",
                 its == 1 && posted && !data->hasUncommitted() && after == "added,edited",
                 QString("its session found %1, posted %2, the grid after Commit [%3]").arg(its).arg(yes(posted), after));
            if (kept)
                now = fresh;
        }
        qunsetenv("TORA_TEST_NO_ROWSCN_TABLE");
        toConnectionRegistrySing::Instance().removeConnection(std::exchange(second, nullptr));

        // ---- threads that meet it together; Cancel, two different words, a word the server refuses
        {
            auto busy = occupy(*open);
            alter("password expire");
            start({ cancel });
            QStringList results;
            QString here;
            bool stayed = false;
            {
                Workers two;
                ready = [&] { return two.over == 2; };
                meanwhile = [&]
                {
                    // a statement of the interface thread while the question is open
                    try
                    {
                        toConnectionSubLoan loan(*open);
                        here = "got a session";
                    }
                    catch (const QString &problem)
                    {
                        here = problem.simplified();
                    }
                    stayed = questionOpen();
                };
                two.start(*open, 2);
                waitUntil([&] { return two.over == 2 && words.isEmpty(); }, 20);
                wait(300);
                results = two.results;
                ready = nullptr;
            }
            const int once = asked, most = together;
            const bool other = elsewhere;
            const bool untouched = open->password() == now && inKeychain(entry).password == now;
            const bool said = results.size() == 2 && results.filter("has expired").size() == 2;

            // each on its own, a new question every time
            const auto again = [&](const QStringList &answers)
            {
                start(answers);
                Workers one;
                one.start(*open, 1);
                waitUntil([&] { return one.over == 1 && words.isEmpty() && !questionOpen(); }, 20);
                wait(500);
                return told.simplified();
            };
            const QString differ = again({ made(), made() });
            const QString tooLong = QString("T").repeated(1200);
            const QString refused = again({ tooLong, tooLong });
            const bool same = open->password() == now && inKeychain(entry).password == now;
            const QString fresh = made();
            const QString fine = again({ fresh, fresh });
            now = fresh;
            QStringList with;
            {
                Workers two;
                start({});
                two.start(*open, 2);
                waitUntil([&] { return two.over == 2; }, 20);
                with = two.results;
            }
            step("Expired password: two threads that need a session get an error and TOra asks once; Cancel, two different passwords and one "
                 "the server refuses change nothing; with the new one they log in",
                 said && once == 1 && most == 1 && !other && stayed && here.contains("Answer TOra's question") && untouched
                 && differ.contains("was not changed") && refused.contains("was not changed") && same && fine.isEmpty()
                 && with == QStringList({ user, user }) && asked == 0 && open->password() == fresh && inKeychain(entry).password == fresh,
                 QString("both told %1, asked %2 times, %3 at once, on another thread %4; the interface thread meanwhile: %5; after Cancel as before %6; "
                         "different: %7; refused: %8; as before %9; then: %10; new sessions: %11")
                 .arg(yes(said)).arg(once).arg(most).arg(yes(other), here.left(120), yes(untouched), differ.left(80), refused.left(160))
                 .arg(yes(same), fine.isEmpty() ? QString("changed") : fine, with.join(",")));
        }

        // ---- the connection is closed while the question is open; no entry is made where none was
        {
            keep(entry, QString());
            {
                auto busy = occupy(*open);
                alter("password expire");
                const QString fresh = made();
                start({ fresh, fresh });
                Workers one;
                one.start(*open, 1);
                waitUntil([&] { return one.over == 1 && words.isEmpty(); }, 20);
                wait(300);
                now = fresh;
            }
            const bool none = inKeychain(entry).missing && open->password() == now;
            auto busy = occupy(*open);
            alter("password expire");
            const int deleted = toConnectionDispatch::deleted();
            bool held = false;
            start({ cancel });
            {
                Workers one;
                ready = [&] { return one.over == 1; };
                meanwhile = [&]
                {
                    busy.clear();
                    toConnectionRegistrySing::Instance().removeConnection(std::exchange(open, nullptr));
                    held = questionOpen() && toConnectionDispatch::deleted() == deleted;
                };
                one.start(*open, 1);
                waitUntil([&] { return one.over == 1 && words.isEmpty(); }, 20);
                ready = nullptr;
            }
            const bool gone = waitUntil([&] { return toConnectionDispatch::deleted() > deleted; }, 10);
            waitUntil([&] { return sessions() == 0; }, 10);
            const int left = sessions();
            step("Expired password: nothing is saved where nothing was; a connection closed while TOra asks is let go after the answer",
                 none && held && gone && left == 0,
                 QString("no entry made %1; kept while the question was open %2, let go after it %3; sessions left %4")
                 .arg(yes(none), yes(held), yes(gone)).arg(left));
        }
    }
    catch (const QString &problem)
    {
        step("Expired password: the steps ran to their end", false, problem.simplified());
    }
    keep(entry, QString());
    keep(entry2, QString());
    if (second)
        toConnectionRegistrySing::Instance().removeConnection(second);
    if (open)
        toConnectionRegistrySing::Instance().removeConnection(open);
    toConnectionRegistrySing::Instance().changeConnection(*m_connection);

    // ---- no password in what TOra wrote or keeps for its Logging window; a
    // word that was written on purpose has to be found there
    {
        const QString marker = "marker" + QString::number(QRandomGenerator::system()->generate(), 36);
        toLog::instance().append(marker);
        fprintf(stderr, "%s\n", qPrintable(marker));
        fflush(stderr);
        wait(1000);
        disconnect(logging);
        int files = 0;
        QStringList found, marked;
        const auto look = [&](const QString &where, const QString &text)
        {
            for (const QString &word : std::as_const(used))
                if (text.contains(word))
                    found << where;
            if (text.contains(marker))
                marked << where;
        };
        QSet<QString> folders { QFileInfo(QSettings().fileName()).absolutePath() };
        for (const QString &oracle : QDir::home().entryList({ "oradiag_*" }, QDir::Dirs))
            folders << QDir::home().filePath(oracle);
        for (const auto place : { QStandardPaths::AppConfigLocation, QStandardPaths::AppDataLocation, QStandardPaths::CacheLocation })
            folders << QStandardPaths::writableLocation(place);
        for (const QString &folder : std::as_const(folders))
            for (QDirIterator each(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); each.hasNext();)
            {
                QFile file(each.next());
                if (!file.open(QIODevice::ReadOnly))
                    continue;
                ++files;
                const QByteArray bytes = file.readAll();
                look(file.fileName(), QString::fromLatin1(bytes));
            }
        // the error output, where a debug build writes its log
        qint64 errors = -1;
        if (QFile output(QFile::symLinkTarget("/proc/self/fd/2")); QFileInfo(output.fileName()).isFile() && output.open(QIODevice::ReadOnly))
        {
            const QByteArray bytes = output.readAll();
            errors = bytes.size();
            look("the error output", QString::fromLatin1(bytes));
        }
        look("the log", logged);
        step("Expired password: none of the passwords, old or new, is in TOra's files or its log",
             found.isEmpty() && files > 0 && marked.contains("the log") && (errors < 0 || marked.contains("the error output")),
             QString("%1 passwords looked for in %2 files, %3 log lines and %4 bytes of error output: %5; the marker was found in %6")
             .arg(used.size()).arg(files).arg(logged.count('\n')).arg(errors)
             .arg(found.isEmpty() ? QString("none") : "FOUND in " + found.join(", "), marked.join(" and ")));
    }
    m_answersOwn = false;
}
