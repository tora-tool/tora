// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.


#include "core/toeditortheme.h"
#include "debugger/todebugcalldialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QtCore/QSettings>

namespace
{
enum Column
{
    ColumnName,
    ColumnMode,
    ColumnType,
    ColumnValue,
    ColumnDefault,
    ColumnCount
};

QString typeText(const toDebugArgument &argument)
{
    if (!argument.typeName.isEmpty())
    {
        QString type = argument.typeName;
        if (!argument.typeSubname.isEmpty())
            type += QLatin1Char('.') + argument.typeSubname;
        return type;
    }
    return argument.plsType.isEmpty() ? argument.dataType : argument.plsType;
}

QString hintFor(const toDebugArgument &argument)
{
    const QString type = argument.dataType.toUpper();
    if (type == QLatin1String("DATE"))
        return toDebugCallDialog::tr("YYYY-MM-DD HH24:MI:SS");
    if (type.startsWith(QLatin1String("TIMESTAMP")))
        return type.contains(QLatin1String(" TIME ZONE")) && !type.contains(QLatin1String("LOCAL")) ? toDebugCallDialog::tr("YYYY-MM-DD HH24:MI:SS.FF +HH:MI")
                                                                                                      : toDebugCallDialog::tr("YYYY-MM-DD HH24:MI:SS.FF");
    if (type.contains(QLatin1String("BOOLEAN")))
        return toDebugCallDialog::tr("TRUE or FALSE");
    if (type == QLatin1String("RAW") || type == QLatin1String("LONG RAW") || type == QLatin1String("BLOB"))
        return toDebugCallDialog::tr("hexadecimal");
    return QString();
}
}

QString toDebugCallDialog::routineText(const toDebugRoutine &routine)
{
    QString text = routine.owner + QLatin1Char('.');
    if (!routine.package.isEmpty())
        text += routine.package + QLatin1Char('.');
    return text + routine.name;
}

toDebugCallDialog::toDebugCallDialog(const QList<toDebugRoutine> &routines, QWidget *parent)
    : QDialog(parent)
    , m_routines(routines)
{
    setObjectName(QStringLiteral("debugCallDialog"));
    setWindowTitle(tr("Debug %1").arg(routines.isEmpty() ? QString() : routineText(routines.first())));
    auto *layout = new QVBoxLayout(this);

    // The routine named in the dialog too, not only in its title bar
    auto *called = new QLabel(tr("Parameters of <b>%1</b>").arg((routines.isEmpty() ? QString() : routineText(routines.first())).toHtmlEscaped()), this);
    called->setObjectName(QStringLiteral("debugCallRoutine"));
    layout->addWidget(called);

    m_overloads = new QComboBox(this);
    m_overloads->setObjectName(QStringLiteral("debugCallOverload"));
    for (int i = 0; i < m_routines.size(); ++i)
    {
        QStringList parameters;
        for (const toDebugArgument &argument : std::as_const(m_routines.at(i).arguments))
            if (argument.position > 0 && !argument.name.isEmpty())
                parameters.append(argument.name + QLatin1Char(' ') + typeText(argument));
        m_overloads->addItem(tr("Overload %1: (%2)").arg(i + 1).arg(parameters.join(QStringLiteral(", "))));
    }
    m_overloads->setVisible(m_routines.size() > 1);
    layout->addWidget(m_overloads);
    connect(m_overloads, &QComboBox::activated, this, &toDebugCallDialog::showOverload);

    auto *splitter = new QSplitter(Qt::Vertical, this);
    layout->addWidget(splitter, 1);

    m_grid = new QTableWidget(0, ColumnCount, splitter);
    m_grid->setObjectName(QStringLiteral("debugCallParameters"));
    m_grid->setHorizontalHeaderLabels({tr("Parameter"), tr("Mode"), tr("Type"), tr("Value"), tr("Default")});
    m_grid->horizontalHeader()->setSectionResizeMode(ColumnValue, QHeaderView::Stretch);
    m_grid->verticalHeader()->hide();
    m_grid->setToolTip(tr("An empty value is NULL. A parameter with a default may be left to it: it is then not passed."));
    connect(m_grid, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item) {
        if (!m_remaking && item->column() == ColumnDefault)
            remake();
    });

    auto *blockArea = new QWidget(splitter);
    auto *blockLayout = new QVBoxLayout(blockArea);
    blockLayout->setContentsMargins(0, 0, 0, 0);
    m_blockNote = new QLabel(blockArea);
    m_blockNote->setWordWrap(true);
    blockLayout->addWidget(m_blockNote);
    m_block = new QPlainTextEdit(blockArea);
    m_block->setObjectName(QStringLiteral("debugCallBlock"));
    m_block->setFont(toEditorTheme::fixedFont());
    m_block->setLineWrapMode(QPlainTextEdit::NoWrap);
    connect(m_block, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_remaking)
        {
            m_blockChanged = true;
            m_blockNote->setText(tr("The block as you changed it is run. The values in the grid go to its bind variables."));
        }
    });
    blockLayout->addWidget(m_block, 1);
    auto *remakeButton = new QPushButton(tr("Make the Block Again"), blockArea);
    remakeButton->setObjectName(QStringLiteral("debugCallRemake"));
    remakeButton->setToolTip(tr("Replace the block with the one made from the routine's parameters"));
    connect(remakeButton, &QPushButton::clicked, this, [this] {
        m_blockChanged = false;
        remake();
    });
    blockLayout->addWidget(remakeButton, 0, Qt::AlignLeft);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Debug"));
    connect(buttons, &QDialogButtonBox::accepted, this, &toDebugCallDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &toDebugCallDialog::reject);
    layout->addWidget(buttons);

    // The overload used last, if there are several
    QSettings settings;
    const int last = settings.value(QStringLiteral("Debugger/Calls/%1/overload").arg(routineText(m_routines.value(0)))).toInt();
    showOverload(last >= 0 && last < m_routines.size() ? last : 0);
    m_overloads->setCurrentIndex(m_overload);
    resize(720, 560);
}

const toDebugRoutine &toDebugCallDialog::routine() const
{
    return m_routines.at(m_overload);
}

QString toDebugCallDialog::settingsGroup() const
{
    return QStringLiteral("Debugger/Calls/%1/%2").arg(routineText(routine())).arg(m_overload);
}

void toDebugCallDialog::showOverload(int index)
{
    if (m_routines.isEmpty())
        return;
    m_overload = index;
    QSettings settings;
    settings.beginGroup(settingsGroup());
    m_remaking = true;
    m_grid->setRowCount(0);
    for (const toDebugArgument &argument : std::as_const(routine().arguments))
    {
        if (argument.position == 0 || argument.name.isEmpty())
            continue;
        const int row = m_grid->rowCount();
        m_grid->insertRow(row);
        auto fixed = [](const QString &text) {
            auto *item = new QTableWidgetItem(text);
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            return item;
        };
        QTableWidgetItem *name = fixed(argument.name);
        name->setData(Qt::UserRole, argument.position);
        m_grid->setItem(row, ColumnName, name);
        m_grid->setItem(row, ColumnMode, fixed(argument.inOut));
        m_grid->setItem(row, ColumnType, fixed(typeText(argument)));
        const toDebugPassing passing = toDebugPassingOf(argument);
        const bool given = argument.inOut != QLatin1String("OUT") && !passing.fromText.isEmpty();
        auto *value = new QTableWidgetItem;
        if (given)
        {
            value->setText(settings.value(QStringLiteral("value/") + argument.name).toString());
            value->setToolTip(hintFor(argument));
        }
        else
        {
            value->setFlags(value->flags() & ~Qt::ItemIsEditable);
            value->setText(argument.inOut == QLatin1String("OUT") ? tr("(given back)") : tr("(set in the block)"));
            value->setForeground(palette().color(QPalette::Disabled, QPalette::Text));
        }
        m_grid->setItem(row, ColumnValue, value);
        auto *useDefault = new QTableWidgetItem;
        if (argument.defaulted)
        {
            useDefault->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
            useDefault->setCheckState(settings.value(QStringLiteral("default/") + argument.name, true).toBool() ? Qt::Checked : Qt::Unchecked);
            useDefault->setToolTip(tr("Leave the parameter to its default: it is not passed"));
        }
        else
            useDefault->setFlags(Qt::ItemIsEnabled);
        m_grid->setItem(row, ColumnDefault, useDefault);
    }
    m_grid->resizeColumnsToContents();
    m_grid->horizontalHeader()->setSectionResizeMode(ColumnValue, QHeaderView::Stretch);
    const QString block = settings.value(QStringLiteral("block")).toString();
    m_remaking = false;
    if (!block.isEmpty())
    {
        m_remaking = true;
        m_block->setPlainText(block);
        m_remaking = false;
        m_blockChanged = true;
        m_blockNote->setText(tr("The block as you changed it last time. \"Make the Block Again\" makes it from the parameters."));
    }
    else
    {
        m_blockChanged = false;
        remake();
    }
}

QStringList toDebugCallDialog::omitted() const
{
    QStringList names;
    for (int row = 0; row < m_grid->rowCount(); ++row)
    {
        const QTableWidgetItem *useDefault = m_grid->item(row, ColumnDefault);
        if (useDefault && (useDefault->flags() & Qt::ItemIsUserCheckable) && useDefault->checkState() == Qt::Checked)
            names.append(m_grid->item(row, ColumnName)->text());
    }
    return names;
}

void toDebugCallDialog::remake()
{
    if (m_blockChanged || m_routines.isEmpty())
        return;
    m_remaking = true;
    m_block->setPlainText(toDebugCallBlock(routine(), omitted()));
    m_remaking = false;
    m_blockNote->setText(tr("The block that is run. You may change it: the values in the grid go to its bind variables."));
}

toDebugCall toDebugCallDialog::call() const
{
    toDebugCall call;
    call.text = m_block->toPlainText();
    const toDebugRoutine &called = routine();
    call.unit.owner = called.owner;
    call.unit.name = called.package.isEmpty() ? called.name : called.package;
    call.unit.type = called.package.isEmpty() ? QString() : QStringLiteral("PACKAGE BODY");
    const QStringList left = omitted();
    for (int row = 0; row < m_grid->rowCount(); ++row)
    {
        const QTableWidgetItem *value = m_grid->item(row, ColumnValue);
        if (!(value->flags() & Qt::ItemIsEditable) || left.contains(m_grid->item(row, ColumnName)->text()))
            continue;
        if (!value->text().isEmpty())
            call.values.insert(toDebugInBind(m_grid->item(row, ColumnName)->data(Qt::UserRole).toInt()), value->text());
    }
    return call;
}

QMap<QString, QString> toDebugCallDialog::resultNames() const
{
    QMap<QString, QString> names;
    if (m_routines.isEmpty())
        return names;
    for (const toDebugArgument &argument : std::as_const(routine().arguments))
    {
        if (argument.position == 0)
            names.insert(toDebugResultBind(), tr("return value"));
        else if (!argument.name.isEmpty())
            names.insert(toDebugOutBind(argument.position), argument.name);
    }
    return names;
}

void toDebugCallDialog::remember() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("Debugger/Calls/%1/overload").arg(routineText(routine())), m_overload);
    settings.beginGroup(settingsGroup());
    settings.remove(QString());
    for (int row = 0; row < m_grid->rowCount(); ++row)
    {
        const QString name = m_grid->item(row, ColumnName)->text();
        const QTableWidgetItem *value = m_grid->item(row, ColumnValue);
        if (value->flags() & Qt::ItemIsEditable)
            settings.setValue(QStringLiteral("value/") + name, value->text());
        const QTableWidgetItem *useDefault = m_grid->item(row, ColumnDefault);
        if (useDefault->flags() & Qt::ItemIsUserCheckable)
            settings.setValue(QStringLiteral("default/") + name, useDefault->checkState() == Qt::Checked);
    }
    if (m_blockChanged)
        settings.setValue(QStringLiteral("block"), m_block->toPlainText());
}

void toDebugCallDialog::accept()
{
    remember();
    QDialog::accept();
}
