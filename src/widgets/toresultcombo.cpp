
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

#include <QtWidgets/QAbstractItemView>
#include <QtWidgets/QStyle>
#include "widgets/toresultcombo.h"
#include "widgets/toresultschema.h"
#include "core/utils.h"
#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/tolog.h"
#include "core/tosql.h"
#include "core/totool.h"

toResultCombo::toResultCombo(QWidget *parent, const char *name)
    : QComboBox(parent)
    , SelectionPolicy(None)
    , SelectedFound(false)
    , Query(NULL)
{
    setObjectName(name);
    connect(this, &QComboBox::activated,
            this, &toResultCombo::slotChangeSelected);
    setSizeAdjustPolicy(QComboBox::AdjustToContents);
    //queryingUserlist = false;
}

toResultCombo::~toResultCombo()
{
    if (Query)
        delete Query;
}

void toResultCombo::query(const QString &sql, toQueryParams const& param)
{
    if (!setSqlAndParams(sql, param))
        return ;

    try
    {
        logRead(QString::fromLatin1("read from the database started"));
        SelectedFound = false;
        blockSignals(true); // Do not emit currentIndexChanged when 1st field is inserted
        clear();
        addItems(Additional);
        for (int i = 0; i < Additional.count(); i++)
            if (Additional[i] == Selected)
                setCurrentIndex(i);
        listEmptied();
        try
        {
            //Q_ASSERT_X(Query == NULL , qPrintable(__QHERE__), "toResultCombo query while BG is running");
            if (Query)
            {
                Query->disconnect(this);
                delete Query;
                Query = NULL;
            }
            Query = new toEventQuery(this, connection(), sql, param, toEventQuery::READ_ALL);
            auto c1 = connect(Query, &toEventQuery::dataAvailable, this, &toResultCombo::receiveData);
            auto c2 = connect(Query, &toEventQuery::done, this, [=, this](toEventQuery *q, unsigned long) { slotQueryDone(); });
            // A read that failed was heard by nobody: the list stayed empty,
            // with its signals blocked, and nothing said why
            connect(Query, &toEventQuery::error, this, [this](toEventQuery *, const toConnection::exception &error) { slotQueryError(error); });
            //connect(Query, SIGNAL(done(toEventQuery*, unsigned long)), this, SLOT(slotQueryDone()));
            Query->start();
        }
        catch (const QString &error)
        {
            logRead(QString::fromLatin1("read could not be started: %1").arg(error.simplified().left(200)));
            blockSignals(false);
            throw;
        }
    }
    TOCATCH
}

void toResultCombo::logRead(const QString &what)
{
    if (LogName.isEmpty())
        return;
    QString where;
    try
    {
        where = connection().description(false);
    }
    catch (...)
    {
    }
    // a list filled again with what it had (at each return to its window) says nothing new
    const QString line = QString::fromLatin1("%1 (%2): %3").arg(LogName, where, what);
    if (LastLogged.contains(line))
        return;
    LastLogged << line;
    if (LastLogged.size() > 2)
        LastLogged.removeFirst();
    toLog::instance().append(line);
}

void toResultCombo::slotQueryError(const QString &error)
{
    logRead(QString::fromLatin1("read failed with %1 entries so far: %2").arg(count()).arg(error.simplified().left(200)));
    blockSignals(false);
    if (Query)
    {
        Query->disconnect(this);
        Query->deleteLater();
        Query = NULL;
    }
    emit currentTextChanged(currentText());
    emit done();
    Utils::toStatusMessage(error);
}

void toResultCombo::clearAdditional()
{
    Additional.clear();
}

void toResultCombo::additionalItem(const QString &item)
{
    Additional << item;
}

bool toResultCombo::canHandle(const toConnection &)
{
    return true;
}

void toResultCombo::setSelected(const QString &sel)
{
    Selected = sel;
    SelectedFound = !Additional.contains(Selected);
}

void toResultCombo::setSelectedData(const QString &sel)
{
    SelectedData = sel;
}

QString toResultCombo::selected(void)
{
    return Selected;
}

void toResultCombo::setSelectionPolicy(selectionPolicy pol)
{
    SelectionPolicy = pol;
}

void toResultCombo::refresh(void)
{
    toResult::refresh();
}

void toResultCombo::receiveData(void)
{
    try
    {
        if (!Utils::toCheckModal(this))
            return ;

        if (Query)
        {
            while (Query->hasMore())
            {
                QString t = (QString)Query->readValue();
                QStringList l;
                for (int i = 1; i < Query->describe().size(); ++i)
                {
                    QString v = (QString)Query->readValue();
                    l.append(v);
                }
                addItem(t, QVariant(l));
                if (t == Selected)
                {
                    setCurrentIndex(count() - 1);
                    SelectedFound = true;
                }
                if (l.contains(SelectedData))
                {
                    setCurrentIndex(count() - 1);
                    SelectedFound = true;
                }
            }
        }
    }
    catch (const QString &exc)
    {
        blockSignals(false);
        emit currentTextChanged(currentText());
        emit done();
        Utils::toStatusMessage(exc);
    }
}

void toResultCombo::slotQueryDone(void)
{
    logRead(QString::fromLatin1("read ended, %1 entries").arg(count()));
    blockSignals(false);
    switch (SelectionPolicy)
    {
        case First:
            if (currentIndex() != 0)
                setCurrentIndex(0);
            break;
        case Last:
            if (currentIndex() != count() - 1)
                setCurrentIndex(count() - 1);
            break;
        case LastButOne:
            if (currentIndex() != count() - 2)
                setCurrentIndex(count() - 2);
            break;
        case None:
            break;
    };
    setFont(font()); // Small hack to invalidate size hint of combobox which should resize to needed size.
    updateGeometry();

    emit currentTextChanged(currentText());
    emit done();
    delete Query;
    Query = NULL;
} // queryDone

void toResultCombo::slotChangeSelected(void)
{
    Selected = currentText();
    SelectedFound = !Additional.contains(Selected);
}

void toResultCombo::setNarrow(int letters)
{
    setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setMinimumContentsLength(letters);
}

void toResultCombo::showPopup()
{
    if (sizeAdjustPolicy() == QComboBox::AdjustToMinimumContentsLengthWithIcon && view())
        view()->setMinimumWidth(view()->sizeHintForColumn(0) + 2 * style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    QComboBox::showPopup();
}
