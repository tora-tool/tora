// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The passwords of saved connections (core/tosavedpasswords): the name of
// an entry, and the move of what an earlier version kept in the settings
// into the keychain, here the store in memory.

#include "core/tosavedpasswords.h"
#include "core/topolicy.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QEventLoop>
#include <QtCore/QFile>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>

#include <cstdio>

// The settings' way of writing a password is the program's (core/utils.cpp,
// tested by the smoke test); here a stand-in of the same shape: a mark,
// then the text as hex
namespace Utils
{
    QString toUnobfuscate(const QString &stored)
    {
        if (!stored.startsWith(QChar(2)))
            return stored;
        return QString::fromUtf8(QByteArray::fromHex(stored.mid(1).toLatin1()));
    }
}
static QString stored(const QString &password)
{
    return QChar(2) + QString::fromLatin1(password.toUtf8().toHex());
}

static int failed = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (!ok)
    {
        ++failed;
        printf("FAIL  %s%s%s\n", what, detail.isEmpty() ? "" : ": ", qPrintable(detail));
    }
}

static toSavedPasswords::Moved migrate(QSettings &settings)
{
    toSavedPasswords::Moved result;
    bool over = false;
    QEventLoop loop;
    toSavedPasswords::migrate(settings, [&](const toSavedPasswords::Moved &moved) { result = moved; over = true; loop.quit(); });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    if (!over)
        loop.exec();
    check(over, "the move answers");
    return result;
}

// a profile as 4.0.0-alpha.6 leaves it: three saved connections, two with a password
static void profile(QSettings &settings)
{
    settings.clear();
    settings.setValue("connections/geometry", "x");
    const struct { const char *provider, *host, *database, *user, *password; int port; } saved[] =
    {
        { "PostgreSQL", "db.example.com", "hr", "hr", "p\xc3\xa4ss w\xe8\xa1\xa8rd", 5432 },
        { "Oracle (TNS)", "ignored", "FREEPDB1", "HR", "tiger\"'", 1521 },
        { "MySQL", "127.0.0.1", "hr", "nobody", "", 3306 },
    };
    int n = 0;
    for (const auto &one : saved)
    {
        const QString group = QString("connections/history/%1/").arg(n++);
        settings.setValue(group + "provider", one.provider);
        settings.setValue(group + "host", one.host);
        settings.setValue(group + "port", one.port);
        settings.setValue(group + "database", one.database);
        settings.setValue(group + "username", one.user);
        settings.setValue(group + "schema", "S");
        if (*one.password)
            settings.setValue(group + "password", stored(QString::fromUtf8(one.password)));
    }
    settings.sync();
}

static int passwordsIn(const QString &file)
{
    QSettings again(file, QSettings::IniFormat);
    int count = 0;
    for (const QString &key : again.allKeys())
        if (key.endsWith("/password"))
            ++count;
    return count;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir folder;
    const QString file = folder.filePath("TOra3.conf");

    // the name of an entry
    check(toSavedPasswords::key("PostgreSQL", "hr", "db.example.com", 5432, "hr") == "PostgreSQL:hr@db.example.com:5432/hr", "key of a login with a host");
    check(toSavedPasswords::key("Oracle (TNS)", "HR", "whatever", 1521, "FREEPDB1") == "Oracle (TNS):HR@:0/FREEPDB1", "a TNS login has no host or port of its own");

    toMemoryPasswordStore *memory = new toMemoryPasswordStore;
    toPasswordStore::use(memory);
    const QString pg = "PostgreSQL:hr@db.example.com:5432/hr", tns = "Oracle (TNS):HR@:0/FREEPDB1";

    // 1. the move: into the keychain, out of the settings, the rest of the settings as it was
    {
        QSettings settings(file, QSettings::IniFormat);
        profile(settings);
        check(toSavedPasswords::waiting(settings) == 2, "two passwords wait in the profile");
        const toSavedPasswords::Moved moved = migrate(settings);
        check(moved.moved == 2 && moved.left == 0 && moved.problem.isEmpty(), "both moved", QString("%1 moved, %2 left").arg(moved.moved).arg(moved.left));
        check(memory->entries.size() == 2 && memory->entries.value(pg) == QString::fromUtf8("p\xc3\xa4ss w\xe8\xa1\xa8rd")
              && memory->entries.value(tns) == "tiger\"'", "the keychain holds both, to the character");
        check(toSavedPasswords::waiting(settings) == 0, "none waits any more");
        check(settings.value("connections/history/1/username") == "HR" && settings.value("connections/history/2/provider") == "MySQL"
              && settings.value("connections/geometry") == "x", "the saved connections themselves are as they were");
    }
    check(passwordsIn(file) == 0, "the file holds no password", QString::number(passwordsIn(file)));

    // 2. again: nothing to do, nothing changed
    {
        QSettings settings(file, QSettings::IniFormat);
        const toSavedPasswords::Moved moved = migrate(settings);
        check(moved.moved == 0 && moved.left == 0 && memory->entries.size() == 2, "a second start moves nothing and changes nothing");
    }

    // 3. a keychain that refuses: the settings as they were, for the next start
    memory->entries.clear();
    memory->failWrites = "the keychain is locked";
    {
        QSettings settings(file, QSettings::IniFormat);
        profile(settings);
        const toSavedPasswords::Moved moved = migrate(settings);
        check(moved.moved == 0 && moved.left == 2 && moved.problem == "the keychain is locked", "a refused write: both left, with the reason");
        check(toSavedPasswords::waiting(settings) == 2 && memory->entries.isEmpty(), "they still wait, and the keychain has none");
    }
    check(passwordsIn(file) == 2, "the file still holds both");
    // ... and the next start, with the keychain open, moves them
    memory->failWrites.clear();
    {
        QSettings settings(file, QSettings::IniFormat);
        const toSavedPasswords::Moved moved = migrate(settings);
        check(moved.moved == 2 && moved.left == 0 && memory->entries.size() == 2, "the next start moves them");
    }
    check(passwordsIn(file) == 0, "then the file holds none");

    // 4. no keychain: nothing touched
    memory->entries.clear();
    memory->unavailable = "no keychain here";
    {
        QSettings settings(file, QSettings::IniFormat);
        profile(settings);
        QString why;
        check(!toSavedPasswords::possible(&why) && why == "no keychain here", "saving is not possible, with the reason");
        const toSavedPasswords::Moved moved = migrate(settings);
        check(moved.moved == 0 && moved.left == 2 && moved.problem == "no keychain here", "no keychain: both left, with the reason");
    }
    check(passwordsIn(file) == 2 && memory->entries.isEmpty(), "no keychain: the file as it was");

    // 5. removed without being kept
    {
        QSettings settings(file, QSettings::IniFormat);
        check(toSavedPasswords::discard(settings) == 2 && toSavedPasswords::waiting(settings) == 0, "discard removes both");
        check(settings.value("connections/history/0/username") == "hr", "and leaves the connections");
    }
    check(passwordsIn(file) == 0 && memory->entries.isEmpty(), "discard: none in the file, none in the keychain");

    // 6. the administrator's policy: read from its file; with it, saving is
    // not possible whatever the keychain says, and the reason says who
    {
        const QString policy = folder.filePath("policy.conf");
        toPolicy::readFromForTests(policy);
        check(!toPolicy::passwordSavingDisabled() && toPolicy::source() == policy, "no policy file: not set");
        const auto write = [&](const char *text)
        {
            QFile out(policy);
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate))
                out.write(text);
            out.close();
        };
        write("DisablePasswordSaving=false\n");
        check(!toPolicy::passwordSavingDisabled(), "DisablePasswordSaving=false: not set");
        write("SomethingElse=true\n");
        check(!toPolicy::passwordSavingDisabled(), "another policy alone: not set");
        for (const char *yes : { "DisablePasswordSaving=true\n", "DisablePasswordSaving=1\n", "DisablePasswordSaving = Yes\n" })
        {
            write(yes);
            check(toPolicy::passwordSavingDisabled(), "set", yes);
        }
        memory->unavailable.clear();
        QString why;
        check(!toSavedPasswords::possible(&why) && why.contains("administrator"), "with the policy saving is not possible, and it says who decided", why);
        toPolicy::readFromForTests(QString());
        check(toSavedPasswords::possible(), "without it, with a keychain, it is");
    }

    delete toPasswordStore::use(nullptr);
    if (!failed)
        printf("savedpasswords: all checks passed\n");
    return failed ? 1 : 0;
}
