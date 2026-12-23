// SPDX-License-Identifier: GPL-2.0-or-later
#include "connection/tosqlsessionthread.h"

#include <QtCore/QCoreApplication>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlDriver>
#include <QtSql/QSqlQuery>
#include <thread>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (!QSqlDatabase::isDriverAvailable("QSQLITE"))
        return 77;

    const QString name = QStringLiteral("session-owner");
    QSqlDatabase db;
    bool destroyedOnOwner = false;
    // The opening borrower goes away before the next borrower starts.
    auto owner = std::async(std::launch::async, [] { return std::make_unique<toSqlSessionThread>(); }).get();
    auto onOwner = [&] { return owner->here() && db.driver()->thread() == QThread::currentThread(); };
    const bool opened = owner->call([&]
    {
        db = QSqlDatabase::addDatabase("QSQLITE", name);
        QObject::connect(db.driver(), &QObject::destroyed, [&] { destroyedOnOwner = owner->here(); });
        db.setDatabaseName(":memory:");
        return onOwner() && db.open() && QSqlQuery(db).exec("CREATE TABLE t (n INTEGER)");
    });
    const auto borrow = [&](bool keep)
    {
        return std::async(std::launch::async, [&, keep]
        {
            return !owner->here() && owner->call([&]
            {
                return owner->call(onOwner) && db.transaction() && QSqlQuery(db).exec("INSERT INTO t VALUES (1)")
                    && (keep ? db.commit() : db.rollback());
            });
        }).get();
    };
    const bool changed = opened && borrow(true) && borrow(false);
    bool caught = false;
    try
    {
        owner->call([] { throw QStringLiteral("refused"); });
    }
    catch (const QString &error)
    {
        caught = error == "refused";
    }
    const bool read = owner->call([&]
    {
        QSqlQuery query(db);
        return onOwner() && query.exec("SELECT COUNT(*) FROM t") && query.next() && query.value(0).toInt() == 1;
    });
    owner->call([&]
    {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    });
    return changed && caught && read && destroyedOnOwner && !QSqlDatabase::contains(name) ? 0 : 1;
}
