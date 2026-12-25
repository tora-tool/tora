// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
    float luma(const QColor &color)
    {
        return 0.299f * color.redF() + 0.587f * color.greenF() + 0.114f * color.blueF();
    }

    /** The drawing for a dark window: colors too dark to be seen there (black
     *  and navy lines, pure blue) are made lighter, keeping hue and
     *  saturation; the darker a color was, the lighter it becomes. */
    QImage lifted(const QImage &source)
    {
        const float Dark = 0.4f;
        QImage image = source.convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < image.height(); ++y)
        {
            QRgb *line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x)
            {
                if (qAlpha(line[x]) == 0)
                    continue;
                QColor color = QColor::fromRgba(line[x]);
                const float was = luma(color);
                if (was >= Dark)
                    continue;
                const float wanted = 0.75f - was * (0.75f - Dark) / Dark;
                const float hue = qMax(0.0f, color.hslHueF()), saturation = color.hslSaturationF(), alpha = color.alphaF();
                float low = color.lightnessF(), high = 1.0f;
                for (int i = 0; i < 8; ++i)
                {
                    const float middle = (low + high) / 2;
                    color.setHslF(hue, saturation, middle, alpha);
                    (luma(color) < wanted ? low : high) = middle;
                }
                line[x] = color.rgba();
            }
        }
        return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }

    class toIconEngine : public QIconEngine
    {
        public:
            explicit toIconEngine(const QString &name, bool classic = false)
                : m_name(name)
                , m_classic(classic)
            {
                if (modernSet() && !classic)
                {
                    QFile file(QString::fromLatin1(":/icons-modern/%1.svg").arg(name));
                    if (file.open(QIODevice::ReadOnly))
                    {
                        m_svg = file.readAll();
                        QFile smallFile(QString::fromLatin1(":/icons-modern/16/%1.svg").arg(name));
                        if (smallFile.open(QIODevice::ReadOnly))
                            m_smallSvg = smallFile.readAll();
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
                const QString key = QString::fromLatin1("toIcons/%1%5/%2/%3/%4")
                                    .arg(m_name).arg(extent).arg(int(mode)).arg(color.name(QColor::HexArgb))
                                    .arg(m_classic ? QLatin1String("/classic") : QLatin1String(""));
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

                // on a dark window the drawings' fixed dark colors would vanish
                if (palette.color(QPalette::Window).lightnessF() < 0.5)
                    image = lifted(image);

                if (mode == QIcon::Disabled)
                {
                    // Also fade the fixed colors
                    QImage faded(image.size(), QImage::Format_ARGB32_Premultiplied);
                    faded.fill(Qt::transparent);
                    QPainter painter(&faded);
                    // half strength is lost on a dark window
                    painter.setOpacity(palette.color(QPalette::Window).lightnessF() < 0.5 ? 0.65 : 0.5);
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
            bool m_classic = false;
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

QIcon toIcons::classic(const QString &name)
{
    return QIcon(new toIconEngine(name, true));
}

QString toIcons::name(const QIcon &icon)
{
    return icon.isNull() ? QString() : names().value(icon.cacheKey());
}

QPixmap toIcons::pixmap(const QString &name, int extent)
{
    return icon(name).pixmap(QSize(extent, extent));
}

QIcon toIcons::application()
{
    static QIcon logo;
    if (logo.isNull())
        for (const int extent : { 16, 24, 32, 48, 64, 128, 256 })
        {
            QImageReader reader(QString::fromLatin1(":/icons/tora.svg"), "svg");
            reader.setScaledSize(QSize(extent, extent));
            const QImage image = reader.read();
            if (!image.isNull())
                logo.addPixmap(QPixmap::fromImage(image));
        }
    return logo;
}
