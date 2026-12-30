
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "tools/tofilesize.h"

#include <QRadioButton>
#include <QDoubleSpinBox>
#include <QLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>

#include <stdio.h>

// the largest whole number of KB a double holds exactly, and that in MB
static const double MostKB = 9007199254740991.0, MostMB = 8796093022207.0;

void toFilesize::setup()
{
    QVBoxLayout *vlayout = new QVBoxLayout(this);
    vlayout->setContentsMargins(0, 0, 0, 0);
    setLayout(vlayout);

    QWidget *hcontainer = new QWidget(this);
    vlayout->addWidget(hcontainer);
    QHBoxLayout *layout = new QHBoxLayout(hcontainer);
    layout->setContentsMargins(8, 4, 8, 6);
    layout->setSpacing(10);
    hcontainer->setLayout(layout);
    vlayout->addWidget(hcontainer);

    Value = new QDoubleSpinBox(this);
    Value->setDecimals(0);
    Value->setSingleStep(1024);
    Value->setMaximum(MostMB);
    Value->setMinimum(1);
    Value->setValue(1024);
    layout->addWidget(Value);
    layout->setStretchFactor(Value, 100);

    MBSize = new QRadioButton(this);
    MBSize->setText(QString::fromLatin1("MB"));
    MBSize->setChecked(true);
    layout->addWidget(MBSize);
    layout->setStretchFactor(MBSize, 1);
    connect(MBSize, &QAbstractButton::toggled, this, &toFilesize::changeType);

    KBSize = new QRadioButton(this);
    KBSize->setText(QString::fromLatin1("KB"));
    KBSize->setChecked(false);
    layout->addWidget(KBSize);
    layout->setStretchFactor(KBSize, 1);
    connect(Value, &QDoubleSpinBox::valueChanged, this, &toFilesize::changedSize);
}

toFilesize::toFilesize(QWidget* parent, const char* name)
    : QGroupBox(parent)
{
    if (name)
        setObjectName(name);
    setup();
}

toFilesize::toFilesize(const QString &title, QWidget* parent, const char* name)
    : QGroupBox(parent)
{
    if (name)
        setObjectName(name);
    setup();
}

qint64 toFilesize::value(void)
{
    if (MBSize->isChecked())
        return qint64(Value->value()) * 1024;
    else
        return qint64(Value->value());
}

void toFilesize::changeType(bool)
{
    Value->setMaximum(MBSize->isChecked() ? MostMB : MostKB);
    // the same number is another size now
    emit valueChanged();
}

void toFilesize::setValue(qint64 sizeInKB)
{
    // (one change, not one of the unit and one of the number)
    const QSignalBlocker unit(MBSize);
    if (sizeInKB % 1024 == 0)
    {
        MBSize->setChecked(true);
        KBSize->setChecked(false);
        Value->setMaximum(MostMB);
        Value->setValue(double(sizeInKB / 1024));
    }
    else
    {
        MBSize->setChecked(false);
        KBSize->setChecked(true);
        Value->setMaximum(MostKB);
        Value->setValue(double(sizeInKB));
    }
}

QString toFilesize::sizeString(void)
{
    return QString::number(value()) + QLatin1String(" K");
}
