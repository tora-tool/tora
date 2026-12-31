// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowicons.h"
#include "core/tolooktokens.h"
#include "core/toicons.h"

#include <QtCore/QBuffer>
#include <QtCore/QHash>
#include <QtGui/QGuiApplication>
#include <QtGui/QImageReader>

namespace
{
    const QHash<QString, QString> &paths()
    {
        static const QHash<QString, QString> all {
            { "leftdock", "M3 4h18v16H3zM9 4v16" },
            { "rightdock", "M3 4h18v16H3zM15 4v16" },
            { "sun", "M12 2v2m0 16v2M2 12h2m16 0h2M5 5l1 1m12 12 1 1M5 19l1-1M18 6l1-1M17 12a5 5 0 1 1-10 0 5 5 0 1 1 10 0" },
            { "moon", "M20 15A9 9 0 0 1 9 4a9 9 0 1 0 11 11z" },
            { "next", "M9 6l6 6-6 6" },
            { "down", "M6 9l6 6 6-6" },
            { "db", "M4 6c0-5 16-5 16 0s-16 5-16 0v12c0 5 16 5 16 0V6M4 12c0 5 16 5 16 0" },
            { "tables", "M3 4h18v16H3zM3 9h18M3 14h18M10 9v11" },
            { "search", "M16 10a6.5 6.5 0 1 1-13 0 6.5 6.5 0 0 1 13 0M14 15l6 6" },
            { "user", "M16 7a4 4 0 1 1-8 0 4 4 0 0 1 8 0M4 21c0-10 16-10 16 0" },
            { "file", "M5 2h9l5 5v15H5zM14 2v6h5M9 12h6m-6 4h4" },
            { "x", "M6 6l12 12M18 6 6 18" },
            { "plus", "M12 4v16M4 12h16" },
            { "tick", "M4 12l5 5L20 6" },
            { "back", "M8 5l-5 5 5 5M3 10h11a6 6 0 0 1 6 6v2" },
            { "clock", "M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0M12 7v5l3 2" },
            { "clockoff", "M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0M12 7v5l3 2M4 4l16 16" },
            { "more", "M4 12h.3m7.7 0h.3m7.7 0h.3" },
            { "stop", "M6 6h12v12H6z" },
            { "run", "M6 4l13 8-13 8Z" },
            { "focus", "M3 9V4h5m8 0h5v5m0 6v5h-5m-8 0H3v-5" },
            { "flow", "M2 5c11 0 7 7 20 7M2 12h20M2 19c11 0 7-7 20-7" },
            { "spark", "M12 1C13 9 15 11 23 12 15 13 13 15 12 23 11 15 9 13 1 12 9 11 11 9 12 1Z" },
            { "up", "M12 20V4M5 11l7-7 7 7" },
            { "refresh", "M20 10a8 8 0 1 0-1 7M20 4v6h-6" },
            { "plug", "M6 9h12v3a6 6 0 0 1-12 0ZM9 9V3m6 6V3m-3 15v4" },
            { "export", "M4 13v7h16v-7M12 15V3M7 8l5-5 5 5" },
            { "bug", "M7 9h10v6a5 5 0 0 1-10 0zM9 9V7a3 3 0 0 1 6 0v2M9 5 7 3m8 2 2-2M7 11 3 8m14 3 4-3M7 14H2m15 0h5M7 17l-4 3m14-3 4 3M12 14v6" },
            { "folder", "M2 6h8l2 2h10v11H2zM2 12h20" },
            { "save", "M4 3h13l4 4v14H4zM8 3v6h8V3M8 21v-8h9v8" },
            { "script", "M4 3h11l4 4v5M4 3v18h6M8 8h5M8 12h3M14 14l7 4-7 4z" },
            { "plan", "M5 5v14m0-10h12M5 18h12M3 3h4v4H3zm14 4h4v4h-4zm0 9h4v4h-4z" },
            { "layers", "M2 7l10-5 10 5-10 5zM2 12l10 5 10-5M2 17l10 5 10-5" },
            { "box", "M3 7l9-5 9 5v10l-9 5-9-5zM3 7l9 5 9-5M12 12v10M7.5 5l9 5" },
            { "code", "M7 7l-5 5 5 5m10-10 5 5-5 5M14 4l-4 16" },
            // the kinds of object of a schema
            { "view", "M2 12c4-8 16-8 20 0-4 8-16 8-20 0M15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0" },
            { "matview", "M2 12c4-8 16-8 20 0M2 12c2 4 6 6 9 6M9 12a3 3 0 0 1 6 0M19 14v8m-3-3 3 3 3-3" },
            { "proc", "M3 4h18v16H3zM7 9l3 3-3 3M12 15h5" },
            { "func", "M11 4c-4 0-4 2-4 5v11M4 11h6M14 11l6 8m0-8-6 8" },
            { "trigger", "M13 2 4 14h7l-1 8 9-12h-7z" },
            { "sequence", "M3 20h5v-5h5v-5h5V5h3" },
            { "index", "M4 5h9M4 10h6M4 15h9M4 20h6M18 4v16m-3-3 3 3 3-3" },
            { "synonym", "M9 15l6-6M10 6l2-2a5 5 0 0 1 7 7l-2 2M14 18l-2 2a5 5 0 0 1-7-7l2-2" },
            { "import", "M12 3v12M7 10l5 5 5-5M4 17v2a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2v-2" },
            { "copy", "M9 9h10a1 1 0 0 1 1 1v10a1 1 0 0 1-1 1H9a1 1 0 0 1-1-1V10a1 1 0 0 1 1-1zM5 15H4a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1h10a1 1 0 0 1 1 1v1" },
            { "filter", "M3 5h18l-7 8v6l-4 2v-8z" },
            { "trash", "M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13M10 11v6M14 11v6" },
            { "minus", "M5 12h14" },
            { "test", "M9 3h6M10 3v6l-5 9a2 2 0 0 0 2 3h10a2 2 0 0 0 2-3l-5-9V3M8 15h8" },
            { "stepinto", "M12 3v11M7 9l5 5 5-5M12 20h.01" },
            { "stepover", "M4.5 13a7.5 7.5 0 0 1 14.3-3M19.5 4.5v5.5H14M12 20h.01" },
            { "stepout", "M12 14V3M7 8l5-5 5 5M12 20h.01" },
            { "pause", "M8 5v14M16 5v14" },
            { "breakpoint", "M12 18.5a6.5 6.5 0 1 0 0-13 6.5 6.5 0 0 0 0 13M12 14a2 2 0 1 0 0-4 2 2 0 0 0 0 4" },
            { "off", "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18M5.6 5.6l12.8 12.8" },
            { "fileoff", "M14 3H6a1 1 0 0 0-1 1v16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V8zM14 3v5h5M9 12l6 6M15 12l-6 6" },
            { "filepen", "M14 3H6a1 1 0 0 0-1 1v16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V8zM14 3v5h5M9 18l1-3 4-4 2 2-4 4z" },
            { "unlock", "M6 11h12v9H6zM8 11V8a4 4 0 0 1 7.6-1.8" },
            { "fileplus", "M14 3H6a1 1 0 0 0-1 1v16a1 1 0 0 0 1 1h12a1 1 0 0 0 1-1V8zM14 3v5h5M12 12v6M9 15h6" },
            { "shield", "M12 3l8 3v6c0 5-3.5 8-8 9-4.5-1-8-4-8-9V6z" },
            { "merge", "M6 4v5a6 6 0 0 0 6 6M18 4v5a6 6 0 0 1-6 6M12 15v6" },
            { "move", "M4 12h15M13 6l6 6-6 6" },
            { "commit", "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18M8 12l3 3 5-6" },
            { "rollback", "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18M16 12H8.5M11.5 9l-3 3 3 3" },
            { "chart", "M4 4v16h16M8 16v-4M12 16V8M16 16v-6" },
            { "nofilter", "M3 5h18l-7 8v6l-4 2v-8zM4 21 20 3" },
            { "lock", "M6 11h12v9H6zM8 11V8a4 4 0 0 1 8 0v3" },
            { "undo", "M9 14 4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3" },
            { "redo", "M15 14l5-5-5-5M20 9H10a6 6 0 0 0 0 12h3" },
            { "cut", "M6 9a3 3 0 1 0 0-6 3 3 0 0 0 0 6M6 21a3 3 0 1 0 0-6 3 3 0 0 0 0 6M20 4 8.1 15.9M14.5 14.5 20 20M8.1 8.1 12 12" },
            { "paste", "M9 2h6v4H9zM15 4h3a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H6a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2h3" },
            { "saveas", "M4 21V3h13l4 4v5M8 3v6h8V3M4 21h7M14 21l1-4 5-5 3 3-5 5z" },
            { "unplug", "M6 11h12v2a6 6 0 0 1-12 0ZM12 19v3M9 3l6 5M15 3 9 8" },
            { "wrap", "M3 6h18M3 12h15a3 3 0 0 1 0 6h-4M16 16l-2 2 2 2M3 18h7" },
            { "indent", "M3 8l4 4-4 4M21 12H11M21 6H11M21 18H11" },
            { "deindent", "M7 8l-4 4 4 4M21 12H11M21 6H11M21 18H11" },
            { "outline", "M3 3h18v18H3zM9 3v18M13 8h4M13 12h4M13 16h2" },
            { "graph", "M5 3h5v5H5zM14 16h5v5h-5zM7.5 8v6a4 4 0 0 0 4 4H14" },
            { "replace", "M3 7h11M10 3l4 4-4 4M21 17H10M14 13l-4 4 4 4" },
            { "bell", "M6 9a6 6 0 0 1 12 0c0 6 2 7 2 8H4c0-1 2-2 2-8M10 20a2 2 0 0 0 4 0" },
            { "adduser", "M15 20v-1a5 5 0 0 0-10 0v1M10 11a4 4 0 1 0 0-8 4 4 0 0 0 0 8M19 8v6M16 11h6" },
            { "pencil", "M4 20h4L19 9l-4-4L4 16zM13 7l4 4" },
            { "first", "M11 6l-6 6 6 6M19 6l-6 6 6 6" },
            { "last", "M5 6l6 6-6 6M13 6l6 6-6 6" },
            { "previous", "M15 6l-6 6 6 6" },
            { "eye", "M2 12s4-7 10-7 10 7 10 7-4 7-10 7S2 12 2 12zM12 15a3 3 0 1 0 0-6 3 3 0 0 0 0 6" },
            { "power", "M12 3v9M6.3 7a8 8 0 1 0 11.4 0" },
            { "list", "M9 6h11M9 12h11M9 18h11M4.5 6h.01M4.5 12h.01M4.5 18h.01" },
            { "kill", "M12 21a9 9 0 1 0 0-18 9 9 0 0 0 0 18M9 9l6 6M15 9l-6 6" },
            { "step", "M5 4l10 8-10 8zM19 5v14" },
            { "column", "M9 4v16M5 4h8a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5" },
            { "key", "M14 10a4 4 0 1 1-3.5-3.97M13.5 9.5 21 17v3h-3v-2h-2v-2h-2l-1.7-1.7" },
            { "type", "M8 3c-3 0-3 2-3 4v2c0 2-1 3-3 3 2 0 3 1 3 3v2c0 2 0 4 3 4M16 3c3 0 3 2 3 4v2c0 2 1 3 3 3-2 0-3 1-3 3v2c0 2 0 4-3 4" },
        };
        return all;
    }

    QPixmap render(const QByteArray &svg, const QSize &size)
    {
        const qreal scale = qGuiApp ? qGuiApp->devicePixelRatio() : 1.0;
        QBuffer buffer;
        buffer.setData(svg);
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader(&buffer, "svg");
        reader.setScaledSize(size * scale);
        QPixmap drawn = QPixmap::fromImage(reader.read());
        drawn.setDevicePixelRatio(scale);
        return drawn;
    }
}

QPixmap toFlowIcons::pixmap(const QString &name, const QColor &color, int extent)
{
    // Drawn once for a color and a size: a list asks for the same one for
    // each of its rows, every time it is filled.
    static QHash<QString, QPixmap> drawn;
    const QString key = QStringLiteral("%1/%2/%3/%4").arg(name, color.name()).arg(extent).arg(qGuiApp ? qGuiApp->devicePixelRatio() : 1.0);
    if (const auto kept = drawn.constFind(key); kept != drawn.constEnd())
        return *kept;
    const bool filled = name == QLatin1String("spark") || name == QLatin1String("run") || name == QLatin1String("stop");
    const QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24' viewBox='0 0 24 24' stroke='%1' "
        "stroke-linecap='round' stroke-linejoin='round' stroke-width='%2' fill='%3'><path d='%4'/></svg>")
        .arg(color.name(), name == QLatin1String("more") ? "3.5" : "1.7", filled ? color.name() : QStringLiteral("none"),
             paths().value(name));
    return *drawn.insert(key, render(svg.toUtf8(), QSize(extent, extent)));
}

QIcon toFlowIcons::icon(const QString &name, const QColor &color, const QColor &disabled, int extent)
{
    QIcon both;
    both.addPixmap(pixmap(name, color, extent), QIcon::Normal);
    both.addPixmap(pixmap(name, disabled, extent), QIcon::Disabled);
    return both;
}

QPixmap toFlowIcons::mark(const QColor &color, int height)
{
    static const char half[] = "M16 5Q12 5 9 7L4 4Q1 6 5 13L3 19 8 24 12 26Q13 29 16 29M9 7 5 13M16 9l-4-1m4 5-4-2M6 14l6 2 1 3-4-2"
                               "M5 19l4 2-1 3m8-2-4 4m4-4-2-2h2";
    const QString svg = QStringLiteral(
        "<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32' viewBox='0 0 32 32' fill='none' stroke='%1' "
        "stroke-width='1.65' stroke-linejoin='round' stroke-linecap='round'><path d='%2'/>"
        "<path d='%2' transform='translate(32) scale(-1 1)'/></svg>").arg(color.name(), QLatin1String(half));
    return render(svg.toUtf8(), QSize(height, height));
}

namespace
{
    // the drawings of the column and their counterparts in TOra's icon sets
    QString setName(const QString &name)
    {
        static const QHash<QString, QString> names {
            { "db", "database" }, { "dbsaved", "connect" }, { "tables", "table" }, { "view", "view" },
            { "index", "index" }, { "box", "package" }, { "proc", "procedure" }, { "func", "function" },
            { "trigger", "compile" }, { "type", "type" }, { "sequence", "sequence" }, { "matview", "view" },
            { "synonym", "synonym" }, { "column", "column" }, { "key", "modconstraint" },
            { "folder", "directory" }, { "file", "sql" }, { "up", "up" }, { "layers", "filter" },
        };
        return names.value(name);
    }
}

QIcon toFlowIcons::shown(const QString &name, const QColor &color, int extent)
{
    if (toLook::paletteTokens())
        if (const QString own = setName(name); !own.isEmpty())
            return toIcons::icon(own);
    return QIcon(pixmap(name == QLatin1String("dbsaved") ? QStringLiteral("db") : name, color, extent));
}

QPixmap toFlowIcons::shownPixmap(const QString &name, const QColor &color, int extent)
{
    if (toLook::paletteTokens())
        if (const QString own = setName(name); !own.isEmpty())
            return toIcons::pixmap(own, extent);
    return pixmap(name == QLatin1String("dbsaved") ? QStringLiteral("db") : name, color, extent);
}
