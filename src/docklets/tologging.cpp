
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
// Copyright (C) 2026 Mark Williams

#include "docklets/tologging.h"
#include "core/tolog.h"
#include "core/toicons.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"
#include "widgets/tosearchreplace.h"
#include "debugger/todebuglog.h"
#include "widgets/tologpane.h"

#include <QtCore/QFile>
#include <QtCore/QTextStream>
#include <QtCore/QSettings>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QVBoxLayout>

REGISTER_VIEW("Logging", toLoggingDocklet);

toLoggingDocklet::toLoggingDocklet(QWidget *parent, toWFlags flags)
    : super(tr("Logging"), parent, flags)
    , toEditWidget()
    , log(nullptr)
{
    setObjectName("Logging Docklet");
    // A log reads best in a wide, low window: this docklet sits under the
    // tools, where it has no tab on a side bar (View, Logging)
    setAllowedAreas(Qt::BottomDockWidgetArea);
    toLogPane *pane = new toLogPane(this);
    log = pane->lines();
    setFocusProxy(log);
    setWidget(pane);

    FlagSet.Save = true;
    FlagSet.Copy = true;
    FlagSet.Search = true;
    FlagSet.SelectAll = true;
}

QIcon toLoggingDocklet::icon() const
{
    return toIcons::icon("logging");
}

QString toLoggingDocklet::name() const
{
    return tr("Logging");
}

void toLoggingDocklet::focusInEvent (QFocusEvent *e)
{
    super::focusInEvent(e);
    toEditWidget::gotFocus();
}

void toLoggingDocklet::focusOutEvent (QFocusEvent *e)
{
    super::focusOutEvent(e);
    toEditWidget::lostFocus();
}

bool toLoggingDocklet::editSave(bool)
{
    const QString file = Utils::toSaveFilename(QStringLiteral("tora-log.txt"), QStringLiteral("*.txt"), this);
    if (file.isEmpty())
        return false;
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate))
    {
        Utils::toStatusMessage(tr("Could not write %1: %2").arg(file, out.errorString()));
        return false;
    }
    QTextStream(&out) << log->toPlainText() << '\n';
    return true;
}

QString toLoggingDocklet::editText()
{
    return log->toPlainText();
}

void toLoggingDocklet::editCopy()
{
    log->copy();
}

void toLoggingDocklet::editSelectAll()
{
    log->selectAll();
}

bool toLoggingDocklet::handleSearching(QString const& search, QString const& replace, Search::SearchFlags flags)
{
    QTextDocument::FindFlags f;
    if (flags & Search::WholeWords)
        f |= QTextDocument::FindWholeWords;
    if (flags & Search::CaseSensitive)
        f |= QTextDocument::FindCaseSensitively;
    return log->find(search, f);
}
