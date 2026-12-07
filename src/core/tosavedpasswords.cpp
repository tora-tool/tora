// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosavedpasswords.h"

#include "core/topolicy.h"
#include "core/utils.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QSettings>
#include <QtCore/QTimer>

#include <memory>

namespace
{
    const QLatin1String TnsProvider("Oracle (TNS)");

    struct Waiting
    {
        QString group;     // connections/history/<n>
        QString key;
        QString password;
    };

    QList<Waiting> waitingIn(QSettings &settings)
    {
        QList<Waiting> found;
        settings.beginGroup("connections/history");
        for (const auto groups = settings.childGroups(); const QString &group : groups)
        {
            const QString stored = settings.value(group + "/password").toString();
            if (stored.isEmpty())
                continue;
            Waiting one;
            one.group = "connections/history/" + group;
            one.key = toSavedPasswords::key(settings.value(group + "/provider").toString(), settings.value(group + "/username").toString(),
                                            settings.value(group + "/host").toString(), settings.value(group + "/port", 0).toInt(),
                                            settings.value(group + "/database").toString());
            one.password = Utils::toUnobfuscate(stored);
            found << one;
        }
        settings.endGroup();
        return found;
    }

    // One after the other: write, read back, compare, remove from the settings
    struct Move
    {
        QSettings *settings;
        QList<Waiting> todo;
        toSavedPasswords::Moved result;
        std::function<void(const toSavedPasswords::Moved &)> done;
    };

    void next(const std::shared_ptr<Move> &move)
    {
        if (move->todo.isEmpty())
        {
            move->settings->sync();
            if (move->done)
                move->done(move->result);
            return;
        }
        const Waiting one = move->todo.takeFirst();
        const auto failed = [move](const QString &why)
        {
            ++move->result.left;
            if (move->result.problem.isEmpty())
                move->result.problem = why;
            next(move);
        };
        // a password that reads as nothing (a damaged entry) is not worth an
        // entry in the keychain: the key goes, as it would not log in
        if (one.password.isEmpty())
        {
            move->settings->remove(one.group + "/password");
            next(move);
            return;
        }
        toPasswordStore &store = toPasswordStore::instance();
        store.write(one.key, one.password, [move, one, failed](const toPasswordStore::Outcome &written)
        {
            if (!written.ok)
            {
                failed(written.error);
                return;
            }
            toPasswordStore::instance().read(one.key, [move, one, failed](const toPasswordStore::Outcome &read)
            {
                if (!read.ok || read.password != one.password)
                {
                    failed(read.ok ? QCoreApplication::translate("toSavedPasswords", "The keychain gave back another password than it was given.")
                                   : read.error);
                    return;
                }
                move->settings->remove(one.group + "/password");
                ++move->result.moved;
                next(move);
            });
        });
    }
}

QString toSavedPasswords::key(const QString &provider, const QString &user, const QString &host, int port, const QString &database)
{
    if (provider == TnsProvider)
        return toPasswordStore::key(provider, user, QString(), 0, database);
    return toPasswordStore::key(provider, user, host, port, database);
}

bool toSavedPasswords::possible(QString *why)
{
    // the administrator's word comes before the keychain's
    if (toPolicy::passwordSavingDisabled())
    {
        if (why)
            *why = QCoreApplication::translate("toSavedPasswords", "Saving passwords is switched off by your administrator.");
        return false;
    }
    return toPasswordStore::instance().available(why);
}

int toSavedPasswords::waiting(QSettings &settings)
{
    return waitingIn(settings).size();
}

void toSavedPasswords::migrate(QSettings &settings, const std::function<void(const Moved &)> &done)
{
    auto move = std::make_shared<Move>();
    move->settings = &settings;
    move->done = done;
    const QList<Waiting> found = waitingIn(settings);
    QString why;
    if (!found.isEmpty() && !possible(&why))
    {
        // no keychain: they stay where they are, untouched and unused
        move->result.left = found.size();
        move->result.problem = why;
    }
    else
        move->todo = found;
    QTimer::singleShot(0, qApp, [move]() { next(move); });
}

int toSavedPasswords::discard(QSettings &settings)
{
    const QList<Waiting> found = waitingIn(settings);
    for (const Waiting &one : found)
        settings.remove(one.group + "/password");
    settings.sync();
    return found.size();
}
