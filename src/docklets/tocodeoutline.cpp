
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

#include "docklets/tocodeoutline.h"
#include "docklets/tooutlinewalk.h"
#include "core/toeditwidget.h"
#include "core/toicons.h"
#include "core/utils.h"
#include "editor/tosqltext.h"
#include "editor/toworksheettext.h"
#include "parsing/tsqlparse.h"

#include <QtCore/QTimerEvent>
#include <QtWidgets/QApplication>
#include <QtCore/QRegularExpression>
#include <QtWidgets/QLabel>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QVBoxLayout>
#include <QtWidgets/QTabWidget>

REGISTER_VIEW("Outline", toCodeOutline);

toCodeOutline::toCodeOutline(QWidget *parent,
                             toWFlags flags)
    : toDocklet(tr("Outline"), parent, flags)
    , m_firstLine(0)
    , m_timerID(-1)
{
    setObjectName("Code Outline");

    TabWidget = new QTabWidget(this);

    procedures = new QListWidget();
    TabWidget->addTab(procedures, tr("Procedures"));

    functions = new QListWidget();
    TabWidget->addTab(functions, tr("Functions"));

    cursors = new QListWidget();
    TabWidget->addTab(cursors, tr("Cursors"));

    types = new QListWidget();
    TabWidget->addTab(types, tr("Types"));

    exceptions = new QListWidget();
    TabWidget->addTab(exceptions, tr("Exceptions"));

    for (QListWidget *list : { procedures, functions, cursors, types, exceptions })
        connect(list, &QListWidget::itemActivated, this, &toCodeOutline::gotoEntry);

    Incomplete = new QLabel(this);
    Incomplete->setWordWrap(true);
    Incomplete->setMargin(4);
    Incomplete->hide();

    QWidget *content = new QWidget(this);
    QVBoxLayout *layout = new QVBoxLayout(content);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(TabWidget);
    layout->addWidget(Incomplete);

    setFocusProxy(TabWidget);
    setWidget(content);

    m_timerID = startTimer(1000);
}

void toCodeOutline::timerEvent(QTimerEvent *e)
{
    if (m_timerID != e->timerId())
    {
        toDocklet::timerEvent(e);
        return;
    }

    if (!isVisible() && !(m_standIn && m_standIn->isVisible()))
        return;

    // While the focus is elsewhere, for one in this panel, the lists stay as they are
    toEditWidget *edit = toEditWidget::findEdit(QApplication::focusWidget());
    QWidget *editor = dynamic_cast<QWidget*>(edit);
    if (!editor)
        return;

    QString text;
    int firstLine = 0;
    if (toWorksheetText *worksheet = qobject_cast<toWorksheetText*>(editor))
    {
        const toSyntaxAnalyzer::statement statement = worksheet->currentStatement();
        // its statements are being found: the outline stays until they are
        if (statement.pending)
            return;
        text = statement.sql;
        firstLine = statement.lineFrom;
    }
    else
        text = edit->editText();

    if (editor == m_editor && firstLine == m_firstLine && text == m_lastText)
        return;

    m_editor = editor;
    m_firstLine = firstLine;
    m_lastText = text;

    QList<toOutlineEntry> entries;
    QString syntaxError;
    try
    {
        std::unique_ptr<SQLParser::Statement> statement = SQLParser::parseStatement("OracleTolerant", text, "");
        entries = toOutlineWalk(*statement);
        syntaxError = statement->syntaxError();
    }
    catch (SQLParser::ParseException const &)
    {
        // No parser for this text; keep what was listed
        return;
    }

    for (QListWidget *list : { procedures, functions, cursors, types, exceptions })
        list->clear();

    for (const toOutlineEntry &entry : std::as_const(entries))
    {
        QListWidget *list = nullptr;
        switch (entry.kind)
        {
            case toOutlineEntry::Procedure:
                list = procedures;
                break;
            case toOutlineEntry::Function:
                list = functions;
                break;
            case toOutlineEntry::Cursor:
                list = cursors;
                break;
            case toOutlineEntry::Type:
                list = types;
                break;
            case toOutlineEntry::Exception:
                list = exceptions;
                break;
        }
        const int line = firstLine + entry.line - 1;
        QListWidgetItem *item = new QListWidgetItem(entry.name, list);
        item->setData(Qt::UserRole, line);
        item->setToolTip(tr("Line %1").arg(line + 1));
    }

    if (syntaxError.isEmpty())
        Incomplete->hide();
    else
    {
        // The parser reports "line N:column message"; N counts within the parsed text
        static const QRegularExpression where("^line (\\d+):");
        const QRegularExpressionMatch match = where.match(syntaxError);
        const QString line = match.hasMatch() ? QString::number(firstLine + match.captured(1).toInt()) : QString("?");
        Incomplete->setText(tr("Syntax not understood at line %1. Entries may be missing.").arg(line));
        Incomplete->setToolTip(syntaxError);
        Incomplete->show();
    }

    // Show a list that has something in it
    if (qobject_cast<QListWidget*>(TabWidget->currentWidget())->count() == 0)
        for (QListWidget *list : { procedures, functions, cursors, types, exceptions })
            if (list->count())
            {
                TabWidget->setCurrentWidget(list);
                break;
            }
}

void toCodeOutline::gotoEntry(QListWidgetItem *item)
{
    toSqlText *editor = qobject_cast<toSqlText*>(m_editor.data());
    if (!editor)
        return;

    const int line = item->data(Qt::UserRole).toInt();
    editor->setCursorPosition(line, 0);
    editor->ensureLineVisible(line);
    editor->setFocus(Qt::OtherFocusReason);
}

QIcon toCodeOutline::icon() const
{
    return toIcons::icon("outline");
}

QString toCodeOutline::name() const
{
    return tr("Outline");
}
