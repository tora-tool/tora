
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

#include "tools/tobrowserbasewidget.h"
#include "core/tosingletonimpl.h"

#include "core/toconnectiontraits.h"
#include "core/utils.h"
#include "result/toresulttabledata.h"
#include "result/tomvc.h"

#include <QApplication>

toBrowserBaseWidget::toBrowserBaseWidget(QWidget * parent)
    : QTabWidget(parent)
{
    setObjectName("toBrowserBaseWidget");

    connect(this, &QTabWidget::currentChanged,
            this, &toBrowserBaseWidget::tabWidget_currentChanged);
}

bool toBrowserBaseWidget::maybeSave()
{
    bool ret = true;
    for (const auto values = m_tabs.values(); const PRESULT &i : values)
    {
        toResultTableData * d = dynamic_cast<toResultTableData*>(i.first);
        if (d)
            ret &= d->maybeSave();
    }
    return ret;
}

void toBrowserBaseWidget::showOrBlank()
{
    bool blank = m_schema.isEmpty() || m_object.isEmpty();
    for (const auto values = m_tabs.values(); const PRESULT &i : values)
        if (const toResultTableData *data = dynamic_cast<toResultTableData*>(i.first))
            blank = blank && !data->hasPending();
    if (QWidget *page = currentWidget())
        if (page->isHidden() != blank)
            page->setVisible(!blank);
}

bool toBrowserBaseWidget::mayClose()
{
    for (const auto values = m_tabs.values(); const PRESULT &i : values)
        if (toResultTableData *data = dynamic_cast<toResultTableData*>(i.first))
            if (!data->mayClose())
                return false;
    return true;
}

int toBrowserBaseWidget::addTab(QWidget * page, const QString & label)
{
    // show must go *before* QTabWidget::addTab() to prevent
    // widgets glitches in the other tabs.
    page->setVisible(true);
    int pos = QTabWidget::addTab(page, label);

    toResult * r = dynamic_cast<toResult*>(page);
    toResult2 *r2 = toResult2::fromQWidget(page);

    Q_ASSERT_X(r || r2,
               "toBrowserBaseWidget::addTab",
               "new tab is neither toResult not toResult2 child");
    // Tab names key the refresh state. Keep names unique so loading a package
    // body cannot suppress its declaration.
    if (page->objectName().isEmpty() || m_tabs.contains(page->objectName()))
        qWarning("toBrowserBaseWidget::addTab: the tab \"%s\" of %s has no name of its own (\"%s\")",
                 qPrintable(label), qPrintable(objectName()), qPrintable(page->objectName()));
    m_tabs[page->objectName()] = PRESULT(r,r2);
    return pos;
}

bool toBrowserBaseWidget::changeParams(const QString & schema, const QString & object, const QString & type)
{
    // Note: "type" may be set when creating an object of a class and that value should
    //       be preserved even when empty value for "type" is given in changeParams.
    //       This also means that "type" cannot be reset to NULL here but that should
    //       never be required.
    if (m_schema != schema || m_object != object || (m_type != type && !type.isEmpty()))
    {
        if (!maybeSave())
            return false;
        m_schema = schema;
        m_object = object;
        if (!type.isEmpty())
            m_type   = type;
        updateData(currentWidget()->objectName());
    }
    showOrBlank();
    return true;
}

void toBrowserBaseWidget::changeConnection()
{
    // rows read on the connection that was left are not kept under the name of the next
    for (const auto values = m_tabs.values(); const PRESULT &i : values)
        if (toResultTableData *data = dynamic_cast<toResultTableData*>(i.first))
            data->clearData();

    m_schema = "";
    m_type   = "";
    m_object = "";

    m_cache.clear();
    m_tabs.clear();
    clear();
}

void toBrowserBaseWidget::tabWidget_currentChanged(int ix)
{
    // Re-read data from sql only when there is no cache for given
    // schema/object
    showOrBlank();
    if (m_schema.isEmpty() || m_object.isEmpty())
        return;

    Utils::toBusy busy;
    QString key(currentWidget()->objectName());

    if (m_cache.value(key) != asked(key))
        updateData(key);
}

QStringList toBrowserBaseWidget::asked(const QString & ix)
{
    toConnection &conn = toConnection::currentConnection(this);
    // stored names, as the list, the cache or the server gave them: a name
    // typed in an editor is made one where it is taken from the text
    const QString Schema = schema();
    const QString Object = object();

    // Some result types need a type specified in order to get information on correct
    // object (when the same object name is used for objects of different types).
    if (ix == "extractView")
        return QStringList() << Schema << Object << type();

    // MySQL requires additional parameter to fetch routine (procedure/function) creation script
    // Parameter type must be passed first because it is not possible to rearrange parameters
    // used in SQL.
    if ((conn.providerIs("QMYSQL") || conn.providerIs("Teradata")) &&
            (type() == "PROCEDURE" || type() == "FUNCTION" || type() == "MACRO"))
        return QStringList() << type() << Schema << Object;

    return QStringList() << Schema << Object;
}

void toBrowserBaseWidget::updateData(const QString & ix)
{
    // When changing connection or refreshing a list of objects (tables, indexes etc.)
    // updateData will be called with schema/object being empty (as after refreshing
    // nothing is selected yet. We have to clear result pane then without executing
    // any queries.
    if (schema().isEmpty() || object().isEmpty())
    {
        if (m_tabs[ix].first)
            m_tabs[ix].first->clearData();
        if (m_tabs[ix].second)
            m_tabs[ix].second->clear();
        m_cache.remove(ix);
        return;
    }

    // Every way to fill a page comes through here, and so does the note of
    // what it shows: an object picked while the page is in front as well.
    m_cache[ix] = asked(ix);
    toQueryParams params;
    for (const QString &each : std::as_const(m_cache[ix]))
        params << each;
    if (m_tabs[ix].first)
        m_tabs[ix].first->refreshWithParams(params);
    if (m_tabs[ix].second)
        m_tabs[ix].second->refreshWithParams(params);
}

void toBrowserBaseWidget::setType(const QString & type)
{
    m_type = type;
} // setType

// The only instance, see core/tosingleton.h
template class toSingleton<toBrowserWidgetFact>;
