// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "tools/toresultflow.h"

#include "tools/toresulttableview.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QPainterPath>
#include <QPointer>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <optional>
#include <utility>

namespace
{
constexpr int PageSize = 6;

// Only materialized scalars. In particular, never ask a LOB for a display
// value or convert a binary cell to text just to draw the chart.
QString scalar(const QVariant &value)
{
    if (value.isNull() || value.typeId() == QMetaType::QByteArray || value.typeId() >= QMetaType::User)
        return {};
    return value.toString().left(128).simplified();
}

std::optional<double> number(const QVariant &value)
{
    if (value.isNull() || value.typeId() == QMetaType::QByteArray || value.typeId() == QMetaType::Bool
        || value.typeId() >= QMetaType::User)
        return {};
    bool ok = false;
    const double n = value.toDouble(&ok);
    if (ok && std::isfinite(n))
        return n;
    return {};
}

QString formatted(double n)
{
    const double a = std::abs(n);
    if (a >= 1e9 || (a > 0 && a < 0.01))
        return QLocale().toString(n, 'g', 5);
    return QLocale().toString(n, 'f', std::trunc(n) == n ? 0 : 2);
}

struct Point
{
    QString label;
    std::optional<double> value;
};

class RibbonChart final : public QWidget
{
public:
    explicit RibbonChart(QWidget *parent) : QWidget(parent)
    {
        setObjectName("flowChart");
        setMouseTracking(true);
    }

    void display(QList<Point> points)
    {
        m_points = std::move(points);
        m_highlight = -1;
        int count = 0;
        double sum = 0;
        for (const Point &p : std::as_const(m_points))
            if (p.value)
                ++count;
        for (const Point &p : std::as_const(m_points))
            if (p.value)
                sum += *p.value / count;
        m_average = count && std::isfinite(sum) ? std::optional<double>(sum) : std::nullopt;
        QStringList description;
        if (m_average && count == 1)
        {
            // one point is not a comparison: say the value, draw nothing
            for (const Point &p : std::as_const(m_points))
                if (p.value)
                    description << tr("One value on this page: %1 is %2.\nA chart compares two rows or more.").arg(p.label, formatted(*p.value));
            m_average = std::nullopt;
        }
        else if (m_average)
        {
            description << tr("Page average %1 across %2 numeric values").arg(formatted(sum)).arg(count);
            for (const Point &p : std::as_const(m_points))
                description << p.label + "  " + (p.value ? formatted(*p.value) : tr("No value"));
        }
        else
            description << (m_points.isEmpty() ? tr("Run a query to compare numeric values.") : tr("Choose a column with numeric values on this page."));
        setAccessibleName(description.join('\n'));
        update();
    }

protected:
    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int row = m_spacing > 0 ? int(std::floor((event->position().y() - m_top) / m_spacing)) : -1;
        if (row != m_highlight)
        {
            m_highlight = row;
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        m_highlight = -1;
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool dark = palette().color(QPalette::Window).lightness() < 128;
        const QColor ink(dark ? "#edf3fc" : "#122c42"), muted(dark ? "#a0b6cf" : "#4a6479");
        const QColor gold(dark ? "#ffbd42" : "#995300"), teal(dark ? "#4be3cc" : "#00796d"), blue(dark ? "#79adff" : "#3164bc");
        const QColor base(dark ? "#081422" : "#f8fbff");
        painter.fillRect(rect(), base);
        painter.setPen(ink);
        if (!m_average)
        {
            painter.drawText(rect().adjusted(10, 0, -10, 0), Qt::AlignCenter | Qt::TextWordWrap, accessibleName());
            return;
        }
        const qreal em = fontMetrics().height();
        const bool narrow = width() < 32 * em;
        const qreal w = width(), h = height();
        const qreal step = qMin(3.25 * em, (h - (narrow ? 2 * em : 0)) / m_points.size());
        if (step < em)
        {
            painter.drawText(rect(), Qt::AlignCenter, tr("Expand the results pane to see the chart."));
            return;
        }
        const qreal top = (h - step * m_points.size() - (narrow ? 2 * em : 0)) / 2;
        m_top = top;
        m_spacing = step;
        QFont body = font();
        if (step >= 1.9 * em && !narrow)
        {
            body.setPixelSize(qRound(em * 0.99));
            painter.setFont(body);
        }
        const qreal start = w * 0.395, end = w * 0.79, span = end - start, center = h / 2;
        const auto draw = [&](qreal x, qreal y, qreal width, const QString &text, Qt::Alignment align, QColor color) {
            painter.setPen(color);
            painter.drawText(QRectF(x, y - em, width, 2*em), align | Qt::AlignVCenter,
                             painter.fontMetrics().elidedText(text, Qt::ElideRight, qMax(0, int(width))));
        };
        const auto dot = [&](QPointF point, QColor color, qreal radius, bool hollow) {
            QRadialGradient halo(point, radius * 3);
            QColor glow = color;
            glow.setAlpha(dark ? 105 : 65);
            halo.setColorAt(0, glow);
            glow.setAlpha(0);
            halo.setColorAt(1, glow);
            painter.setPen(Qt::NoPen);
            painter.setBrush(halo);
            painter.drawEllipse(point, radius * 3, radius * 3);
            painter.setPen(QPen(color, 2));
            painter.setBrush(hollow ? base : color.lighter(110));
            painter.drawEllipse(point, radius, radius);
        };
        const double average = *m_average;
        const double reference = std::abs(average);
        for (int i = 0; i < m_points.size(); ++i)
        {
            const Point &p = m_points.at(i);
            const qreal y = top + step * (i + 0.5);
            const double value = p.value.value_or(average);
            const double change = reference ? (value - average) / reference : 0;
            const QColor color = i == m_highlight ? gold : value > average ? teal : value < average ? blue : muted;
            if (i == m_highlight)
            {
                QColor tint = gold;
                tint.setAlpha(22);
                painter.fillRect(QRectF(0, y - step / 2, narrow ? w : start, step), tint);
            }
            QString percent = QStringLiteral("—");
            if (p.value && reference && std::isfinite(change * 100))
                percent = (change > 0 ? QStringLiteral("+") : QString()) + QLocale().toString(change * 100, 'f', 0) + '%';
            const qreal left = narrow ? w * 0.38 : w * 0.14;
            const qreal right = narrow ? w * 0.73 : w * 0.265;
            draw(0.9 * em, y, left - em, p.label, Qt::AlignLeft, i == m_highlight ? gold : ink);
            draw(left, y, right - left, p.value ? formatted(value) : QStringLiteral("—"), Qt::AlignRight, ink);
            draw(right + 4, y, (narrow ? w - em : start - em) - right - 4, percent, Qt::AlignRight, p.value ? color : muted);
            if (narrow || !p.value)
                continue;

            // Each strand starts at its row and converges on the page mean.
            // The direction of the bend follows the sign of the deviation.
            const qreal bend = (value < average ? 1 : -1) * step * qMin(0.55, std::abs(change) * 1.2);
            QLinearGradient gradient(start, y, end, center);
            gradient.setColorAt(0, color);
            gradient.setColorAt(0.72, color);
            gradient.setColorAt(1, gold);
            painter.setBrush(Qt::NoBrush);
            for (int strand = -2; strand <= 2; ++strand)
            {
                const qreal delta = strand * step * 0.092;
                QPainterPath path(QPointF(start, y));
                path.cubicTo(start + span * 0.35, y + bend + delta, end - span * 0.32, center + (y - center) * 0.52 + delta, end, center);
                if (strand == 0)
                {
                    painter.setOpacity(dark ? 0.14 : 0.08);
                    painter.setPen(QPen(gradient, 7));
                    painter.drawPath(path);
                }
                painter.setOpacity(strand == 0 ? 1 : 0.63);
                painter.setPen(QPen(gradient, strand == 0 ? 2.7 : 1.4));
                painter.drawPath(path);
            }
            painter.setOpacity(1);
            dot({start, y}, color, em * 0.24, false);
        }
        if (narrow)
            draw(0, h - em, w, tr("Page average  %1").arg(formatted(average)), Qt::AlignHCenter, gold);
        else
        {
            dot({end, center}, gold, em * 0.50, true);
            draw(end + em, center - em * 0.8, w - end - 1.3 * em, tr("Page average"), Qt::AlignLeft, muted);
            QFont large = font();
            large.setBold(true);
            large.setPixelSize(int(em * 1.22));
            painter.setFont(large);
            draw(end + em, center + 0.75 * em, w - end - 1.3 * em, formatted(average), Qt::AlignLeft, gold);
        }
    }

private:
    int m_highlight = -1;
    qreal m_top = 0, m_spacing = 0;
    QList<Point> m_points;
    std::optional<double> m_average;
};

// A page is a bounded sample of the rows already in the grid. Changing
// columns or pages never calls fetchMore or takes ownership of the model.
class FlowPage final : public QWidget
{
public:
    FlowPage(QTabWidget *tabs, toResultTableView *grid)
        : QWidget(tabs), m_grid(grid)
    {
        setObjectName("worksheetFlow");
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *controls = new QHBoxLayout;
        controls->setContentsMargins(10, 5, 10, 5);
        controls->setSpacing(7);
        layout->addLayout(controls);
        m_previous = new QToolButton(this);
        m_next = new QToolButton(this);
        m_previous->setArrowType(Qt::LeftArrow);
        m_previous->setToolTip(tr("Previous rows"));
        m_next->setArrowType(Qt::RightArrow);
        m_next->setToolTip(tr("Next rows already in the grid"));
        m_previous->setAccessibleName(m_previous->toolTip());
        m_next->setAccessibleName(m_next->toolTip());
        m_next->setObjectName("flowNext");
        m_previous->setObjectName("flowPrevious");
        m_range = new QLabel(this);
        m_range->setObjectName("flowRange");
        m_range->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        controls->addWidget(m_previous);
        controls->addWidget(m_next);
        controls->addWidget(m_range, 2);
        for (auto *box : {m_label, m_value})
        {
            auto *caption = new QLabel(box == m_label ? tr("Label") : tr("Value"), this);
            caption->setBuddy(box);
            m_captions.append(caption);
            controls->addWidget(caption);
            controls->addWidget(box, 1);
            box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
            box->setMinimumContentsLength(2);
            box->setAccessibleName(caption->text());
            connect(box, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
        }
        m_label->setObjectName("flowLabel");
        m_value->setObjectName("flowValue");
        // a hairline between the choices and what is drawn
        auto *rule = new QFrame(this);
        rule->setFrameShape(QFrame::HLine);
        rule->setFrameShadow(QFrame::Plain);
        rule->setForegroundRole(QPalette::Mid);
        rule->setFixedHeight(1);
        layout->addWidget(rule);
        layout->addWidget(m_chart, 1);
        connect(m_previous, &QToolButton::clicked, this, [this] { m_first -= PageSize; refresh(); });
        connect(m_next, &QToolButton::clicked, this, [this] { m_first += PageSize; refresh(); });
        connect(grid, &toResultTableView::modelChanged, this, &FlowPage::bind);
        bind(grid->model());
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        for (auto *caption : std::as_const(m_captions))
            caption->setVisible(width() >= 32 * fontMetrics().height());
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        columns();
        refresh();
    }

private:
    void bind(toResultModel *model)
    {
        if (m_model)
            disconnect(m_model, nullptr, this, nullptr);
        m_model = model;
        m_first = 0;
        if (model)
        {
            connect(model, &QAbstractItemModel::rowsInserted, this, [this] {
                if (isVisible() && !m_value->count())
                    columns();
                refresh();
            });
            connect(model, &QAbstractItemModel::layoutChanged, this, [this] { refresh(); });
            connect(model, &QAbstractItemModel::dataChanged, this, [this] { refresh(); });
            connect(model, &QAbstractItemModel::modelReset, this, [this] { columns(); refresh(); });
        }
        columns();
        refresh();
    }

    void columns()
    {
        const QSignalBlocker labelGuard(m_label), valueGuard(m_value);
        const QString previousLabel = m_label->currentIndex() < 0 ? QString() : m_label->currentText();
        const QString previousValue = m_value->currentIndex() < 0 ? QString() : m_value->currentText();
        const bool hadLabel = m_label->currentIndex() >= 0;
        m_label->clear();
        m_value->clear();
        if (!isVisible() || !m_model || !m_grid || !m_model->rowCount())
            return;
        m_label->addItem(tr("Row number"), 0);
        // Value offers the columns that hold numbers only; a column is one
        // when every value read so far that is not null is a number
        QStringList headers;
        int label = 0, labelNames = 0;
        const int judged = qMin(m_model->rowCount(), 60);
        for (int col = 1; col < m_model->columnCount(); ++col)
        {
            if (m_grid->isColumnHidden(col))
                continue;
            const QString name = m_model->headerData(col, Qt::Horizontal, Qt::DisplayRole).toString();
            headers << name;
            int numbers = 0, others = 0;
            QSet<QString> different;
            for (int row = 0; row < judged; ++row)
            {
                const QVariant v = m_model->data(m_model->index(row, col), Qt::UserRole);
                if (v.isNull())
                    continue;
                if (number(v))
                    ++numbers;
                else if (!scalar(v).isEmpty())
                {
                    ++others;
                    different.insert(scalar(v));
                }
            }
            m_label->addItem(name, col);
            if (numbers && !others)
                m_value->addItem(name, col);
            // the label: the text column that tells the rows apart best, the first of equals
            else if (others && different.size() > labelNames)
            {
                label = col;
                labelNames = different.size();
            }
        }
        // a choice made by hand stays while the result has the same columns;
        // another query starts from the first text and the first number
        const bool same = headers == m_headers;
        m_headers = headers;
        const int key = same && hadLabel ? m_label->findText(previousLabel) : -1;
        const int measure = same ? m_value->findText(previousValue) : -1;
        m_label->setCurrentIndex(key >= 0 ? key : m_label->findData(label));
        m_value->setCurrentIndex(measure >= 0 ? measure : (m_value->count() ? 0 : -1));
        m_value->setPlaceholderText(m_value->count() ? tr("Choose a column") : tr("No column of numbers"));
    }

    void refresh()
    {
        if (!isVisible())
            return;
        const int rows = m_model ? m_model->rowCount() : 0;
        m_first = qBound(0, m_first, qMax(0, (rows - 1) / PageSize * PageSize));
        const int end = m_first + qMin(PageSize, rows - m_first);
        m_range->setText(rows ? tr("Rows %1–%2 of %3 loaded").arg(m_first + 1).arg(end).arg(rows) : tr("No rows loaded"));
        m_previous->setEnabled(m_first > 0);
        m_next->setEnabled(end < rows);
        const int key = m_label->currentData().toInt();
        const int measure = m_value->currentData().toInt();
        QList<Point> points;
        for (int row = m_first; row < end; ++row)
        {
            const QString name = key ? scalar(m_model->data(m_model->index(row, key), Qt::UserRole)) : QString();
            const auto value = measure ? number(m_model->data(m_model->index(row, measure), Qt::UserRole)) : std::nullopt;
            points.append({name.isEmpty() ? tr("Row %1").arg(row + 1) : name, value});
        }
        m_chart->display(std::move(points));
    }

    QPointer<toResultTableView> m_grid;
    QPointer<toResultModel> m_model;
    QToolButton *m_previous, *m_next;
    QStringList m_headers;
    QLabel *m_range;
    QList<QLabel *> m_captions;
    QComboBox *m_label = new QComboBox(this);
    QComboBox *m_value = new QComboBox(this);
    RibbonChart *m_chart = new RibbonChart(this);
    int m_first = 0;
};

// The chart of the rows is a page beside the grid in every look; what a
// user can do does not depend on the look.
class FlowTab final : public QObject
{
public:
    FlowTab(QTabWidget *tabs, toResultTableView *grid)
        : QObject(tabs)
    {
        auto *page = new FlowPage(tabs, grid);
        tabs->insertTab(tabs->indexOf(grid) + 1, page, tr("Chart"));
    }
};
}

void toResultFlow::attach(QTabWidget *tabs, toResultTableView *grid)
{
    new FlowTab(tabs, grid);
}
