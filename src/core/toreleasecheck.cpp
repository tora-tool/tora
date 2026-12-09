// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toreleasecheck.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QRegularExpression>
#include <QtCore/QStringList>

namespace
{
    struct Parsed
    {
        QList<int> numbers;     // 4, 0, 0
        int stage = 3;          // 0 alpha, 1 beta, 2 rc, 3 release
        QList<int> stageNumbers;
    };

    Parsed parse(const QString &text)
    {
        Parsed parsed;
        // "v4.0.0-alpha.7-142-g6599b838", "4.0.0~beta.1", "4.0.0"
        static const QRegularExpression version(QStringLiteral("^v?(\\d+(?:\\.\\d+)*)(?:[-~.]?(alpha|beta|rc)(?:[.]?(\\d+(?:\\.\\d+)*))?)?"),
                                                QRegularExpression::CaseInsensitiveOption);
        const QRegularExpressionMatch match = version.match(text.trimmed());
        if (!match.hasMatch())
            return parsed;
        for (const QString &number : match.captured(1).split('.'))
            parsed.numbers << number.toInt();
        const QString stage = match.captured(2).toLower();
        if (stage == QLatin1String("alpha"))
            parsed.stage = 0;
        else if (stage == QLatin1String("beta"))
            parsed.stage = 1;
        else if (stage == QLatin1String("rc"))
            parsed.stage = 2;
        if (!match.captured(3).isEmpty())
            for (const QString &number : match.captured(3).split('.'))
                parsed.stageNumbers << number.toInt();
        return parsed;
    }

    int compareNumbers(const QList<int> &a, const QList<int> &b)
    {
        for (int i = 0; i < qMax(a.size(), b.size()); ++i)
        {
            const int x = i < a.size() ? a.at(i) : 0, y = i < b.size() ? b.at(i) : 0;
            if (x != y)
                return x < y ? -1 : 1;
        }
        return 0;
    }

    QString tr(const char *text)
    {
        return QCoreApplication::translate("toReleaseCheck", text);
    }
}

QString toReleaseCheck::releasesUrl()
{
    return QStringLiteral("https://api.github.com/repos/tora-tool/tora/releases?per_page=30");
}

int toReleaseCheck::compare(const QString &a, const QString &b)
{
    const Parsed x = parse(a), y = parse(b);
    if (const int numbers = compareNumbers(x.numbers, y.numbers))
        return numbers;
    if (x.stage != y.stage)
        return x.stage < y.stage ? -1 : 1;
    return compareNumbers(x.stageNumbers, y.stageNumbers);
}

bool toReleaseCheck::isPrerelease(const QString &version)
{
    return parse(version).stage < 3;
}

QString toReleaseCheck::platform()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

bool toReleaseCheck::forPlatform(const QString &file, const QString &platform)
{
    const QString name = file.toLower();
    if (platform == QLatin1String("windows"))
        return name.contains(QLatin1String("windows")) && !name.contains(QLatin1String("symbols"))
               && (name.endsWith(QLatin1String(".msi")) || name.endsWith(QLatin1String(".zip")));
    if (platform == QLatin1String("macos"))
        return name.contains(QLatin1String("macos")) && name.endsWith(QLatin1String(".zip"));
    return name.endsWith(QLatin1String(".deb")) || name.endsWith(QLatin1String(".rpm"));
}

toReleaseCheck::Release toReleaseCheck::newest(const QByteArray &json, bool prereleases, const QString &platform, QString *error)
{
    Release best;
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
    if (!document.isArray())
    {
        if (error)
            *error = document.isObject() && document.object().contains(QLatin1String("message"))
                     ? tr("GitHub answered: %1").arg(document.object().value(QLatin1String("message")).toString())
                     : tr("GitHub's answer could not be read (%1)").arg(parseError.errorString());
        return best;
    }
    for (const QJsonValue &value : document.array())
    {
        const QJsonObject release = value.toObject();
        const QString tag = release.value(QLatin1String("tag_name")).toString();
        if (tag.isEmpty() || release.value(QLatin1String("draft")).toBool() || parse(tag).numbers.isEmpty())
            continue;
        if (!prereleases && (release.value(QLatin1String("prerelease")).toBool() || isPrerelease(tag)))
            continue;
        if (!best.version.isEmpty() && compare(tag, best.version) <= 0)
            continue;
        best = Release();
        best.version = tag;
        best.name = release.value(QLatin1String("name")).toString();
        best.notes = release.value(QLatin1String("body")).toString();
        best.page = release.value(QLatin1String("html_url")).toString();
        for (const QJsonValue &asset : release.value(QLatin1String("assets")).toArray())
        {
            const QString name = asset.toObject().value(QLatin1String("name")).toString();
            if (forPlatform(name, platform))
                best.downloads << qMakePair(name, asset.toObject().value(QLatin1String("browser_download_url")).toString());
        }
    }
    return best;
}

QString toReleaseCheck::describe(const Release &release, const QString &running)
{
    if (release.version.isEmpty() || compare(release.version, running) <= 0)
        return tr("This is the newest version of TOra (%1).").arg(running);
    QString text = tr("**A newer version of TOra is out: %1** (this is %2).").arg(release.version, running);
    text += QLatin1String("\n\n") + tr("[Its page on GitHub](%1)").arg(release.page);
    if (!release.downloads.isEmpty())
    {
        text += QLatin1String("\n\n") + tr("Downloads for this system:") + QLatin1String("\n");
        for (const auto &download : release.downloads)
            text += QStringLiteral("\n- [%1](%2)").arg(download.first, download.second);
    }
    if (!release.notes.trimmed().isEmpty())
        text += QLatin1String("\n\n---\n\n") + release.notes.trimmed();
    return text;
}
