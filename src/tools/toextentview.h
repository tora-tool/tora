// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/toextentsummary.h"

#include <QtCore/QList>
#include <QtCore/QRect>
#include <QtWidgets/QWidget>

/**
 * Where one object's extents lie and how they add up, drawn for what the
 * object is: one extent as a mark in its file, extents in one file as the
 * stretches of blocks they take in it, extents in several files as a bar for
 * each file with the sizes it holds.
 *
 * It draws in the colors of the window, so it is the same under every look.
 * It reads nothing itself: whoever shows it gives it the extents and what is
 * known of the files.
 */
class toExtentView : public QWidget
{
        Q_OBJECT;

    public:
        explicit toExtentView(QWidget *parent = nullptr);

        /** The object the extents are of, for the heading */
        void setObject(const QString &owner, const QString &name);
        /** Its extents and what is known of the data files they lie in */
        void setExtents(const QList<toExtents::Extent> &extents, const QList<toExtents::File> &files);
        /** In place of the drawing: being read, or why there is none. Empty shows the drawing. */
        void setSaid(const QString &text);

        /** The extent marked in the drawing: -1 for none */
        int chosenExtent() const { return Chosen; }
        /** The file whose sizes are shown beside the bars */
        int chosenFile() const { return File; }
        /** The size whose extents alone are drawn strongly: -1 for every size */
        qint64 chosenSize() const { return Size; }
        bool zoomed() const { return Zoomed; }
        bool byCount() const { return ByCount; }

        const toExtents::Summary &summary() const { return All; }
        QString observation() const { return Observation; }

        // ---- where things are, for whoever drives it without a mouse
        /** The middle of an extent's mark in the strip; null when it is not drawn */
        QPoint extentAt(int id) const;
        /** The row of a file in the bars; empty when there are none */
        QRect fileRow(int file) const;
        /** A control by what it says ("Zoom to extent", "Extent count", a size's caption) */
        QRect control(const QString &text) const;
        QStringList controls() const;

        QSize sizeHint() const override;
        QSize minimumSizeHint() const override;

    public slots:
        /** Mark an extent, as a click on it does; -1 for none */
        void chooseExtent(int id);

    signals:
        /** An extent was marked in the drawing by the user */
        void extentChosen(int id);

    protected:
        void paintEvent(QPaintEvent *event) override;
        void mousePressEvent(QMouseEvent *event) override;
        void mouseMoveEvent(QMouseEvent *event) override;
        void resizeEvent(QResizeEvent *event) override;
        bool event(QEvent *event) override;

    private:
        struct Control
        {
            QRect at;
            QString text;
            enum What { AllSizes, OneSize, Zoom, BySize, ByCountOf } what = AllSizes;
            qint64 size = -1;
            bool on = false;
        };
        struct Mark
        {
            QRect at;
            int extent = 0;
        };
        // what the last drawing put where
        void lay();
        int high() const;
        const toExtents::FileShare *share(int file) const;
        const toExtents::Extent *extent(int id) const;
        QColor classColor(int at) const;
        void drawStrip(QPainter &paint, const QRect &strip, const toExtents::FileShare &share);
        void span(const toExtents::FileShare &share, qint64 &from, qint64 &to) const;

        QString Owner, Name, Said, Observation;
        QList<toExtents::Extent> Extents;
        toExtents::Summary All;
        int Chosen = -1, File = 0;
        qint64 Size = -1;
        bool Zoomed = false, ByCount = false;

        QList<Control> Controls;
        QList<Mark> Marks;
        QList<QPair<QRect, int>> Rows;
        QRect Strip;
        int StripFile = 0;
};
