// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The smoke test, part: life. See tosmoketest.cpp.

#include "main/tosmoketestparts.h"
#include <atomic>
#include <QtCore/QThread>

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
        make->commit();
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
    // what another session sees of the names of this run
    const auto others = [&](const QString &catalog, const QString &column, const QString &name)
    {
        toConnectionSubLoan observer(*m_connection);
        return ask(observer, QString("select count(*) from %1 where %2 = '%3'").arg(catalog, column, name));
    };
    const auto caught = [](toConnectionSubLoan &lent)
    {
        try
        {
            lent->commit();
        }
        catch (const QString &e)
        {
            return e.simplified();
        }
        return QString();
    };
    const auto emptied = [&](toConnectionSubLoan &lent)
    {
        ask(lent, "delete from public." + scratch);
        lent->commit();
    };
    const QString held = "cannot run while a transaction is open", undone = "Nothing was committed";
    scenario("a definition after a change that waits", [&](toConnectionSubLoan &lent)
    {
        ask(lent, once);
        onto(lent);
        const QString error = refused(lent, "create table public." + never + " (x integer)");
        QString problem = error.isEmpty() ? QString() : "the statement said: " + error + ". ";
        problem += expect("tables its session sees", ask(lent, "select count(*) from pg_tables where tablename = '" + never + "'"), "1");
        problem += expect("tables another session sees", others("pg_tables", "tablename", never), "0");
        problem += expect("rows another session sees", seen(), "0");
        problem += lent->hasTransaction() ? QString() : "no transaction is open. ";
        lent->rollback();
        problem += expect("tables after the rollback", ask(lent, "select count(*) from pg_tables where tablename = '" + never + "'"), "0");
        return problem + expect("rows after the rollback", seen(), "0");
    });
    scenario("a view with a column named concurrently", [&](toConnectionSubLoan &lent)
    {
        const QString view = scratch + "_v";
        const QString error = refused(lent, "create view public." + view + " as select 1 as concurrently");
        QString problem = error.isEmpty() ? QString() : "the statement said: " + error + ". ";
        problem += expect("views its session sees", ask(lent, "select count(*) from pg_views where viewname = '" + view + "'"), "1");
        problem += expect("views another session sees", others("pg_views", "viewname", view), "0");
        lent->rollback();
        return problem + expect("views after the rollback", others("pg_views", "viewname", view), "0");
    });
    for (const QString &outside : { "vacuum public." + scratch, "create index concurrently " + scratch + "_c on public." + scratch + " (id)" })
    {
        const QString word = outside.section(' ', 0, 0);
        scenario(word + " with a change waiting, then Commit", [&](toConnectionSubLoan &lent)
        {
            ask(lent, once);
            const QString error = refused(lent, outside);
            QString problem = error.contains(held) ? QString() : "the statement said: " + error + ". ";
            problem += lent->hasTransaction() ? QString() : "no transaction is open. ";
            problem += expect("rows before the commit", seen(), "0");
            problem += expect("commit", caught(lent), QString());
            problem += expect("rows", seen(), "1");
            emptied(lent);
            return problem + expect("indexes", others("pg_indexes", "indexname", scratch + "_c"), "0");
        });
        scenario(word + " with a change waiting, then COMMIT typed", [&](toConnectionSubLoan &lent)
        {
            ask(lent, once);
            const QString error = refused(lent, outside);
            QString problem = error.contains(held) ? QString() : "the statement said: " + error + ". ";
            problem += expect("commit", refused(lent, "commit"), QString());
            problem += expect("rows", seen(), "1");
            emptied(lent);
            return problem;
        });
        scenario(word + " with a definition waiting, then Commit", [&](toConnectionSubLoan &lent)
        {
            ask(lent, "create table public." + never + " (x integer)");
            const QString error = refused(lent, outside);
            QString problem = error.contains(held) ? QString() : "the statement said: " + error + ". ";
            problem += expect("commit", caught(lent), QString());
            problem += expect("tables", others("pg_tables", "tablename", never), "1");
            ask(lent, "drop table public." + never);
            lent->commit();
            return problem + expect("tables left", others("pg_tables", "tablename", never), "0");
        });
        scenario(word + " in a transaction that had failed", [&](toConnectionSubLoan &lent)
        {
            ask(lent, "begin");
            ask(lent, once);
            refused(lent, "release savepoint tora_smoke_never_set");
            const QString error = refused(lent, outside);
            QString problem = error.contains(held) ? QString() : "the statement said: " + error + ". ";
            problem += caught(lent).contains(undone) ? QString() : "the commit did not say that nothing was committed. ";
            return problem + expect("rows", seen(), "0");
        });
    }
    scenario("commands for outside a transaction, none open", [&](toConnectionSubLoan &lent)
    {
        const QString index = scratch + "_c";
        // a concurrent build waits for every older snapshot in the database: bounded, and what it waited for is named
        readGridsToEnd();
        ask(lent, "set statement_timeout = '20s'");
        QString problem = expect("vacuum", refused(lent, "vacuum public." + scratch), QString());
        problem += expect("create", refused(lent, "create unique index concurrently " + index + " on public." + scratch + " (id)"), QString());
        problem += expect("indexes made", others("pg_indexes", "indexname", index), "1");
        problem += expect("reindex", refused(lent, "reindex index concurrently public." + index), QString());
        problem += expect("reindex of the table", refused(lent, "reindex (concurrently) table public." + scratch), QString());
        problem += lent->hasTransaction() ? "a transaction is open. " : "";
        problem += expect("drop", refused(lent, "drop index concurrently public." + index), QString());
        if (!problem.isEmpty())
        {
            refused(lent, "drop index if exists public." + index);
            refused(lent, "commit");
            toConnectionSubLoan observer(*m_connection);
            problem += "Sessions with a snapshot: " + ask(observer, "select coalesce(string_agg(pid || ' ' || state || ' ' || left(query, 70), ' ; '), 'none') "
                       "from pg_stat_activity where backend_xmin is not null and pid <> pg_backend_pid()") + ". ";
        }
        ask(lent, "reset statement_timeout");
        return problem + expect("indexes left", others("pg_indexes", "indexname", index), "0");
    });
    scenario("Commit of a transaction that failed", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, once);
        onto(lent);
        const QString error = refused(lent, "release savepoint tora_smoke_never_set");
        const QString next = refused(lent, where);
        QString problem = (error.isEmpty() ? "the release ran. " : "") + (next.contains("25P02") || next.contains("aborted") ? QString() : "the transaction had not failed: " + next + ". ");
        const QString said = caught(lent);
        problem += said.contains(undone) ? QString() : "the commit said: " + said + ". ";
        problem += lent->hasTransaction() ? "a transaction is still open. " : "";
        problem += expect("schema", ask(lent, where), other);
        return problem + expect("rows", seen(), "0");
    });
    scenario("COMMIT typed in a transaction that failed", [&](toConnectionSubLoan &lent)
    {
        ask(lent, "begin");
        ask(lent, once);
        refused(lent, "release savepoint tora_smoke_never_set");
        const QString said = refused(lent, "commit");
        QString problem = said.contains(undone) ? QString() : "the commit said: " + said + ". ";
        problem += lent->hasTransaction() ? "a transaction is still open. " : "";
        return problem + expect("rows", seen(), "0");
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
    // A transaction before every statement, as psql with AUTOCOMMIT off:
    // whatever a statement turns out to do can be rolled back, and one that
    // wrote nothing leaves nothing open. The server is the witness.
    {
        const QString pathWrong = wrong.join(" | ");
        wrong.clear();
        const QString f = "public." + scratch + "_f()";
        const auto state = [&](const QString &pid)
        {
            toConnectionSubLoan observer(*m_connection);
            return ask(observer, "select state from pg_stat_activity where pid = " + pid);
        };
        const auto open = [](toConnectionSubLoan &lent) { return QString(lent->hasTransaction() ? "open" : "none"); };
        QString made;
        try
        {
            toConnectionSubLoan make(*m_connection);
            ask(make, "create function " + f + " returns integer language sql as $$ insert into public." + scratch + " values (9) returning 1 $$");
            make->commit();
        }
        catch (const QString &error)
        {
            made = error.simplified();
        }
        scenario("a query", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            const QString got = ask(lent, "select 41 + 1");
            return expect("value", got, "42") + expect("transaction", open(lent), "none") + expect("server", state(pid), "idle");
        });
        scenario("a query that calls a function that writes, rolled back", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            const QString got = ask(lent, "select " + f);
            const QString held = expect("value", got, "1") + expect("transaction", open(lent), "open") + expect("server", state(pid), "idle in transaction")
                                 + expect("rows seen by another session", seen(), "0");
            lent->rollback();
            return held + expect("rows after the rollback", seen(), "0") + expect("transaction after it", open(lent), "none");
        });
        scenario("the same, committed, and its row locked by a query", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            ask(lent, "with x as (select 1 as merge) select " + f + " from x");
            const QString before = expect("rows seen before the commit", seen(), "0");
            lent->commit();
            const QString kept = expect("rows after the commit", seen(), "1") + expect("transaction after it", open(lent), "none");
            ask(lent, "select id from public." + scratch + " where id = 9 for update");
            const QString locked = expect("transaction after FOR UPDATE", open(lent), "open");
            lent->rollback();
            // FOR UPDATE that finds no row locks nothing
            ask(lent, "select id from public." + scratch + " where id = -1 for update");
            const QString none = expect("transaction after FOR UPDATE of no row", open(lent), "none") + expect("server", state(pid), "idle");
            ask(lent, "delete from public." + scratch);
            lent->commit();
            return before + kept + locked + none + expect("rows left", seen(), "0");
        });
        scenario("a change behind a comment that names a query", [&](toConnectionSubLoan &lent)
        {
            ask(lent, "/* select */ -- with\ninsert into public." + scratch + " values (8)");
            const QString held = expect("transaction", open(lent), "open") + expect("rows seen by another session", seen(), "0");
            lent->rollback();
            return held + expect("rows after the rollback", seen(), "0");
        });
        scenario("a query whose rows are not all read", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            QString during;
            {
                toQuery query(lent, "select generate_series(1, 200000)", toQueryParams());
                query.readValue();
                during = expect("transaction while rows wait", open(lent), "none");
            }
            return during + expect("transaction after", open(lent), "none") + expect("server", state(pid), "idle")
                   + expect("the next statement", ask(lent, "select 5"), "5");
        });
        scenario("a writing query whose rows are not all read", [&](toConnectionSubLoan &lent)
        {
            {
                toQuery query(lent, "select " + f + " from generate_series(1, 200000)", toQueryParams());
                query.readValue();
            }
            // stopped and undone, or ended and open: nothing is committed either way
            const QString held = expect("rows seen by another session", seen(), "0");
            if (lent->hasTransaction())
                lent->rollback();
            return held + expect("rows after", seen(), "0") + expect("the next statement", ask(lent, "select 5"), "5");
        });
        scenario("a query that fails", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            const QString error = refused(lent, "select 1 / (select count(*) from public." + scratch + ")");
            return QString(error.isEmpty() ? "it ran. " : "") + expect("transaction", open(lent), "none") + expect("server", state(pid), "idle")
                   + expect("the next statement", ask(lent, "select 5"), "5");
        });
        scenario("a setting of the session, and what runs outside a transaction only", [&](toConnectionSubLoan &lent)
        {
            const QString pid = ask(lent, "select pg_backend_pid()");
            ask(lent, "set search_path to pg_catalog");
            const QString set = expect("schema", ask(lent, where), "pg_catalog") + expect("transaction", open(lent), "none")
                                + expect("server", state(pid), "idle");
            const QString vacuum = refused(lent, "vacuum public." + scratch);
            // SET LOCAL is the transaction's own: it stays open for it
            ask(lent, "set local statement_timeout = 0");
            const QString local = expect("transaction after SET LOCAL", open(lent), "open");
            lent->rollback();
            return set + (vacuum.isEmpty() ? QString() : "VACUUM: " + vacuum + ". ") + local;
        });
        try
        {
            toConnectionSubLoan drop(*m_connection);
            ask(drop, "drop function if exists " + f);
            drop->commit();
        }
        catch (const QString &error)
        {
            wrong << "dropping the function of the test: " + error.simplified();
        }
        step("PostgreSQL: every statement runs in a transaction, so a change a query makes can be rolled back, and a statement that wrote nothing leaves none open",
             made.isEmpty() && wrong.isEmpty(), made.isEmpty() ? wrong.join(" | ") : "not tried: the function of the test was not made: " + made);
        wrong = pathWrong.isEmpty() ? QStringList() : QStringList(pathWrong);
    }
    try
    {
        toConnectionSubLoan drop(*m_connection);
        ask(drop, "drop table if exists public." + never);
        ask(drop, "drop table public." + scratch);
        drop->commit();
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
    // The database ends the session while its values are held: a cell goes
    // on showing what was read with its row, the whole value says that it
    // could not be read, and the values are dropped all the same.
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
        killedShown = !clob || !blob ? QString("not LOB values")
                      : clob->displayData().left(22) + " / " + (clob->editData().contains("could not be read") ? "the CLOB could not be read" : clob->editData().right(60).simplified())
                        + " / " + (blob->editData().contains("could not be read") ? "the BLOB could not be read" : blob->editData().right(60).simplified());
        killed.kept.clear();
    }
    step("Oracle: LOB values of a grid are shown, edited and dropped after their session was given up, and its session at the database ends with them",
         problem.isEmpty() && controlShown == wanted && goneShown == wanted && control.ended == 0 && gone.ended == 1 && unread.ended == 1
         && goneLife == "1 then 0" && unreadLife == "1 then 0"
         && killedShown == "{clob}text of the test / the CLOB could not be read / the BLOB could not be read",
         QString("%1session given up (%3 of TOra's ended): %4; at the database with the values, then without: %5; "
                 "dropped unread (%6 ended): %7; ended by the database, the cell shows and the whole values say: %8; session kept: %2")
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
        waitQuiet(15);
        const QList<toToolWidget*> before = toWorkSpaceSingle::Instance().toolWindowList();
        toConnectionRegistrySing::Instance().changeConnection(*other);
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*other))
                tool->createWindow();
        waitQuiet(15);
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
                // by its text: a message box on macOS has no window title
                QAbstractButton *wanted = box && box->text().startsWith("Save changes") ? box->button(button) : nullptr;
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

// Stop of a statement that has just ended by itself: the interface thread is
// busy and has not heard of the end, and the statement's worker is gone, so
// nobody answers the stop. Once without rows (from the moment its columns
// are told), once after the last row.
void toSmokeTest::stopAtEndTest()
{
    m_doing = "Stop as a statement ends";
    const QString one = m_mysql || m_pg ? "select 1" : "select 1 from dual";
    const QString none = m_mysql ? "do 1" : m_pg ? "do $$ begin null; end $$" : "begin null; end;";
    for (const bool rows : { false, true })
    {
        const QString title = rows ? QString("Stop just after a query's last row returns at once, and its session runs the next statement")
                                   : QString("Stop of a statement that has just ended by itself returns at once, and its session runs the next statement");
        waitQuiet();
        QSharedPointer<toConnectionSubLoan> lent;
        try
        {
            lent.reset(new toConnectionSubLoan(*m_connection));
        }
        catch (const QString &error)
        {
            step(title, false, error);
            continue;
        }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        qint64 took = -1;
        bool held = false, entered = false;
        int dones = 0, errors = 0;
        QString failure;
        toEventQuery *query = new toEventQuery(this, lent, rows ? one : none, toQueryParams(), toEventQuery::READ_ALL);
        // the interface thread stays in here, as one that draws a grid does,
        // until the statement is over and its worker has been deleted
        const auto stop = [&]
        {
            if (entered)
                return;
            entered = true;
            QElapsedTimer limit;
            limit.start();
            while (!(held = toTestBarrier::reached("query.over")) && limit.elapsed() < 20000)
                QThread::msleep(2);
            toTestBarrier::open("query.over");
            QThread::msleep(200);
            QElapsedTimer timer;
            timer.start();
            query->stop();
            took = timer.elapsed();
        };
        connect(query, &toEventQuery::error, this, [&](toEventQuery*, const toConnection::exception &problem) { failure = problem; ++errors; });
        connect(query, &toEventQuery::done, this, [&](toEventQuery*, unsigned long) { ++dones; });
        connect(query, rows ? &toEventQuery::dataAvailable : &toEventQuery::descriptionAvailable, this, [&](toEventQuery*) { stop(); });
        toTestBarrier::arm("query.over");
        query->start();
        waitUntil([&] { return took >= 0; }, 40);
        // never left armed: a statement of TOra's own would wait at it
        if (!entered)
            toTestBarrier::open("query.over");
        wait(300);
        const QString said = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        disconnect(query, nullptr, this, nullptr);
        delete query;
        wait(300);
        QString after;
        try
        {
            toQuery next(*lent, one, toQueryParams());
            after = (QString) next.readValue();
        }
        catch (const QString &error)
        {
            after = error;
        }
        step(title, held && took >= 0 && took < 500 && errors == 0 && !said.contains("Cancelled") && after == "1",
             QString("the statement was over before the stop: %1; the stop took %2 ms; errors told: %3%4; done told %5 time(s); status line \"%6\"; then \"%7\" on the same session gave %8")
             .arg(held ? "yes" : "no").arg(took).arg(errors).arg(failure.isEmpty() ? QString() : " (" + failure.simplified().left(80) + ")")
             .arg(dones).arg(said.left(80), one, after.simplified().left(80)));
    }
    waitQuiet();
}

// Stop of a statement in a session that holds a change: the line says that
// what the session changed still waits, and claims nothing about the stopped
// statement itself (it may have ended already, or have written where
// nothing is undone).
void toSmokeTest::stopWordsTest()
{
    // (Oracle's session has words of its own)
    if (m_oracle)
        return;
    m_doing = "Stop with a change waiting";
    const QString table = "tora_stop_words";
    waitQuiet();
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key)");
    QString said, problem;
    bool waits = false;
    try
    {
        QSharedPointer<toConnectionSubLoan> lent(new toConnectionSubLoan(*m_connection));
        {
            toQuery change(*lent, "insert into " + table + " values (1)", toQueryParams());
            change.eof();
        }
        if (m_window && m_window->statusBar())
            m_window->statusBar()->clearMessage();
        toEventQuery *query = new toEventQuery(this, lent, m_pg ? "select pg_sleep(30)" : "select sleep(30)", toQueryParams(), toEventQuery::READ_ALL);
        query->start();
        wait(1500);
        QElapsedTimer timer;
        timer.start();
        query->stop();
        wait(500);
        said = m_window && m_window->statusBar() ? m_window->statusBar()->currentMessage() : QString();
        waits = (*lent)->hasTransaction();
        disconnect(query, nullptr, this, nullptr);
        delete query;
        wait(300);
        (*lent)->rollback();
    }
    catch (const QString &error)
    {
        problem = error;
    }
    otherSession("drop table if exists " + table);
    step("Stop of a statement in a session that holds a change: the line says that what the session changed still waits for Commit or Rollback, "
         "and nothing of the stopped statement being undone",
         problem.isEmpty() && said.startsWith("Cancelled. What this session changed") && !said.contains("undone") && waits,
         QString("status line \"%1\"; the session still holds its change: %2%3").arg(said.left(120)).arg(waits)
         .arg(problem.isEmpty() ? QString() : "; error: " + problem.simplified().left(120)));
    waitQuiet();
}

// PostgreSQL: a session keeps the time zone the server gives its login, or
// the PGTZ of the computer, as a session of psql does
void toSmokeTest::pgZoneTest()
{
    m_doing = "PostgreSQL: the session's time zone";
    const QString ask = "select current_setting('TimeZone') || '|' || (select source from pg_settings where name = 'TimeZone')"
                        " || '|' || (timestamptz '2026-12-27 10:00' = timestamptz '2026-12-27 10:00-05')::text"
                        " || '|' || (timestamptz '2026-12-26 23:30:00-05')::date::text";
    // the sessions that are open were made without a wish of the computer: theirs is the server's
    const QString open = otherSession("select source || '|' || (setting = reset_val)::text from pg_settings where name = 'TimeZone'");
    // PGTZ is what libpq asks the server for; a zone that is not UTC, so that one put there afterwards shows
    const bool had = qEnvironmentVariableIsSet("PGTZ");
    const QByteArray before = qgetenv("PGTZ");
    qputenv("PGTZ", "America/New_York");
    QString answer, shown;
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
        } other{new toConnection(m_connection->connectionOptions())};
        toConnectionSubLoan session(*other.connection);
        {
            toQuery query(session, ask, toQueryParams());
            answer = query.readValue().displayData();
        }
        toQuery query(session, "select timestamptz '2026-12-27 10:00'", toQueryParams());
        shown = query.readValue().displayData();
    }
    catch (const QString &problem)
    {
        answer = problem.simplified().left(200);
    }
    if (had)
        qputenv("PGTZ", before);
    else
        qunsetenv("PGTZ");
    step("PostgreSQL: a session runs in its own time zone, not in UTC: a time typed without a zone is the moment psql stores, and one with a zone is shown in the session's",
         answer == "America/New_York|client|true|2026-12-26" && shown == "2026-12-27 10:00:00-05" && !open.startsWith("session") && open.endsWith("|true"),
         QString("a new session with PGTZ=America/New_York: %1, shows %2; an open session's zone comes from \"%3\"").arg(answer, shown, open));
}

// MySQL and MariaDB: what TOra says of the work that waits in a session is
// what the server holds
void toSmokeTest::mysqlOpenWorkTest()
{
    if (!m_mysql)
        return;
    m_doing = "MySQL: the work that waits in a session";
    const QString table = "TORA_WORK_T";
    otherSession("drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, n int, key tora_work_i (n)) engine = InnoDB");
    otherSession("insert into " + table + " values (1, 10), (2, 20)");
    const auto dropped = qScopeGuard([=, this]() { otherSession("drop table if exists " + table); });
    const bool maria = otherSession("select version()").contains("MariaDB", Qt::CaseInsensitive);
    const QString change = "update " + table + " set n = n + 1 where id = 1";
    // The statements in a session of their own, then: what TOra says waits
    // there, and what a rollback leaves in the table
    struct Ran { bool waits = false; QString row, problem; };
    const auto ran = [&](const QStringList &statements)
    {
        Ran result;
        try
        {
            toConnectionSubLoan lent(*m_connection);
            for (const QString &sql : statements)
            {
                try
                {
                    toQuery query(lent, sql, toQueryParams());
                    while (!query.eof())
                        query.readValue();
                }
                catch (const QString &said)
                {
                    result.problem += said.simplified().left(80) + "; ";
                }
            }
            result.waits = lent->hasTransaction();
            lent->rollback();
        }
        catch (const QString &said)
        {
            result.problem += said.simplified().left(80);
        }
        result.row = otherSession("select n from " + table + " where id = 1");
        // (as it was, for the next case)
        otherSession("update " + table + " set n = 10 where id = 1");
        return result;
    };

    // ---- a statement that ends nothing, after a change: the change still waits
    {
        QList<QStringList> cases { { change, "prepare tora_s from 'select 1'", "drop prepare tora_s" } };
        if (maria)
            cases << QStringList { change, "analyze select * from " + table } << QStringList { change, "analyze format=json select * from " + table }
                  << QStringList { change, "xa recover" }
                  // a change the words ANALYZE and SET STATEMENT stand before
                  << QStringList { "analyze " + change } << QStringList { "set statement max_statement_time = 5 for " + change };
        QStringList wrong;
        for (const QStringList &statements : std::as_const(cases))
        {
            const Ran result = ran(statements);
            // it waited, TOra said so, and the rollback took it back
            if (!result.waits || result.row != "10" || !result.problem.isEmpty())
                wrong << QString("%1: TOra says %2, after the rollback n is %3 %4").arg(statements.join(" | "), result.waits ? "it waits" : "nothing waits", result.row,
                                                                                    result.problem);
        }
        step(maria ? "MariaDB: a change still waits after DROP PREPARE, ANALYZE of a query and XA RECOVER, and a change behind ANALYZE or SET STATEMENT is seen"
             : "MySQL: a change still waits after DROP PREPARE", wrong.isEmpty(), wrong.join(" || "));
    }

    // ---- autocommit switched on by a text TOra does not read: nobody gets that session afterwards
    {
        QString id, problem;
        try
        {
            toConnectionSubLoan lent(*m_connection);
            const auto run = [&lent](const QString &sql)
            {
                toQuery query(lent, sql, toQueryParams());
                const QString first = query.eof() ? QString() : (QString) query.readValue();
                while (!query.eof())
                    query.readValue();
                return first;
            };
            id = run("select connection_id()");
            if (maria)
                run("execute immediate 'set autocommit = 1'");
            else
            {
                run("prepare tora_s from 'set autocommit = 1'");
                run("execute tora_s");
            }
            lent->rollback();
        }
        catch (const QString &said)
        {
            problem = said.simplified().left(120);
        }
        // closed when it was given back: the server no longer lists it
        const bool closed = !id.isEmpty()
                            && waitUntil([&] { return otherSession("select count(*) from information_schema.processlist where id = " + id) == "0"; }, 10);
        // and the next session's change waits for Commit
        const Ran next = ran({ change });
        step("MySQL: a session whose autocommit was switched on through EXECUTE is closed, and a change in the next session waits",
             problem.isEmpty() && closed && next.waits && next.row == "10" && next.problem.isEmpty(),
             QString("session %1 %2; next: TOra says %3, after the rollback n is %4 %5 %6")
             .arg(id, closed ? "is closed" : "is still open", next.waits ? "it waits" : "nothing waits", next.row, next.problem, problem));
    }

    // ---- a statement that fails: DDL has committed before it ran, anything else has ended nothing
    {
        const QString none = "tora_no_such_t";
        // (what the server has committed, a rollback leaves: n is 11)
        const QList<QStringList> committed
        {
            { change, "create table " + table + " (id int)" },
            { change, "drop table " + none },
            { change, "alter table " + none + " add c int" },
            { change, "alter table " + table + " add n int" },
            { change, "alter table " + table + " drop column no_such_c" },
            { change, "create index tora_work_i on " + table + " (n)" },
            { change, "alter table " + table + " add primary key (id)" },
            { change, "truncate table " + none },
            { change, "rename table " + none + " to tora_no_such_u" },
            { change, "create database " + otherSession("select database()") },
            { change, "drop database tora_no_such_db" },
        };
        const QList<QStringList> waiting
        {
            { change, "create tabel " + none + " (id int)" },
            { change, "update " + none + " set n = 1" },
            { change, "drop temporary table " + none },
            { change, "create temporary table tora_work_tmp (n int)", "create temporary table tora_work_tmp (n int)", "drop temporary table tora_work_tmp" },
        };
        QStringList wrong;
        for (const QStringList &statements : committed)
        {
            const Ran result = ran(statements);
            if (result.waits || result.row != "11" || result.problem.isEmpty())
                wrong << QString("%1: TOra says %2, after the rollback n is %3 (%4)").arg(statements.join(" | "), result.waits ? "it waits" : "nothing waits", result.row,
                                                                                      result.problem);
        }
        for (const QStringList &statements : waiting)
        {
            const Ran result = ran(statements);
            if (!result.waits || result.row != "10" || result.problem.isEmpty())
                wrong << QString("%1: TOra says %2, after the rollback n is %3 (%4)").arg(statements.join(" | "), result.waits ? "it waits" : "nothing waits", result.row,
                                                                                      result.problem);
        }
        stepOnServerState("MySQL: after a CREATE, ALTER, DROP, TRUNCATE or RENAME that failed nothing waits, as the server has committed; after another failed statement the change waits",
             wrong.isEmpty(), wrong.join(" || "));
    }

    // ---- autocommit switched on, in any spelling: what waited is committed, and so is each change after it
    {
        QStringList spellings { "set local autocommit = 1", "set @@local.autocommit = 1", "set @tora_a = 1, autocommit = 1", "set session autocommit = on",
                                "set autocommit = 1" };
        if (otherSession("select @@global.autocommit") == "1")
            spellings << "set autocommit = default";
        if (maria)
            spellings << "execute immediate 'set autocommit = 1'";
        QStringList wrong;
        const auto tried = [&](const QStringList &statements, bool waits, const QString &row)
        {
            const Ran result = ran(statements);
            if (result.waits != waits || result.row != row || !result.problem.isEmpty())
                wrong << QString("%1: TOra says %2, after the rollback n is %3 %4").arg(statements.join(" | "), result.waits ? "it waits" : "nothing waits", result.row,
                                                                                    result.problem);
        };
        for (const QString &on : std::as_const(spellings))
        {
            tried({ change, on }, false, "11");
            tried({ on, change }, false, "11");
            // but for a transaction opened after it
            tried({ on, "start transaction", change }, true, "10");
        }
        // set on once more inside a transaction, it commits nothing
        tried({ "set autocommit = 1", "start transaction", change, "set autocommit = 1" }, true, "10");
        tried({ "set autocommit = 1", "begin", change, "commit", change }, false, "12");
        step("MySQL: with autocommit switched on, in any spelling, nothing waits but what a transaction opened after it holds", wrong.isEmpty(), wrong.join(" || "));
    }

    // ---- a procedure that commits, and one that does not
    {
        const QString commits = "TORA_WORK_COMMITS", leaves = "TORA_WORK_LEAVES";
        for (const QString &name : { commits, leaves })
            otherSession("drop procedure if exists " + name);
        otherSession("create procedure " + commits + "() begin " + change + "; commit; end");
        otherSession("create procedure " + leaves + "() begin " + change + "; end");
        const Ran committed = ran({ change, "call " + commits + "()" }), left = ran({ "call " + leaves + "()" });
        for (const QString &name : { commits, leaves })
            otherSession("drop procedure if exists " + name);
        stepOnServerState("MySQL: after a CALL of a procedure that commits nothing waits; what a procedure changes without a commit does",
             !committed.waits && committed.row == "12" && committed.problem.isEmpty() && left.waits && left.row == "10" && left.problem.isEmpty(),
             QString("the one that commits: TOra says %1, after the rollback n is %2 %3; the other: TOra says %4, after the rollback n is %5 %6")
             .arg(committed.waits ? "it waits" : "nothing waits", committed.row, committed.problem, left.waits ? "it waits" : "nothing waits", left.row, left.problem));
    }

    // ---- a stored function called in a query: what it changed waits
    {
        const QString writes = "TORA_WORK_WRITES", reads = "TORA_WORK_READS", counts = "TORA_WORK_COUNTS";
        for (const QString &name : { writes, reads, counts })
            otherSession("drop function if exists " + name);
        otherSession("create function " + writes + "() returns int deterministic begin " + change + "; return 1; end");
        otherSession("create function " + counts + "() returns int deterministic return 1");
        // (a name with a letter outside A to Z)
        const QString accented = QString::fromUtf8("TORA_WORK_\u00c9CRIT");
        otherSession("drop function if exists " + accented);
        otherSession("create function " + accented + "() returns int deterministic begin " + change + "; return 1; end");
        QStringList wrong;
        const auto tried = [&](const QString &statement, bool waits)
        {
            const Ran result = ran({ statement });
            if (result.waits != waits || result.row != "10" || !result.problem.isEmpty())
                wrong << QString("%1: TOra says %2, after the rollback n is %3 %4").arg(statement, result.waits ? "it waits" : "nothing waits", result.row, result.problem);
        };
        tried("select " + writes + "()", true);
        tried("select 1, " + writes.toLower() + " ( ) as n", true);
        tried("select `" + writes + "`()", true);
        tried("set @tora_work_x = " + writes + "()", true);
        tried("do " + writes + "()", true);
        tried("select " + accented.toLower() + "()", true);
        tried("with x as (select " + writes + "() as n) select n from x", true);
        // a function that touches no table opens no transaction, and a built-in one is none of the user's
        tried("select " + counts + "()", false);
        tried("select count(*), max(n) from " + table, false);
        for (const QString &name : { writes, reads, counts, accented })
            otherSession("drop function if exists " + name);
        stepOnServerState("MySQL: what a stored function changed, called in a SELECT, SET or DO, waits and is taken back by a rollback; a query without one leaves nothing waiting",
             wrong.isEmpty(), wrong.join(" || "));
    }

    // ---- what the session keeps of the user's last statement is theirs:
    // TOra's own questions leave its row count, warnings and errors alone
    {
        // The statements in a new session, as the SQL Editor runs them (it
        // asks after each one whether work waits): what the last one gave
        const QString schema = otherSession("select database()");
        const auto last = [&](const QStringList &statements)
        {
            QStringList rows;
            try
            {
                toConnectionSubLoan lent(*m_connection, schema, toConnectionSubLoan::Source::Fresh);
                for (const QString &sql : statements)
                {
                    rows.clear();
                    try
                    {
                        toQuery query(lent, sql, toQueryParams());
                        const int columns = query.columns();
                        while (!query.eof())
                        {
                            QStringList row;
                            for (int i = 0; i < columns; i++)
                                row << query.readValue().displayData();
                            rows << row.join("|");
                        }
                    }
                    catch (const QString &)
                    {
                    }
                    lent->hasTransaction();
                }
                lent->rollback();
            }
            catch (const QString &said)
            {
                rows << "(" + said.simplified().left(80) + ")";
            }
            otherSession("update " + table + " set n = 10 where id = 1");
            return rows.join(" / ");
        };
        const QString all = "update " + table + " set n = n + 1";
        const QString counted = last({ all, "select row_count()" });
        const QString found = last({ "select sql_calc_found_rows id from " + table + " order by id limit 1", "select found_rows()" });
        otherSession("update " + table + " set n = 20 where id = 2");
        step("MySQL: ROW_COUNT() and FOUND_ROWS() answer for the user's statement before them, not for a question of TOra's",
             counted == "2" && found == "2", QString("row_count() after an update of 2 rows: %1; found_rows() after a query that found 2: %2").arg(counted, found));

        const QString none = "TORA_WORK_NONE";
        const QString errors = last({ change, "select * from " + none, "show errors" });
        const QString warnings = last({ change, "select * from " + none, "show warnings" });
        const QString number = last({ change, "select * from " + none, "select @@error_count" });
        const QString still = last({ change, "select sql_calc_found_rows id from " + table + " order by id limit 1", "select * from " + none, "select found_rows()" });
        stepOnServerState("MySQL: after a statement that failed while work waits, SHOW ERRORS, SHOW WARNINGS, @@error_count and FOUND_ROWS() tell what they told before TOra asked",
             errors.contains("1146") && warnings.contains("1146") && number == "1" && still == "2",
             QString("show errors: [%1]; show warnings: [%2]; @@error_count: %3; found_rows() of the query before: %4").arg(errors, warnings, number, still));

        const QString exists = last({ "create table if not exists " + table + " (id int)", "show warnings" });
        const QString absent = last({ "drop table if exists " + none, "show warnings" });
        const QString cut = last({ "set @tora_work_x = cast('12abc' as signed)", "show warnings" });
        const QString mode = last({ "set sql_mode = 'ANSI_QUOTES,NO_ZERO_DATE'", "show warnings" });
        const QString warns = "TORA_WORK_WARNS";
        otherSession("drop procedure if exists " + warns);
        otherSession("create procedure " + warns + "() begin set @tora_work_x = cast('12abc' as signed); end");
        const QString called = last({ "call " + warns + "()", "show warnings" });
        otherSession("drop procedure if exists " + warns);
        stepOnServerState("MySQL: SHOW WARNINGS gives the note of CREATE TABLE IF NOT EXISTS for a table that is there, of DROP TABLE IF EXISTS for one that is not, and the warning of a SET and of a CALL",
             exists.contains("1050") && absent.contains("1051") && cut.contains("1292") && called.contains("1292"),
             QString("create: [%1]; drop: [%2]; set: [%3]; set sql_mode: [%4]; call: [%5]").arg(exists, absent, cut, mode, called));
    }

    // ---- a function made in this connection is known at once
    {
        const QString late = "TORA_WORK_LATE";
        otherSession("drop function if exists " + late);
        const Ran result = ran({ "select " + late + "()",
                                 "create function " + late + "() returns int deterministic begin " + change + "; return 1; end",
                                 "select " + late + "()" });
        otherSession("drop function if exists " + late);
        step("MySQL: what a function changed that was created a moment ago in the same connection waits",
             result.waits && result.row == "10",
             QString("TOra says %1, after the rollback n is %2 %3").arg(result.waits ? "it waits" : "nothing waits", result.row, result.problem));
    }

    // ---- LOAD INDEX INTO CACHE commits on MySQL, and not on MariaDB
    {
        const Ran result = ran({ change, "load index into cache " + table });
        step(maria ? "MariaDB: after LOAD INDEX INTO CACHE the change still waits" : "MySQL: after LOAD INDEX INTO CACHE nothing waits, as the server has committed",
             maria ? result.waits && result.row == "10" : !result.waits && result.row == "11",
             QString("TOra says %1, after the rollback n is %2 %3").arg(result.waits ? "it waits" : "nothing waits", result.row, result.problem));
        // CACHE INDEX likewise: what TOra says is what the rollback shows
        const Ran cached = ran({ change, "cache index " + table + " in default" });
        step(maria ? "MariaDB: after CACHE INDEX the change still waits" : "MySQL: after CACHE INDEX nothing waits, as the server has committed",
             maria ? cached.waits && cached.row == "10" : !cached.waits && cached.row == "11",
             QString("TOra says %1, after the rollback n is %2 %3").arg(cached.waits ? "it waits" : "nothing waits", cached.row, cached.problem));
    }

    // ---- a deadlock: the server undoes the whole transaction of the one it picks
    {
        const auto run = [](toConnectionSubLoan &lent, const QString &sql)
        {
            try
            {
                toQuery query(lent, sql, toQueryParams());
                while (!query.eof())
                    query.readValue();
            }
            catch (const QString &said)
            {
                return said.simplified();
            }
            return QString();
        };
        const auto a = std::make_shared<toConnectionSubLoan>(*m_connection), b = std::make_shared<toConnectionSubLoan>(*m_connection);
        QString detail = run(*a, change) + run(*b, "update " + table + " set n = n + 1 where id = 2");
        // a waits for b's row ...
        const auto told = std::make_shared<QString>();
        const auto back = std::make_shared<std::atomic<bool>>(false);
        const QString second = "update " + table + " set n = n + 1 where id = 2";
        toConnectionUse use(*m_connection);
        QThread *worker = QThread::create([a, use, told, back, second, run]
        {
            *told = run(*a, second);
            *back = true;
        });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->start();
        const bool blocked = waitUntil([&] { return otherSession("select count(*) from information_schema.processlist where info like 'update " + table
                                                                  + " set n = n + 1 where id = 2%' and time >= 0 and command = 'Query'").toInt() > 0; }, 20);
        // ... and b for a's: one of the two is refused
        const QString last = run(*b, change);
        const bool returned = waitUntil([&] { return back->load(); }, 60);
        use.drop();
        const bool victimIsB = last.contains("eadlock");
        const bool victimIsA = returned && told->contains("eadlock");
        bool right = blocked && returned && (victimIsA != victimIsB);
        QString rows;
        if (right)
        {
            toConnectionSubLoan &victim = victimIsB ? *b : *a, &other = victimIsB ? *a : *b;
            // the victim's earlier change is gone, and TOra says so; the other's work waits
            const bool lost = !victim->hasTransaction(), kept = other->hasTransaction();
            victim->commit();
            other->rollback();
            rows = otherSession("select group_concat(n order by id) from " + table);
            right = lost && kept && rows == "10,20";
            detail += QString(" the one refused: nothing waits %1; the other: work waits %2; after its commit and the other's rollback the rows are %3").arg(lost).arg(kept).arg(rows);
        }
        else
        {
            detail += QString(" blocked %1, returned %2, said: %3 | %4").arg(blocked).arg(returned).arg(last.left(120), told->left(120));
            if (returned)
            {
                (*a)->rollback();
                (*b)->rollback();
            }
        }
        otherSession("update " + table + " set n = id * 10");
        step("MySQL: after a deadlock nothing waits in the session that was refused, and the other session's work still does", right, detail);
    }

    // ---- a lock of the session, taken through the assistant's run_query, does not stay with an idle session
    {
        const QString lock = "tora_smoke_lock";
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        {
            toAssistantSession session(*m_connection, nullptr);
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", "select get_lock('" + lock + "', 0)" } }, session,
                                                     [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
            waitUntil([&] { return answer->came; }, 30);
        }
        const bool free = waitUntil([&] { return otherSession("select is_free_lock('" + lock + "')") == "1"; }, 10);
        step("MySQL: a lock taken with GET_LOCK through the assistant's run_query is free again when the assistant has ended", answer->came && free,
             QString("%1; the lock is %2").arg(QString::fromUtf8(QJsonDocument(answer->told).toJson(QJsonDocument::Compact)).left(200), free ? "free" : "still held"));
    }

    // ---- the session ends while a result comes in: that is said, and no empty result is shown
    {
        // rows too long for the server to hold back, one every 300 ms: the
        // first are here while the others are still to come
        const QString sql = "with recursive tora_lost_answer (i) as (select 1 union all select i + 1 from tora_lost_answer where i < 40) "
                            "select i, repeat('x', 200000) as filler, sleep(0.3) as waited from tora_lost_answer";
        struct Answer { QJsonObject told; bool came = false; };
        const auto answer = std::make_shared<Answer>();
        QString id;
        {
            toAssistantSession session(*m_connection, nullptr);
            toAssistantTools::find("run_query")->run(QJsonObject { { "sql", sql } }, session,
                                                     [answer](const QJsonObject &given) { answer->told = given; answer->came = true; });
            waitUntil([&]
            {
                id = otherSession("select id from information_schema.processlist where info like 'with recursive tora_lost_answer%' and id <> connection_id()");
                return id.toLongLong() > 0 || answer->came;
            }, 15);
            // some rows have come by now
            wait(1500);
            if (id.toLongLong() > 0 && !answer->came)
                otherSession("kill " + id);
            waitUntil([&] { return answer->came; }, 40);
        }
        const QString told = QString::fromUtf8(QJsonDocument(answer->told).toJson(QJsonDocument::Compact));
        const bool said = told.contains("closed this session") || told.contains("ERROR 20");
        step("MySQL: a session that ends while a result comes in is said to be lost, and no empty result is shown in its place",
             id.toLongLong() > 0 && answer->came && said,
             QString("%1; the statement's session was %2; the answer: %3").arg(said ? "the loss is said" : "nothing says that the session was lost",
                                                                              id.toLongLong() > 0 ? "found and ended" : "not found: " + id, told.left(300)));
    }
}

// While the list of schemas is read, and whatever it turns out to hold, the
// schema of a tab is the one chosen for it: by the connection or by the user.
void toSmokeTest::schemaWhileListTest()
{
    m_doing = "SQL Editor: the schema while the list is read";
    const auto open = [this]() -> toWorksheet *
    {
        for (toTool *tool : ToolsRegistrySing::Instance())
            if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
                if (auto *sheet = qobject_cast<toWorksheet *>(tool->createWindow()))
                {
                    waitQuiet(15);
                    return sheet;
                }
        return nullptr;
    };
    const auto close = [this](toWorksheet *sheet)
    {
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
    };
    // what a statement of the tab answers, its value ending in a colon and the tag; or that it gave no answer
    const auto answerOf = [this](toWorksheet *sheet, const QString &sql, const QString &tag) -> QString
    {
        sheet->editor()->setText(sql);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        QString ran;
        waitUntil([&]
        {
            for (QTableView *view : sheet->findChildren<QTableView *>())
                if (view->isVisible() && view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() > 0)
                    for (int column = 0; column < view->model()->columnCount(); ++column)
                        if (view->model()->index(0, column).data().toString().endsWith(":" + tag))
                            ran = view->model()->index(0, column).data().toString().section(':', 0, 0);
            return !ran.isNull();
        }, 8);
        return ran.isNull() ? QString("(no answer)") : ran;
    };
    // the schema a statement of the tab runs in
    const auto ranIn = [&](toWorksheet *sheet, const QString &tag) -> QString
    {
        return answerOf(sheet, m_oracle ? QString("select sys_context('userenv', 'current_schema') || ':%1' from dual").arg(tag)
                        : m_pg ? QString("select coalesce(current_schema(), '') || ':%1'").arg(tag)
                        : QString("select concat(coalesce(database(), ''), ':%1')").arg(tag), tag);
    };
    // a choice of the user in the main toolbar's box, which stands for the tab's own
    const auto pick = [](QComboBox *bar, toResultSchema *box, const QString &schema)
    {
        QComboBox *where = bar && bar->findText(schema) >= 0 ? bar : box;
        const int at = where->findText(schema);
        if (at < 0)
            return;
        where->setCurrentIndex(at);
        emit where->activated(at);
        emit where->textActivated(schema);
    };
    const auto same = [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) == 0; };
    const auto times = [](QComboBox *box, const QString &text)
    {
        int found = 0;
        for (int i = 0; i < box->count(); ++i)
            if (box->itemText(i) == text)
                ++found;
        return found;
    };
    const QString listSql = toSQL::string(toSQL::TOSQL_USERLIST, *m_connection);
    QComboBox *bar = m_window->findChild<QComboBox *>("mainSchemaBox");
    const QString halfStep = "SQL Editor: with the list of schemas half read, the tab shows the schema chosen for it and its new session is in that schema";
    const QString pickStep = "SQL Editor: a schema picked while the list is read stays picked when the list is whole, each schema is listed once, "
                             "and one picked after is the next statement's";

    // ---- the list half read, and a pick meanwhile
    toWorksheet *sheet = open();
    toResultSchema *box = sheet ? sheet->findChild<toResultSchema *>() : nullptr;
    if (!sheet || !box)
    {
        step(halfStep, false, "no SQL Editor with a schema box");
        return;
    }
    const QString own = sheet->schema();
    const QString first = box->count() ? box->itemText(0) : QString();
    if (first.isEmpty() || same(first, own))
    {
        step(halfStep, true, QString("skipped: the list starts with the tab's own schema %1").arg(own));
        step(pickStep, true, "skipped with it");
    }
    else
    {
        // the rows of the list arrive one at a time, and the second waits
        toTestBarrier::arm("read.batch");
        auto release = qScopeGuard([] { toTestBarrier::open("read.batch"); });
        box->toResultCombo::query(listSql + " ", toQueryParams());
        const bool half = waitUntil([&] { return toTestBarrier::reached("read.batch") && box->findText(first) >= 0; }, 15);
        const int entries = box->count();
        const QString shown = box->currentText(), barShown = bar ? bar->currentText() : QString("(no box)"), meant = sheet->schema();
        // the tab's session is taken now
        const QString ran = ranIn(sheet, "h");
        step(halfStep, half && same(shown, own) && same(barShown, own) && same(meant, own) && same(ran, own),
             QString("the tab's schema is %1, the list's first entry %2; held with %3 of its entries read (%4): the tab's box shows [%5], the main toolbar's [%6], "
                     "the tab answers [%7], and a statement in its new session ran in [%8]")
             .arg(own, first).arg(entries).arg(half ? "held" : "not held").arg(shown, barShown, meant, ran));

        pick(bar, box, first);
        const QString pickedMeant = sheet->schema();
        toTestBarrier::open("read.batch");
        release.dismiss();
        waitQuiet(15);
        const QString wholeShown = box->currentText(), wholeMeant = sheet->schema();
        const int whole = box->count(), firstTimes = times(box, first), ownTimes = times(box, box->itemText(qMax(0, box->findText(own, Qt::MatchFixedString))));
        const QString ranPicked = ranIn(sheet, "p");
        pick(bar, box, box->itemText(qMax(0, box->findText(own, Qt::MatchFixedString))));
        const QString backMeant = sheet->schema(), ranBack = ranIn(sheet, "o");
        step(pickStep, same(pickedMeant, first) && same(wholeShown, first) && same(wholeMeant, first) && same(ranPicked, first)
             && whole > entries && firstTimes == 1 && ownTimes == 1 && same(backMeant, own) && same(ranBack, own),
             QString("%1 picked with the list half read: the tab answers [%2]; with all %3 entries it shows [%4], answers [%5] and a statement ran in [%6]; "
                     "%1 is listed %7 time(s), %8 %9 time(s); %8 picked then: the tab answers [%10] and a statement ran in [%11]")
             .arg(first, pickedMeant).arg(whole).arg(wholeShown, wholeMeant, ranPicked).arg(firstTimes).arg(own).arg(ownTimes).arg(backMeant, ranBack));
    }
    // ---- a statement of the user's changes the session's schema: the tab follows the server
    if (!first.isEmpty() && !same(first, own))
    {
        const auto execute = [&](const QString &sql)
        {
            sheet->editor()->setText(sql);
            QMetaObject::invokeMethod(sheet, "slotExecute");
            wait(500);
            waitQuiet(15);
        };
        const auto to = [&](const QString &schema)
        {
            return m_oracle ? QString("alter session set current_schema = %1").arg(schema)
                   : m_pg ? QString("set search_path to %1").arg(schema) : QString("use %1").arg(schema);
        };
        const auto state = [&]()
        {
            return QString("box [%1], main toolbar [%2], tab [%3]").arg(box->currentText(), bar ? bar->currentText() : QString("(no box)"), sheet->schema());
        };
        const auto all = [&](const QString &schema)
        {
            return same(box->currentText(), schema) && (!bar || same(bar->currentText(), schema)) && same(sheet->schema(), schema);
        };
        execute(to(first));
        const QString moved = state();
        const bool movedRight = all(first);
        const QString ranMoved = ranIn(sheet, "u"), stays = state();
        const bool staysRight = all(first);
        // one that fails changes nothing
        execute(to(m_oracle ? "TORA_NO_SUCH_SCHEMA" : "tora_no_such_schema"));
        const QString failed = state();
        // PostgreSQL takes a missing name into its search path: the session then has no first schema but the role's and public
        const bool failedRight = m_pg ? true : all(first);
        const QString ranFailed = ranIn(sheet, "f");
        // a second tab has its own
        toWorksheet *second = open();
        const QString secondIn = second ? second->schema() : QString(), ranSecond = second ? ranIn(second, "s") : QString("(no tab)");
        if (second)
            close(second);
        toWorkSpaceSingle::Instance().setCurrentTool(sheet);
        wait(200);
        execute(to(own));
        const QString back = state();
        const bool backRight = all(own);
        const QString ranBack = ranIn(sheet, "k");
        stepOnServerState("SQL Editor: after a statement of the user's that changes the session's schema the tab shows and uses the schema the session has",
             movedRight && same(ranMoved, first) && staysRight && failedRight && (m_pg || same(ranFailed, first))
             && same(secondIn, own) && same(ranSecond, own) && backRight && same(ranBack, own),
             QString("[%1]: %2; a statement ran in [%3], then %4; one naming a missing schema: %5, a statement ran in [%6]; "
                     "a second tab is on [%7] and ran in [%8]; [%9]: %10, a statement ran in [%11]")
             .arg(to(first), moved, ranMoved, stays, failed, ranFailed, secondIn, ranSecond, to(own), back, ranBack));
    }
    close(sheet);

    // ---- the server ends the session of a tab that a statement had moved: the new session is in that schema
    if (!m_oracle && !first.isEmpty() && !same(first, own))
    {
        sheet = open();
        box = sheet ? sheet->findChild<toResultSchema *>() : nullptr;
        QString detail = "no SQL Editor with a schema box";
        bool right = false;
        if (sheet && box)
        {
            sheet->editor()->setText(m_pg ? QString("set search_path to %1").arg(first) : QString("use %1").arg(first));
            QMetaObject::invokeMethod(sheet, "slotExecute");
            wait(500);
            waitQuiet(15);
            const QString before = ranIn(sheet, "m");
            // the session's own number, read in it
            const QString id = answerOf(sheet, m_pg ? "select pg_backend_pid() || ':i'" : "select concat(connection_id(), ':i')", "i");
            waitQuiet(15);
            const bool number = id.toLongLong() > 0;
            if (number)
                otherSession(m_pg ? QString("select pg_terminate_backend(%1)").arg(id.toLongLong()) : QString("kill %1").arg(id.toLongLong()));
            wait(1000);
            // the first statement after it is told that the session is gone; the one after runs in a new session
            const QString lost = ranIn(sheet, "l");
            waitQuiet(15);
            const QString again = ranIn(sheet, "n");
            const QString newId = answerOf(sheet, m_pg ? "select pg_backend_pid() || ':j'" : "select concat(connection_id(), ':j')", "j");
            waitQuiet(15);
            right = number && same(before, first) && lost == "(no answer)" && same(again, first) && newId.toLongLong() > 0 && newId != id
                    && same(box->currentText(), first) && same(sheet->schema(), first);
            detail = QString("moved to %1 by a statement, a statement ran in [%2]; session %3 ended by the server: the next statement [%4], "
                             "the one after ran in [%5] in session %6; the tab's box shows [%7], the tab answers [%8]")
                     .arg(first, before, number ? "with its number read" : "(number not read)", lost, again,
                          newId.toLongLong() <= 0 ? "(not read)" : newId == id ? "the same" : "another", box->currentText(), sheet->schema());
            close(sheet);
        }
        stepOnServerState("SQL Editor: after the server ended a session that a statement had moved to another schema, the tab's new session is in that schema", right, detail);
    }

    // ---- a schema the connection was given that the list does not have, and no schema at all
    {
        const QString before = m_connection->defaultSchema();
        const QString gone = m_oracle ? "TORA_NO_SUCH_SCHEMA" : "tora_no_such_schema";
        m_connection->setDefaultSchema(gone);
        sheet = open();
        box = sheet ? sheet->findChild<toResultSchema *>() : nullptr;
        QString detail, none;
        bool right = sheet && box, noneRight = false;
        if (right)
        {
            const QString shown = box->currentText(), barShown = bar ? bar->currentText() : QString("(no box)"), meant = sheet->schema();
            const QString told = m_connection->defaultSchema();
            const int entries = box->count(), listed = times(box, gone);
            // the server answers for a schema it does not have; PostgreSQL passes over a missing name in its search path
            bool heard = false, failed = false;
            QString said;
            sheet->runForAssistant(m_oracle ? "select 1 from dual" : "select 1", toSyntaxAnalyzer::SELECT, [&](bool error, const QString &message)
            {
                heard = true;
                failed = error;
                said = message;
            });
            waitUntil([&] { return heard; }, 20);
            waitQuiet(15);
            const QString after = sheet->schema();
            const bool refused = m_pg ? heard && !failed
                                 : heard && failed && said.contains(m_oracle ? QLatin1String("ORA-01435") : QLatin1String("tora_no_such_schema"));
            pick(bar, box, box->itemText(qMax(0, box->findText(own, Qt::MatchFixedString))));
            const QString pickedMeant = sheet->schema(), ranPicked = ranIn(sheet, "b");
            right = same(shown, gone) && same(barShown, gone) && same(meant, gone) && told == gone && listed == 1 && refused
                    && m_connection->defaultSchema() == gone && same(pickedMeant, own) && same(ranPicked, own);
            detail = QString("set to %1, not among %2 entries: the tab's box shows [%3], the main toolbar's [%4], the tab answers [%5], the connection's is [%6], "
                             "listed %7 time(s); a statement: %8 [%9], the tab then answers [%10]; %11 picked: the tab answers [%12], a statement ran in [%13]")
                     .arg(gone).arg(entries).arg(shown, barShown, meant, told).arg(listed).arg(!heard ? "no answer" : failed ? "failed" : "ran")
                     .arg(said.simplified().left(70), after, own, pickedMeant, ranPicked);

            // nothing chosen: nothing is shown as if it were
            box->setSelected(QString());
            box->toResultCombo::query(listSql + "  ", toQueryParams());
            waitQuiet(15);
            const QString noneShown = box->currentText(), noneMeant = sheet->schema(), noneBar = bar ? bar->currentText() : QString();
            noneRight = box->count() > 1 && noneShown.isEmpty() && noneMeant.isEmpty() && noneBar.isEmpty();
            none = QString("%1 entries read: the tab's box shows [%2], the main toolbar's [%3] and the tab answers [%4]")
                   .arg(box->count()).arg(noneShown, noneBar, noneMeant);
            close(sheet);
        }
        else
            detail = none = "no SQL Editor with a schema box";
        m_connection->setDefaultSchema(before);
        step("SQL Editor: a schema the list does not have stays the tab's and the connection's, the server answers for it, and another can be picked", right, detail);
        step("SQL Editor: with no schema chosen the list's first entry is not shown or used as if it were", noneRight, none);
    }
}

// A tab that holds its session: the schema the user picks is the next
// statement's, and what a statement of the user's set in the session stays
// as the user set it. The box shows both; only the pick is sent.
void toSmokeTest::schemaHeldTest()
{
    m_doing = "SQL Editor: the schema of a session the tab holds";
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet *>(tool->createWindow());
    waitQuiet(15);
    toResultSchema *box = sheet ? sheet->findChild<toResultSchema *>() : nullptr;
    QComboBox *bar = m_window->findChild<QComboBox *>("mainSchemaBox");
    const QString pickStep = "SQL Editor: a schema picked while the tab holds its session (locked, or with a change that waits) is the next statement's, "
                             "and one picked while a statement runs stays picked";
    const QString scriptStep = "SQL Editor: after a script that changes the session's schema and ends in no query, the tab shows and uses the schema the session has";
    if (!sheet || !box || !bar)
    {
        step(pickStep, false, "no SQL Editor with a schema box");
        return;
    }
    const auto same = [](const QString &a, const QString &b) { return a.compare(b, Qt::CaseInsensitive) == 0; };
    const auto execute = [&](const QString &sql, const char *how = "slotExecute")
    {
        sheet->editor()->setText(sql);
        sheet->editor()->setCursorPosition(0, 0);
        QMetaObject::invokeMethod(sheet, how);
        wait(300);
        waitRan(sheet, 30);
        waitQuiet(15);
    };
    // the first value a query of the tab answers, which ends in a colon and the tag
    const auto answerOf = [&](const QString &expression, const QString &tag) -> QString
    {
        sheet->editor()->setText(m_mysql ? QString("select concat(%1, ':%2')").arg(expression, tag)
                                 : QString("select %1 || ':%2'%3").arg(expression, tag, m_oracle ? " from dual" : ""));
        QMetaObject::invokeMethod(sheet, "slotExecute");
        QString ran;
        waitUntil([&]
        {
            for (QTableView *view : sheet->findChildren<QTableView *>())
                if (view->isVisible() && view->model() && view->model()->rowCount() > 0)
                    for (int column = 0; column < view->model()->columnCount(); ++column)
                        if (const QString text = view->model()->index(0, column).data().toString(); text.endsWith(":" + tag))
                            ran = text.left(text.size() - tag.size() - 1);
            return !ran.isNull();
        }, 10);
        waitRan(sheet, 15);
        return ran.isNull() ? QString("(no answer)") : ran;
    };
    int asked = 0;
    const auto ranIn = [&]()
    {
        return answerOf(m_oracle ? "sys_context('userenv', 'current_schema')" : m_pg ? "coalesce(current_schema(), '')" : "coalesce(database(), '')",
                        QString("h%1").arg(++asked));
    };
    // the user's choice in the main toolbar's box
    const auto pick = [&](const QString &schema)
    {
        const int at = bar->findText(schema, Qt::MatchFixedString);
        if (at < 0)
            return;
        const QString text = bar->itemText(at);
        bar->setCurrentIndex(at);
        emit bar->activated(at);
        emit bar->textActivated(text);
    };
    const auto shows = [&](const QString &schema)
    {
        return same(box->currentText(), schema) && same(bar->currentText(), schema) && same(sheet->schema(), schema);
    };
    const auto state = [&]() { return QString("box [%1], main toolbar [%2], tab [%3]").arg(box->currentText(), bar->currentText(), sheet->schema()); };
    const auto rollBack = [&]()
    {
        sheet->rollbackChanges();
        waitQuiet(15);
    };

    const QString own = sheet->schema(), other = box->count() ? box->itemText(0) : QString();
    const QString table = m_pg ? "tora_held" : "TORA_HELD";
    const QString full = own + "." + table;
    otherSession("drop table " + full);
    otherSession("create table " + full + " (id " + (m_oracle ? "number" : "int") + ")");
    otherChange("insert into " + full + " values (1)");
    QAction *lock = nullptr;
    for (QAction *action : sheet->findChildren<QAction *>())
        if (action->text().startsWith("Lock connection"))
            lock = action;
    if (other.isEmpty() || same(other, own) || !lock)
        step(pickStep, !other.isEmpty() && lock, QString("skipped: the list starts with the tab's own schema %1").arg(own));
    else
    {
        QStringList wrong;
        // locked by the button
        lock->setChecked(true);
        QString before = ranIn();
        pick(other);
        QString shown = state();
        bool right = shows(other);
        QString ran = ranIn();
        if (!same(before, own) || !right || !same(ran, other) || !shows(other))
            wrong << QString("locked, in [%1], %2 picked: %3; the next statement ran in [%4], then %5").arg(before, other, shown, ran, state());
        pick(own);
        ran = ranIn();
        if (!same(ran, own) || !shows(own))
            wrong << QString("%1 picked again: the next statement ran in [%2], then %3").arg(own, ran, state());
        // picked while a statement runs
        sheet->editor()->setText(m_oracle ? "begin dbms_session.sleep(2); end;" : m_pg ? "select pg_sleep(2)" : "select sleep(2)");
        QMetaObject::invokeMethod(sheet, "slotExecute");
        wait(700);
        pick(other);
        waitRan(sheet, 20);
        waitQuiet(15);
        shown = state();
        right = shows(other);
        ran = ranIn();
        if (!right || !same(ran, other) || !shows(other))
            wrong << QString("%1 picked while a statement ran: after it %2; the next statement ran in [%3], then %4").arg(other, shown, ran, state());
        pick(own);
        ranIn();
        lock->setChecked(false);
        waitQuiet(15);
        // held by a change that waits
        execute("update " + full + " set id = 2");
        pick(other);
        ran = ranIn();
        if (!same(ran, other) || !shows(other) || !sheet->hasTransaction())
            wrong << QString("a change waits (%1), %2 picked: the next statement ran in [%3], then %4").arg(sheet->hasTransaction()).arg(other, ran, state());
        rollBack();
        pick(own);
        ran = ranIn();
        if (!same(ran, own) || !shows(own) || otherSession("select id from " + full) != "1")
            wrong << QString("after the rollback, %1 picked: the next statement ran in [%2], then %3").arg(own, ran, state());
        step(pickStep, wrong.isEmpty(), wrong.join(" || "));

        // a script moves the session and ends in a statement that is no query
        execute(m_oracle ? QString("alter session set current_schema = %1;\nbegin null; end;\n/\n").arg(other)
                : m_pg ? QString("set search_path to %1;\nset application_name to 'tora held';\n").arg(other)
                : QString("use %1;\nset @tora_held = 1;\n").arg(other), "slotExecuteAll");
        shown = state();
        right = shows(other);
        ran = ranIn();
        stepOnServerState(scriptStep, right && same(ran, other) && shows(other),
             QString("a script moved the session to %1: %2; the next statement ran in [%3], then %4").arg(other, shown, ran, state()));
        rollBack();
        pick(own);
        ranIn();
    }

    // PostgreSQL: the user's own search path, of two schemas and without public
    if (m_pg)
    {
        const QString pathStep = "SQL Editor, PostgreSQL: after the user's SET search_path to two schemas the next statement runs with that path: it changes the "
                                 "table of the second schema, not the one of that name in public";
        const auto count = [&](const QString &schema) { return otherSession("select count(*) from " + schema + ".tora_path_t"); };
        for (const QString schema : { "tora_path_a", "tora_path_b" })
        {
            otherSession("drop schema if exists " + schema + " cascade");
            otherSession("create schema " + schema);
        }
        otherSession("drop table if exists public.tora_path_t");
        for (const QString schema : { "tora_path_b", "public" })
        {
            otherSession("create table " + schema + ".tora_path_t (id int)");
            otherChange("insert into " + schema + ".tora_path_t values (1)");
        }
        box->toResultCombo::query(toSQL::string(toSQL::TOSQL_USERLIST, *m_connection) + "   ", toQueryParams());
        waitQuiet(15);
        execute("set search_path to tora_path_a, tora_path_b");
        const QString shown = state();
        const bool right = shows("tora_path_a");
        const QString path = answerOf("current_setting('search_path')", "s1");
        execute("delete from tora_path_t where id = 1");
        sheet->commitChanges();
        waitQuiet(15);
        const QString after = answerOf("current_setting('search_path')", "s2");
        const QString b = count("tora_path_b"), pub = count("public");
        // a pick after it is the user's as well: TOra's path for that schema
        pick("tora_path_b");
        const QString picked = ranIn();
        step(pathStep, right && path == "tora_path_a, tora_path_b" && after == path && b == "0" && pub == "1" && same(picked, "tora_path_b"),
             QString("after the SET: %1, the path is [%2]; a DELETE and Commit left %3 row(s) in tora_path_b and %4 in public (0 and 1 expected), the path is [%5]; "
                     "tora_path_b picked: a statement ran in [%6]").arg(shown, path, b, pub, after, picked));
        rollBack();
        pick(own);
        ranIn();

        // The server takes a SET back with a rollback, a SET LOCAL with any end, and a schema
        // that is renamed or dropped is no longer the first of the path: the tab shows it,
        // and the statement behind it changes the table of the schema shown.
        const QString endStep = "SQL Editor, PostgreSQL: after a Rollback takes the user's SET search_path back, after the end of a SET LOCAL and after the schema "
                                "shown was renamed or dropped the tab shows the schema the session is in, and the next DELETE runs there";
        QStringList wrong, did;
        const auto fill = [&]()
        {
            for (const QString schema : { "tora_path_b", "public" })
            {
                otherSession("create schema if not exists " + schema);
                otherSession("create table if not exists " + schema + ".tora_path_t (id int)");
                otherChange("delete from " + schema + ".tora_path_t");
                otherChange("insert into " + schema + ".tora_path_t values (1)");
            }
        };
        const auto lock = [&](bool on)
        {
            for (QAction *action : sheet->findChildren<QAction *>())
                if (action->isCheckable() && action->text().remove('&').startsWith("Lock connection", Qt::CaseInsensitive) && action->isChecked() != on)
                    action->trigger();
            waitQuiet(15);
        };
        for (const bool held : { false, true })
            for (const QString how : { "rollback", "local commit", "local rollback", "rename", "drop" })
            {
                fill();
                pick("public");
                ranIn();
                lock(held);
                if (how != "rename" && how != "drop")
                    execute("create table if not exists public.tora_path_w (id int); ");
                if (how.contains("rollback") || how.contains("commit"))
                {
                    execute("insert into public.tora_path_w values (1)");
                    execute(QString("set %1search_path to tora_path_b").arg(how.startsWith("local") ? "local " : ""));
                }
                else
                    pick("tora_path_b");
                const QString in = ranIn(), before = state();
                if (how == "rename")
                    execute("alter schema tora_path_b rename to tora_path_c");
                else if (how == "drop")
                    execute("drop schema tora_path_b cascade");
                if (how.endsWith("rollback"))
                    sheet->rollbackChanges();
                else
                    sheet->commitChanges();
                waitQuiet(15);
                const QString shown = state(), named = box->currentText();
                execute("delete from tora_path_t where id = 1");
                sheet->commitChanges();
                waitQuiet(15);
                const QString b = how == "rename" || how == "drop" ? QString("-") : count("tora_path_b"), pub = count("public");
                const bool good = same(in, "tora_path_b") && same(named, "public") && pub == "0" && (b == "-" || b == "1");
                (good ? did : wrong) << QString("%1%2: in [%3] with %4, then %5; the DELETE left %6 row(s) in tora_path_b and %7 in public")
                                     .arg(how, held ? ", connection locked" : "").arg(in, before, shown, b, pub);
                rollBack();
                lock(false);
                otherSession("drop schema if exists tora_path_c cascade");
            }
        step(endStep, wrong.isEmpty(), wrong.isEmpty() ? QString("%1 ways").arg(did.size()) : wrong.join(" || "));
        pick(own);
        ranIn();
        otherSession("drop table if exists public.tora_path_w");
        for (const QString schema : { "tora_path_a", "tora_path_b" })
            otherSession("drop schema if exists " + schema + " cascade");
        otherSession("drop table if exists public.tora_path_t");
    }
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(300);
    otherSession("drop table " + full);
}

// What the server says of a statement that worked, beside that it worked,
// reaches the user: MySQL's and MariaDB's count of warnings.
void toSmokeTest::remarksTest()
{
    m_doing = "SQL Editor: what the server remarks on a statement";
    if (!m_mysql && !m_oracle)
        return;
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet *>(tool->createWindow());
    const QString alone = m_oracle ? "SQL Editor, Oracle: a trigger or a view created with compilation errors says so, one that compiles and a query do not"
                          : "SQL Editor, MySQL: a statement the server answered with warnings says how many, and nothing of TOra's is sent before the next one";
    const QString script = m_oracle ? "SQL Editor, Oracle: a script says which of its statements created something with compilation errors"
                           : "SQL Editor, MySQL: a script says the warnings of each of its statements";
    if (!sheet)
    {
        step(alone, false, "no SQL Editor");
        return;
    }
    waitQuiet(15);
    const QString t = "tora_e_warn";
    QMainWindow *main = qobject_cast<QMainWindow *>(m_window);
    const auto status = [&]() { return main && main->statusBar() ? main->statusBar()->currentMessage().simplified() : QString(); };
    // what Messages has for a statement, its newest line
    const auto logged = [&](const QString &part)
    {
        QString found;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                    if (QTreeWidget *list = qobject_cast<QTreeWidget *>(tabs->widget(i)))
                        for (int j = 0; j < list->topLevelItemCount(); ++j)
                            if (list->topLevelItem(j)->text(0).contains(part))
                                found = list->topLevelItem(j)->text(1).simplified();
        return found;
    };
    const auto run = [&](const QString &sql, const char *how = "slotExecute")
    {
        sheet->editor()->setText(sql);
        // on the statement, not on a line that only ends it
        sheet->editor()->setCursorPosition(0, 0);
        QMetaObject::invokeMethod(sheet, how);
        wait(300);
        waitRan(sheet, 30);
        waitQuiet(15);
    };
    const auto cell = [&]()
    {
        QString first;
        for (QTableView *view : sheet->findChildren<QTableView *>())
            if (first.isEmpty() && view->isVisible() && view->model() && view->model()->rowCount() > 0 && view->model()->columnCount() > 0)
                for (int column = 0; column < view->model()->columnCount() && first.isEmpty(); ++column)
                    first = view->model()->index(0, column).data().toString();
        return first;
    };
    const auto rows = [&]()
    {
        int most = 0;
        for (QTableView *view : sheet->findChildren<QTableView *>())
            if (view->isVisible() && view->model())
                most = qMax(most, view->model()->rowCount());
        return most;
    };
    if (m_oracle)
    {
        const auto state = [&](const QString &name) { return otherSession("select nvl(max(status), 'gone') from user_objects where object_name = '" + name + "'"); };
        const QString bad = "create or replace trigger tora_e_trg before insert on tora_e_t for each row\nbegin\n  :new.nope := 1;\nend;";
        const QString good = "create or replace trigger tora_e_trg before insert on tora_e_t for each row\nbegin\n  :new.n := 1;\nend;";
        const QString view = "create or replace force view tora_e_v as select nope from tora_e_missing";
        otherSession("begin execute immediate 'drop view tora_e_v'; exception when others then null; end;");
        otherSession("begin execute immediate 'drop table tora_e_t purge'; exception when others then null; end;");
        run("create table tora_e_t (n number)");
        QStringList wrong;
        run(bad + "\n/\n");
        const QString said = status(), kept = logged("tora_e_trg");
        if (!said.contains("1 warning") || !said.contains("ORA-24344") || !kept.contains("ORA-24344") || state("TORA_E_TRG") != "INVALID")
            wrong << "a trigger that does not compile (" + state("TORA_E_TRG") + "): " + said + " / Messages: " + kept;
        run(view);
        const QString forced = status();
        if (!forced.contains("1 warning") || !forced.contains("ORA-24344") || state("TORA_E_V") != "INVALID")
            wrong << "a FORCE view on a table that is not there (" + state("TORA_E_V") + "): " + forced;
        run(good + "\n/\n");
        const QString fine = status();
        if (fine.contains("warning") || state("TORA_E_TRG") != "VALID")
            wrong << "a trigger that compiles (" + state("TORA_E_TRG") + "): " + fine;
        run("alter trigger tora_e_trg compile");
        if (status().contains("warning"))
            wrong << "a compile of a valid trigger: " + status();
        // a NULL left out of an aggregate is no remark on a query
        run("select max(n) as tora_e_max from (select cast(null as number) n from dual union all select 1 from dual)");
        const QString query = status() + " / " + logged("tora_e_max");
        if (query.contains("warning") || cell() != "1")
            wrong << "a query over a NULL: " + query + ", its row " + cell();
        run("insert into tora_e_t values (5)");
        if (status().contains("warning") || !status().contains("1 row inserted."))
            wrong << "an insert: " + status();
        rollBack(sheet);
        step(alone, wrong.isEmpty(), wrong.isEmpty() ? QString("the trigger: %1; the view: %2; one that compiles: %3; a query: %4").arg(said, forced, fine, query)
             : wrong.join(" | "));

        wrong.clear();
        run(good + "\n/\n" + view + ";\n" + bad + "\n/\n", "slotExecuteAll");
        // every line of Messages for the two triggers and the view, the earlier runs' too
        QStringList lines;
        int marked = 0, unmarked = 0, clean = 0, views = 0;
        for (QTabWidget *tabs : sheet->findChildren<QTabWidget *>())
            for (int i = 0; i < tabs->count(); ++i)
                if (tabs->tabText(i).remove('&') == "Messages")
                    if (QTreeWidget *list = qobject_cast<QTreeWidget *>(tabs->widget(i)))
                        for (int j = 0; j < list->topLevelItemCount(); ++j)
                        {
                            const QString ran = list->topLevelItem(j)->text(0).simplified(), told = list->topLevelItem(j)->text(1).simplified();
                            const bool noted = told.contains("ORA-24344");
                            if (ran.contains(":new.nope"))
                                ++(noted ? marked : unmarked);
                            else if (ran.contains(":new.n :=") && !told.contains("warning"))
                                ++clean;
                            else if (ran.contains("force view") && noted)
                                ++views;
                            lines << ran.right(24) + " => " + told.left(40);
                        }
        // each ran once alone and once in the script
        if (marked != 2 || unmarked != 0 || clean != 2 || views != 2 || state("TORA_E_TRG") != "INVALID")
            wrong << QString("the trigger %1; with the notice %2, without %3, the one that compiles clean %4, the view %5; Messages: %6")
                     .arg(state("TORA_E_TRG")).arg(marked).arg(unmarked).arg(clean).arg(views).arg(lines.join(" || "));
        step(script, wrong.isEmpty(), wrong.isEmpty() ? QString("the statement that does not compile says so each time it ran, the one that compiles does not") : wrong.join(" | "));
        otherSession("begin execute immediate 'drop view tora_e_v'; exception when others then null; end;");
        otherSession("begin execute immediate 'drop table tora_e_t purge'; exception when others then null; end;");
        sheet->editor()->setModified(false);
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        wait(300);
        return;
    }
    run("drop table if exists " + t);
    run("create table " + t + " (v varchar(5), n tinyint)");
    // a session that takes what does not fit and says so in warnings
    run("set session sql_mode = ''");

    QStringList wrong;
    const QString bad = "insert into " + t + " values ('Anna-Maria', 300)";
    run(bad);
    const QString said = status(), kept = logged("'Anna-Maria', 300");
    if (!said.contains("1 row inserted.") || !said.contains("2 warnings") || !said.contains("SHOW WARNINGS"))
        wrong << "status after the insert: " + said;
    if (!kept.contains("2 warnings"))
        wrong << "Messages after the insert: " + kept;
    run("select row_count() as tora_rc");
    if (cell() != "1")
        wrong << "row_count() right after it: " + cell();
    run(bad);
    run("show warnings");
    if (rows() != 2)
        wrong << QString("SHOW WARNINGS after the next one lists %1").arg(rows());
    run("insert into " + t + " values ('ok', 1)");
    if (!status().contains("1 row inserted.") || status().contains("warning"))
        wrong << "status after an insert that fits: " + status();
    run("drop table if exists tora_e_warn_none");
    const QString note = status();
    if (!note.contains("1 warning") || note.contains("1 warnings"))
        wrong << "status after dropping a table that is not there: " + note;
    run("select cast('abc' as signed) as tora_cast");
    const QString query = status() + " / " + logged("tora_cast");
    if (!query.contains("1 warning"))
        wrong << "a query whose row gave a warning: " + query;
    step(alone, wrong.isEmpty(), wrong.isEmpty() ? QString("status after the insert: %1; row_count() then 1; SHOW WARNINGS lists 2; a note: %2; a query: %3").arg(said, note, query)
         : wrong.join(" | "));

    wrong.clear();
    run(bad + ";\nselect row_count() as tora_rc2;\ninsert into " + t + " values ('ok', 2);\n", "slotExecuteAll");
    const QString first = logged("'Anna-Maria', 300"), count = cell(), clean = logged("'ok', 2");
    if (!first.contains("1 row inserted.") || !first.contains("2 warnings"))
        wrong << "the script's first statement: " + first;
    if (clean.contains("warning") || !clean.contains("1 row inserted."))
        wrong << "its statement that fits: " + clean;
    const QString counted = otherSession("select count(*) from " + t);
    step(script, wrong.isEmpty(), wrong.isEmpty() ? QString("the first: %1; the one that fits: %2").arg(first, clean) : wrong.join(" | ") + "; rows in the table " + counted);

    if (sheet->hasTransaction())
        rollBack(sheet);
    run("drop table if exists " + t);

    // An error that took the session's transaction with it says so; one
    // that undid its own statement only says nothing of the kind.
    {
        const QString ended = "SQL Editor, MySQL: an error after which the session's transaction is gone says so, and one that left it does not";
        const QString lock = "tora_e_lock", heavy = "tora_e_heavy";
        otherSession("drop table if exists " + lock);
        otherSession("drop table if exists " + heavy);
        otherSession("create table " + lock + " (id int primary key, n int) engine = InnoDB");
        otherSession("insert into " + lock + " values (1, 0), (2, 0)");
        // what the other session changes first, so that the server picks the tab as the one to undo
        otherSession("create table " + heavy + " (id int primary key, n int) engine = InnoDB");
        otherSession("insert into " + heavy + " select a.d + 10 * b.d + 100 * c.d, 0 from "
                     "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                     "union all select 8 union all select 9) a, "
                     "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                     "union all select 8 union all select 9) b, "
                     "(select 0 d union all select 1 union all select 2 union all select 3 union all select 4 union all select 5 union all select 6 union all select 7 "
                     "union all select 8 union all select 9) c");
        const auto send = [](toConnectionSubLoan &lent, const QString &sql)
        {
            try
            {
                toQuery query(lent, sql, toQueryParams());
                while (!query.eof())
                    query.readValue();
            }
            catch (const QString &said)
            {
                return said.simplified();
            }
            return QString();
        };
        const auto committed = [&](int id) { return otherSession(QString("select n from %1 where id = %2").arg(lock).arg(id)); };
        const auto waiting = [&]()
        {
            return waitUntil([&]
            {
                return otherSession("select count(*) from information_schema.processlist where command = 'Query' and time >= 1 and info like '%" + lock
                                    + "%' and info not like '%processlist%'").toInt() > 0;
            }, 40);
        };
        const QString gone = "transaction";     // both sentences name it; the server's own errors here do not
        QStringList wrong, did;

        // a statement that fails with work waiting: the work still waits
        run("update " + lock + " set n = n + 1 where id = 1");
        run("update tora_e_nosuch set n = 1");
        QString said = status();
        if (!said.contains("1146") || said.contains("rolled back") || said.contains("no open transaction") || !sheet->hasTransaction())
            wrong << QString("a table that is not there, with work waiting (waits %1): %2").arg(sheet->hasTransaction()).arg(said);
        else
            did << "a plain error: " + said.left(60);

        // a lock that is not had in time: the statement alone is undone
        {
            const auto other = std::make_shared<toConnectionSubLoan>(*m_connection);
            QString problem = send(*other, "update " + lock + " set n = n + 1 where id = 2");
            run("set session innodb_lock_wait_timeout = 1");
            run("update " + lock + " set n = n + 20 where id = 2");
            said = status();
            problem += send(*other, "rollback");
            if (!problem.isEmpty() || !said.contains("1205") || said.contains("rolled back") || said.contains("no open transaction") || !sheet->hasTransaction())
                wrong << QString("a lock wait that timed out (waits %1) [%2]: %3").arg(sheet->hasTransaction()).arg(problem, said);
            else
                did << "a lock wait timed out: " + said.left(60);
            run("set session innodb_lock_wait_timeout = 50");
        }

        // a deadlock, the tab its victim: its change of row 1 is gone with it
        {
            const auto other = std::make_shared<toConnectionSubLoan>(*m_connection);
            QString problem = send(*other, "update " + heavy + " set n = n + 1") + send(*other, "update " + lock + " set n = n + 1 where id = 2");
            sheet->editor()->setText("update " + lock + " set n = n + 10 where id = 2");
            sheet->editor()->setCursorPosition(0, 0);
            QMetaObject::invokeMethod(sheet, "slotExecute");
            const bool waits = waiting();
            const auto told = std::make_shared<QString>();
            const auto back = std::make_shared<std::atomic<bool>>(false);
            const QString want = "update " + lock + " set n = n + 1 where id = 1";
            toConnectionUse use(*m_connection);
            QThread *worker = QThread::create([other, use, told, back, want, send]
            {
                *told = send(*other, want);
                *back = true;
            });
            connect(worker, &QThread::finished, worker, &QObject::deleteLater);
            worker->start();
            const bool returned = waitUntil([&] { return back->load(); }, 60);
            waitRan(sheet, 60);
            waitQuiet(15);
            said = status();
            const QString kept = logged("n + 10 where id = 2");
            const bool open = sheet->hasTransaction();
            problem += send(*other, "rollback");
            use.drop();
            if (!problem.isEmpty() || !waits || !returned || !told->isEmpty() || !said.contains("1213") || !said.contains("rolled back the session's whole transaction")
                    || !kept.contains("rolled back the session's whole transaction") || open || committed(1) != "0" || committed(2) != "0")
                wrong << QString("a deadlock [%1] waited %2, the other came back %3 [%4], work waits after %5, rows %6/%7: %8 / Messages: %9")
                         .arg(problem).arg(waits).arg(returned).arg(*told).arg(open).arg(committed(1), committed(2), said, kept);
            else
                did << "a deadlock: " + said.left(160);
        }

        // a statement that commits before it runs, and then fails: the work before it is in
        run("update " + lock + " set n = n + 5 where id = 1");
        run("create table " + lock + " (id int)");
        said = status();
        if (!said.contains("1050") || !said.contains("no open transaction") || sheet->hasTransaction() || committed(1) != "5")
            wrong << QString("CREATE TABLE of a table that is there, with work waiting (waits %1, row %2): %3").arg(sheet->hasTransaction()).arg(committed(1), said);
        else
            did << "CREATE TABLE that failed: " + said.left(150);

        // nothing open, an error: nothing to say
        run("select * from tora_e_nosuch");
        said = status();
        if (!said.contains("1146") || said.contains(gone))
            wrong << "an error with nothing open: " + said;

        step(ended, wrong.isEmpty(), wrong.isEmpty() ? did.join("; ") : wrong.join(" | "));
        if (sheet->hasTransaction())
            rollBack(sheet);
        otherSession("drop table if exists " + lock);
        otherSession("drop table if exists " + heavy);
    }
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(300);
}

// A statement sent right after a connection opens, before the list of
// schemas is read, runs in the schema the tab is for.
void toSmokeTest::schemaBeforeListTest()
{
    m_doing = "SQL Editor: the schema before the list is read";
    const QString other = m_oracle ? "SYSTEM" : "information_schema";
    QString own, meant, ran;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            if (auto *sheet = qobject_cast<toWorksheet *>(tool->createWindow()))
            {
                waitQuiet(15);
                own = sheet->schema();
                if (toResultSchema *box = sheet->findChild<toResultSchema *>())
                {
                    // as the box is while its list is on the way: nothing shown, the schema to show known
                    box->setSelected(other);
                    box->clear();
                }
                meant = sheet->schema();
                sheet->editor()->setText(m_oracle ? "select sys_context('userenv', 'current_schema') from dual"
                                         : m_pg ? "select current_schema()" : "select database()");
                QMetaObject::invokeMethod(sheet, "slotExecute");
                wait(500);
                waitQuiet(15);
                for (QTableView *view : sheet->findChildren<QTableView *>())
                    if (view->isVisible() && view->model() && view->model()->rowCount() > 0)
                        for (int column = 0; column < view->model()->columnCount(); ++column)
                            ran += view->model()->index(0, column).data().toString() + " ";
                sheet->editor()->setModified(false);
                toWorkSpaceSingle::Instance().closeToolWidget(sheet);
                wait(300);
                break;
            }
    step("SQL Editor: a statement sent before the list of schemas is read runs in the schema the tab is for",
         meant.compare(other, Qt::CaseInsensitive) == 0 && ran.contains(other, Qt::CaseInsensitive),
         QString("the tab's schema was %1; with the list not read and %2 to be shown it answers [%3]; the statement ran in [%4]")
         .arg(own, other, meant, ran.simplified()));
}

Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state, Qt::MouseButton button,
                                      QEvent::Type type, Qt::KeyboardModifiers mods, int timestamp);

// A statement with a password, got back from the Messages tab: the password
// is not kept, and what comes back is no statement that stores the stars
void toSmokeTest::loggedPasswordTest()
{
    m_doing = "SQL Editor: a statement with a password, from Messages";
    const QString back = "SQL Editor: a statement with a password comes back from Messages with stars that no database takes for a value, and running it changes nothing";
    const QString direct = "SQL Editor: with \"Execute directly when selecting in log\" such a statement is not sent by the click; one without a password is";
    toWorksheet *sheet = nullptr;
    for (toTool *tool : ToolsRegistrySing::Instance())
        if (!sheet && tool->menuItem() && QLatin1String(tool->menuItem()) == QLatin1String("SQL Editor") && tool->canHandle(*m_connection))
            sheet = qobject_cast<toWorksheet *>(tool->createWindow());
    if (!sheet)
    {
        step(back, false, "no SQL Editor");
        return;
    }
    waitQuiet(15);
    const QString secret = "Winter-2027", table = "tora_e_secret";
    otherSession(m_oracle ? "begin execute immediate 'drop table " + table + " purge'; exception when others then null; end;" : "drop table if exists " + table);
    otherSession("create table " + table + " (id int primary key, password varchar(40))");
    otherChange("insert into " + table + " values (1, 'first')");
    otherChange("insert into " + table + " values (2, 'second')");
    // what the table holds, for everybody: what the tab left open is committed first
    const auto holds = [&]()
    {
        if (sheet->hasTransaction())
            sheet->commitChanges();
        waitQuiet(15);
        return otherSession("select password from " + table + " where id = 1") + "/" + otherSession("select password from " + table + " where id = 2");
    };
    QMainWindow *main = qobject_cast<QMainWindow *>(m_window);
    const auto status = [&]() { return main && main->statusBar() ? main->statusBar()->currentMessage().simplified() : QString(); };
    QTabWidget *results = nullptr;
    QTreeWidget *list = nullptr;
    for (QTabWidget *tabs : sheet->findChildren<QTabWidget *>())
        for (int i = 0; i < tabs->count(); ++i)
            if (!list && tabs->tabText(i).remove('&') == "Messages")
                if ((list = qobject_cast<QTreeWidget *>(tabs->widget(i))))
                    results = tabs;
    const auto run = [&](const QString &sql)
    {
        sheet->editor()->setText(sql);
        sheet->editor()->setCursorPosition(0, 0);
        QMetaObject::invokeMethod(sheet, "slotExecute");
        wait(300);
        waitRan(sheet, 30);
        waitQuiet(15);
    };
    // the newest row of Messages whose statement has the text
    const auto rowOf = [&](const QString &part)
    {
        QTreeWidgetItem *found = nullptr;
        for (int j = 0; list && j < list->topLevelItemCount(); ++j)
            if (list->topLevelItem(j)->text(0).contains(part))
                found = list->topLevelItem(j);
        return found;
    };
    // a click on the row, as the mouse makes it
    const auto click = [&](QTreeWidgetItem *item)
    {
        static int stamp = 7000000;
        QWindow *native = sheet->window()->windowHandle();
        if (!item || !native)
            return false;
        results->setCurrentWidget(list);
        list->scrollToItem(item);
        QApplication::processEvents();
        const QPoint at = list->visualItemRect(item).center();
        const QPoint local = list->viewport()->mapTo(sheet->window(), at), global = list->viewport()->mapToGlobal(at);
        stamp += 1000;
        qt_handleMouseEvent(native, local, global, Qt::LeftButton, Qt::LeftButton, QEvent::MouseButtonPress, Qt::NoModifier, stamp);
        QApplication::processEvents();
        stamp += 50;
        qt_handleMouseEvent(native, local, global, Qt::NoButton, Qt::LeftButton, QEvent::MouseButtonRelease, Qt::NoModifier, stamp);
        wait(300);
        waitRan(sheet, 30);
        waitQuiet(15);
        return true;
    };
    if (!list)
    {
        step(back, false, "no Messages tab");
        toWorkSpaceSingle::Instance().closeToolWidget(sheet);
        return;
    }
    toWorkSpaceSingle::Instance().setCurrentTool(sheet);
    const QString update = "update " + table + " set password = '" + secret + "' where id = 1";
    run(update);
    const QString stored = holds();
    // the user goes on: the statement is no longer in the editor
    run("select id from " + table + " where id = 2");
    QTreeWidgetItem *row = rowOf("set password");
    const QString shown = row ? row->text(0) + " / " + row->toolTip(0) : QString("no row");
    QStringList wrong;
    if (stored != secret + "/second")
        wrong << "the statement itself stored " + stored;
    if (!row || shown.contains(secret))
        wrong << "Messages shows: " + shown;
    const bool clicked = click(row);
    const QString came = sheet->editor()->text().simplified(), said = status();
    if (!clicked || !came.contains("set password = ******** where id = 1") || came.contains(secret) || came.contains("'********'"))
        wrong << "the editor has: " + came.left(200);
    if (!said.contains("does not keep"))
        wrong << "the status line: " + said;
    // run as it came back
    const int before = list->topLevelItemCount();
    QMetaObject::invokeMethod(sheet, "slotExecute");
    wait(300);
    waitRan(sheet, 30);
    waitQuiet(15);
    QTreeWidgetItem *again = rowOf("set password = ********");
    const QString answer = again ? again->text(1).simplified() : QString("no row");
    const QString after = holds();
    if (list->topLevelItemCount() != before + 1 || after != secret + "/second")
        wrong << QString("run as it came back: %1 new rows in Messages, answer \"%2\", the table holds %3").arg(list->topLevelItemCount() - before).arg(answer.left(120), after);
    step(back, wrong.isEmpty(), wrong.isEmpty() ? QString("Messages: %1; the editor: %2; run: %3; the table: %4").arg(shown.left(120), came.left(120), answer.left(100), after)
         : wrong.join(" | "));

    // the click that runs at once
    wrong.clear();
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::ExecLogBool, true);
    run("select id from " + table + " where id = 1");
    int rows = list->topLevelItemCount();
    click(rowOf("where id = 2"));
    const int plain = list->topLevelItemCount() - rows;
    if (plain != 1)
        wrong << QString("a statement without a password: %1 new rows in Messages").arg(plain);
    rows = list->topLevelItemCount();
    // the row of the statement that ran with the password, the first of them
    QTreeWidgetItem *first = nullptr;
    for (int j = 0; !first && j < list->topLevelItemCount(); ++j)
        if (list->topLevelItem(j)->text(0).contains("set password") && !list->topLevelItem(j)->text(1).contains("rror", Qt::CaseInsensitive)
                && list->topLevelItem(j)->text(1).contains("1 row"))
            first = list->topLevelItem(j);
    click(first);
    const int sent = list->topLevelItemCount() - rows;
    const QString directly = holds(), editor = sheet->editor()->text().simplified();
    if (!first || sent != 0 || directly != secret + "/second" || !editor.contains("set password = ******** where id = 1"))
        wrong << QString("the statement with a password%1: %2 new rows in Messages, the table holds %3, the editor %4")
              .arg(first ? "" : " (its row was not found)").arg(sent).arg(directly, editor.left(160));
    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Worksheet::ExecLogBool, false);
    step(direct, wrong.isEmpty(), wrong.isEmpty() ? QString("without a password: run; with one: not sent, the table holds %1").arg(directly) : wrong.join(" | "));

    if (sheet->hasTransaction())
        rollBack(sheet);
    otherSession(m_oracle ? "drop table " + table + " purge" : "drop table " + table);
    sheet->editor()->setModified(false);
    toWorkSpaceSingle::Instance().closeToolWidget(sheet);
    wait(300);
}
