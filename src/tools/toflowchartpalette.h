// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/tolook.h"

#include <QEvent>
#include <QGuiApplication>
#include <QPainter>
#include <QVariant>
#include <QWidget>
#include <iterator>

// One series order across the line, stacked and pie charts and their keys.
// Keep the original brush patterns to distinguish the next group of series.
class toFlowChartPalette
{
public:
    // Chart refreshes can be frequent. Read the setting only at creation and
    // when the application style changes, even for a chart in a new window.
    static void watch(QWidget *chart)
    {
        class Watcher final : public QObject
        {
        public:
            explicit Watcher(QWidget *widget) : QObject(widget)
            {
                widget->installEventFilter(this);
                refresh(widget);
            }

        private:
            static void refresh(QObject *widget)
            {
                widget->setProperty("toraFlowChart", toLook::theme() == toLook::Theme::Flow);
            }

            bool eventFilter(QObject *widget, QEvent *event) override
            {
                if (event->type() == QEvent::StyleChange)
                    refresh(widget);
                return false;
            }
        };
        new Watcher(chart);
    }

    toFlowChartPalette(const QWidget *chart, const QPainter *p)
        : active(p->device() == chart && chart->property("toraFlowChart").toBool())
        , dark(active && QGuiApplication::palette().color(QPalette::Window).lightness() < 128)
    {
    }

    const bool active;

    QColor paper() const { return dark ? QColor(0x091523) : QColor(0xffffff); }
    QColor panel() const { return dark ? QColor(0x0e1d2e) : QColor(0xf2f6fa); }
    QColor ink() const { return dark ? QColor(0xedf4ff) : QColor(0x132b43); }
    QColor label() const { return dark ? QColor(0xb3c6da) : QColor(0x455e77); }
    QColor grid() const { return dark ? QColor(0x21364a) : QColor(0xdbe6ef); }
    QColor border() const { return dark ? QColor(0x3b536c) : QColor(0xaabed0); }
    QColor hatch() const { return active ? (dark ? QColor(9, 21, 35, 165) : QColor(255, 255, 255, 180)) : QColor(Qt::white); }

    void prepare(QPainter *p, const QRect &rect) const
    {
        if (active)
        {
            p->fillRect(rect, panel());
            p->setPen(ink());
        }
    }

    void tint(QBrush &brush, int series) const
    {
        if (!active)
            return;
        // Utils::toChartBrush cycles through 14 colors per hatch pattern.
        static constexpr struct { QRgb night, day; } colors[] = {
            {0x58e6cc, 0x007468}, {0xffbd59, 0xac5e00}, {0x80aeff, 0x305fbb}, {0xec92bc, 0xb33270},
            {0xb79dff, 0x7047bb}, {0x88d583, 0x397d30}, {0xff876f, 0xc64424}, {0x63c7f0, 0x007ca9},
            {0xd8dd77, 0x797606}, {0xe1abff, 0x9643aa}, {0x6fb9a0, 0x438873}, {0xe29e77, 0x9e5336},
            {0xa2aadb, 0x565494}, {0xc1d0df, 0x50677c}
        };
        const auto &color = colors[unsigned(series) % std::size(colors)];
        brush.setColor(QColor::fromRgb(dark ? color.night : color.day));
    }

private:
    const bool dark;
};
