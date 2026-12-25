// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/toextentview.h"

#include <QtCore/QLocale>
#include <QtGui/QHelpEvent>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QToolTip>

namespace
{
    const int Edge = 14, Gap = 10, StripHigh = 30, RowHigh = 24;

    QColor blend(const QColor &a, const QColor &b, qreal part)
    {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part, a.greenF() + (b.greenF() - a.greenF()) * part,
                                a.blueF() + (b.blueF() - a.blueF()) * part);
    }

    QString number(qint64 value)
    {
        return QLocale().toString(value);
    }
}

toExtentView::toExtentView(QWidget *parent)
    : QWidget(parent)
{
    setObjectName("extentView");
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void toExtentView::setObject(const QString &owner, const QString &name)
{
    Owner = owner;
    Name = name;
    update();
}

void toExtentView::setExtents(const QList<toExtents::Extent> &extents, const QList<toExtents::File> &files)
{
    Extents = extents;
    All = toExtents::summarize(extents, files);
    Observation = toExtents::observation(All);
    Chosen = -1;
    Size = -1;
    Zoomed = false;
    // the file that holds the most is the one looked into first
    File = 0;
    qint64 most = -1;
    for (const toExtents::FileShare &share : std::as_const(All.files))
        if (share.bytes > most)
        {
            most = share.bytes;
            File = share.file.id;
        }
    Said.clear();
    lay();
}

void toExtentView::setSaid(const QString &text)
{
    Said = text;
    lay();
}

void toExtentView::lay()
{
    setMinimumHeight(high());
    updateGeometry();
    update();
}

const toExtents::FileShare *toExtentView::share(int file) const
{
    for (const toExtents::FileShare &one : All.files)
        if (one.file.id == file)
            return &one;
    return nullptr;
}

const toExtents::Extent *toExtentView::extent(int id) const
{
    for (const toExtents::Extent &one : Extents)
        if (one.id == id)
            return &one;
    return nullptr;
}

// Colors that are told apart on a light and on a dark window alike
QColor toExtentView::classColor(int at) const
{
    static const char *light[] = { "#0f8a78", "#2f6fd0", "#7a4fc4", "#b86a00", "#b03060" },
                      *dark[] = { "#4fe0c4", "#7fb0ff", "#c09bff", "#ffc060", "#ff8fb0" };
    const bool onDark = palette().color(QPalette::Window).lightness() < 128;
    return QColor(QLatin1String((onDark ? dark : light)[qBound(0, at, 4)]));
}

int toExtentView::high() const
{
    const int line = fontMetrics().lineSpacing();
    int height = Edge + line + Gap + (line + 10) + Gap;    // heading, sizes
    if (!Said.isEmpty() || All.kind == toExtents::Kind::None)
        return height + 3 * line + Edge;
    if (All.kind == toExtents::Kind::Files)
        height += line + 6 + int(All.files.size()) * RowHigh + Gap;
    height += line + 4 + StripHigh + line + Gap;    // file line, strip, its scale
    height += line + Edge;                          // what is worth saying
    return height;
}

QSize toExtentView::sizeHint() const
{
    return QSize(640, high());
}

QSize toExtentView::minimumSizeHint() const
{
    return QSize(360, high());
}

void toExtentView::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    update();
}

// The blocks a strip shows of a file: the whole file when its size is known,
// else from the object's first block to its last; zoomed, around the chosen extent
void toExtentView::span(const toExtents::FileShare &of, qint64 &from, qint64 &to) const
{
    from = 0;
    to = of.known ? of.file.blocks : 0;
    if (!of.known && !of.ranges.isEmpty())
    {
        from = of.ranges.first().from;
        to = of.ranges.last().to + 1;
    }
    const toExtents::Extent *chosen = extent(Chosen);
    if (Zoomed && chosen && chosen->file == of.file.id)
    {
        // the extent a twentieth of the strip, what lies around it at its sides
        const qint64 around = qMax<qint64>(chosen->blocks * 10, 64);
        from = qMax<qint64>(from, chosen->block - around);
        to = qMin<qint64>(qMax(to, chosen->block + chosen->blocks), chosen->block + chosen->blocks + around);
    }
    if (to <= from)
        to = from + 1;
}

void toExtentView::drawStrip(QPainter &paint, const QRect &strip, const toExtents::FileShare &of)
{
    const QPalette colors = palette();
    const QColor ground = blend(colors.color(QPalette::Base), colors.color(QPalette::WindowText), 0.10),
                 mine = classColor(0),
                 chosenColor = QColor(colors.color(QPalette::Window).lightness() < 128 ? "#ffc857" : "#c77700");
    qint64 from, to;
    span(of, from, to);
    const double perBlock = double(strip.width()) / double(to - from);
    paint.fillRect(strip, ground);
    const auto place = [&](qint64 first, qint64 blocks)
    {
        const int left = strip.left() + int((first - from) * perBlock);
        const int right = strip.left() + int((first + blocks - from) * perBlock);
        // two pixels at least: a single one is lost among the others
        return QRect(left, strip.top(), qMax(right - left, 2), strip.height()).intersected(strip);
    };
    Strip = strip;
    StripFile = of.file.id;
    Marks.clear();
    // a size chosen: its extents drawn strongly, each one; else the stretches
    if (Size == -1)
    {
        for (const toExtents::Range &range : of.ranges)
            if (const QRect at = place(range.from, range.to - range.from + 1); !at.isEmpty())
                paint.fillRect(at, mine);
    }
    for (const toExtents::Extent &one : std::as_const(Extents))
    {
        if (one.file != of.file.id)
            continue;
        const QRect at = place(one.block, one.blocks);
        if (at.isEmpty())
            continue;
        if (Size != -1)
        {
            const int own = toExtents::classOf(All.classes, one.bytes);
            const bool strong = own >= 0 && All.classes.at(own).bytes == Size;
            paint.fillRect(at, strong ? classColor(own) : blend(ground, mine, 0.30));
        }
        // where a click finds it: the last one drawn at a pixel wins, which is as good as any
        if (Marks.isEmpty() || Marks.last().at != at)
            Marks << Mark { at, one.id };
    }
    if (const toExtents::Extent *chosen = extent(Chosen); chosen && chosen->file == of.file.id)
    {
        QRect at = place(chosen->block, chosen->blocks);
        if (!at.isEmpty())
        {
            // seen at any width: three pixels at least, and a mark above it
            if (at.width() < 3)
                at = QRect(qBound(strip.left(), at.left() - 1, strip.right() - 2), at.top(), 3, at.height());
            paint.fillRect(at, chosenColor);
            QPainterPath tip;
            const int middle = at.center().x();
            tip.moveTo(middle - 5, strip.top() - 7);
            tip.lineTo(middle + 5, strip.top() - 7);
            tip.lineTo(middle, strip.top() - 1);
            tip.closeSubpath();
            paint.fillPath(tip, chosenColor);
        }
    }
    paint.setPen(blend(colors.color(QPalette::Base), colors.color(QPalette::WindowText), 0.30));
    paint.drawRect(strip.adjusted(0, 0, -1, -1));

    // the scale under it: blocks, and what they come to where the size of a block is known
    const QFontMetrics metrics = paint.fontMetrics();
    paint.setPen(blend(colors.color(QPalette::WindowText), colors.color(QPalette::Window), 0.35));
    const auto label = [&](qint64 block)
    {
        return All.blockSize > 0 && !Zoomed ? toExtents::sizeText(block * All.blockSize) : tr("block %1").arg(number(block));
    };
    const QRect scale(strip.left(), strip.bottom() + 3, strip.width(), metrics.lineSpacing());
    paint.drawText(scale, Qt::AlignLeft | Qt::AlignVCenter, label(from));
    paint.drawText(scale, Qt::AlignRight | Qt::AlignVCenter, label(to));
    if (strip.width() > 420)
        paint.drawText(scale, Qt::AlignHCenter | Qt::AlignVCenter, label(from + (to - from) / 2));
}

void toExtentView::paintEvent(QPaintEvent *)
{
    QPainter paint(this);
    paint.setRenderHint(QPainter::Antialiasing);
    const QPalette colors = palette();
    const QColor ink = colors.color(QPalette::WindowText),
                 soft = blend(ink, colors.color(QPalette::Window), 0.35),
                 line = blend(colors.color(QPalette::Window), ink, 0.18),
                 accent = colors.color(QPalette::Highlight);
    paint.fillRect(rect(), colors.window());
    const QFontMetrics metrics = paint.fontMetrics();
    const int text = metrics.lineSpacing();
    QFont bold = font();
    bold.setBold(true);
    Controls.clear();
    Rows.clear();
    Marks.clear();
    Strip = QRect();

    const int left = Edge, right = width() - Edge, wide = right - left;
    int y = Edge;

    // ---- the object, and what its extents come to
    paint.setFont(bold);
    paint.setPen(ink);
    const QString object = Owner.isEmpty() ? Name : Owner + QLatin1Char('.') + Name;
    paint.drawText(QRect(left, y, wide, text), Qt::AlignLeft | Qt::AlignVCenter, object);
    const int objectWide = QFontMetrics(bold).horizontalAdvance(object);
    paint.setFont(font());
    if (Said.isEmpty() && All.extents > 0)
    {
        QStringList sum;
        sum << (All.extents == 1 ? tr("1 extent") : tr("%1 extents").arg(number(All.extents)))
            << toExtents::sizeText(All.bytes)
            << (All.files.size() == 1 ? tr("1 file") : tr("%1 files").arg(All.files.size()));
        if (All.blockSize > 0)
            sum << tr("blocks of %1").arg(toExtents::sizeText(All.blockSize));
        paint.setPen(soft);
        paint.drawText(QRect(left + objectWide + 16, y, wide - objectWide - 16, text), Qt::AlignRight | Qt::AlignVCenter,
                       metrics.elidedText(sum.join(QStringLiteral("  ·  ")), Qt::ElideRight, wide - objectWide - 16));
    }
    y += text + Gap;

    if (!Said.isEmpty() || All.kind == toExtents::Kind::None)
    {
        paint.setPen(soft);
        paint.drawText(QRect(left, y, wide, 3 * text), Qt::AlignCenter | Qt::TextWordWrap,
                       !Said.isEmpty() ? Said : tr("No extents: nothing has been allocated to it."));
        return;
    }

    // ---- a control: outlined, filled when it is the one chosen
    const auto control = [&](int x, int top, const QString &caption, Control::What what, qint64 size, bool on, const QColor &dot)
    {
        const int dotWide = dot.isValid() ? 14 : 0;
        const QRect at(x, top, metrics.horizontalAdvance(caption) + 18 + dotWide, text + 8);
        paint.setPen(on ? accent : line);
        paint.setBrush(on ? blend(colors.color(QPalette::Window), accent, 0.22) : QBrush(Qt::NoBrush));
        paint.drawRoundedRect(at.adjusted(0, 0, -1, -1), 5, 5);
        paint.setBrush(Qt::NoBrush);
        if (dot.isValid())
            paint.fillRect(QRect(at.left() + 8, at.center().y() - 4, 9, 9), dot);
        paint.setPen(ink);
        paint.drawText(at.adjusted(9 + dotWide, 0, -9, 0), Qt::AlignVCenter | Qt::AlignLeft, caption);
        Control one;
        one.at = at;
        one.text = caption;
        one.what = what;
        one.size = size;
        one.on = on;
        Controls << one;
        return at.right() + 7;
    };

    // ---- the sizes: each one chosen shows its extents alone
    {
        int x = left;
        if (All.classes.size() > 1)
            x = control(x, y, tr("All sizes"), Control::AllSizes, -1, Size == -1, QColor());
        for (int at = 0; at < All.classes.size(); ++at)
        {
            const toExtents::SizeClass &size = All.classes.at(at);
            const QString caption = size.bytes > 0 ? tr("%1 × %2").arg(toExtents::sizeText(size.bytes), number(size.count))
                                                   : tr("other sizes × %1").arg(number(size.count));
            if (All.classes.size() > 1 && size.bytes > 0)
                x = control(x, y, caption, Control::OneSize, size.bytes, Size == size.bytes, classColor(at));
            else
            {
                // one size: said, nothing to choose
                paint.fillRect(QRect(x + 2, y + (text + 8) / 2 - 4, 9, 9), classColor(at));
                paint.setPen(ink);
                paint.drawText(QRect(x + 18, y, wide, text + 8), Qt::AlignVCenter | Qt::AlignLeft, caption);
                x += 18 + metrics.horizontalAdvance(caption) + 14;
            }
        }
    }
    y += text + 10 + Gap;

    const toExtents::FileShare *shown = share(File);
    if (!shown && !All.files.isEmpty())
        shown = &All.files.first();

    // ---- several files: a bar for each, and what the chosen one holds
    if (All.kind == toExtents::Kind::Files)
    {
        // by what is allocated, or by the number of extents
        int x = right;
        const QString captions[] = { tr("Extent count"), tr("Allocated size") };
        for (int at = 0; at < 2; ++at)
        {
            const int need = metrics.horizontalAdvance(captions[at]) + 18;
            x -= need;
            control(x, y - 4, captions[at], at == 0 ? Control::ByCountOf : Control::BySize, -1, ByCount == (at == 0), QColor());
            x -= 7;
        }
        paint.setPen(soft);
        paint.drawText(QRect(left, y, wide, text), Qt::AlignLeft | Qt::AlignVCenter, tr("Data file"));
        y += text + 6;

        const int nameWide = qMin(wide / 4, 190), figures = metrics.horizontalAdvance(QStringLiteral("00,000   0000.00 MB")) + 12;
        // beside the bars, when there is room: the sizes of the chosen file
        const bool beside = wide > 760;
        const int barsWide = (beside ? wide * 56 / 100 : wide) - nameWide - figures;
        double most = 1;
        for (const toExtents::FileShare &one : std::as_const(All.files))
            most = qMax(most, ByCount ? double(one.extents) : double(one.bytes));
        const int top = y;
        for (const toExtents::FileShare &one : std::as_const(All.files))
        {
            const QRect row(left, y, (beside ? wide * 56 / 100 : wide), RowHigh);
            Rows << qMakePair(row, one.file.id);
            const bool on = shown && one.file.id == shown->file.id;
            if (on)
            {
                paint.setPen(accent);
                paint.setBrush(blend(colors.color(QPalette::Window), accent, 0.14));
                paint.drawRoundedRect(row.adjusted(0, 1, -1, -2), 4, 4);
                paint.setBrush(Qt::NoBrush);
            }
            paint.setPen(ink);
            const QString name = one.file.name.isEmpty() ? tr("file %1").arg(one.file.id) : one.file.name.section(QLatin1Char('/'), -1).section(QLatin1Char('\\'), -1);
            paint.drawText(QRect(row.left() + 8, y, nameWide - 12, RowHigh), Qt::AlignVCenter | Qt::AlignLeft,
                           metrics.elidedText(name, Qt::ElideMiddle, nameWide - 12));
            const QRect bar(row.left() + nameWide, y + RowHigh / 2 - 4, barsWide, 8);
            paint.fillRect(bar, blend(colors.color(QPalette::Base), ink, 0.10));
            int at = bar.left();
            for (int size = 0; size < one.classes.size(); ++size)
            {
                const double part = ByCount ? one.classes.at(size).count : double(one.classes.at(size).total);
                const int piece = int(part / most * bar.width() + 0.5);
                if (piece > 0)
                    paint.fillRect(QRect(at, bar.top(), piece, bar.height()),
                                   Size == -1 || All.classes.at(size).bytes == Size ? classColor(size) : blend(colors.color(QPalette::Base), classColor(size), 0.30));
                at += piece;
            }
            paint.setPen(on ? ink : soft);
            paint.drawText(QRect(bar.right() + 8, y, figures - 16, RowHigh), Qt::AlignVCenter | Qt::AlignRight,
                           tr("%1   %2").arg(number(one.extents), toExtents::sizeText(one.bytes)));
            y += RowHigh;
        }
        // the chosen file's sizes, each with a line to what they come to
        if (beside && shown)
        {
            const QRect area(left + wide * 56 / 100 + 24, top, wide - wide * 56 / 100 - 24, y - top);
            paint.setPen(line);
            paint.drawLine(area.left() - 12, area.top(), area.left() - 12, area.bottom());
            QList<int> held;
            for (int size = 0; size < shown->classes.size(); ++size)
                if (shown->classes.at(size).count > 0)
                    held << size;
            const int rowsHigh = qMin(area.height(), qMax(2 * text + 8, int(held.size()) * (2 * text + 10)));
            const int each = held.isEmpty() ? 0 : rowsHigh / int(held.size());
            const QPoint sum(area.right() - metrics.horizontalAdvance(toExtents::sizeText(shown->bytes)) - 40, area.top() + rowsHigh / 2);
            for (int at = 0; at < held.size(); ++at)
            {
                const toExtents::SizeClass &size = shown->classes.at(held.at(at));
                const int middle = area.top() + at * each + each / 2;
                paint.setPen(ink);
                paint.setFont(bold);
                paint.drawText(QRect(area.left(), middle - text, 150, text), Qt::AlignLeft | Qt::AlignVCenter,
                               size.bytes > 0 ? tr("%1 × %2").arg(number(size.count), toExtents::sizeText(size.bytes))
                                              : tr("%1 of other sizes").arg(number(size.count)));
                paint.setFont(font());
                paint.setPen(soft);
                paint.drawText(QRect(area.left(), middle, 150, text), Qt::AlignLeft | Qt::AlignVCenter, toExtents::sizeText(size.total));
                // with one size there is nothing to bring together
                if (held.size() > 1 && sum.x() > area.left() + 190)
                {
                    const QPoint from(area.left() + 150, middle);
                    QPainterPath curve(from);
                    const int between = (sum.x() - from.x()) / 2;
                    curve.cubicTo(from.x() + between, from.y(), sum.x() - between, sum.y(), sum.x() - 6, sum.y());
                    paint.setPen(QPen(classColor(held.at(at)), 2));
                    paint.drawPath(curve);
                    paint.setPen(Qt::NoPen);
                    paint.setBrush(classColor(held.at(at)));
                    paint.drawEllipse(from, 4, 4);
                    paint.setBrush(Qt::NoBrush);
                }
            }
            if (held.size() > 1 && sum.x() > area.left() + 190)
            {
                paint.setPen(Qt::NoPen);
                paint.setBrush(accent);
                paint.drawEllipse(sum, 5, 5);
                paint.setBrush(Qt::NoBrush);
                paint.setPen(ink);
                paint.setFont(bold);
                paint.drawText(QRect(sum.x() + 12, sum.y() - text, area.right() - sum.x() - 12, text), Qt::AlignLeft | Qt::AlignVCenter,
                               toExtents::sizeText(shown->bytes));
                paint.setFont(font());
                paint.setPen(soft);
                paint.drawText(QRect(sum.x() + 12, sum.y(), area.right() - sum.x() - 12, text), Qt::AlignLeft | Qt::AlignVCenter, tr("in this file"));
            }
        }
        y += Gap;
    }

    // ---- where its extents lie in the file
    if (shown)
    {
        const toExtents::Extent *chosen = extent(Chosen);
        const bool here = chosen && chosen->file == shown->file.id;
        // one extent is the one looked at without being chosen
        if (All.kind == toExtents::Kind::Single && !chosen)
            chosen = &Extents.first();
        QString where = shown->file.name.isEmpty() ? tr("File %1").arg(shown->file.id) : shown->file.name;
        if (!shown->known)
            where += tr("  ·  size of the file not known to this login: from its first block here to its last");
        else
            where += tr("  ·  %1").arg(toExtents::sizeText(shown->file.bytes));
        int room = wide;
        // zooming is to an extent of the file shown
        if ((here || All.kind == toExtents::Kind::Single) && chosen)
        {
            const QString caption = Zoomed ? tr("Whole file") : tr("Zoom to extent");
            room -= metrics.horizontalAdvance(caption) + 18 + 10;
            control(right - metrics.horizontalAdvance(caption) - 18, y - 4, caption, Control::Zoom, -1, Zoomed, QColor());
            const QString blocks = tr("Extent %1  ·  blocks %2 to %3").arg(chosen->id).arg(number(chosen->block), number(chosen->block + chosen->blocks - 1));
            room -= metrics.horizontalAdvance(blocks) + 16;
            paint.setPen(QColor(colors.color(QPalette::Window).lightness() < 128 ? "#ffc857" : "#a05f00"));
            paint.drawText(QRect(left + room, y, metrics.horizontalAdvance(blocks) + 8, text), Qt::AlignLeft | Qt::AlignVCenter, blocks);
        }
        paint.setPen(ink);
        paint.drawText(QRect(left, y, room, text), Qt::AlignLeft | Qt::AlignVCenter, metrics.elidedText(where, Qt::ElideMiddle, room - 8));
        y += text + 10;
        const int kept = Chosen;
        if (All.kind == toExtents::Kind::Single)
            Chosen = Extents.first().id;
        drawStrip(paint, QRect(left, y, wide, StripHigh), *shown);
        Chosen = kept;
        y += StripHigh + text + Gap;
    }

    // ---- what is worth saying of it; the legend at the right
    paint.setPen(ink);
    paint.drawText(QRect(left, y, wide, text), Qt::AlignLeft | Qt::AlignVCenter, metrics.elidedText(Observation, Qt::ElideRight, wide));
    if (wide > 560)
    {
        const QString captions[] = { tr("this object"), tr("not this object") };
        const QColor marks[] = { classColor(0), blend(colors.color(QPalette::Base), ink, 0.10) };
        int x = right;
        for (int at = 1; at >= 0; --at)
        {
            x -= metrics.horizontalAdvance(captions[at]);
            paint.setPen(soft);
            paint.drawText(QRect(x, y, metrics.horizontalAdvance(captions[at]) + 2, text), Qt::AlignLeft | Qt::AlignVCenter, captions[at]);
            x -= 15;
            paint.fillRect(QRect(x, y + text / 2 - 4, 9, 9), marks[at]);
            paint.setPen(line);
            paint.drawRect(QRect(x, y + text / 2 - 4, 8, 8));
            x -= 14;
        }
    }
}

QPoint toExtentView::extentAt(int id) const
{
    for (const Mark &mark : Marks)
        if (mark.extent == id)
            return mark.at.center();
    // drawn under another extent's pixel: its place all the same
    if (const toExtents::Extent *one = extent(id); one && one->file == StripFile && !Strip.isEmpty())
        if (const toExtents::FileShare *of = share(StripFile))
        {
            qint64 from, to;
            span(*of, from, to);
            const int x = Strip.left() + int((one->block + one->blocks / 2.0 - from) * Strip.width() / double(to - from));
            if (x >= Strip.left() && x <= Strip.right())
                return QPoint(x, Strip.center().y());
        }
    return QPoint();
}

QRect toExtentView::fileRow(int file) const
{
    for (const auto &row : Rows)
        if (row.second == file)
            return row.first;
    return QRect();
}

QRect toExtentView::control(const QString &text) const
{
    for (const Control &one : Controls)
        if (one.text == text)
            return one.at;
    return QRect();
}

QStringList toExtentView::controls() const
{
    QStringList all;
    for (const Control &one : Controls)
        all << one.text;
    return all;
}

void toExtentView::chooseExtent(int id)
{
    const toExtents::Extent *one = extent(id);
    if (!one)
        id = -1;
    if (Chosen == id)
        return;
    Chosen = id;
    if (one)
        File = one->file;
    else
        Zoomed = false;
    update();
}

void toExtentView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const QPoint at = event->position().toPoint();
    for (const Control &one : std::as_const(Controls))
        if (one.at.contains(at))
        {
            switch (one.what)
            {
                case Control::AllSizes: Size = -1; break;
                case Control::OneSize: Size = Size == one.size ? -1 : one.size; break;
                case Control::Zoom:
                    if (All.kind == toExtents::Kind::Single && Chosen == -1 && !Extents.isEmpty())
                        Chosen = Extents.first().id;
                    Zoomed = !Zoomed;
                    break;
                case Control::BySize: ByCount = false; break;
                case Control::ByCountOf: ByCount = true; break;
            }
            update();
            return;
        }
    for (const auto &row : std::as_const(Rows))
        if (row.first.contains(at))
        {
            if (File != row.second)
            {
                File = row.second;
                // an extent of another file is not in the strip any more
                if (const toExtents::Extent *chosen = extent(Chosen); chosen && chosen->file != File)
                {
                    Chosen = -1;
                    Zoomed = false;
                    emit extentChosen(-1);
                }
                update();
            }
            return;
        }
    if (Strip.adjusted(0, -8, 0, 0).contains(at))
    {
        // the extent under the pointer, else the nearest drawn one
        int found = -1, away = 6;
        for (const Mark &mark : std::as_const(Marks))
        {
            const int off = at.x() < mark.at.left() ? mark.at.left() - at.x() : at.x() > mark.at.right() ? at.x() - mark.at.right() : 0;
            if (off < away)
            {
                away = off;
                found = mark.extent;
            }
        }
        if (found != -1 && found != Chosen)
        {
            Chosen = found;
            update();
            emit extentChosen(found);
        }
    }
}

void toExtentView::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint at = event->position().toPoint();
    bool hand = false;
    for (const Control &one : std::as_const(Controls))
        hand = hand || one.at.contains(at);
    for (const auto &row : std::as_const(Rows))
        hand = hand || row.first.contains(at);
    setCursor(hand ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

bool toExtentView::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip)
    {
        const QPoint at = static_cast<QHelpEvent*>(event)->pos();
        for (const Mark &mark : std::as_const(Marks))
            if (mark.at.adjusted(-2, 0, 2, 0).contains(at))
                if (const toExtents::Extent *one = extent(mark.extent))
                {
                    QToolTip::showText(static_cast<QHelpEvent*>(event)->globalPos(),
                                       tr("Extent %1: blocks %2 to %3, %4").arg(one->id)
                                       .arg(number(one->block), number(one->block + one->blocks - 1), toExtents::sizeText(one->bytes))
                                       + (one->partition.isEmpty() ? QString() : tr(", partition %1").arg(one->partition)), this);
                    return true;
                }
        QToolTip::hideText();
    }
    return QWidget::event(event);
}
