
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
 * as published by the Free Software Foundation;  either version 2 of
 * the License, or (at your option) any later version.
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

#include "widgets/tosplash.h"


#include <QApplication>
#include <QtGui/QPixmap>
#include <QLabel>
#include <QScreen>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QtGui/QPalette>

toSplash::toSplash(QWidget *parent)
    : QWidget(parent)
{
//    setWindowFlags(Qt::WindowStaysOnTopHint);
    setObjectName("toSplash");

    QVBoxLayout *vbox = new QVBoxLayout;
    vbox->setSpacing(0);
    vbox->setContentsMargins(0, 0, 0, 0);
    setLayout(vbox);

    QPalette palette = this->palette();
    palette.setColor(backgroundRole(), Qt::white);
    setPalette(palette);

    QLabel *logo = new QLabel("Logo", this);
    vbox->addWidget(logo);
    logo->setPalette(palette);
    logo->setPixmap(QPixmap(QString::fromLatin1(":/icons/largelogo.xpm")));
    Label = new QLabel(tr("Loading plugins"), this);
    vbox->addWidget(Label);
    Label->setPalette(palette);
    Progress = new QProgressBar(this);
    vbox->addWidget(Progress);

    QRect d = QGuiApplication::primaryScreen()->availableGeometry();
    move(d.center() - frameGeometry().center()/2);
}

toSplash::~toSplash()
{
}
