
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

#include "core/tooracletns.h"
#include "core/totunnel.h"
#include "main/tonewconnection.h"
#include "assistant/toassistantsession.h"
#include "core/toicons.h"
#include "core/tolook.h"
#include <QApplication>
#include <QStyledItemDelegate>

#include "core/utils.h"
#include "core/toconnectionprovider.h"
#include "core/toconnectionregistry.h"
#include "core/toconnectionmodel.h"
#include "core/toconnection.h"
#include "core/tooracleconst.h"
#include "core/toconfiguration.h"
#include "core/tomainwindow.h"
#include "core/toglobalconfiguration.h"
#include "core/tosavedpasswords.h"
#include "core/topolicy.h"


#include <QtCore/QDir>
#include <QtCore/QEventLoop>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtWidgets/QLabel>
#include <QMessageBox>
#include <QHeaderView>
#include <QtCore/QStringList>
#include <QMenu>
#include <QtGui/QIcon>
#include <QSortFilterProxyModel>
#include <QtCore/QEvent>
#include <QKeyEvent>

#include "main/toconnectionimport.h"

#include <QtWidgets/QPushButton>
#include <QtWidgets/QBoxLayout>

#include <QtWidgets/QHBoxLayout>
#include "main/toconnectionexport.h"
#include "widgets/tohelp.h"

static toConnectionModel     *m_connectionModel = 0;
static QSortFilterProxyModel *m_proxyModel      = 0;

namespace
{
    // The two views share their proxy model. Keep all the presentation on
    // each view, including the database emphasis and the original grid.
    class HistoryLook final : public QStyledItemDelegate
    {
    public:
        explicit HistoryLook(QTableView *table)
            : QStyledItemDelegate(table), m_table(table), m_grid(table->showGrid())
        {
            table->installEventFilter(this);
            apply();
        }

    protected:
        void initStyleOption(QStyleOptionViewItem *option, const QModelIndex &index) const override
        {
            QStyledItemDelegate::initStyleOption(option, index);
            option->font.setWeight(QFont::DemiBold);
            option->fontMetrics = QFontMetrics(option->font);
        }

        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (watched != m_table)
                return QStyledItemDelegate::eventFilter(watched, event);
            if (event->type() == QEvent::StyleChange)
                QMetaObject::invokeMethod(this, &HistoryLook::apply, Qt::QueuedConnection);
            return false;
        }

    private:
        void apply()
        {
            const bool flow = toLook::theme() == toLook::Theme::Flow;
            if (m_flow != flow)
            {
                m_flow = flow;
                m_table->setShowGrid(flow ? false : m_grid);
                m_table->setItemDelegateForColumn(3, flow ? this : nullptr);
            }
        }

        QTableView *m_table;
        const bool m_grid;
        bool m_flow = false;
    };
}

void toNewConnection::styleHistory(QTableView *table)
{
    new HistoryLook(table);
}

void toNewConnection::changeEvent(QEvent *event)
{
    QDialog::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange)
        QMetaObject::invokeMethod(this, &toNewConnection::applyLook, Qt::QueuedConnection);
}

void toNewConnection::applyLook()
{
    const bool flow = toLook::theme() == toLook::Theme::Flow;
    const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
    // The application theme supplies fields, tables, groups and default
    // buttons. Only the hierarchy and the hints are specific to this form.
    const QString sheet = flow ? QStringLiteral(
        "QLabel#TextLabel2, QLabel#ProviderLabel { font-weight: bold; }"
        "QLabel#tnsnamesLabel { color: %1; }"
        "QLabel#waitingPasswordsLabel { color: %2; }"
        "QLineEdit#searchEdit { padding: 4px 8px; }"
        // as high as the text fields beside them; a border here would take the arrows away
        "toNewConnection > QComboBox, QSpinBox#Port { min-height: 24px; }")
        .arg(dark ? "#a0b4ca" : "#516881", dark ? "#ffbd59" : "#945000") : QString();
    if (styleSheet() != sheet)
        setStyleSheet(sheet);
}

toNewConnection::toNewConnection(QWidget* parent, toWFlags fl)
    : QDialog(parent, fl)
    , toHelpContext(QString::fromLatin1("newconnection.html"))
{
    setupUi(this);
    applyLook();

    // Which tnsnames.ora the names of this dialog and of the client come
    // from, and how it was found: a line under everything else
    {
        const toOracleTns::Found tns = toOracleTns::current();
        QLabel *where = new QLabel(this);
        where->setObjectName("tnsnamesLabel");
        where->setTextInteractionFlags(Qt::TextSelectableByMouse);
        where->setForegroundRole(QPalette::PlaceholderText);
        where->setWordWrap(true);
        if (!tns.file.isEmpty())
            where->setText(tr("tnsnames.ora: %1 (%2)").arg(QDir::toNativeSeparators(tns.file), tns.from));
        else if (!tns.folder.isEmpty())
            where->setText(tr("No tnsnames.ora in %1 (%2). Connect with host, port and service, or set the folder in Preferences, Global, TNS_ADMIN.")
                           .arg(QDir::toNativeSeparators(tns.folder), tns.from));
        else
        {
            where->setText(tr("No tnsnames.ora was found. Connect with host, port and service, or set its folder in Preferences, Global, TNS_ADMIN."));
            QStringList looked;
            for (const QString &folder : tns.looked)
                looked << QDir::toNativeSeparators(folder);
            where->setToolTip(tr("Looked in:\n%1").arg(looked.join("\n")));
        }
        gridLayout->addWidget(where, gridLayout->rowCount(), 0, 1, -1);
    }
    // A build for testers with a tunnel: where its test database is reached
    if (!toTunnelProcess::instance().description().isEmpty())
    {
        QLabel *tunnel = new QLabel(toTunnelProcess::instance().description(), this);
        tunnel->setObjectName("tunnelLabel");
        tunnel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        tunnel->setWordWrap(true);
        tunnel->setToolTip(toTunnelProcess::instance().lastOutput());
        gridLayout->addWidget(tunnel, gridLayout->rowCount(), 0, 1, -1);
    }

    colorComboBox->addItem("None", "");
    const QMap<QString, QVariant> ColorsMap(toConfigurationNewSingle::Instance().option(ToConfiguration::Global::ColorizedConnectionsMap).toMap());
    QMapIterator<QString, QVariant> it(ColorsMap);
    while (it.hasNext())
    {
        it.next();
        colorComboBox->addItem(Utils::connectionColorPixmap(it.key()), it.value().toString(), it.key());
    }

    ConnectionType->addItems({ tr("Development"), tr("Test"), tr("Production") });
    ConnectionType->setPlaceholderText(tr("Not set"));
    ConnectionType->setCurrentIndex(-1);

    toHelp::connectDialog(this);

    Previous->setModel(proxyModel());
    styleHistory(Previous);
    proxyModel()->setFilterWildcard("*");

    QList<QString> lst = toConnectionProviderRegistrySing::Instance().providers();
    for (const QString &p : std::as_const(lst))
    {
        try
        {
            if (p == "Oracle")
            {
                Provider->addItem(ORACLE_INSTANTCLIENT, QVariant(QString::fromLatin1(ORACLE_PROVIDER)));
                Provider->addItem(ORACLE_TNSCLIENT, QVariant(QString::fromLatin1(ORACLE_PROVIDER)));
            }
            else
            {
                toConnectionProvider &provider = toConnectionProviderRegistrySing::Instance().get(p);
                Provider->addItem(provider.displayName(), QVariant(provider.name()));
            }
        }
        TOCATCH
    }

    if (Provider->count() < 1)
    {
        TOMessageBox::information(
            NULL,
            tr("No connection provider"),
            tr("No available connection provider"));

        reject();
        return;
    }

    NewConnection = 0;

    Previous->setContextMenuPolicy(Qt::CustomContextMenu);

    PreviousContext = new QMenu(this);
    QAction *delact = PreviousContext->addAction(
                          toIcons::icon("trash"),
                          tr("&Delete"));
    connect(delact,
            &QAction::triggered,
            this,
            &toNewConnection::historyDelete);

    connect(Previous,
            &QWidget::customContextMenuRequested,
            this,
            &toNewConnection::previousMenu);

    // the button says what it does
    if (QPushButton *go = ButtonBox->button(QDialogButtonBox::Ok))
        go->setText(tr("Connect"));

    Settings.beginGroup("connections");
    readSettings();

    Previous->horizontalHeader()->setStretchLastSection(true);
    Previous->horizontalHeader()->setHighlightSections(false);
    Previous->verticalHeader()->setVisible(false);

    connect(Previous->selectionModel(),
            &QItemSelectionModel::currentRowChanged,
            this,
            &toNewConnection::previousCellChanged);

    connect(Provider,
            &QComboBox::currentIndexChanged,
            this,
            &toNewConnection::changeProvider);

    connect(Previous,
            &QAbstractItemView::doubleClicked,
            this,
            &QDialog::accept);

    connect(Host,
            &QComboBox::editTextChanged,
            this,
            &toNewConnection::changeHost);

    // another address is another database: what was read for the one before
    // is not carried over to it; what the user chose for this one stays
    connect(ConnectionType, &QComboBox::activated, this, [this]() { TypeChosen = true; });
    connect(Provider, &QComboBox::currentIndexChanged, this, [this]() { TypeChosen = false; showConnectionType(); });
    connect(Username, &QLineEdit::textChanged, this, &toNewConnection::showConnectionType);
    connect(Host, &QComboBox::editTextChanged, this, &toNewConnection::showConnectionType);
    connect(Port, &QSpinBox::valueChanged, this, &toNewConnection::showConnectionType);
    connect(Database, &QComboBox::editTextChanged, this, &toNewConnection::showConnectionType);

    connect(ImportButton, &QAbstractButton::clicked,
            this, &toNewConnection::importButton_clicked);
    connect(ExportButton, &QAbstractButton::clicked,
            this, &toNewConnection::exportButton_clicked);

    connect(searchEdit, &QLineEdit::textEdited,
            this, &toNewConnection::searchEdit_textEdited);

    connect(testConnectionButton, &QAbstractButton::clicked,
            this, &toNewConnection::testConnectionButton_clicked);

    connect(saveConnectionButton, &QAbstractButton::clicked,
            this, &toNewConnection::saveConnectionButton_clicked);
    // Save changes the saved connection that was picked, whatever was changed;
    // this one keeps it and adds what is in the form beside it
    saveAsNewButton = new QPushButton(tr("Save as New"), saveConnectionButton->parentWidget());
    saveAsNewButton->setObjectName("saveAsNewButton");
    saveAsNewButton->setToolTip(tr("Keep the saved connection you picked as it is, and save what is in the form as another one"));
    saveConnectionButton->setToolTip(tr("Save the connection. A saved connection you picked from the list is changed to what is in the form"));
    for (QBoxLayout *row : findChildren<QBoxLayout*>())
        if (const int at = row->indexOf(saveConnectionButton); at >= 0)
        {
            row->insertWidget(at + 1, saveAsNewButton);
            break;
        }
    connect(saveAsNewButton, &QAbstractButton::clicked, this, &toNewConnection::saveAsNew);

    // must make sure this gets called manually.
    changeProvider(Provider->currentIndex());

    // The view shows the proxy model: an index for it comes from the proxy,
    // not from the model behind it.
    int r = proxyModel()->rowCount() - 1;
    QModelIndex last = proxyModel()->index(r, 1);
    Previous->setCurrentIndex(last);
    Previous->selectionModel()->clear();
    searchEdit->setFocus(Qt::OtherFocusReason);
	searchEdit->installEventFilter(this);
}

QString toNewConnection::getCurrentProvider() const
{
    QVariant d = Provider->itemData (Provider->currentIndex(), Qt::UserRole );
    return d.toString();
}

void toNewConnection::readSettings()
{
    restoreGeometry(Settings.value("geometry").toByteArray());

    connectionModel()->readConfig();

    Previous->setSortingEnabled(false);

    Previous->resizeColumnsToContents();
    Previous->setSortingEnabled(true);

    int sortList = toConfigurationNewSingle::Instance().option(ToConfiguration::Main::ConnectionModelSortColumnInt).toInt();
    Previous->sortByColumn((std::abs)(sortList), (sortList >= 0 ? Qt::AscendingOrder : Qt::DescendingOrder));
    // Passwords are saved in the keychain of the system or not at all
    QString why;
    const bool possible = toSavedPasswords::possible(&why);
    Remembered = possible && toConfigurationNewSingle::Instance().option(ToConfiguration::Global::SavePasswordBool).toBool();
    checkBoxRememberPasswords->setChecked(Remembered);
    checkBoxRememberPasswords->setEnabled(possible);
    checkBoxRememberPasswords->setToolTip(possible ? tr("Saved in the keychain of the system, not in TOra's settings")
                                          : toPolicy::passwordSavingDisabled() ? why : tr("Passwords cannot be saved here: %1").arg(why));

    // Passwords an earlier version left in the settings and no keychain has
    // taken yet (core/tosavedpasswords.h): they are not used. Said here,
    // with a way to be rid of them
    QSettings all;
    const int waiting = toSavedPasswords::waiting(all);
    if (waiting > 0)
    {
        QWidget *row = new QWidget(this);
        row->setObjectName("waitingPasswords");
        QHBoxLayout *layout = new QHBoxLayout(row);
        layout->setContentsMargins(0, 0, 0, 0);
        QLabel *label = new QLabel(tr("%n password(s) saved by an earlier version wait to be moved to a keychain and are not used.", nullptr, waiting), row);
        label->setObjectName("waitingPasswordsLabel");
        label->setWordWrap(true);
        QPushButton *remove = new QPushButton(tr("Remove them now"), row);
        remove->setObjectName("removeWaitingPasswords");
        remove->setToolTip(tr("Removes these passwords from TOra's settings. They are kept nowhere else."));
        layout->addWidget(label, 1);
        layout->addWidget(remove);
        gridLayout->addWidget(row, gridLayout->rowCount(), 0, 1, gridLayout->columnCount());
        connect(remove, &QAbstractButton::clicked, row, [row]()
        {
            QSettings settings;
            toSavedPasswords::discard(settings);
            settings.sync();
            row->hide();
        });
    }

    Previous->hideColumn(0);
}


void toNewConnection::writeSettings(bool checkHistory)
{
    int r = 0;
    // of the dialog on screen: for the File menu it is made and never shown
    if (isVisible())
        Settings.setValue("geometry", saveGeometry());
    // not possible here: the box is greyed and says nothing of what the user wants
    if (checkBoxRememberPasswords->isEnabled())
        toConfigurationNewSingle::Instance().setOption(ToConfiguration::Global::SavePasswordBool,
                checkBoxRememberPasswords->isChecked());
    // "Remember passwords" says whether the password of this login is saved,
    // nothing more: unticked, those saved before stay in the keychain and are
    // still read. A saved password goes with its saved connection.
    if (checkBoxRememberPasswords->isEnabled())
        Remembered = checkBoxRememberPasswords->isChecked();

    toConfigurationNewSingle::Instance().setOption(ToConfiguration::Main::ConnectionModelSortColumnInt,
                                                   (Previous->horizontalHeader()->sortIndicatorOrder() == Qt:: AscendingOrder ? 1 : -1) * Previous->horizontalHeader()->sortIndicatorSection()
                                                   );
    // The list is written anew. A password an earlier version left in it,
    // which waits for a keychain to be moved to (core/tosavedpasswords.h),
    // is carried over as it is; none is ever added
    QHash<QString, QVariant> waiting;
    Settings.beginGroup("history");
    for (const auto groups = Settings.childGroups(); const QString &group : groups)
        if (Settings.contains(group + "/password"))
            waiting.insert(toSavedPasswords::key(Settings.value(group + "/provider").toString(), Settings.value(group + "/username").toString(),
                                                 Settings.value(group + "/host").toString(), Settings.value(group + "/port", 0).toInt(),
                                                 Settings.value(group + "/database").toString()),
                           Settings.value(group + "/password"));
    Settings.endGroup();
    const auto carryOver = [&](const QString &provider, const QString &user, const QString &host, int port, const QString &database)
    {
        const QString key = toSavedPasswords::key(provider, user, host, port, database);
        if (waiting.contains(key))
            Settings.setValue("password", waiting.value(key));
    };
    Settings.remove("history");

    if (!Provider->currentText().isEmpty() && checkHistory)
    {
        Settings.beginGroup("history/0");
        Settings.setValue("provider", Provider->currentText());
        Settings.setValue("username", Username->text());
        carryOver(Provider->currentText(), Username->text(), Host->currentText(), Port->value(), Database->currentText());
        Settings.setValue("host", Host->currentText());
        Settings.setValue("port", Port->value());
        Settings.setValue("database", Database->currentText());
        Settings.setValue("schema", Schema->text());
        Settings.setValue("color", colorComboBox->itemData(colorComboBox->currentIndex()));
        if (!ConnectionName->text().simplified().isEmpty())
            Settings.setValue("name", ConnectionName->text().simplified());

        Settings.beginGroup("options");
        QList<QCheckBox *> widgets = OptionGroup->findChildren<QCheckBox *>();
        for (QCheckBox *box : std::as_const(widgets))
        Settings.setValue(box->text(), box->isChecked());
        for (const QString &chosen : chosenOptions())
            Settings.setValue(chosen, true);
        Settings.endGroup(); // options
        Settings.endGroup(); // history/0
        ++r;
    }

    // find history item with same options. will skip later.
    int skip = -1;
    if (checkHistory)
    {
        skip = findHistory(Provider->currentText(),
                           Username->text(),
                           Host->currentText(),
                           Database->currentText(),
                           Schema->text(),
                           Port->value()
                          );
    }

    QMap<int, toConnectionOptions> c = connectionModel()->availableConnections();
    for (const auto keys = c.keys(); int row : keys)
    {
        if (row == skip)// && ++skipped)
            continue;

        toConnectionOptions &opt = c[row];

        Settings.beginGroup("history/" + QString::number(r/*row*/));// + 1 - skipped));
        Settings.setValue("provider", opt.provider);
        Settings.setValue("username", opt.username);
        Settings.setValue("host", opt.host);
        Settings.setValue("database", opt.database);
        Settings.setValue("schema", opt.schema);
        Settings.setValue("color", opt.color);
        if (!opt.name.isEmpty())
            Settings.setValue("name", opt.name);
        Settings.setValue("port", opt.port);
        carryOver(opt.provider, opt.username, opt.host, opt.port, opt.database);
        Settings.beginGroup("options");
        for (const auto optionsCopy = opt.options; const QString &s : optionsCopy)
            Settings.setValue(s, true);
        Settings.endGroup();

        Settings.endGroup();
        ++r;
    }

    connectionModel()->readConfig();
    Settings.sync();
    toConfiguration::protectSettingsFiles();
}

QString toNewConnection::passwordKey() const
{
    return toSavedPasswords::key(Provider->currentText(), Username->text(), Host->currentText(), Port->value(), Database->currentText());
}

// The password of the saved connection now in the form, from the keychain.
// It comes later: a keychain may ask the user first.
void toNewConnection::readSavedPassword()
{
    const int mine = ++PasswordRead;
    PasswordPending = false;
    Password->setPlaceholderText(QString());
    // read whether or not new ones are saved; not where there is no keychain
    if (!checkBoxRememberPasswords->isEnabled())
        return;
    PasswordPending = true;
    Password->setPlaceholderText(tr("(saved: asking the keychain)"));
    QPointer<toNewConnection> self(this);
    toPasswordStore::instance().read(passwordKey(), [self, mine](const toPasswordStore::Outcome &read)
    {
        if (!self || mine != self->PasswordRead)
            return;
        self->PasswordPending = false;
        self->Password->setPlaceholderText(QString());
        // what the user typed meanwhile stays
        if (read.ok && self->Password->text().isEmpty())
            self->Password->setText(read.password);
        else if (!read.ok && !read.missing)
            Utils::toStatusMessage(tr("The saved password could not be read from the keychain: %1").arg(read.error));
    });
}

// Connect or Test pressed (or a double click on a row) before the keychain
// has answered: the login waits for the answer, the window stays alive
void toNewConnection::waitForSavedPassword()
{
    if (!PasswordPending || !Password->text().isEmpty())
        return;
    QEventLoop loop;
    QTimer watch;
    connect(&watch, &QTimer::timeout, &loop, [&]() { if (!PasswordPending) loop.quit(); });
    watch.start(20);
    // a keychain that asks the user waits for the user; not for ever
    QTimer::singleShot(120000, &loop, &QEventLoop::quit);
    loop.exec();
}

// After a login, or Save: the password of the login in the form goes to the keychain
void toNewConnection::saveShownPassword()
{
    if (!Remembered || Password->text().isEmpty())
        return;
    toPasswordStore::instance().write(passwordKey(), Password->text(), [](const toPasswordStore::Outcome &written)
    {
        if (!written.ok)
            Utils::toStatusMessage(QCoreApplication::translate("toNewConnection", "The password was not saved: the keychain said: %1").arg(written.error));
    });
}

// A saved connection leaves the list: its password leaves the keychain,
// unless another saved connection is the same login
void toNewConnection::forgetPassword(const toConnectionOptions &saved)
{
    const QString key = toSavedPasswords::key(saved.provider, saved.username, saved.host, saved.port, saved.database);
    for (const toConnectionOptions &each : connectionModel()->availableConnections())
        if (toSavedPasswords::key(each.provider, each.username, each.host, each.port, each.database) == key)
            return;
    toPasswordStore::instance().remove(key, {});
}


int toNewConnection::findHistory(const QString &provider,
                                 const QString &username,
                                 const QString &host,
                                 const QString &database,
                                 const QString &schema,
                                 quint16 port)
{
    QMapIterator<int, toConnectionOptions> i(connectionModel()->availableConnections());
    while (i.hasNext())
    {
        i.next();
        toConnectionOptions opt = i.value();
        if (provider == opt.provider &&
                username == opt.username &&
                host == opt.host &&
                database == opt.database &&
                schema == opt.schema &&
                port == opt.port)
            return i.key();
    }
    return -1;
}

void toNewConnection::loadPrevious(const QModelIndex & current)
{
    if (!current.isValid())
        return;

    QModelIndex baseIndex = proxyModel()->index(current.row(), 0);
    int index = proxyModel()->data(baseIndex, Qt::DisplayRole).toInt();
    toConnectionOptions opt = connectionModel()->availableConnection(index);

    // Connection provider for selected/current history connection entry was not found => throw exception
    QVariant p = QVariant::fromValue(opt.provider);
    int idx = Provider->findData(p, Qt::DisplayRole);
    if (idx == -1)
    {
    	connectionModel()->disableConnection(index);
        TOMessageBox::warning(this, "Connection error", QString("Connection provider not loaded: %1").arg(opt.provider));
    	return;
        //throw QString("Connection provider not loaded: %1").arg(opt.provider);
    }
    QString RealProviderName = Provider->itemData(idx, Qt::UserRole).toString();
    toConnectionProvider &prov = toConnectionProviderRegistrySing::Instance().get(RealProviderName);

    Picked = opt;
    HasPicked = true;
    TypeChosen = false;
    Provider->setCurrentIndex(Provider->findText(opt.provider));
    Host->lineEdit()->setText(opt.host);
    Database->lineEdit()->setText(opt.database);
    Username->setText(opt.username);
    Password->clear();
    Port->setValue(opt.port);
    Schema->setText(opt.schema);
    ConnectionName->setText(opt.name);
    readSavedPassword();
    int ix = colorComboBox->findData(opt.color);
    // safe fallback routine for undefined colors...
    if (ix == -1)
    {
        colorComboBox->addItem(Utils::connectionColorPixmap(opt.color), opt.color, opt.color);
        ix = colorComboBox->count() - 1;
    }
    colorComboBox->setCurrentIndex(ix);

    QList<QCheckBox *> widgets = OptionGroup->findChildren<QCheckBox *>();
    for (QCheckBox *box : std::as_const(widgets))
    box->setChecked(opt.options.find(box->text()) != opt.options.end());
    // the choices: what the connection was saved with, else the default
    for (const auto choices = OptionGroup->findChildren<QComboBox *>(); QComboBox *choice : choices)
    {
        const QString name = choice->property("optionName").toString() + "=";
        QString value = choice->property("optionDefault").toString();
        for (const QString &option : opt.options)
            if (option.startsWith(name) && choice->findText(option.mid(name.size())) >= 0)
                value = option.mid(name.size());
        choice->setCurrentText(value);
    }
    showConnectionType();
}

void toNewConnection::showConnectionType()
{
    if (TypeChosen)
        return;
    const toAssistantPermissions kept = toAssistantPermissions::of(makeConnectionOtions(false));
    ConnectionType->setCurrentIndex(kept.known ? kept.type : -1);
}

// Before a production database is made less than that, the user is asked
void toNewConnection::agreeToType()
{
    const int type = ConnectionType->currentIndex();
    const toConnectionOptions login = makeConnectionOtions(false);
    const toAssistantPermissions kept = toAssistantPermissions::of(login);
    if (type < 0 || !kept.known || !kept.production() || type == kept.type)
        return;
    const QString name = login.name.isEmpty() ? login.username + "@" + (login.host.isEmpty() ? login.database : login.database + "." + login.host) : login.name;
    if (!toAssistantPermissions::mayLower(this, name, type))
        ConnectionType->setCurrentIndex(kept.type);
}

void toNewConnection::keepConnectionType(toConnection *made)
{
    toAssistantPermissions said;
    said.type = ConnectionType->currentIndex();
    if (said.type < 0)
        return;
    const toConnectionOptions login = makeConnectionOtions(false);
    const toAssistantPermissions kept = made ? toAssistantPermissions::of(*made) : toAssistantPermissions::of(login);
    if (kept.known && kept.type == said.type)
        return;
    if (made)
        said.store(*made);
    else
        said.store(login);
}

QStringList toNewConnection::chosenOptions() const
{
    // "name=value" for each choice that is not at its default: a connection
    // saved before the choice was there is the same connection still
    QStringList chosen;
    for (const auto choices = OptionGroup->findChildren<QComboBox *>(); const QComboBox *choice : choices)
        if (choice->currentText() != choice->property("optionDefault").toString())
            chosen << choice->property("optionName").toString() + "=" + choice->currentText();
    return chosen;
}

void toNewConnection::done(int r)
{
    if (r == QDialog::Rejected)
    {
        QDialog::done(r);
        return;
    }

    agreeToType();
    NewConnection = makeConnection(/*savePrefs*/true, /*test connection*/false);
    if (!NewConnection)
        return;
    keepConnectionType(NewConnection);

    writeSettings(false);
    QDialog::done(r);
}


void toNewConnection::previousCellChanged(const QModelIndex & current)
{
    loadPrevious(current);
}


void toNewConnection::changeProvider(int current)
{
    try
    {
        QString provider = getCurrentProvider();
        if (provider.isNull() || provider.isEmpty())
            return;

        toConnectionProvider const& ProviderRef = toConnectionProviderRegistrySing::Instance().get(provider);

        // Database provider Hosts
        bool oldStateH = Host->blockSignals(true);
        Host->clear();
        Username->clear();
        Password->clear();
        ++PasswordRead;
        PasswordPending = false;
        Password->setPlaceholderText(QString());
        for (const auto hosts = ProviderRef.hosts(); QString const &host : hosts)
        {
            if (host.isEmpty())
                continue;
            Host->addItem(host); // This might also call changeHost(), unless blockSignals == true
        }
        Host->blockSignals(oldStateH);

        // Database provider Hosts
        Database->clear();

        if (Provider->currentText().startsWith("Oracle")) // TODO add provider property
        {
            SchemaLabel->show();
            Schema->show();
        }
        else
        {
            SchemaLabel->hide();
            Schema->hide();
        }

        // Default connection parameters
        DefaultUser = ProviderRef.defaultConnection()["USER"];
        DefaultPort = ProviderRef.defaultConnection()["PORT"].toInt();
        DefaultHost = ProviderRef.defaultConnection()["HOST"];
        DefaultDatabase = ProviderRef.defaultConnection()["DB"];
        Username->setPlaceholderText(DefaultUser);
        Port->setValue(DefaultPort);
        Host->lineEdit()->setPlaceholderText(DefaultHost);
        Database->lineEdit()->setPlaceholderText(DefaultDatabase);

        if (Provider->currentText().startsWith(ORACLE_TNSCLIENT) || getCurrentProvider() == "QODBC")
        {
            HostLabel->hide();
            Host->hide();
            PortLabel->hide();
            Port->hide();
            QList<QString> databases = ProviderRef.databases("", Username->text(), Password->text());
            for (QString const &s : std::as_const(databases))
            {
                Database->addItem(s);
            }
        }
        else
        {
            HostLabel->show();
            Host->show();
            PortLabel->show();
            Port->show();
        }

        // Database connection options
        // (the group's own: a list's inner widgets go with it)
        QList<QWidget *> widgets = OptionGroup->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly);
        for (QWidget *w : std::as_const(widgets))
            delete w;

        QList<QString> options = toConnectionProviderRegistrySing::Instance().get(provider).options();
        for (QString option : std::as_const(options))
        {

            if (option == "-")
                continue;

            // a choice, "name=a|*b|c" (core/toconnectionprovider.h): a list
            // under its name. Label and list are the group's own children,
            // as the boxes are: the loop above deletes every one of them
            if (option.contains('='))
            {
                const QString name = option.section('=', 0, 0);
                QLabel *label = new QLabel(name + ":", OptionGroup);
                QComboBox *choice = new QComboBox(OptionGroup);
                choice->setObjectName("option_" + name);
                choice->setProperty("optionName", name);
                for (QString value : option.section('=', 1).split('|'))
                {
                    if (value.startsWith("*"))
                    {
                        value = value.mid(1);
                        choice->setProperty("optionDefault", value);
                    }
                    choice->addItem(value);
                }
                choice->setCurrentText(choice->property("optionDefault").toString());
                label->setBuddy(choice);
                OptionGroup->layout()->addWidget(label);
                OptionGroup->layout()->addWidget(choice);
                label->show();
                choice->show();
                continue;
            }

            bool defOn = false;
            if (option.startsWith("*"))
            {
                defOn = true;
                option = option.mid(1);
            }

            QCheckBox *ow = new QCheckBox(OptionGroup);
            ow->setText(option);
            ow->setChecked(defOn);
            OptionGroup->layout()->addWidget(ow);
            ow->show();
        }

        if (options.empty())
            OptionGroup->hide();
        else
            OptionGroup->show();
    }
    catch (const QString &str)
    {
        Utils::toStatusMessage(str);
    }
}


void toNewConnection::changeHost(void)
{
    QString prov = getCurrentProvider();

    try
    {
        if (Host->isVisible() || prov == "Oracle" || prov == "QODBC")
        {
            QString host = Host->currentText();
            if (Provider->currentText() == ORACLE_TNSCLIENT)
                host = "SQL*Net";
            QList<QString> databases = toConnectionProviderRegistrySing::Instance().get(prov).databases(host, Username->text(), Password->text());
            QString current = Database->currentText();

            Database->clear();
            for (QString const &s : std::as_const(databases))
            {
                Database->addItem(s);
            }
            Database->lineEdit()->setText(current);
        }
    }
    catch (const QString &str)
    {
        Database->clear();
        Utils::toStatusMessage(str);
    }
}


void toNewConnection::importSaved(QWidget *parent)
{
    // the dialog knows how the list is read and written; it is not shown
    toNewConnection dialog(parent);
    dialog.importOver(parent);
}

void toNewConnection::exportSaved(QWidget *parent)
{
    toNewConnection dialog(parent);
    dialog.exportOver(parent);
}

void toNewConnection::importButton_clicked()
{
    importOver(this);
}

void toNewConnection::exportButton_clicked()
{
    exportOver(this);
}

void toNewConnection::importOver(QWidget *over)
{
    toConnectionImport dia(over);
    if (!dia.exec())
        return;

    Previous->setSortingEnabled(false);

    int notKept = 0;
    for (const auto values = dia.availableConnections().values(); const toConnectionOptions &opt : values)
    {
        // one that is saved already is left as it is; from a file of TOra's
        // own export it takes the password the file has for it
        if (connectionModel()->findConnection(opt) < 0)
            connectionModel()->append(opt);
        else if (!dia.fromToraFile())
            continue;
        if (opt.password.isEmpty())
            continue;
        // the password it brings goes to the keychain, as one typed here does
        if (Remembered)
            toPasswordStore::instance().write(toSavedPasswords::key(opt.provider, opt.username, opt.host, opt.port, opt.database), opt.password, {});
        else
            ++notKept;
    }
    writeSettings(false);

    Previous->setSortingEnabled(true);
    if (notKept > 0)
        TOMessageBox::information(over, tr("Import Connections"),
                                  tr("The connections were imported without the %n password(s) that came with them: "
                                     "\"Remember passwords\" is not ticked.", nullptr, notKept));
}

void toNewConnection::exportOver(QWidget *over)
{
    // what is saved now, the row being edited included
    writeSettings(false);
    const QMap<int, toConnectionOptions> saved = connectionModel()->availableConnections();
    if (saved.isEmpty())
    {
        TOMessageBox::information(over, tr("Export Connections"), tr("There are no saved connections to export."));
        return;
    }
    toConnectionExport dialog(saved.values(), over);
    dialog.run();
}

void toNewConnection::searchEdit_textEdited(const QString & text)
{
    proxyModel()->setFilterWildcard(QString("*%1*").arg(text));
}

void toNewConnection::testConnectionButton_clicked()
{
    toConnection * c = makeConnection(/*savePrefs*/false, /*test connection*/ true);
    if (c)
    {
        QMessageBox::information(this->parentWidget(),
                                 tr("Connection succeeded"),
                                 tr("Connection succeeded")
                                );
        toConnectionRegistry::discard(c);
    }
}

void toNewConnection::saveConnectionButton_clicked()
{
    saveForm(false);
}

void toNewConnection::saveAsNew()
{
    saveForm(true);
}

void toNewConnection::saveForm(bool asNew)
{
    // A saved connection that was picked is changed to what the form holds,
    // its address as much as its name; with a new address the old row would
    // else stay beside the new one.
    const bool known = HasPicked && findHistory(Picked.provider, Picked.username, Picked.host, Picked.database, Picked.schema, Picked.port) >= 0;
    const bool moved = known && (Picked.provider != Provider->currentText() || Picked.username != Username->text()
                                 || Picked.host != Host->currentText() || Picked.database != Database->currentText()
                                 || Picked.schema != Schema->text() || Picked.port != Port->value());
    const bool taken = findHistory(Provider->currentText(), Username->text(), Host->currentText(), Database->currentText(),
                                   Schema->text(), Port->value()) >= 0;
    if (moved && !taken && !asNew)
    {
        const toConnectionOptions old = Picked;
        for (int row = 0; row < connectionModel()->rowCount(QModelIndex()); ++row)
        {
            const toConnectionOptions each = connectionModel()->availableConnection(
                                                 connectionModel()->data(connectionModel()->index(row, 0), Qt::DisplayRole).toInt());
            if (each.provider == old.provider && each.username == old.username && each.host == old.host
                    && each.database == old.database && each.schema == old.schema && each.port == old.port)
            {
                connectionModel()->removeRow(row, QModelIndex());
                break;
            }
        }
        // its password goes with it: the one in the form is written by
        // Save; one that is not in the form is moved
        const QString oldKey = toSavedPasswords::key(old.provider, old.username, old.host, old.port, old.database);
        const QString newKey = passwordKey();
        if (oldKey != newKey)
        {
            if (!Remembered || Password->text().isEmpty())
                toPasswordStore::instance().read(oldKey, [oldKey, newKey](const toPasswordStore::Outcome &read)
                {
                    if (read.ok && !read.missing && !read.password.isEmpty())
                        toPasswordStore::instance().write(newKey, read.password, [oldKey](const toPasswordStore::Outcome &written)
                        {
                            if (written.ok)
                                toPasswordStore::instance().remove(oldKey, {});
                        });
                });
            else
                forgetPassword(old);
        }
        Utils::toStatusMessage(tr("The saved connection was changed to %1@%2").arg(Username->text(), Host->currentText()), false, false);
    }
    agreeToType();
    keepConnectionType(nullptr);
    writeSettings(true);
    saveShownPassword();
    // what is in the form is now the saved connection that further changes are made to
    HasPicked = false;
    const int at = findHistory(Provider->currentText(), Username->text(), Host->currentText(), Database->currentText(),
                               Schema->text(), Port->value());
    if (at >= 0)
    {
        Picked = connectionModel()->availableConnection(at);
        HasPicked = true;
    }
}

toConnection* toNewConnection::makeConnection(bool savePrefs, bool test)
{
    try
    {
        waitForSavedPassword();
        toConnectionOptions opts = makeConnectionOtions(test);

        // checks for existing connection (a test always gets one of its own:
        // it is discarded afterwards)
        for (const auto connections = toConnectionRegistrySing::Instance().connections(); toConnection *conn : connections)
        {
            if (!test && opts == *conn)
            {
                if (!opts.name.isEmpty())
                    conn->setName(opts.name);
                return conn;
            }
        }

        toConnection *retCon = new toConnection(opts);

        // an expired password was changed while connecting (Oracle asks for
        // the new one): that one is saved, not the one typed here, with
        // which the next start failed to log in
        if (retCon->password() != Password->text())
            Password->setText(retCon->password());

        if (savePrefs)
        {
            writeSettings(true);
            // after the login: a password that does not log in is not kept
            saveShownPassword();
        }

        return retCon;
    }
    catch (const QString &exc)
    {
        QString str = tr("Unable to connect to the database.\n");
        str.append(exc);
        TOMessageBox::information(this->parentWidget(),
                                  tr("Unable to connect to the database"),
                                  str);
        return NULL;
    }
}

toConnectionOptions toNewConnection::makeConnectionOtions(bool test) const
{
    QString database = Database->currentText();

    int port = Port->value();

    // (hidden by the provider, not because the dialog is not shown yet)
    QString host;
    if (Host->isVisibleTo(this))
        host = Host->currentText();
    if (Port->isVisibleTo(this) && Port->value() != 0 && Port->value())
        host += ":" + QString::number(Port->value());
    if (Provider->currentText().startsWith(ORACLE_INSTANTCLIENT))
    {
        // create the rest of the connect string. this will work
        // without an ORACLE_HOME.
        database = "//" + Host->currentText() +
                   ":" + QString::number(port) +
                   "/" + database;
        host = "";
    }

    QString schema;
    if (Schema->isVisible())
        schema = Schema->text();

    QString color = colorComboBox->itemData(colorComboBox->currentIndex()).toString();

    // This connection is just for testing. Do not run any BG queries.
    QSet<QString> options;
    if(test)
        options.insert("TEST");

    QList<QCheckBox *> widgets = OptionGroup->findChildren<QCheckBox *>();
    for (QCheckBox *box : std::as_const(widgets))
    {
        if (box->isChecked())
        {
            // ug. this is awesome. i broke it when i added
            // accelerators.
            options.insert(box->text().replace("&", ""));
        }
    }
    for (const QString &chosen : chosenOptions())
        options.insert(chosen);

    toConnectionOptions opts(getCurrentProvider()
                             , host
                             , database
                             , Username->text()
                             , Password->text()
                             , schema
                             , color
                             , port
                             , options);
    opts.name = ConnectionName->text().simplified();
    opts.savedAs = passwordKey();
    return opts;
}

bool toNewConnection::eventFilter(QObject *obj, QEvent *event)
{
	if (obj == searchEdit && event->type() == QEvent::KeyPress)
	{
		QKeyEvent *keyEvent = static_cast<QKeyEvent *>(event);
		if(keyEvent->key() == Qt::Key_Down)
			Previous->setFocus(Qt::OtherFocusReason);
	}
	return QObject::eventFilter(obj, event);
}

void toNewConnection::previousMenu(const QPoint &pos)
{
    Q_UNUSED(pos);
    PreviousContext->exec(QCursor::pos());
}

void toNewConnection::historyDelete()
{
    QModelIndex index = proxyModel()->mapToSource(Previous->currentIndex());
    const toConnectionOptions gone = connectionModel()->availableConnection(connectionModel()->data(connectionModel()->index(index.row(), 0), Qt::DisplayRole).toInt());
    connectionModel()->removeRow(index.row(), QModelIndex());
    forgetPassword(gone);

    writeSettings(false);
    readSettings();
}


toConnectionModel* toNewConnection::connectionModel()
{
    if (!m_connectionModel)
        m_connectionModel = new toConnectionModel;
    return m_connectionModel;
}


QSortFilterProxyModel* toNewConnection::proxyModel()
{
    if (!m_proxyModel)
    {
        m_proxyModel = new QSortFilterProxyModel;
        m_proxyModel->setSourceModel(connectionModel());
        m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);
        m_proxyModel->setFilterKeyColumn(-1);
    }

    return m_proxyModel;
}
