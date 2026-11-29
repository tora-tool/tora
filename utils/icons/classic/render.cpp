// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Renders TOra's icons the way TOra draws them, for the contact sheets.
//
//   iconrender icon <out dir> <size> <name>...   toIcons::icon(name) at size, as <name>_<size>.png
//   iconrender disabled <out dir> <size> <name>... the same, as a disabled action shows it
//   iconrender svg  <out dir> <size> <name>...   the SVG alone, without the 16 pixel bitmap
//   iconrender xpm  <out.png> <file>             an original bitmap (XPM or PNG), centered in a 16 pixel square if smaller
#include "core/toicons.h"

#include <QtCore/QDir>
#include <QtGui/QGuiApplication>
#include <QtGui/QImage>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>

#include <cstdio>
#include <cstring>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc >= 4 && !std::strcmp(argv[1], "xpm"))
    {
        const QImage original(QString::fromLocal8Bit(argv[3]));
        if (original.isNull())
            return std::fprintf(stderr, "cannot read %s\n", argv[3]), 1;
        const int extent = qMax(16, qMax(original.width(), original.height()));
        QImage square(extent, extent, QImage::Format_ARGB32);
        square.fill(Qt::transparent);
        QPainter(&square).drawImage((extent - original.width()) / 2, (extent - original.height()) / 2, original);
        return square.save(QString::fromLocal8Bit(argv[2])) ? 0 : 1;
    }
    if (argc < 5 || (std::strcmp(argv[1], "icon") && std::strcmp(argv[1], "disabled") && std::strcmp(argv[1], "svg")))
        return std::fprintf(stderr, "usage: iconrender icon|disabled|svg <out dir> <size> <name>... | xpm <out.png> <file.xpm>\n"), 2;

    const bool svgOnly = !std::strcmp(argv[1], "svg");
    const QIcon::Mode mode = std::strcmp(argv[1], "disabled") ? QIcon::Normal : QIcon::Disabled;
    const QDir out(QString::fromLocal8Bit(argv[2]));
    const int size = std::atoi(argv[3]);
    int rc = 0;
    for (int i = 4; i < argc; ++i)
    {
        const QString name = QString::fromLocal8Bit(argv[i]);
        QImage image;
        if (svgOnly)
        {
            QImageReader reader(":/icons/" + name + ".svg", "svg");
            reader.setScaledSize(QSize(size, size));
            image = reader.read();
        }
        else
            image = toIcons::icon(name).pixmap(QSize(size, size), mode).toImage();
        if (image.isNull() || !image.save(out.filePath(QString("%1_%2.png").arg(name).arg(size))))
        {
            std::fprintf(stderr, "cannot draw %s\n", argv[i]);
            rc = 1;
        }
    }
    return rc;
}
