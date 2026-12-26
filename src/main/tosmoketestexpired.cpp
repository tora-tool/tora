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
#include <QtCore/QRandomGenerator>

// TORA_TEST_EXPIRED_USER names an account that may log in and need do no
// more; the login of the test must be able to alter it. The step gives it
// passwords of its own, which are never printed.
void toSmokeTest::expiredPasswordTest()
{
    const QString user = qEnvironmentVariable("TORA_TEST_EXPIRED_USER");
    if (user.isEmpty())
        return;
    m_doing = "an expired password";
    m_answersOwn = true;
    const auto made = []
    {
        QString word = "T";
        for (int i = 0; i < 4; ++i)
            word += QString::number(QRandomGenerator::system()->generate(), 36);
        return word.left(20) + "a1";
    };
    const auto alter = [this, &user](const QString &what)
    {
        toConnectionSubLoan loan(*m_connection);
        toQuery(loan, QString("alter user \"%1\" %2").arg(user, what), toQueryParams());
    };
    const auto sessions = [this, &user]
    {
        return otherSession(QString("select count(*) from v$session where username = '%1'").arg(user)).toInt();
    };

    // answers TOra's questions for the new password with the words given
    QStringList words;
    int asked = 0;
    QTimer answer;
    connect(&answer, &QTimer::timeout, this, [&]
    {
        for (QWidget *each : QApplication::topLevelWidgets())
            if (QInputDialog *box = qobject_cast<QInputDialog*>(each); box && box->isVisible() && !words.isEmpty())
            {
                ++asked;
                box->setTextValue(words.takeFirst());
                box->accept();
                return;
            }
    });
    answer.start(50);

    try
    {
        const QString old = made(), fresh = made();
        alter(QString("identified by \"%1\" account unlock").arg(old));
        alter("password expire");
        words = { fresh, fresh };
        toConnectionOptions options = m_connection->connectionOptions();
        options.username = user;
        options.password = old;
        options.schema.clear();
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
    catch (const QString &problem)
    {
        step("Expired password: the new one is asked for twice at login, and the connection knows the database's version as any other",
             false, problem.simplified());
    }
    m_answersOwn = false;
}
