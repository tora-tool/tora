// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Saved passwords: the store in front of the keychain (core/topasswordstore),
// by its stand-in that keeps them in memory.

#include "core/topasswordstore.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QEventLoop>
#include <QtCore/QTimer>

#include <cstdio>

static int failed = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++failed;
        printf("FAIL  %s%s%s\n", what, detail.isEmpty() ? "" : ": ", qPrintable(detail));
    }
}

// one call, waited for: what it came to, and whether it had answered before
// the call returned (it must not: a keychain never does)
struct Call
{
    toPasswordStore::Outcome outcome;
    bool answered = false;
    bool atOnce = false;

    void wait()
    {
        atOnce = answered;
        QEventLoop loop;
        QTimer watch;
        QObject::connect(&watch, &QTimer::timeout, &loop, [&]() { if (answered) loop.quit(); });
        watch.start(1);
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        if (!answered)
            loop.exec();
    }
    toPasswordStore::Done done()
    {
        return [this](const toPasswordStore::Outcome &given) { outcome = given; answered = true; };
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    // the name of an entry: the login, and no secret
    check(toPasswordStore::key("Oracle (TNS)", "HR", "", 0, "FREEPDB1") == "Oracle (TNS):HR@:0/FREEPDB1", "key of a TNS login");
    check(toPasswordStore::key("PostgreSQL", "hr", "db.example.com", 5432, "hr") == "PostgreSQL:hr@db.example.com:5432/hr", "key of a PostgreSQL login");
    check(toPasswordStore::key("MySQL", "hr", "a", 3306, "x") != toPasswordStore::key("MySQL", "hr", "a", 3307, "x"), "another port is another login");

    // before a store is set: none, and it says so
    {
        QString why;
        check(!toPasswordStore::instance().available(&why) && !why.isEmpty(), "no store set: not available, with a reason", why);
        Call call;
        toPasswordStore::instance().write("k", "secret", call.done());
        call.wait();
        check(call.answered && !call.outcome.ok && !call.outcome.error.isEmpty() && !call.atOnce, "no store set: a write fails, later");
    }

    toMemoryPasswordStore *memory = new toMemoryPasswordStore;
    check(toPasswordStore::use(memory) == nullptr, "use() returns no store the first time");
    check(&toPasswordStore::instance() == memory, "the store set is the store of the program");
    toPasswordStore &store = toPasswordStore::instance();

    const QString key = toPasswordStore::key("PostgreSQL", "hr", "db.example.com", 5432, "hr");
    const QString secret = QString::fromUtf8("p\xc3\xa4ss \"w\xe8\xa1\xa8rd'\n;");
    {
        Call call;
        store.read(key, call.done());
        call.wait();
        check(call.answered && !call.outcome.ok && call.outcome.missing && call.outcome.error.isEmpty(), "an entry that is not there: missing, no error");
        check(!call.atOnce, "a read answers from the event loop");
    }
    {
        Call call;
        store.write(key, secret, call.done());
        call.wait();
        check(call.answered && call.outcome.ok && !call.atOnce, "write");
    }
    {
        Call call;
        store.read(key, call.done());
        call.wait();
        check(call.outcome.ok && call.outcome.password == secret, "read gives what was written, to the character");
    }
    {
        Call call;
        store.write(key, "second", call.done());
        call.wait();
        Call again;
        store.read(key, again.done());
        again.wait();
        check(call.outcome.ok && again.outcome.password == "second" && memory->entries.size() == 1, "a second write replaces the first");
    }
    {
        Call call;
        store.remove(key, call.done());
        call.wait();
        Call twice;
        store.remove(key, twice.done());
        twice.wait();
        Call read;
        store.read(key, read.done());
        read.wait();
        check(call.outcome.ok && twice.outcome.ok && read.outcome.missing, "remove; removing what is not there is ok");
    }

    // a write the keychain refuses
    memory->failWrites = "the keychain is locked";
    {
        Call call;
        store.write(key, secret, call.done());
        call.wait();
        check(!call.outcome.ok && call.outcome.error == "the keychain is locked" && memory->entries.isEmpty(), "a refused write: the error, and nothing kept");
    }
    memory->failWrites.clear();

    // no keychain
    memory->unavailable = "no keychain here";
    {
        QString why;
        check(!store.available(&why) && why == "no keychain here", "not available, with the reason");
        Call write, read, remove;
        store.write(key, secret, write.done());
        store.read(key, read.done());
        store.remove(key, remove.done());
        write.wait();
        read.wait();
        remove.wait();
        check(!write.outcome.ok && !read.outcome.ok && !read.outcome.missing && !remove.outcome.ok && memory->entries.isEmpty(),
              "no keychain: every call fails and nothing is kept");
    }

    delete toPasswordStore::use(nullptr);
    if (!failed)
        printf("passwordstore: all checks passed\n");
    return failed ? 1 : 0;
}
