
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

#pragma once

#include "result/tomvc.h"
#include "views/toplaintextview.h"
#include "widgets/topushbutton.h"

namespace ResultPlan
{
    struct TraitsPlanText : public MVCTraits
    {
        static const int  ShowRowNumber = NoRowNumber;
        static const int  ColumnResize = RowColumResize;
        static const toEventQuery::FETCH_MODE FetchMode = toEventQuery::READ_ALL;
        typedef Views::toPlainTextView View;
    };

    class PlanTextMVC
            : public TOMVC
              <
              TraitsPlanText,
              Views::DefaultPlainTextViewPolicy,
              ::DefaultDataProviderPolicy
              >
    {
        Q_OBJECT;
    public:
        typedef TOMVC<
                TraitsPlanText,
                Views::DefaultPlainTextViewPolicy,
                ::DefaultDataProviderPolicy
                  > _s;
        PlanTextMVC(QWidget *parent) : _s(parent)
        {};
        virtual ~PlanTextMVC() {};
        void observeDone() override;
    };
}

class toXPlanFormatButton;
class QShowEvent;
class QHideEvent;

class toResultPlanNew : public QWidget
{
    Q_OBJECT;

public:
    enum XPlanFormat
    {
        BASIC = 0, // see ToConfiguration::Oracle::XPlanFormat
        TYPICAL,
        SERIAL,
        ALL,
        ADVANCED,
        ADAPTIVE
    };
    Q_ENUM(XPlanFormat)

    toResultPlanNew(QWidget *parent, const char* name = "toResultPlan");
    ~toResultPlanNew();

    void refreshWithParams(toQueryParams const&);

    /** Another statement than DBMS_XPLAN.DISPLAY_CURSOR by name (for a cursor
     * of another instance of a cluster); empty: that one again. The format is
     * its last bind either way. */
    void setStatement(const QString &sql);

protected:
    void showEvent(QShowEvent * event) override;
    void hideEvent(QHideEvent * event) override;

    ResultPlan::PlanTextMVC* mvca;
    toXPlanFormatButton *explainFormat;
    QString format;
};

/**
 * Subclass toToggleButton and iterate over values of HighlighterTypeEnum
 */
class toXPlanFormatButton : public toToggleButton
{
        Q_OBJECT;
    public:
        toXPlanFormatButton(QWidget *parent, const char *name = 0);
        toXPlanFormatButton();

    protected:
        void toggle() override;
        void toggle(const QModelIndex&) override;
};
