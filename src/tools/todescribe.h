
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

#ifndef TODESCRIBE_H
#define TODESCRIBE_H

#include "ui_todescribeui.h"
#include "core/tocache.h"

class toConnection;

/*! \brief Enhanced "key F4 describe table" dialog.
It tries to find object by its name. It uses describe
widget based on name's type.
*/
class toDescribe : public QDialog, public Ui::toDescribe
{
        Q_OBJECT

    public:
        toDescribe(QWidget * parent = 0);
        /*! \brief This method tries to find object type
        by its name. It shows the dialog itself - so there
        is no need to call show() explicitly.
        */
        void changeParams(const toCache::ObjectRef &object);

        /** Shows @a object in a window of its own above @a above. The window
         *  belongs to @a connection from then on: its pages read and write
         *  there, whatever connection the tab it was called from is given
         *  later. It is asked before that connection closes and goes with
         *  it. Null when there is nothing to show. */
        static toDescribe *open(toConnection &connection, QWidget *above, const toCache::ObjectRef &object);

    protected:
        //! Save the prefs
        void hideEvent(QHideEvent * event);
        /** Its Data tab may hold rows posted and not committed: asked about,
         * as the Schema Browser does, before the dialog goes */
        void closeEvent(QCloseEvent *event) override;
        void reject() override;
};

#endif
