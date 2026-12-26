/* -*- Mode: C++ -*- */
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

#include "core/tohelpcontext.h"
#include "core/toconnectionoptions.h"
#include "core/utils.h"
#include "ui_tonewconnectionui.h"

#include <QtCore/QMap>
#include <QtCore/QVector>
#include <QtCore/QSettings>

class toConnection;
class toConnectionModel;
class QSortFilterProxyModel;
class QMenu;

class toNewConnection : public QDialog
    , public Ui::toNewConnectionUI
    , public toHelpContext
{
        Q_OBJECT;

    private:
        QSettings Settings;
        QString DefaultHost, DefaultDatabase, DefaultUser;
        // provider's default port
        int DefaultPort;

        QMenu *PreviousContext;

        // connection created by dialog
        toConnection *NewConnection;

        QString getCurrentProvider(void) const;

        void applyLook();
        void readSettings(void);
        void writeSettings(bool checkHistory = false);
        int findHistory(const QString &provider,
                        const QString &username,
                        const QString &host,
                        const QString &database,
                        const QString &schema,
                        quint16 port);
        // fills form with data from previous connection at param row
        void loadPrevious(const QModelIndex & current);

        // The password of the login in the form: where the keychain keeps
        // it, read when a saved connection is chosen, written after a login
        QString passwordKey() const;
        void readSavedPassword();
        void waitForSavedPassword();
        void saveShownPassword();
        void forgetPassword(const toConnectionOptions &saved);
        // each read of a saved password has a number: an answer to an
        // earlier one, for a row left since, is dropped
        int PasswordRead = 0;
        bool PasswordPending = false;
        // "Remember passwords" as it was when the dialog opened
        bool Remembered = false;
        // The saved connection that was picked from the list and put in the
        // form: Save with another address asks whether that one is meant
        toConnectionOptions Picked;
        bool HasPicked = false;
        void saveForm(bool asNew);

        // What the user says the database is. Shown as it is kept for the
        // login in the form; a choice made here is written on Connect and Save
        bool TypeChosen = false;
        void showConnectionType();
        void agreeToType();
        void keepConnectionType(toConnection *made);
        QPushButton *saveAsNewButton = nullptr;

        // what the Import and Export buttons do, their windows over that one
        void importOver(QWidget *over);
        void exportOver(QWidget *over);

        toConnection* makeConnection(bool savePrefs, bool test);
        toConnectionOptions makeConnectionOtions(bool test) const;
    protected:
        void changeEvent(QEvent *event) override;
        bool eventFilter(QObject *obj, QEvent *event) override;

    public slots:
        void done(int r) override;

    public:
        toNewConnection(QWidget* parent = 0,
                        toWFlags fl = {});

        toConnection* connection()
        {
            return NewConnection;
        }

        /** The choices among the options that are not at their default, as
         * "name=value" (toConnectionProvider::options) */
        QStringList chosenOptions() const;

        /** Import and export of the saved connections without the dialog
         * on screen, for the File menu: what its Import and Export buttons
         * do. Their windows open over parent. */
        static void importSaved(QWidget *parent);
        static void exportSaved(QWidget *parent);

        static toConnectionModel* connectionModel(void);
        static QSortFilterProxyModel* proxyModel(void);

        /** Apply the same presentation to the saved connections in this dialog and the dock. */
        static void styleHistory(QTableView *table);

    private slots:

        /**
         * Handles selection changes in Previous. On selecting a new row,
         * will load details from history.
         *
         */
        void previousCellChanged(const QModelIndex & current);
        void previousMenu(const QPoint &pos);
        void historyDelete(void);
        void changeProvider(int current);
        void changeHost(void);
        void importButton_clicked(void);
        void exportButton_clicked(void);
        void searchEdit_textEdited(const QString & text);
        void testConnectionButton_clicked();
        void saveConnectionButton_clicked();
        // the form saved beside the connection it was picked from
        void saveAsNew();
};
