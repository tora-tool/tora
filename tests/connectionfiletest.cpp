// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// The file saved connections are exported to: what it holds with and
// without a primary password, and what is noticed when it is read.

#include "core/toconnectionfile.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

#include <cstdio>

static int failed = 0;

static void check(bool ok, const char *what, const QString &detail = QString())
{
    if (ok)
        return;
    ++failed;
    printf("FAIL %s %s\n", what, qPrintable(detail));
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    using namespace toConnectionFile;

    QList<Entry> saved;
    {
        Entry one;
        one.provider = "Oracle (TNS)";
        one.database = "FREEPDB1";
        one.username = "HR";
        one.schema = "HR";
        one.color = "#ff0000";
        one.options = QStringList() << "SYS_DBA";
        one.password = QString::fromUtf8("s3cret \xc3\xa9\xe8\xa1\xa8 \"'\\");
        Entry two;
        two.provider = "PostgreSQL";
        two.host = "db.example.com";
        two.port = 5432;
        two.database = "hr";
        two.username = "hr";
        two.name = QString::fromUtf8("HR \xe2\x80\x93 test server");
        Entry three = two;
        three.name.clear();
        three.provider = "MySQL";
        three.port = 3306;
        three.password = "another one";
        saved << one << two << three;
    }
    const auto same = [](const QList<Entry> &a, const QList<Entry> &b, bool passwords)
    {
        if (a.size() != b.size())
            return false;
        for (int i = 0; i < a.size(); ++i)
            if (a[i].provider != b[i].provider || a[i].host != b[i].host || a[i].port != b[i].port || a[i].database != b[i].database
                    || a[i].username != b[i].username || a[i].schema != b[i].schema || a[i].color != b[i].color || a[i].name != b[i].name || a[i].options != b[i].options
                    || (passwords ? a[i].password != b[i].password : !b[i].password.isEmpty()))
                return false;
        return true;
    };

    // 1. without a primary password: the connections, and no password in any form
    {
        const QByteArray file = write(saved, QString());
        QList<Entry> back;
        bool has = true;
        check(read(file, &back, &has) == Read::Ok && !has && same(saved, back, false), "without a primary password: the connections, no passwords");
        // the provider by its id, not the label of the dialog; a file that names the label is read as well
        check(file.contains("\"oracle-tns\"") && !file.contains("Oracle (TNS)"), "the file names the provider by its id");
        QByteArray labeled = file;
        labeled.replace("\"oracle-tns\"", "\"Oracle (TNS)\"");
        check(read(labeled, &back, &has) == Read::Ok && same(saved, back, false), "a file that names the label of the dialog is read the same");
        check(!file.contains("s3cret") && !file.contains("another one") && !file.contains("passwords"), "nothing of a password is in the file");
        check(open(file, "anything", &back) == Read::Ok && same(saved, back, false), "opening it with a password gives the connections");
    }

    // 2. with one: read without it gives the connections alone, opened with it the passwords too
    const QString primary = QString::fromUtf8("corr\xc3\xa9t horse");
    const QByteArray file = write(saved, primary);
    {
        QList<Entry> back;
        bool has = false;
        check(read(file, &back, &has) == Read::Ok && has && same(saved, back, false), "with a primary password: read gives the connections and says passwords are there");
        check(!file.contains("s3cret") && !file.contains("another one") && !file.contains("corr"), "no password is readable in the file");
        check(file.contains("db.example.com") && file.contains("FREEPDB1"), "the connections stay readable");
        check(open(file, primary, &back) == Read::Ok && same(saved, back, true), "opened with the primary password: the passwords as saved");
        const QJsonObject passwords = QJsonDocument::fromJson(file).object().value("passwords").toObject();
        check(passwords.value("rounds").toInt() == 600000 && passwords.value("kdf").toString() == "PBKDF2-HMAC-SHA256"
              && passwords.value("cipher").toString() == "AES-256-GCM", "the file names how it was made");
        // each file has a salt and a nonce of its own
        const QJsonObject again = QJsonDocument::fromJson(write(saved, primary)).object().value("passwords").toObject();
        check(again.value("salt") != passwords.value("salt") && again.value("nonce") != passwords.value("nonce")
              && again.value("data") != passwords.value("data"), "written twice: another salt, nonce and text");
    }

    // 3. a wrong primary password is told from a changed file
    {
        QList<Entry> back;
        check(open(file, "corret horse", &back) == Read::WrongPassword && back.isEmpty(), "a wrong primary password is named as that");
        check(open(file, QString(), &back) == Read::WrongPassword, "so is none");

        QByteArray host = file;
        host.replace("db.example.com", "db.example.org");
        check(open(host, primary, &back) == Read::Changed && back.isEmpty(), "a host changed in the file is noticed");
        bool has = false;
        check(read(host, &back, &has) == Read::Ok, "(it still reads as a list of connections)");

        const auto with = [&](const char *member, const QJsonValue &value)
        {
            QJsonObject all = QJsonDocument::fromJson(file).object();
            QJsonObject passwords = all.value("passwords").toObject();
            passwords[member] = value;
            all["passwords"] = passwords;
            return QJsonDocument(all).toJson();
        };
        QByteArray data = QByteArray::fromBase64(QJsonDocument::fromJson(file).object().value("passwords").toObject().value("data").toString().toLatin1());
        data[3] = data[3] ^ 1;
        back.clear();
        check(open(with("data", QString::fromLatin1(data.toBase64())), primary, &back) == Read::Changed && back.isEmpty(), "a changed bit of the passwords is noticed");
        check(open(with("tag", QString("AAAAAAAAAAAAAAAAAAAAAA==")), primary, &back) == Read::Changed, "a changed tag is noticed");
        check(open(with("rounds", 1000), primary, &back) == Read::Changed, "a file that asks for too few rounds is refused");
        check(open(with("cipher", QString("AES-256-CBC")), primary, &back) == Read::Changed, "another cipher is refused");

        // one connection taken out: the list no longer fits the tag
        QJsonObject all = QJsonDocument::fromJson(file).object();
        QJsonArray list = all.value("connections").toArray();
        list.removeAt(1);
        all["connections"] = list;
        check(open(QJsonDocument(all).toJson(), primary, &back) == Read::Changed, "a connection removed from the file is noticed");

        // the layout of the file may change: the same content written compact
        check(open(QJsonDocument::fromJson(file).toJson(QJsonDocument::Compact), primary, &back) == Read::Ok && same(saved, back, true),
              "the same file laid out differently opens");
    }

    // 4. what is not such a file
    {
        QList<Entry> back;
        bool has = false;
        check(read("not json", &back, &has) == Read::NotThisFormat, "text that is no JSON");
        check(read("{\"format\":\"something else\",\"connections\":[]}", &back, &has) == Read::NotThisFormat, "another format");
        check(read("{\"format\":\"tora-connections\",\"version\":1}", &back, &has) == Read::NotThisFormat, "no list of connections");
        check(read("{\"format\":\"tora-connections\",\"version\":2,\"connections\":[]}", &back, &has) == Read::NewerVersion, "a later version says so");
        check(read("{\"format\":\"tora-connections\",\"version\":1,\"connections\":[{\"host\":\"x\"}]}", &back, &has) == Read::NotThisFormat,
              "a connection without a provider");
        check(read(write(QList<Entry>(), QString()), &back, &has) == Read::Ok && back.isEmpty(), "an empty list is a file");
    }

    if (!failed)
        printf("connectionfile: all checks passed\n");
    return failed ? 1 : 0;
}
