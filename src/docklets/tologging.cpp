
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
    , log(new QPlainTextEdit(this))
{
    setObjectName("Logging Docklet");

    log->setReadOnly(true);
    log->setMaximumBlockCount(toLog::Limit);
    log->setLineWrapMode(QPlainTextEdit::NoWrap);
    log->setFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString()));
    log->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::MinimumExpanding);
    // what was logged before the docklet was opened, then what follows;
    // the lines come from any thread, and are added in this one
    log->setPlainText(toLog::instance().lines().join(QLatin1Char('\n')));
    connect(&toLog::instance(), &toLog::lineAdded, log, &QPlainTextEdit::appendPlainText, Qt::QueuedConnection);
    setFocusProxy(log);
    // A log reads best in a wide, low window: this docklet may also sit
    // under the tools, where it has no tab on a side bar (View, Logging)
    setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);

    QWidget *w = new QWidget(this);
    QVBoxLayout *l = new QVBoxLayout();
    l->setSpacing(0);
    l->setContentsMargins(0, 0, 0, 0);
    // The debugger's log is off unless wanted: the switch takes effect at
    // once and is remembered
    QCheckBox *debugger = new QCheckBox(tr("Log the PL/SQL debugger"), w);
    debugger->setObjectName(QStringLiteral("debuggerLog"));
    debugger->setToolTip(tr("Records every request, reply and change of state of the PL/SQL debugger here, with the time and the thread. "
                            "File, Save writes the log to a file for a bug report."));
    debugger->setChecked(toDebugLog::enabled());
    connect(debugger, &QCheckBox::toggled, this, [](bool on) {
        toDebugLog::setEnabled(on);
        QSettings().setValue(QStringLiteral("Debugger/Log"), on);
    });
    // the debugger's Log tab has the same switch
    connect(this, &QDockWidget::visibilityChanged, debugger, [debugger](bool shown) {
        if (shown && debugger->isChecked() != toDebugLog::enabled())
        {
            const QSignalBlocker quiet(debugger);
            debugger->setChecked(toDebugLog::enabled());
        }
    });
    l->addWidget(debugger);
    l->addWidget(log);
    w->setLayout(l);
    setWidget(w);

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
