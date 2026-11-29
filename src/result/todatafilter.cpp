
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

#include "result/todatafilter.h"

#include <QtCore/QSettings>

#include <QtCore/QRegularExpression>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QVBoxLayout>

namespace
{
    // A name as SQL takes it: as it is if it is an ordinary one, in double quotes if not
    QString named(const QString &column)
    {
        static const QRegularExpression ordinary("^[A-Z][A-Z0-9_$#]*$");
        return ordinary.match(column).hasMatch() ? column : "\"" + QString(column).replace('"', "\"\"") + "\"";
    }

    QString literal(const QString &value, const QString &type)
    {
        const QString text = value.trimmed();
        static const QRegularExpression number("^[-+]?(\\d+\\.?\\d*|\\.\\d+)([eE][-+]?\\d+)?$");
        static const QRegularExpression isoDate("^\\d{4}-\\d{2}-\\d{2}$");
        static const QRegularExpression isoTime("^\\d{4}-\\d{2}-\\d{2}[ T]\\d{2}:\\d{2}(:\\d{2})?$");
        // already SQL: a text in quotes, a bind, a call, a keyword
        static const QRegularExpression sql("^('.*'|:\\w+|\\w+\\s*\\(.*\\)|(DATE|TIMESTAMP)\\s+'.*'|SYSDATE|SYSTIMESTAMP|NULL|USER)$",
                                            QRegularExpression::CaseInsensitiveOption);
        if (sql.match(text).hasMatch())
            return text;
        const QString kind = type.toUpper();
        const bool numeric = kind.startsWith("NUMBER") || kind.startsWith("FLOAT") || kind.startsWith("BINARY_") || kind.startsWith("INTEGER");
        const bool date = kind.startsWith("DATE") || kind.startsWith("TIMESTAMP");
        if ((numeric || kind.isEmpty()) && number.match(text).hasMatch())
            return text;
        if ((date || kind.isEmpty()) && isoDate.match(text).hasMatch())
            return "DATE '" + text + "'";
        if ((date || kind.isEmpty()) && isoTime.match(text).hasMatch())
            return "TIMESTAMP '" + QString(text).replace('T', ' ') + (text.count(':') == 1 ? ":00'" : "'");
        return "'" + QString(text).replace('\'', "''") + "'";
    }
}

QString toDataFilterDialog::condition(const QString &column, const QString &comparison, const QString &value, const QString &type)
{
    const QString name = named(column);
    if (comparison == "IS NULL" || comparison == "IS NOT NULL")
        return name + " " + comparison;
    if (comparison == "IN" || comparison == "NOT IN")
    {
        // the values separated by commas
        QStringList values;
        for (const QString &each : value.split(',', Qt::SkipEmptyParts))
            values << literal(each, type);
        return name + " " + comparison + " (" + values.join(", ") + ")";
    }
    if (comparison == "BETWEEN")
    {
        // two values, separated by "and" or a comma
        const QStringList ends = value.split(QRegularExpression("\\s+and\\s+|,", QRegularExpression::CaseInsensitiveOption), Qt::SkipEmptyParts);
        return name + " BETWEEN " + literal(ends.value(0), type) + " AND " + literal(ends.value(1), type);
    }
    if (comparison == "LIKE" || comparison == "NOT LIKE")
        // a pattern is a text, whatever the column
        return name + " " + comparison + " " + literal(value, "VARCHAR2");
    return name + " " + comparison + " " + literal(value, type);
}

toDataFilterDialog::toDataFilterDialog(const QString &table, const QStringList &columns, const QStringList &types, QWidget *parent)
    : QDialog(parent)
    , m_columns(columns)
    , m_types(types)
{
    m_table = table;
    setWindowTitle(tr("Sort and filter %1").arg(table));
    QVBoxLayout *layout = new QVBoxLayout(this);

    // A filter can be kept under a name for this table, and taken again
    QHBoxLayout *named = new QHBoxLayout;
    QLabel *nameLabel = new QLabel(tr("Filter &name:"), this);
    m_name = new QComboBox(this);
    m_name->setEditable(true);
    m_name->setInsertPolicy(QComboBox::NoInsert);
    m_name->setMinimumContentsLength(24);
    m_name->addItem(QString());
    m_name->addItems(savedNames(table));
    m_name->setToolTip(tr("Choose a filter kept for this table, or type a name: with OK the filter and the sorting are kept under it"));
    nameLabel->setBuddy(m_name);
    QPushButton *forgetName = new QPushButton(tr("&Delete"), this);
    forgetName->setToolTip(tr("Delete the filter kept under this name"));
    named->addWidget(nameLabel);
    named->addWidget(m_name);
    named->addWidget(forgetName);
    named->addStretch();
    layout->addLayout(named);
    connect(m_name, &QComboBox::activated, this, [this]()
    {
        QString where, orderBy;
        if (saved(m_table, m_name->currentText(), where, orderBy))
        {
            setCriteria(where);
            setOrder(orderBy);
        }
    });
    connect(forgetName, &QPushButton::clicked, this, [this]()
    {
        const QString name = m_name->currentText().trimmed();
        if (name.isEmpty())
            return;
        forget(m_table, name);
        const int at = m_name->findText(name);
        if (at > 0)
            m_name->removeItem(at);
        m_name->setCurrentIndex(0);
        m_name->clearEditText();
    });

    QTabWidget *tabs = new QTabWidget(this);
    layout->addWidget(tabs);

    // ---- Filter
    QWidget *filter = new QWidget(tabs);
    QVBoxLayout *filterLayout = new QVBoxLayout(filter);
    QHBoxLayout *line = new QHBoxLayout;
    m_column = new QComboBox(filter);
    m_column->setMinimumContentsLength(22);
    line->addWidget(new QLabel(tr("Column:"), filter));
    line->addWidget(m_column, 2);
    m_comparison = new QComboBox(filter);
    m_comparison->addItems({ "=", "<>", "<", "<=", ">", ">=", "LIKE", "NOT LIKE", "IN", "NOT IN", "BETWEEN", "IS NULL", "IS NOT NULL" });
    line->addWidget(m_comparison);
    m_value = new QLineEdit(filter);
    m_value->setPlaceholderText(tr("Value"));
    line->addWidget(m_value, 3);
    filterLayout->addLayout(line);

    QHBoxLayout *adders = new QHBoxLayout;
    QPushButton *addAnd = new QPushButton(tr("Add to filter (&AND)"), filter);
    QPushButton *addOr = new QPushButton(tr("Add to filter (&OR)"), filter);
    QPushButton *open = new QPushButton(tr("Add ("), filter);
    QPushButton *close = new QPushButton(tr("Add )"), filter);
    adders->addWidget(addAnd);
    adders->addWidget(addOr);
    adders->addStretch();
    adders->addWidget(open);
    adders->addWidget(close);
    filterLayout->addLayout(adders);

    filterLayout->addWidget(new QLabel(tr("The filter: what stands after WHERE. It can be written and changed by hand."), filter));
    m_where = new QPlainTextEdit(filter);
    m_where->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    filterLayout->addWidget(m_where, 1);
    tabs->addTab(filter, tr("&Filter"));

    // ---- Sort
    QWidget *sort = new QWidget(tabs);
    QGridLayout *sortLayout = new QGridLayout(sort);
    sortLayout->addWidget(new QLabel(tr("Columns"), sort), 0, 0);
    sortLayout->addWidget(new QLabel(tr("Sort by, in this order"), sort), 0, 2);
    m_available = new QListWidget(sort);
    m_sorted = new QListWidget(sort);
    sortLayout->addWidget(m_available, 1, 0);
    sortLayout->addWidget(m_sorted, 1, 2);
    QVBoxLayout *between = new QVBoxLayout;
    QPushButton *ascending = new QPushButton(tr("&Ascending  >"), sort);
    QPushButton *descending = new QPushButton(tr("&Descending  >"), sort);
    QPushButton *remove = new QPushButton(tr("<  &Remove"), sort);
    QPushButton *up = new QPushButton(tr("Move &up"), sort);
    QPushButton *down = new QPushButton(tr("Move do&wn"), sort);
    between->addStretch();
    for (QPushButton *button : { ascending, descending, remove, up, down })
        between->addWidget(button);
    between->addStretch();
    sortLayout->addLayout(between, 1, 1);
    tabs->addTab(sort, tr("&Sort"));

    // ---- under both
    QHBoxLayout *options = new QHBoxLayout;
    m_alphabetical = new QCheckBox(tr("Alphabeti&ze columns"), this);
    m_allTables = new QCheckBox(tr("Use for all &tables"), this);
    m_allTables->setToolTip(tr("Keep this filter and sort order for every table shown in this tab, not only for this one"));
    options->addWidget(m_alphabetical);
    options->addWidget(m_allTables);
    options->addStretch();
    layout->addLayout(options);
    QDialogButtonBox *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    QPushButton *clearSort = buttons->addButton(tr("Clear s&ort"), QDialogButtonBox::ResetRole);
    QPushButton *clearFilter = buttons->addButton(tr("&Clear filter"), QDialogButtonBox::ResetRole);
    layout->addWidget(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(clearSort, &QPushButton::clicked, m_sorted, &QListWidget::clear);
    connect(clearFilter, &QPushButton::clicked, m_where, &QPlainTextEdit::clear);
    connect(addAnd, &QPushButton::clicked, this, [this]() { addCondition("AND"); });
    connect(addOr, &QPushButton::clicked, this, [this]() { addCondition("OR"); });
    connect(m_value, &QLineEdit::returnPressed, this, [this]() { addCondition("AND"); });
    connect(open, &QPushButton::clicked, this, [this]()
    {
        const QString now = m_where->toPlainText().trimmed();
        m_where->setPlainText(now.isEmpty() ? QString("(") : now + "\nAND (");
    });
    connect(close, &QPushButton::clicked, this, [this]()
    {
        m_where->setPlainText(m_where->toPlainText().trimmed() + ")");
    });
    connect(m_comparison, &QComboBox::currentTextChanged, this, [this](const QString &comparison)
    {
        const bool none = comparison.startsWith("IS ");
        m_value->setEnabled(!none);
        m_value->setPlaceholderText(comparison.contains("IN") ? tr("Values, separated by commas") : comparison == "BETWEEN" ? tr("From and to, as: 10 and 20")
                                    : comparison.contains("LIKE") ? tr("Pattern, with % and _") : tr("Value"));
    });
    connect(m_alphabetical, &QCheckBox::toggled, this, &toDataFilterDialog::fillColumns);
    connect(ascending, &QPushButton::clicked, this, [this]() { addSort(false); });
    connect(descending, &QPushButton::clicked, this, [this]() { addSort(true); });
    connect(m_available, &QListWidget::itemDoubleClicked, this, [this]() { addSort(false); });
    connect(remove, &QPushButton::clicked, this, [this]() { delete m_sorted->currentItem(); });
    connect(m_sorted, &QListWidget::itemDoubleClicked, this, [this]() { delete m_sorted->currentItem(); });
    connect(up, &QPushButton::clicked, this, [this]()
    {
        const int row = m_sorted->currentRow();
        if (row > 0)
        {
            m_sorted->insertItem(row - 1, m_sorted->takeItem(row));
            m_sorted->setCurrentRow(row - 1);
        }
    });
    connect(down, &QPushButton::clicked, this, [this]()
    {
        const int row = m_sorted->currentRow();
        if (row >= 0 && row + 1 < m_sorted->count())
        {
            m_sorted->insertItem(row + 1, m_sorted->takeItem(row));
            m_sorted->setCurrentRow(row + 1);
        }
    });

    fillColumns();
    resize(640, 460);
    m_value->setFocus();
}

namespace
{
    // a name of a table or a filter as a key of the settings
    QString key(const QString &text)
    {
        return QString::fromLatin1(text.toUtf8().toPercentEncoding());
    }
}

QStringList toDataFilterDialog::savedNames(const QString &table)
{
    QSettings settings;
    settings.beginGroup("DataFilters/" + key(table));
    QStringList names;
    for (const QString &group : settings.childGroups())
        names << QString::fromUtf8(QByteArray::fromPercentEncoding(group.toLatin1()));
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool toDataFilterDialog::saved(const QString &table, const QString &name, QString &where, QString &orderBy)
{
    if (name.trimmed().isEmpty())
        return false;
    QSettings settings;
    settings.beginGroup("DataFilters/" + key(table) + "/" + key(name.trimmed()));
    if (!settings.contains("where"))
        return false;
    where = settings.value("where").toString();
    orderBy = settings.value("order").toString();
    return true;
}

void toDataFilterDialog::keep(const QString &table, const QString &name, const QString &where, const QString &orderBy)
{
    if (name.trimmed().isEmpty())
        return;
    QSettings settings;
    settings.beginGroup("DataFilters/" + key(table) + "/" + key(name.trimmed()));
    settings.setValue("where", where);
    settings.setValue("order", orderBy);
}

void toDataFilterDialog::forget(const QString &table, const QString &name)
{
    QSettings settings;
    settings.remove("DataFilters/" + key(table) + "/" + key(name.trimmed()));
}

// With a name in the field the filter is kept under it
void toDataFilterDialog::accept()
{
    const QString name = m_name->currentText().trimmed();
    if (!name.isEmpty() && (!criteria().isEmpty() || !order().isEmpty()))
        keep(m_table, name, criteria(), order());
    QDialog::accept();
}

void toDataFilterDialog::setColumns(const QStringList &columns, const QStringList &types)
{
    m_columns = columns;
    m_types = types;
    fillColumns();
}

void toDataFilterDialog::fillColumns()
{
    QStringList columns = m_columns;
    if (m_alphabetical->isChecked())
        columns.sort(Qt::CaseInsensitive);
    const QString was = m_column->currentText();
    m_column->clear();
    m_column->addItems(columns);
    if (!was.isEmpty())
        m_column->setCurrentText(was);
    m_available->clear();
    m_available->addItems(columns);
}

void toDataFilterDialog::addCondition(const QString &joiner)
{
    const QString column = m_column->currentText(), comparison = m_comparison->currentText();
    if (column.isEmpty() || (!comparison.startsWith("IS ") && m_value->text().trimmed().isEmpty()))
        return;
    const QString each = condition(column, comparison, m_value->text(), m_types.value(m_columns.indexOf(column)));
    const QString now = m_where->toPlainText().trimmed();
    // after an opening parenthesis the condition is the first of its group
    m_where->setPlainText(now.isEmpty() ? each : now.endsWith('(') ? now + each : now + "\n" + joiner + " " + each);
    m_value->clear();
    m_value->setFocus();
}

void toDataFilterDialog::addSort(bool descending)
{
    QListWidgetItem *item = m_available->currentItem();
    if (!item)
        return;
    const QString name = named(item->text());
    // a column is sorted by once: asked again, its direction is what changes
    for (int row = 0; row < m_sorted->count(); ++row)
        if (m_sorted->item(row)->text().section(' ', 0, 0) == name || m_sorted->item(row)->text() == name)
        {
            m_sorted->item(row)->setText(descending ? name + " DESC" : name);
            return;
        }
    m_sorted->addItem(descending ? name + " DESC" : name);
}

void toDataFilterDialog::setCriteria(const QString &where)
{
    m_where->setPlainText(where);
}

void toDataFilterDialog::setOrder(const QString &orderBy)
{
    m_sorted->clear();
    for (const QString &each : orderBy.split(',', Qt::SkipEmptyParts))
        m_sorted->addItem(each.simplified());
}

void toDataFilterDialog::setAllTables(bool all)
{
    m_allTables->setChecked(all);
}

QString toDataFilterDialog::criteria() const
{
    return m_where->toPlainText().simplified();
}

QString toDataFilterDialog::order() const
{
    QStringList parts;
    for (int row = 0; row < m_sorted->count(); ++row)
        parts << m_sorted->item(row)->text();
    return parts.join(", ");
}

bool toDataFilterDialog::allTables() const
{
    return m_allTables->isChecked();
}
