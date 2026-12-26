// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/tosavedpasswords.h"

#include "core/topolicy.h"
#include "core/toproviderid.h"
#include "core/utils.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QPair>
#include <QtCore/QSettings>
#include <QtCore/QTimer>

#include <memory>

namespace
{
    const QLatin1String TnsProvider("Oracle (TNS)");
    // connections/keychainNames of the settings: the entries have the names of today
    const QLatin1String NamesKey("connections/keychainNames");
    const int NamesNow = 2;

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

QString toSavedPasswords::providerId(const QString &provider)
{
    return toProviderId::id(provider);
}

QString toSavedPasswords::key(const QString &provider, const QString &user, const QString &host, int port, const QString &database)
{
    if (provider == TnsProvider)
        return toPasswordStore::key(providerId(provider), user, QString(), 0, database);
    return toPasswordStore::key(providerId(provider), user, host, port, database);
}

QString toSavedPasswords::labelKey(const QString &provider, const QString &user, const QString &host, int port, const QString &database)
{
    if (provider == TnsProvider)
        return toPasswordStore::key(provider, user, QString(), 0, database);
    return toPasswordStore::key(provider, user, host, port, database);
}

namespace
{
    struct Rename
    {
        QSettings *settings;
        QList<QPair<QString, QString>> todo;   // old name, new name
        toSavedPasswords::Moved result;
        std::function<void(const toSavedPasswords::Moved &)> done;
    };

    void nextName(const std::shared_ptr<Rename> &work)
    {
        if (work->todo.isEmpty())
        {
            // one that failed is tried again at the next start
            if (work->result.left == 0)
            {
                work->settings->setValue(NamesKey, NamesNow);
                work->settings->sync();
            }
            if (work->done)
                work->done(work->result);
            return;
        }
        const QPair<QString, QString> one = work->todo.takeFirst();
        const auto failed = [work](const QString &why)
        {
            ++work->result.left;
            if (work->result.problem.isEmpty())
                work->result.problem = why;
            nextName(work);
        };
        toPasswordStore::instance().read(one.first, [work, one, failed](const toPasswordStore::Outcome &old)
        {
            if (old.missing)
            {
                nextName(work);
                return;
            }
            if (!old.ok)
            {
                failed(old.error);
                return;
            }
            const QString password = old.password;
            toPasswordStore::instance().write(one.second, password, [work, one, failed, password](const toPasswordStore::Outcome &written)
            {
                if (!written.ok)
                {
                    failed(written.error);
                    return;
                }
                toPasswordStore::instance().read(one.second, [work, one, failed, password](const toPasswordStore::Outcome &back)
                {
                    if (!back.ok || back.password != password)
                    {
                        failed(back.ok ? QCoreApplication::translate("toSavedPasswords", "The keychain gave back another password than it was given.")
                                       : back.error);
                        return;
                    }
                    // the old entry going wrong leaves a spare one, no loss
                    toPasswordStore::instance().remove(one.first, [work](const toPasswordStore::Outcome &)
                    {
                        ++work->result.moved;
                        nextName(work);
                    });
                });
            });
        });
    }
}

bool toSavedPasswords::renamePending(QSettings &settings)
{
    return settings.value(NamesKey, 0).toInt() < NamesNow;
}

void toSavedPasswords::rename(QSettings &settings, const std::function<void(const Moved &)> &done)
{
    auto work = std::make_shared<Rename>();
    work->settings = &settings;
    work->done = done;
    QString why;
    if (!possible(&why))
    {
        // no keychain to look into: asked again when there is one
        work->result.left = 1;
        work->result.problem = why;
        QTimer::singleShot(0, qApp, [work]()
        {
            if (work->done)
                work->done(work->result);
        });
        return;
    }
    settings.beginGroup("connections/history");
    for (const auto groups = settings.childGroups(); const QString &group : groups)
    {
        const QString provider = settings.value(group + "/provider").toString(), user = settings.value(group + "/username").toString(),
                      host = settings.value(group + "/host").toString(), database = settings.value(group + "/database").toString();
        const int port = settings.value(group + "/port", 0).toInt();
        const QPair<QString, QString> one(labelKey(provider, user, host, port, database), key(provider, user, host, port, database));
        if (one.first != one.second && !work->todo.contains(one))
            work->todo << one;
    }
    settings.endGroup();
    QTimer::singleShot(0, qApp, [work]() { nextName(work); });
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

void toSavedPasswords::renew(const QString &key, const QString &password)
{
    if (!possible())
        return;
    const auto problem = [](const QString &error)
    {
        Utils::toStatusMessage(QCoreApplication::translate("toSavedPasswords",
                               "The keychain still has the old password: %1").arg(error));
    };
    toPasswordStore::instance().read(key, [key, password, problem](const toPasswordStore::Outcome &old)
    {
        if (old.missing)
            return;
        if (!old.ok)
            return problem(old.error);
        toPasswordStore::instance().write(key, password, [problem](const toPasswordStore::Outcome &written)
        {
            if (!written.ok)
                problem(written.error);
        });
    });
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
