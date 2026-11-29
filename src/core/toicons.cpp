
/* BEGIN_COMMON_COPYRIGHT_HEADER
 *
 * TOra - An Oracle Toolkit for DBA's and developers
 *
 * Shared/mixed copyright is held throughout files in this product
 *
 * Portions Copyright (C) 2000-2001 Underscore AB
 * Portions Copyright (C) 2003-2005 Quest Software, Inc.
 * Portions Copyright (C) 2004-2013 Numerous Other Contributors
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */


#include "core/toicons.h"
#include "core/toconfiguration.h"
#include "core/toglobalconfiguration.h"

#include <QtCore/QBuffer>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtGui/QGuiApplication>
#include <QtGui/QIconEngine>
#include <QtGui/QImageReader>
#include <QtGui/QPainter>
#include <QtGui/QPalette>
#include <QtGui/QPixmapCache>

namespace
{
    /** Whether the modern icons are used. Read once: icons are shared and
     *  kept, so a change of the preference shows at the next start. */
    bool modernSet()
    {
        static const bool modern = toConfigurationNewSingle::Instance().option(ToConfiguration::Global::IconSetInt).toInt() == 1;
        return modern;
    }

    /** Draws an SVG icon at any size, in the colors of the current palette.
     *
     *  The SVG is rendered through Qt's image format plugin for SVG, which
     *  belongs to the Qt SVG module but needs nothing of it at build time.
     *
     *  There are two sets with the same names: the classic one under
     *  ":/icons" and the modern one under ":/icons-modern".
     *
     *  At 16 pixels an icon has a drawing of its own where there is one: for
     *  a classic icon the original bitmap, for a modern one a second SVG on
     *  a 16 pixel grid. Every other size is drawn from the main SVG.
     */
    class toIconEngine : public QIconEngine
    {
        public:
            explicit toIconEngine(const QString &name)
                : m_name(name)
            {
                if (modernSet())
                {
                    QFile file(QString::fromLatin1(":/icons-modern/%1.svg").arg(name));
                    if (file.open(QIODevice::ReadOnly))
                    {
                        m_svg = file.readAll();
                        QFile small(QString::fromLatin1(":/icons-modern/16/%1.svg").arg(name));
                        if (small.open(QIODevice::ReadOnly))
                            m_smallSvg = small.readAll();
                        return;
                    }
                    // an icon the modern set does not have is the classic one
                }

                QFile file(QString::fromLatin1(":/icons/%1.svg").arg(name));
                if (file.open(QIODevice::ReadOnly))
                    m_svg = file.readAll();
                else
                    qWarning("toIcons: there is no icon named \"%s\"", qPrintable(name));

                // A bitmap smaller than the square is centered in it, as a button did with it
                QImage bitmap(QString::fromLatin1(":/icons/16/%1.xpm").arg(name));
                if (bitmap.isNull())
                    bitmap = QImage(QString::fromLatin1(":/icons/16/%1.png").arg(name));
                if (!bitmap.isNull() && bitmap.width() <= BitmapExtent && bitmap.height() <= BitmapExtent)
                {
                    m_bitmap = QImage(BitmapExtent, BitmapExtent, QImage::Format_ARGB32_Premultiplied);
                    m_bitmap.fill(Qt::transparent);
                    QPainter painter(&m_bitmap);
                    painter.drawImage((BitmapExtent - bitmap.width()) / 2, (BitmapExtent - bitmap.height()) / 2, bitmap);
                }
            }

            void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State state) override
            {
                const qreal scale = painter->device() ? painter->device()->devicePixelRatioF() : 1.0;
                painter->drawPixmap(rect, scaledPixmap(rect.size(), mode, state, scale));
            }

            QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
            {
                return scaledPixmap(size, mode, state, 1.0);
            }

            QPixmap scaledPixmap(const QSize &size, QIcon::Mode mode, QIcon::State, qreal scale) override
            {
                if (m_svg.isEmpty() || size.isEmpty())
                    return QPixmap();

                const QPalette palette = QGuiApplication::palette();
                QColor color = palette.color(QPalette::Active, QPalette::WindowText);
                if (mode == QIcon::Disabled)
                    color = palette.color(QPalette::Disabled, QPalette::WindowText);
                else if (mode == QIcon::Selected)
                    color = palette.color(QPalette::Active, QPalette::HighlightedText);

                // The icons are square
                const int extent = qRound(qMin(size.width(), size.height()) * scale);
                const QString key = QString::fromLatin1("toIcons/%1/%2/%3/%4")
                                    .arg(m_name).arg(extent).arg(int(mode)).arg(color.name(QColor::HexArgb));
                QPixmap pixmap;
                if (QPixmapCache::find(key, &pixmap))
                {
                    pixmap.setDevicePixelRatio(scale);
                    return pixmap;
                }

                QImage image;
                if (extent == BitmapExtent && !m_bitmap.isNull())
                    image = m_bitmap;
                else
                {
                    QByteArray svg = extent == BitmapExtent && !m_smallSvg.isEmpty() ? m_smallSvg : m_svg;
                    svg.replace("currentColor", color.name().toLatin1());
                    QBuffer buffer(&svg);
                    buffer.open(QIODevice::ReadOnly);
                    QImageReader reader(&buffer, "svg");
                    reader.setScaledSize(QSize(extent, extent));
                    image = reader.read();
                    if (image.isNull())
                    {
                        static bool warned = false;
                        if (!warned)
                            qWarning("toIcons: cannot draw SVG icons (%s). Is the Qt SVG image plugin installed?",
                                     qPrintable(reader.errorString()));
                        warned = true;
                        return QPixmap();
                    }
                }

                if (mode == QIcon::Disabled)
                {
                    // Also fade the fixed colors
                    QImage faded(image.size(), QImage::Format_ARGB32_Premultiplied);
                    faded.fill(Qt::transparent);
                    QPainter painter(&faded);
                    painter.setOpacity(0.5);
                    painter.drawImage(0, 0, image);
                    painter.end();
                    image = faded;
                }

                pixmap = QPixmap::fromImage(image);
                QPixmapCache::insert(key, pixmap);
                pixmap.setDevicePixelRatio(scale);
                return pixmap;
            }

            QSize actualSize(const QSize &size, QIcon::Mode, QIcon::State) override
            {
                const int extent = qMin(size.width(), size.height());
                return QSize(extent, extent);
            }

            QIconEngine* clone() const override
            {
                return new toIconEngine(*this);
            }

            QString key() const override
            {
                return QString::fromLatin1("toIconEngine");
            }

            bool isNull() override
            {
                return m_svg.isEmpty();
            }

        private:
            static constexpr int BitmapExtent = 16;

            QString m_name;
            QByteArray m_svg;
            QByteArray m_smallSvg;  // the drawing for 16 pixels, empty if there is none
            QImage m_bitmap;  // null if the icon has no bitmap
    };
}

namespace
{
    // The copies of an icon share its key
    QHash<qint64, QString> &names()
    {
        static QHash<qint64, QString> all;
        return all;
    }
}

QIcon toIcons::icon(const QString &name)
{
    // QIcon is shared, so every user of a name gets the same engine
    static QHash<QString, QIcon> icons;
    auto found = icons.constFind(name);
    if (found != icons.constEnd())
        return *found;
    QIcon icon(new toIconEngine(name));
    icons.insert(name, icon);
    names().insert(icon.cacheKey(), name);
    return icon;
}

QString toIcons::name(const QIcon &icon)
{
    return icon.isNull() ? QString() : names().value(icon.cacheKey());
}

QPixmap toIcons::pixmap(const QString &name, int extent)
{
    return icon(name).pixmap(QSize(extent, extent));
}
