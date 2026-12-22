// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include "widgets/toterminalscreen.h"

#include <QtCore/QBasicTimer>
#include <QtGui/QFont>
#include <QtWidgets/QAbstractScrollArea>

/** Paints a toTerminalScreen and takes the keyboard and the mouse for it.
 * Knows nothing of the program: what the program wrote is given to feed(),
 * what is to be sent to it comes out of typed().
 */
class toTerminalView : public QAbstractScrollArea
{
        Q_OBJECT;
    public:
        explicit toTerminalView(QWidget *parent = nullptr);

        /** What the program wrote */
        void feed(const QByteArray &bytes);
        void setDark(bool dark);

        int columns() const { return Screen.columns(); }
        int rows() const { return Screen.rows(); }
        const toTerminalScreen &screen() const { return Screen; }
        /** One cell in pixels, and where the first one begins */
        QSize cellSize() const { return QSize(CellWidth, CellHeight); }
        static int margin() { return 2; }
        bool hasSelection() const { return Selecting != None; }
        QString selectedText() const;
        /** What is on the screen, a line each (for tests) */
        Q_INVOKABLE QString screenText() const { return Screen.screenText().join('\n'); }

    public slots:
        void copy();
        void paste();
        /** Everything kept, from the first line of the history, to the clipboard */
        void copyAll();

    signals:
        /** Bytes for the program */
        void typed(const QByteArray &bytes);
        /** The screen has another size, in cells */
        void sized(int columns, int rows);

    protected:
        void paintEvent(QPaintEvent *event) override;
        void resizeEvent(QResizeEvent *event) override;
        void keyPressEvent(QKeyEvent *event) override;
        bool event(QEvent *event) override;
        bool focusNextPrevChild(bool) override { return false; } // Tab is the program's
        void mousePressEvent(QMouseEvent *event) override;
        void mouseMoveEvent(QMouseEvent *event) override;
        void mouseReleaseEvent(QMouseEvent *event) override;
        void mouseDoubleClickEvent(QMouseEvent *event) override;
        void wheelEvent(QWheelEvent *event) override;
        void focusInEvent(QFocusEvent *event) override;
        void focusOutEvent(QFocusEvent *event) override;
        void inputMethodEvent(QInputMethodEvent *event) override;
        QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
        void timerEvent(QTimerEvent *event) override;

    private:
        enum Selection { None, Characters, Words, Lines };
        // a place that stays the same while lines scroll off: line counts
        // from the first line the screen ever kept
        struct Place
        {
            qint64 line = 0;
            int column = 0;
            bool operator<(const Place &other) const { return line < other.line || (line == other.line && column < other.column); }
        };

        void setUpFonts();
        void fit();
        void changed();
        void followBottom(bool wasAtBottom);
        int top() const;
        Place placeAt(const QPoint &position) const;
        void selectionEnds(Place &first, Place &last) const;
        void extendSelection(const Place &to);
        bool reportsMouse(Qt::KeyboardModifiers modifiers) const;
        QRgb color(quint32 color, bool foreground) const;
        bool drawSpecial(QPainter &painter, const QRect &cell, char32_t code, const QColor &ink) const;
        void send(const QByteArray &bytes);

        toTerminalScreen Screen;
        QFont Fonts[4];   // plain, bold, italic, both
        int CellWidth = 8, CellHeight = 16, Ascent = 12;
        bool Dark = true;
        QRgb Foreground, Background;
        const QRgb *Palette;

        Selection Selecting = None;
        Place Anchor, AnchorEnd, Head;
        bool Dragging = false;
        int Pressed = -1;        // the button the program was told of
        QPoint LastCell = QPoint(-1, -1);
        int WheelRest = 0;

        QBasicTimer Blink, Held;
        bool BlinkOn = true;
};
