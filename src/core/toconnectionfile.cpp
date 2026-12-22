// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toconnectionfile.h"

#include "core/toproviderid.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QMessageAuthenticationCode>

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <memory>

namespace
{
    const char Format[] = "tora-connections";
    const int Version = 1;
    const int SaltBytes = 16, NonceBytes = 12, TagBytes = 16, KeyBytes = 32;
    // what a file may ask for: fewer rounds would be a weakened file, more
    // would hold the program for minutes
    const int FewestRounds = 100000, MostRounds = 20000000;

    QString text(const char *source)
    {
        return QCoreApplication::translate("toConnectionFile", source);
    }

    QJsonArray connections(const QList<toConnectionFile::Entry> &entries)
    {
        QJsonArray list;
        for (const toConnectionFile::Entry &entry : entries)
        {
            QJsonObject one;
            // by its id, not the label of the connection dialog, which may be reworded
            one["provider"] = toProviderId::id(entry.provider);
            one["host"] = entry.host;
            one["port"] = entry.port;
            one["database"] = entry.database;
            one["user"] = entry.username;
            one["schema"] = entry.schema;
            one["color"] = entry.color;
            if (!entry.name.isEmpty())   // a file without names reads as one of before them
                one["name"] = entry.name;
            QStringList options = entry.options;
            options.sort();
            one["options"] = QJsonArray::fromStringList(options);
            list.append(one);
        }
        return list;
    }

    // What the tag covers beside the passwords: the list of connections as
    // Qt writes it (members in the order of their names), so that the
    // layout of the file can change without the tag failing
    QByteArray covered(const QJsonArray &list)
    {
        return QByteArray(Format) + ' ' + QByteArray::number(Version) + ' ' + QJsonDocument(list).toJson(QJsonDocument::Compact);
    }

    // The encryption key and the key of the check, from the primary password
    bool keys(const QString &primaryPassword, const QByteArray &salt, int rounds, QByteArray *key, QByteArray *checkKey)
    {
        const QByteArray password = primaryPassword.toUtf8();
        QByteArray both(2 * KeyBytes, '\0');
        if (PKCS5_PBKDF2_HMAC(password.constData(), int(password.size()),
                              reinterpret_cast<const unsigned char *>(salt.constData()), int(salt.size()), rounds, EVP_sha256(),
                              int(both.size()), reinterpret_cast<unsigned char *>(both.data())) != 1)
            return false;
        *key = both.left(KeyBytes);
        *checkKey = both.mid(KeyBytes);
        return true;
    }

    QByteArray check(const QByteArray &checkKey)
    {
        return QMessageAuthenticationCode::hash(QByteArray(Format) + " check", checkKey, QCryptographicHash::Sha256);
    }

    struct Free
    {
        void operator()(EVP_CIPHER_CTX *context) const
        {
            EVP_CIPHER_CTX_free(context);
        }
    };
    using Context = std::unique_ptr<EVP_CIPHER_CTX, Free>;

    const unsigned char *bytes(const QByteArray &of)
    {
        return reinterpret_cast<const unsigned char *>(of.constData());
    }

    bool seal(const QByteArray &key, const QByteArray &nonce, const QByteArray &also, const QByteArray &plain, QByteArray *sealed, QByteArray *tag)
    {
        Context context(EVP_CIPHER_CTX_new());
        int length = 0;
        sealed->resize(plain.size() + 16);
        tag->resize(TagBytes);
        if (!context
                || EVP_EncryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
                || EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_IVLEN, NonceBytes, nullptr) != 1
                || EVP_EncryptInit_ex(context.get(), nullptr, nullptr, bytes(key), bytes(nonce)) != 1
                || EVP_EncryptUpdate(context.get(), nullptr, &length, bytes(also), int(also.size())) != 1)
            return false;
        int written = 0;
        if (EVP_EncryptUpdate(context.get(), reinterpret_cast<unsigned char *>(sealed->data()), &length, bytes(plain), int(plain.size())) != 1)
            return false;
        written = length;
        if (EVP_EncryptFinal_ex(context.get(), reinterpret_cast<unsigned char *>(sealed->data()) + written, &length) != 1)
            return false;
        written += length;
        sealed->resize(written);
        return EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_GET_TAG, TagBytes, tag->data()) == 1;
    }

    bool unseal(const QByteArray &key, const QByteArray &nonce, const QByteArray &also, const QByteArray &sealed, const QByteArray &tag, QByteArray *plain)
    {
        Context context(EVP_CIPHER_CTX_new());
        int length = 0;
        plain->resize(sealed.size() + 16);
        QByteArray expected = tag;
        if (!context
                || EVP_DecryptInit_ex(context.get(), EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1
                || EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_IVLEN, NonceBytes, nullptr) != 1
                || EVP_DecryptInit_ex(context.get(), nullptr, nullptr, bytes(key), bytes(nonce)) != 1
                || EVP_DecryptUpdate(context.get(), nullptr, &length, bytes(also), int(also.size())) != 1)
            return false;
        int read = 0;
        if (EVP_DecryptUpdate(context.get(), reinterpret_cast<unsigned char *>(plain->data()), &length, bytes(sealed), int(sealed.size())) != 1)
            return false;
        read = length;
        if (EVP_CIPHER_CTX_ctrl(context.get(), EVP_CTRL_GCM_SET_TAG, TagBytes, expected.data()) != 1)
            return false;
        // fails when the tag does not fit: nothing of the text is to be used then
        if (EVP_DecryptFinal_ex(context.get(), reinterpret_cast<unsigned char *>(plain->data()) + read, &length) != 1)
        {
            plain->fill('\0');
            plain->clear();
            return false;
        }
        plain->resize(read + length);
        return true;
    }

    // The parts of a file; false when it is not one of ours
    toConnectionFile::Read parts(const QByteArray &file, QJsonArray *list, QJsonObject *passwords, QList<toConnectionFile::Entry> *entries)
    {
        QJsonParseError problem;
        const QJsonDocument document = QJsonDocument::fromJson(file, &problem);
        const QJsonObject all = document.object();
        if (problem.error != QJsonParseError::NoError || all.value("format").toString() != QLatin1String(Format)
                || !all.value("connections").isArray())
            return toConnectionFile::Read::NotThisFormat;
        if (all.value("version").toInt() > Version)
            return toConnectionFile::Read::NewerVersion;
        *list = all.value("connections").toArray();
        *passwords = all.value("passwords").toObject();
        entries->clear();
        for (const QJsonValue &value : std::as_const(*list))
        {
            const QJsonObject one = value.toObject();
            toConnectionFile::Entry entry;
            // a file of before the ids names the label, which comes back as it is
            entry.provider = toProviderId::label(one.value("provider").toString());
            entry.host = one.value("host").toString();
            entry.port = one.value("port").toInt();
            entry.database = one.value("database").toString();
            entry.username = one.value("user").toString();
            entry.schema = one.value("schema").toString();
            entry.color = one.value("color").toString();
            entry.name = one.value("name").toString().simplified();
            for (const QJsonValue &option : one.value("options").toArray())
                entry.options << option.toString();
            if (entry.provider.isEmpty() || entry.port < 0 || entry.port > 65535)
                return toConnectionFile::Read::NotThisFormat;
            entries->append(entry);
        }
        return toConnectionFile::Read::Ok;
    }
}

QByteArray toConnectionFile::write(const QList<Entry> &entries, const QString &primaryPassword, QString *error)
{
    const QJsonArray list = connections(entries);
    QJsonObject all;
    all["format"] = QLatin1String(Format);
    all["version"] = Version;
    all["connections"] = list;
    if (!primaryPassword.isEmpty())
    {
        QJsonArray secrets;
        for (const Entry &entry : entries)
            secrets.append(entry.password.isEmpty() ? QJsonValue() : QJsonValue(entry.password));
        QByteArray plain = QJsonDocument(secrets).toJson(QJsonDocument::Compact);

        QByteArray salt(SaltBytes, '\0'), nonce(NonceBytes, '\0'), key, checkKey, sealed, tag;
        const bool done = RAND_bytes(reinterpret_cast<unsigned char *>(salt.data()), SaltBytes) == 1
                          && RAND_bytes(reinterpret_cast<unsigned char *>(nonce.data()), NonceBytes) == 1
                          && keys(primaryPassword, salt, Rounds, &key, &checkKey)
                          && seal(key, nonce, covered(list), plain, &sealed, &tag);
        plain.fill('\0');
        key.fill('\0');
        if (!done)
        {
            if (error)
                *error = text("The passwords could not be encrypted (OpenSSL refused).");
            return QByteArray();
        }
        QJsonObject passwords;
        passwords["kdf"] = QLatin1String("PBKDF2-HMAC-SHA256");
        passwords["rounds"] = Rounds;
        passwords["salt"] = QString::fromLatin1(salt.toBase64());
        passwords["check"] = QString::fromLatin1(check(checkKey).toBase64());
        passwords["cipher"] = QLatin1String("AES-256-GCM");
        passwords["nonce"] = QString::fromLatin1(nonce.toBase64());
        passwords["tag"] = QString::fromLatin1(tag.toBase64());
        passwords["data"] = QString::fromLatin1(sealed.toBase64());
        all["passwords"] = passwords;
    }
    return QJsonDocument(all).toJson(QJsonDocument::Indented);
}

toConnectionFile::Read toConnectionFile::read(const QByteArray &file, QList<Entry> *entries, bool *hasPasswords)
{
    QJsonArray list;
    QJsonObject passwords;
    QList<Entry> found;
    const Read result = parts(file, &list, &passwords, &found);
    if (result != Read::Ok)
        return result;
    if (entries)
        *entries = found;
    if (hasPasswords)
        *hasPasswords = !passwords.isEmpty();
    return Read::Ok;
}

toConnectionFile::Read toConnectionFile::open(const QByteArray &file, const QString &primaryPassword, QList<Entry> *entries)
{
    QJsonArray list;
    QJsonObject passwords;
    QList<Entry> found;
    const Read result = parts(file, &list, &passwords, &found);
    if (result != Read::Ok)
        return result;
    if (passwords.isEmpty())
    {
        *entries = found;
        return Read::Ok;
    }
    const auto part = [&](const char *name)
    {
        return QByteArray::fromBase64(passwords.value(QLatin1String(name)).toString().toLatin1());
    };
    const int rounds = passwords.value("rounds").toInt();
    const QByteArray salt = part("salt"), nonce = part("nonce"), tag = part("tag"), sealed = part("data"), expected = part("check");
    if (passwords.value("kdf").toString() != QLatin1String("PBKDF2-HMAC-SHA256") || passwords.value("cipher").toString() != QLatin1String("AES-256-GCM")
            || rounds < FewestRounds || rounds > MostRounds || salt.size() != SaltBytes || nonce.size() != NonceBytes || tag.size() != TagBytes
            || expected.size() != 32)
        return Read::Changed;

    QByteArray key, checkKey, plain;
    if (!keys(primaryPassword, salt, rounds, &key, &checkKey))
        return Read::Changed;
    // compared in a time that does not depend on where they differ
    const QByteArray mine = check(checkKey);
    unsigned char differs = 0;
    for (int i = 0; i < 32; ++i)
        differs |= static_cast<unsigned char>(mine.at(i) ^ expected.at(i));
    if (differs)
        return Read::WrongPassword;
    const bool opened = unseal(key, nonce, covered(list), sealed, tag, &plain);
    key.fill('\0');
    if (!opened)
        return Read::Changed;
    const QJsonArray secrets = QJsonDocument::fromJson(plain).array();
    plain.fill('\0');
    if (secrets.size() != found.size())
        return Read::Changed;
    for (int i = 0; i < found.size(); ++i)
        found[i].password = secrets.at(i).toString();
    *entries = found;
    return Read::Ok;
}
