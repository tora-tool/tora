// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "tools/tostorageview.h"

#include "core/toextentsummary.h"

#include <QtCore/QLocale>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStyledItemDelegate>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QVBoxLayout>

using namespace toStorageSpace;

namespace
{
    QColor blend(const QColor &a, const QColor &b, qreal part)
    {
        return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part, a.greenF() + (b.greenF() - a.greenF()) * part,
                                a.blueF() + (b.blueF() - a.blueF()) * part);
    }

    bool dark(const QPalette &palette)
    {
        return palette.color(QPalette::Window).lightness() < 128;
    }

    QString bytesText(qint64 bytes)
    {
        return toExtents::sizeText(bytes);
    }

    QColor muted(const QPalette &palette)
    {
        return blend(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.6);
    }

    QColor track(const QPalette &palette)
    {
        return blend(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.16);
    }

    QColor freeColor(const QPalette &palette)
    {
        return dark(palette) ? QColor(0x4f, 0xe0, 0xc2) : QColor(0x0f, 0x9d, 0x83);
    }

    QColor fileColor(const QPalette &palette)
    {
        return dark(palette) ? QColor(0x6e, 0xa8, 0xff) : QColor(0x2f, 0x6f, 0xd6);
    }

    const int Role = Qt::UserRole + 1;      // the bar of a segment: its share of the largest
    const int ColorRole = Qt::UserRole + 2;

    // The bar of a segment against the largest one listed
    class Bar : public QStyledItemDelegate
    {
        public:
            using QStyledItemDelegate::QStyledItemDelegate;
            void paint(QPainter *paint, const QStyleOptionViewItem &option, const QModelIndex &index) const override
            {
                QStyledItemDelegate::paint(paint, option, index);
                const qreal share = index.data(Role).toDouble();
                const QRect all = option.rect.adjusted(8, option.rect.height() / 2 - 4, -10, -(option.rect.height() / 2 - 4));
                if (all.width() < 12)
                    return;
                paint->save();
                paint->setPen(Qt::NoPen);
                paint->setBrush(track(option.palette));
                paint->drawRect(all);
                paint->setBrush(index.data(ColorRole).value<QColor>());
                paint->drawRect(QRect(all.left(), all.top(), qMax(2, int(all.width() * share)), all.height()));
                paint->restore();
            }
    };
}

QString toStorageSpace::kindName(Kind kind)
{
    switch (kind)
    {
        case Kind::Tables:
            return QCoreApplication::translate("toStorageSpace", "Tables");
        case Kind::Indexes:
            return QCoreApplication::translate("toStorageSpace", "Indexes");
        case Kind::Lobs:
            return QCoreApplication::translate("toStorageSpace", "LOBs");
        default:
            return QCoreApplication::translate("toStorageSpace", "Other");
    }
}

QColor toStorageSpace::kindColor(Kind kind, const QPalette &palette)
{
    const bool night = dark(palette);
    switch (kind)
    {
        case Kind::Tables:
            return night ? QColor(0x4f, 0xe0, 0xc2) : QColor(0x0f, 0x9d, 0x83);
        case Kind::Indexes:
            return night ? QColor(0x7f, 0xb0, 0xff) : QColor(0x2f, 0x6f, 0xd6);
        case Kind::Lobs:
            return night ? QColor(0xc3, 0x9b, 0xff) : QColor(0x7a, 0x4f, 0xd0);
        default:
            return night ? QColor(0xf5, 0xb9, 0x4e) : QColor(0xb3, 0x74, 0x00);
    }
}

// ---------------------------------------------------------------- the balance

// A data file by its name without the folders: the whole path stands over its free space
static QString shortName(const QString &path)
{
    const int cut = qMax(path.lastIndexOf('/'), path.lastIndexOf('\\'));
    return cut >= 0 && cut + 1 < path.size() ? path.mid(cut + 1) : path;
}

toStorageBalance::toStorageBalance(Middle middle, QWidget *parent)
    : QWidget(parent)
    , Mid(middle)
{
    setObjectName("storageBalance");
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void toStorageBalance::setPicture(const Picture &picture)
{
    Shown = picture;
    bool there = false;
    for (const DataFile &file : std::as_const(Shown.files))
        there = there || file.id == Chosen;
    if (!there)
        Chosen = Shown.files.isEmpty() ? 0 : Shown.files.first().id;
    updateGeometry();
    update();
}

int toStorageBalance::rowHeight() const
{
    return fontMetrics().height() + 20;
}

int toStorageBalance::rows() const
{
    return qMax(4, int(Shown.files.size()));
}

QSize toStorageBalance::sizeHint() const
{
    const QFontMetrics metrics = fontMetrics();
    return QSize(760, metrics.height() + 16 + rows() * rowHeight() + 2 * metrics.lineSpacing() + 14);
}

// The room a kind's name and its size need side by side, at the left
int toStorageBalance::leftNeeds() const
{
    const QFontMetrics metrics = fontMetrics();
    int name = metrics.horizontalAdvance(tr("Segment type"));
    for (const KindSum &kind : std::as_const(Shown.kinds))
        name = qMax(name, metrics.horizontalAdvance(kindName(kind.kind)));
    return 30 + name + 14 + metrics.horizontalAdvance("1023.99 MB");
}

// One place for where things stand: the drawing and the least width both come from it, so that at any
// font a name cannot run into the figures beside it.
toStorageBalance::Places toStorageBalance::places(int wide) const
{
    const QFontMetrics metrics = fontMetrics();
    Places at;
    const int count = rows(), line = rowHeight();
    // (narrow: the kinds and the gaps give way first, then the bars; the figures stay)
    const bool narrow = wide < 620;
    at.leftRight = qMax(leftNeeds(), qBound(narrow ? 130 : 170, wide * 26 / 100, 250));
    at.ring = Mid == Ring ? qMin(62, count * line / 2 - 4) : 0;
    // (room for the longest a size is written: four digits, two decimals and its unit)
    QFont middleFont = font();
    middleFont.setPointSizeF(middleFont.pointSizeF() * 1.35);
    middleFont.setBold(true);
    at.boxWide = qMax(82, QFontMetrics(middleFont).horizontalAdvance("1023.99 MB") + 14);
    const int half = Mid == Ring ? at.ring : at.boxWide / 2;
    // (never over the sizes of the kinds)
    at.middleX = qMax(wide * 42 / 100, at.leftRight + 26 + half);
    at.inLeft = at.middleX - half;
    at.inRight = at.middleX + half;
    at.nameX = at.inRight + (narrow ? 44 : qMax(70, wide * 9 / 100));
    at.figureWide = figuresWide();
    const int room = wide - at.nameX - at.figureWide - 12;
    at.nameWide = room >= 148 ? qBound(80, room - 128, 190) : qMax(0, room - 38);
    at.barLeft = at.nameX + at.nameWide + 8;
    at.barRight = wide - 12 - at.figureWide;
    return at;
}

int toStorageBalance::figuresWide() const
{
    // both sizes with their units, at their longest
    return fontMetrics().horizontalAdvance("1023.99 MB / 1023.99 MB") + 6;
}

QSize toStorageBalance::minimumSizeHint() const
{
    // the kinds, the middle, a file's name, a bar and the figures side by side: narrower than this the
    // name would run into the figures, so the picture scrolls instead
    // (from the widest gaps the drawing takes, so that the width asked for is enough whichever it takes)
    const Places at = places(4000);
    const int middle = Mid == Ring ? 2 * at.ring : at.boxWide;
    return QSize(qMax(400, leftNeeds() + 26 + middle + 70 + 60 + 8 + 30 + 12 + figuresWide() + 12), sizeHint().height());
}

QRect toStorageBalance::fileRow(int file) const
{
    for (const auto &row : Rows)
        if (row.second == file)
            return row.first;
    return QRect();
}

void toStorageBalance::chooseFile(int file)
{
    for (const DataFile &one : std::as_const(Shown.files))
        if (one.id == file && Chosen != file)
        {
            Chosen = file;
            update();
            emit fileChosen(file);
            return;
        }
}

void toStorageBalance::mousePressEvent(QMouseEvent *event)
{
    for (const auto &row : std::as_const(Rows))
        if (row.first.contains(event->pos()))
        {
            chooseFile(row.second);
            emit filePressed(row.second);
            return;
        }
    QWidget::mousePressEvent(event);
}

void toStorageBalance::paintEvent(QPaintEvent *)
{
    QPainter paint(this);
    paint.setRenderHint(QPainter::Antialiasing);
    const QPalette colors = palette();
    const QFontMetrics metrics = fontMetrics();
    const QColor text = colors.color(QPalette::WindowText), soft = muted(colors);
    const int wide = width(), line = rowHeight(), top = metrics.height() + 16;
    const int count = rows();
    Rows.clear();

    // where things stand
    const Places at = places(wide);
    const int leftRight = at.leftRight, ring = at.ring, boxWide = at.boxWide, boxHigh = 54;
    const int middleX = at.middleX, middleY = top + count * line / 2;
    const int inLeft = at.inLeft, inRight = at.inRight, nameX = at.nameX, figureWide = at.figureWide, nameWide = at.nameWide;
    const int barLeft = at.barLeft, barRight = at.barRight;

    // headings
    paint.setPen(soft);
    paint.drawText(QRect(14, 4, leftRight - 14, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, tr("Segment type"));
    paint.drawText(QRect(14, 4, leftRight - 14, metrics.height()), Qt::AlignRight | Qt::AlignVCenter, tr("Size"));
    paint.drawText(QRect(nameX, 4, nameWide, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, tr("Data file"));
    paint.drawText(QRect(wide - 12 - figureWide, 4, figureWide, metrics.height()), Qt::AlignRight | Qt::AlignVCenter, tr("Used / size"));

    const auto curve = [&](const QPointF &from, const QPointF &to, const QColor &color, qreal thick)
    {
        QPainterPath path(from);
        const qreal bend = (to.x() - from.x()) * 0.55;
        path.cubicTo(QPointF(from.x() + bend, from.y()), QPointF(to.x() - bend, to.y()), to);
        paint.setPen(QPen(color, thick));
        paint.setBrush(Qt::NoBrush);
        paint.drawPath(path);
    };

    // the kinds of segment
    qint64 used = -1;
    const int kindsTop = top + (count - 4) * line / 2;
    if (Shown.kindsKnown)
    {
        used = 0;
        for (const KindSum &kind : std::as_const(Shown.kinds))
            used += kind.bytes;
        for (int i = 0; i < Shown.kinds.size() && i < 4; ++i)
        {
            const KindSum &kind = Shown.kinds.at(i);
            const int y = kindsTop + i * line + line / 2;
            const QColor color = kindColor(kind.kind, colors);
            paint.setPen(Qt::NoPen);
            paint.setBrush(color);
            paint.drawRect(QRect(14, y - 4, 8, 8));
            paint.setPen(text);
            paint.drawText(QRect(30, y - line / 2, leftRight - 30, line), Qt::AlignLeft | Qt::AlignVCenter, kindName(kind.kind));
            paint.drawText(QRect(30, y - line / 2, leftRight - 30, line), Qt::AlignRight | Qt::AlignVCenter, bytesText(kind.bytes));
            if (kind.bytes > 0)
            {
                curve(QPointF(leftRight + 10, y), QPointF(inLeft, middleY), color, 2);
                paint.setPen(Qt::NoPen);
                paint.setBrush(color);
                paint.drawEllipse(QPointF(leftRight + 10, y), 3.5, 3.5);
            }
        }
    }
    else
    {
        paint.setPen(soft);
        paint.drawText(QRect(14, kindsTop, leftRight - 4, 4 * line), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                       Shown.kindsSaid.isEmpty() ? tr("The segments of this tablespace were not read.") : Shown.kindsSaid);
    }

    // the files
    for (int i = 0; i < Shown.files.size(); ++i)
    {
        const DataFile &file = Shown.files.at(i);
        const int y = top + (count - Shown.files.size()) * line / 2 + i * line + line / 2;
        const QRect row(nameX - 8, y - line / 2 + 2, wide - nameX + 4, line - 4);
        Rows << qMakePair(row, file.id);
        const bool chosen = file.id == Chosen;
        const QColor color = chosen ? freeColor(colors) : fileColor(colors);
        if (chosen)
        {
            paint.setPen(QPen(blend(colors.color(QPalette::Window), colors.color(QPalette::Highlight), 0.8), 1));
            paint.setBrush(blend(colors.color(QPalette::Window), colors.color(QPalette::Highlight), 0.22));
            paint.drawRoundedRect(row, 3, 3);
        }
        curve(QPointF(inRight, middleY), QPointF(nameX - 8, y), chosen ? color : blend(colors.color(QPalette::Window), fileColor(colors), 0.7),
              chosen ? 2 : 1.5);
        paint.setPen(Qt::NoPen);
        paint.setBrush(color);
        paint.drawEllipse(QPointF(nameX - 8, y), 3.5, 3.5);
        paint.setPen(text);
        paint.drawText(QRect(nameX, y - line / 2, nameWide, line), Qt::AlignLeft | Qt::AlignVCenter,
                       metrics.elidedText(shortName(file.name), Qt::ElideLeft, nameWide));    // files of a tablespace differ at the end
        const QRect bar(barLeft, y - 4, qMax(0, barRight - barLeft), 8);
        const bool known = file.freeBytes >= 0 && file.bytes > 0;
        if (bar.width() > 24)
        {
            paint.setPen(Qt::NoPen);
            paint.setBrush(track(colors));
            paint.drawRect(bar);
            if (known)
            {
                paint.setBrush(color);
                paint.drawRect(QRect(bar.left(), bar.top(), int(bar.width() * qBound(0.0, double(file.bytes - file.freeBytes) / file.bytes, 1.0)), bar.height()));
            }
        }
        paint.setPen(soft);
        paint.drawText(QRect(wide - 12 - figureWide, y - line / 2, figureWide, line), Qt::AlignRight | Qt::AlignVCenter,
                       known ? tr("%1 / %2").arg(bytesText(file.bytes - file.freeBytes), bytesText(file.bytes))
                       : file.temporary ? bytesText(file.bytes) : tr("? / %1").arg(bytesText(file.bytes)));
    }

    // the middle: the used space both sides add up to
    // (of the files, as the line of totals has it: the segments may add up to less,
    // the recycle bin and the files' own headers are not among them)
    const bool totalKnown = Shown.free >= 0 && Shown.total > 0;
    used = totalKnown ? Shown.total - Shown.free : -1;
    QFont large = font();
    large.setPointSizeF(large.pointSizeF() * (Mid == Ring ? 1.9 : 1.35));
    large.setBold(true);
    if (Mid == Ring)
    {
        const QRectF around(middleX - ring, middleY - ring, 2 * ring, 2 * ring);
        paint.setBrush(Qt::NoBrush);
        paint.setPen(QPen(track(colors), 7));
        paint.drawEllipse(around);
        const qreal share = totalKnown ? qBound(0.0, double(Shown.total - Shown.free) / Shown.total, 1.0) : 0;
        if (totalKnown)
        {
            paint.setPen(QPen(freeColor(colors), 7, Qt::SolidLine, Qt::FlatCap));
            paint.drawArc(around, 90 * 16, -int(share * 360 * 16));
        }
        MiddleSaid = totalKnown ? tr("%1% used").arg(QLocale().toString(share * 100, 'f', share * 100 == int(share * 100) ? 0 : 1))
                                : Shown.temporary ? tr("Temporary") : tr("Used space not known");
        paint.setPen(text);
        if (totalKnown)
        {
            paint.setFont(large);
            paint.drawText(around.adjusted(0, -8, 0, -8), Qt::AlignCenter, MiddleSaid.section(' ', 0, 0));
            paint.setFont(font());
            paint.setPen(soft);
            paint.drawText(around.adjusted(0, 22, 0, 22), Qt::AlignCenter, tr("used"));
        }
        else
        {
            paint.setPen(soft);
            paint.drawText(around.adjusted(8, 0, -8, 0), Qt::AlignCenter | Qt::TextWordWrap, MiddleSaid);
        }
    }
    else
    {
        const QRect box(middleX - boxWide / 2, middleY - boxHigh / 2, boxWide, boxHigh);
        paint.setPen(QPen(track(colors), 1));
        paint.setBrush(colors.color(QPalette::Base));
        paint.drawRoundedRect(box, 4, 4);
        MiddleSaid = used >= 0 ? tr("%1 used").arg(bytesText(used)) : Shown.temporary ? tr("Temporary") : tr("Used space not known");
        if (used >= 0)
        {
            paint.setPen(text);
            paint.setFont(large);
            paint.drawText(box.adjusted(0, 4, 0, -boxHigh / 2 + 6), Qt::AlignCenter, bytesText(used));
            paint.setFont(font());
            paint.setPen(soft);
            paint.drawText(box.adjusted(0, boxHigh / 2, 0, -4), Qt::AlignCenter, tr("used"));
        }
        else
        {
            paint.setPen(soft);
            paint.drawText(box.adjusted(4, 0, -4, 0), Qt::AlignCenter | Qt::TextWordWrap, Shown.temporary ? tr("temporary") : tr("not known"));
        }
    }
    paint.setFont(font());

    // what the curves are, and are not
    paint.setPen(soft);
    // (two lines when it has to: this is the sentence that keeps the picture from being misread)
    if (!Shown.temporary)       // (a temporary tablespace has no kinds and no curves to explain)
        paint.drawText(QRect(14, top + count * line + 4, wide - 28, 2 * metrics.lineSpacing() + 4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       tr("Used space by file, and segments by kind. The curves do not place a kind of segment in a file."));
}

// ---------------------------------------------------------------- the free space of a file

toStorageFree::toStorageFree(QWidget *parent)
    : QWidget(parent)
    , Ask(new QPushButton(this))
{
    setObjectName("storageFree");
    Ask->setObjectName("storageLastSegment");
    Ask->hide();
    connect(Ask, &QPushButton::clicked, this, [this]()
    {
        if (Asking)
            emit lastSegmentStopped(File.id);
        else
            emit lastSegmentWanted(File.id);
    });
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void toStorageFree::setFile(const DataFile &file, const FileFree &free, const QString &said)
{
    if (file.id != File.id || file.name != File.name)
    {
        Last.clear();
        Asking = false;
    }
    File = file;
    Free = free;
    Said = said;
    Figures.clear();
    if (Said.isEmpty() && Free.known)
    {
        Figures << tr("Free %1").arg(bytesText(Free.bytes)) << tr("Free ranges %1").arg(QLocale().toString(Free.ranges))
                << tr("Largest %1").arg(bytesText(Free.largest));
        if (Free.sized)
            Figures << tr("End of file %1").arg(bytesText(Free.tailBytes));
    }
    place();
    update();
}

void toStorageFree::setLastSegment(const QString &text)
{
    Last = text;
    Asking = false;
    place();
    update();
}

void toStorageFree::setAsking(bool asking)
{
    Asking = asking;
    place();
    update();
}

QList<bool> toStorageFree::strip() const
{
    QList<bool> stretches;
    if (Said.isEmpty())
        for (const Span &span : Free.spans)
            stretches << span.free;
    return stretches;
}

QSize toStorageFree::sizeHint() const
{
    return QSize(520, 11 * fontMetrics().height() + 96);
}

QSize toStorageFree::minimumSizeHint() const
{
    return QSize(360, 9 * fontMetrics().height() + 80);
}

void toStorageFree::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    place();
}

void toStorageFree::place()
{
    const QFontMetrics metrics = fontMetrics();
    // (the same sums as in the drawing)
    ButtonTop = 12 + metrics.height() + 10 + 30 + metrics.height() + 12 + metrics.height() + 22;
    const bool offered = Said.isEmpty() && Free.known && Free.sized && !File.temporary;
    Ask->setVisible(offered);
    Ask->setText(Asking ? tr("Stop") : tr("Which segment is last?"));
    Ask->setToolTip(Asking ? tr("Give up the search for the last segment of this file.")
                           : tr("Reads the extents of this one file to name the segment that lies last in it. On a large file this can take minutes; it can be stopped."));
    Ask->adjustSize();
    Ask->move(width() - 14 - Ask->width(), ButtonTop + 2);
}

void toStorageFree::paintEvent(QPaintEvent *)
{
    QPainter paint(this);
    const QPalette colors = palette();
    const QFontMetrics metrics = fontMetrics();
    const QColor text = colors.color(QPalette::WindowText), soft = muted(colors);
    const int wide = width();
    int y = 12;

    // the file
    QFont bold = font();
    bold.setBold(true);
    paint.setFont(bold);
    paint.setPen(text);
    const QString name = File.name.isEmpty() ? tr("No data file chosen") : File.name;
    const int nameWide = qMin(QFontMetrics(bold).horizontalAdvance(name), wide - 220);
    paint.drawText(QRect(14, y, nameWide, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, QFontMetrics(bold).elidedText(name, Qt::ElideMiddle, nameWide));
    paint.setFont(font());
    paint.setPen(soft);
    if (File.bytes > 0)
        paint.drawText(QRect(14 + nameWide + 10, y, 120, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, QString::fromUtf8("\xC2\xB7  ") + bytesText(File.bytes));

    if (!Said.isEmpty() || !Free.known)
    {
        paint.drawText(QRect(14, y + metrics.height() + 12, wide - 28, height() - y - metrics.height() - 20), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       Said.isEmpty() ? tr("The free space of this file was not read.") : Said);
        return;
    }

    // legend
    const QColor inUse = blend(colors.color(QPalette::Window), colors.color(QPalette::WindowText), dark(colors) ? 0.28 : 0.3), freeIs = freeColor(colors);
    int right = wide - 14;
    for (const auto &[label, color] : { std::pair<QString, QColor> { tr("Free"), freeIs }, { tr("In use"), inUse } })
    {
        const int labelWide = metrics.horizontalAdvance(label);
        paint.setPen(soft);
        paint.drawText(QRect(right - labelWide, y, labelWide, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, label);
        paint.fillRect(QRect(right - labelWide - 14, y + metrics.height() / 2 - 4, 8, 8), color);
        right -= labelWide + 30;
    }
    y += metrics.height() + 10;

    // the file as a strip
    const QRect strip(14, y, wide - 28, 30);
    paint.fillRect(strip, inUse);
    const qint64 blocks = Free.sized ? Free.fileBlocks : (Free.spans.isEmpty() ? 1 : Free.spans.last().to);
    for (const Span &span : std::as_const(Free.spans))
        if (span.free && blocks > 0)
        {
            const int from = strip.left() + int(double(span.from - 1) / blocks * strip.width());
            const int to = strip.left() + int(double(span.to) / blocks * strip.width());
            paint.fillRect(QRect(from, strip.top(), qMax(1, to - from), strip.height()), freeIs);
        }
    if (Free.tailBlocks > 0 && blocks > 0)
    {
        // where the last extent ends
        const int at = strip.left() + int(double(blocks - Free.tailBlocks) / blocks * strip.width());
        paint.fillRect(QRect(at - 1, strip.top() - 3, 2, strip.height() + 6), dark(colors) ? QColor(0xf5, 0xb9, 0x4e) : QColor(0xb3, 0x74, 0x00));
    }
    y += strip.height() + 2;
    paint.setPen(soft);
    paint.drawText(QRect(14, y, 80, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, "0");
    if (Free.sized)
    {
        paint.drawText(QRect(wide / 2 - 60, y, 120, metrics.height()), Qt::AlignHCenter | Qt::AlignVCenter, bytesText(Free.fileBytes / 2));
        paint.drawText(QRect(wide - 14 - 120, y, 120, metrics.height()), Qt::AlignRight | Qt::AlignVCenter, bytesText(Free.fileBytes));
    }
    else
        paint.drawText(QRect(wide - 14 - 220, y, 220, metrics.height()), Qt::AlignRight | Qt::AlignVCenter, tr("size of the file not known"));
    y += metrics.height() + 12;

    // the figures
    int x = 14;
    for (const auto &[label, value] : { std::pair<QString, QString> { tr("Free"), bytesText(Free.bytes) }, { tr("Free ranges"), QLocale().toString(Free.ranges) },
                                        { tr("Largest"), bytesText(Free.largest) } })
    {
        paint.setPen(soft);
        paint.setFont(font());
        paint.drawText(QRect(x, y, 200, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, label);
        x += metrics.horizontalAdvance(label) + 8;
        paint.setPen(text);
        paint.setFont(bold);
        paint.drawText(QRect(x, y, 200, metrics.height()), Qt::AlignLeft | Qt::AlignVCenter, value);
        x += QFontMetrics(bold).horizontalAdvance(value) + 26;
    }
    paint.setFont(font());
    y += metrics.height() + 12;
    paint.setPen(QPen(track(colors), 1));
    paint.drawLine(14, y, wide - 14, y);
    y += 10;

    // the end of the file
    if (File.temporary)
    {
        paint.setPen(soft);
        paint.drawText(QRect(14, y, wide - 28, 3 * metrics.height()), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       tr("A temporary file: its space is taken and given back as statements run."));
        return;
    }
    if (!Free.sized)
    {
        paint.setPen(soft);
        paint.drawText(QRect(14, y, wide - 28, 3 * metrics.height()), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       tr("Free space at end of file: unavailable, the size of the file could not be read."));
        return;
    }
    paint.setFont(bold);
    paint.setPen(Free.tailBytes > 0 ? (dark(colors) ? QColor(0xf5, 0xb9, 0x4e) : QColor(0x8a, 0x5a, 0x00)) : text);
    const QString head = tr("Free space at end of file");
    paint.drawText(QRect(14, y, wide - 28 - Ask->width() - 10, metrics.height() + 4), Qt::AlignLeft | Qt::AlignVCenter,
                   Free.tailBytes > 0 ? QString("%1   %2").arg(head, bytesText(Free.tailBytes)) : tr("%1   none: the file is in use up to its end").arg(head));
    paint.setFont(font());
    y += metrics.height() + 10;
    paint.setPen(soft);
    paint.drawText(QRect(14, y, wide - 28, 2 * metrics.height() + 4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                   tr("May include space of dropped objects in the recycle bin. How far the file can be made smaller can be less."));
    y += 2 * metrics.height() + 8;
    if (!Last.isEmpty() || Asking)
    {
        paint.setPen(text);
        paint.drawText(QRect(14, y, wide - 28, 2 * metrics.height() + 4), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
                       Asking ? tr("Reading the extents of this file...") : Last);
    }
}

// ---------------------------------------------------------------- the largest segments

toStorageSegments::toStorageSegments(QWidget *parent)
    : QWidget(parent)
    , Title(new QLabel(tr("Largest segments"), this))
    , Foot(new QLabel(this))
    , Filter(new QLineEdit(this))
    , Kinds(new QComboBox(this))
    , List(new QTreeWidget(this))
{
    setObjectName("storageSegments");
    QFont bold = font();
    bold.setBold(true);
    Title->setFont(bold);
    Filter->setObjectName("storageSegmentFilter");
    Filter->setPlaceholderText(tr("Filter names"));
    Filter->setClearButtonEnabled(true);
    Kinds->setObjectName("storageSegmentKind");
    Kinds->addItem(tr("All types"), -1);
    for (Kind kind : { Kind::Tables, Kind::Indexes, Kind::Lobs, Kind::Other })
        Kinds->addItem(kindName(kind), int(kind));
    List->setObjectName("storageSegmentList");
    List->setRootIsDecorated(false);
    List->setUniformRowHeights(true);
    List->setHeaderLabels({ tr("Owner / segment"), tr("Type"), tr("Size"), tr("Relative size") });
    List->headerItem()->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
    List->setItemDelegateForColumn(3, new Bar(List));
    List->header()->setStretchLastSection(true);
    Foot->setObjectName("storageSegmentFoot");
    Foot->setWordWrap(true);

    QHBoxLayout *top = new QHBoxLayout;
    top->setContentsMargins(10, 8, 10, 4);
    top->addWidget(Title);
    top->addStretch(1);
    top->addWidget(Filter);
    top->addWidget(Kinds);
    QVBoxLayout *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addLayout(top);
    all->addWidget(List, 1);
    QHBoxLayout *foot = new QHBoxLayout;
    foot->setContentsMargins(10, 6, 10, 8);
    foot->addWidget(Foot);
    all->addLayout(foot);
    connect(Filter, &QLineEdit::textChanged, this, [this]() { fill(); });
    connect(Kinds, &QComboBox::currentIndexChanged, this, [this]() { fill(); });
}

void toStorageSegments::setPicture(const Picture &picture)
{
    Shown = picture;
    fill();
}

int toStorageSegments::shown() const
{
    return List->topLevelItemCount();
}

QString toStorageSegments::footer() const
{
    return Foot->text();
}

void toStorageSegments::fill()
{
    List->clear();
    if (!Shown.segmentsKnown)
    {
        Foot->setText(Shown.segmentsSaid.isEmpty() ? tr("The segments of this tablespace were not read.") : Shown.segmentsSaid);
        return;
    }
    const QString wanted = Filter->text().trimmed();
    const int kind = Kinds->currentData().toInt();
    const qint64 largest = Shown.segments.isEmpty() ? 0 : Shown.segments.first().bytes;
    for (const Segment &segment : std::as_const(Shown.segments))
    {
        QString name = segment.owner + "." + segment.name;
        if (!segment.partition.isEmpty())
            name += " (" + segment.partition + ")";
        if (!wanted.isEmpty() && !name.contains(wanted, Qt::CaseInsensitive))
            continue;
        const Kind is = kindOf(segment.type);
        if (kind >= 0 && int(is) != kind)
            continue;
        QString type = segment.type.toLower();
        if (!type.isEmpty())
            type[0] = type[0].toUpper();
        QTreeWidgetItem *row = new QTreeWidgetItem(List, { name, type, bytesText(segment.bytes), QString() });
        row->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
        row->setData(3, Role, largest > 0 ? double(segment.bytes) / largest : 0.0);
        row->setData(3, ColorRole, kindColor(is, palette()));
        row->setToolTip(0, name);
    }
    for (int column = 0; column < 3; ++column)
        List->resizeColumnToContents(column);
    List->setColumnWidth(0, qMin(List->columnWidth(0), 340));
    // the scope, said: the list is of the tablespace whatever file is chosen, and is the top of it only
    // (a filter looks through the largest that were read, not through every segment: said, so that
    // "none" is not taken for "there is none")
    const bool narrowed = !wanted.isEmpty() || kind >= 0;
    const QString count = narrowed ? (Shown.segmentCount >= 0
                                      ? tr("%1 of the %2 largest match; %3 segments in all").arg(QLocale().toString(shown()), QLocale().toString(Shown.segments.size()),
                                                                                                    QLocale().toString(Shown.segmentCount))
                                      : tr("%1 of the %2 largest match").arg(QLocale().toString(shown()), QLocale().toString(Shown.segments.size())))
                          : Shown.segmentCount >= 0 ? tr("%1 of %2 shown").arg(QLocale().toString(shown()), QLocale().toString(Shown.segmentCount))
                          : tr("%1 shown").arg(QLocale().toString(shown()));
    Foot->setText(tr("Largest segments in %1 \xC2\xB7 %2").arg(Shown.tablespace, count));
}

// ---------------------------------------------------------------- the two layouts

toStorageAllocation::toStorageAllocation(Layout layout, QWidget *parent)
    : QWidget(parent)
    , Kind(layout)
    , Name(new QLabel(this))
    , Totals(new QLabel(this))
    , SaidLabel(new QLabel(this))
    , Body(new QWidget(this))
    , Balance(new toStorageBalance(layout == Flow ? toStorageBalance::Ring : toStorageBalance::Box, this))
    , FreeView(new toStorageFree(this))
    , Segments(new toStorageSegments(this))
{
    setObjectName(layout == Flow ? "storageAllocationFlow" : "storageAllocationClassic");
    QFont bold = font();
    bold.setBold(true);
    bold.setPointSizeF(bold.pointSizeF() * 1.1);
    Name->setFont(bold);
    Name->setObjectName("storageName");
    Totals->setObjectName("storageTotals");
    SaidLabel->setObjectName("storageSaid");
    SaidLabel->setAlignment(Qt::AlignCenter);
    SaidLabel->setWordWrap(true);
    SaidLabel->hide();

    QHBoxLayout *head = new QHBoxLayout;
    head->setContentsMargins(12, 8, 12, 6);
    head->addWidget(Name);
    head->addStretch(1);
    head->addWidget(Totals);

    QScrollArea *picture = new QScrollArea(this);
    picture->setObjectName("storageBalanceScroll");
    picture->setFrameShape(QFrame::NoFrame);
    picture->setWidgetResizable(true);
    picture->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);   // below its least width nothing is cut: it scrolls
    picture->setWidget(Balance);

    QVBoxLayout *body = new QVBoxLayout(Body);
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);
    if (layout == Classic)
    {
        // the segments beside the picture, the file under the picture
        QSplitter *across = new QSplitter(Qt::Horizontal, Body);
        across->setObjectName("storageSplitClassic");
        across->setChildrenCollapsible(false);
        QWidget *right = new QWidget(across);
        QVBoxLayout *down = new QVBoxLayout(right);
        down->setContentsMargins(0, 0, 0, 0);
        down->setSpacing(0);
        down->addLayout(head);
        down->addWidget(picture, 3);
        down->addWidget(FreeView, 2);
        across->addWidget(Segments);
        across->addWidget(right);
        across->setStretchFactor(0, 2);
        across->setStretchFactor(1, 3);
        across->setSizes({ 2000, 3200 });
        body->addWidget(across);
    }
    else
    {
        // the picture across, the segments and the file under it
        body->addLayout(head);
        body->addWidget(picture, 3);
        QSplitter *across = new QSplitter(Qt::Horizontal, Body);
        across->setObjectName("storageSplitFlow");
        across->setChildrenCollapsible(false);
        across->addWidget(Segments);
        across->addWidget(FreeView);
        across->setSizes({ 3000, 3000 });
        body->addWidget(across, 4);
    }

    QVBoxLayout *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(SaidLabel, 1);
    all->addWidget(Body, 1);

    connect(Balance, &toStorageBalance::fileChosen, this, &toStorageAllocation::fileChosen);
    connect(Balance, &toStorageBalance::filePressed, this, &toStorageAllocation::filePressed);
    connect(FreeView, &toStorageFree::lastSegmentWanted, this, &toStorageAllocation::lastSegmentWanted);
    connect(FreeView, &toStorageFree::lastSegmentStopped, this, &toStorageAllocation::lastSegmentStopped);
}

QString toStorageAllocation::totals() const
{
    return Totals->text();
}

QString toStorageAllocation::said() const
{
    return Body->isHidden() ? SaidLabel->text() : QString();
}

void toStorageAllocation::setSaid(const QString &text)
{
    SaidLabel->setText(text);
    SaidLabel->setVisible(!text.isEmpty());
    Body->setVisible(text.isEmpty());
}

void toStorageAllocation::setPicture(const Picture &picture)
{
    Shown = picture;
    Name->setText(picture.tablespace);
    QStringList parts;
    if (picture.total > 0)
        parts << tr("%1 total").arg(bytesText(picture.total));
    if (picture.total > 0 && picture.free >= 0)
        parts << tr("%1 used").arg(bytesText(picture.total - picture.free)) << tr("%1 free").arg(bytesText(picture.free));
    else if (picture.temporary)
        parts << tr("temporary");
    else
        parts << tr("free space not known");
    Totals->setText(parts.join(QString::fromUtf8("  \xC2\xB7  ")));
    Balance->setPicture(picture);
    // every kind and every file of a usual tablespace in sight: a picture one row high says nothing
    if (QScrollArea *around = findChild<QScrollArea *>("storageBalanceScroll"))
        around->setMinimumHeight(qMin(Balance->sizeHint().height(), 12 * fontMetrics().lineSpacing() + 60));
    Segments->setPicture(picture);
    setSaid(QString());
}
