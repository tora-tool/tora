// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "core/toeditortheme.h"
#include "tools/toobjectchange.h"

#include "core/toconnection.h"
#include "core/toeventquery.h"
#include "core/toquery.h"
#include "core/toquestion.h"

#include <QtGui/QClipboard>
#include <QtGui/QFontDatabase>
#include <QtGui/QGuiApplication>

#include <memory>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QDialogButtonBox>
#include <QtWidgets/QFormLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QSpinBox>
#include <QtWidgets/QVBoxLayout>

toObjectChange::toObjectChange(toConnection &connection, const QString &title, const QString &apply, QWidget *parent)
    : QDialog(parent)
    , Connection(connection)
{
    setObjectName("objectChange");
    setWindowTitle(title);
    QVBoxLayout *all = new QVBoxLayout(this);
    all->setContentsMargins(21, 18, 21, 16);
    all->setSpacing(14);

    // where the change goes: the connection clicked, which need not be the one in front
    Target = new QLabel(this);
    Target->setObjectName("objectChangeTarget");
    Target->setWordWrap(true);
    Target->setTextInteractionFlags(Qt::TextSelectableByMouse);
    Target->hide();
    all->addWidget(Target);

    Fields = new QFormLayout;
    Fields->setRowWrapPolicy(QFormLayout::WrapAllRows);
    Fields->setVerticalSpacing(6);
    all->addLayout(Fields);

    Note = new QLabel(this);
    Note->setObjectName("objectChangeNote");
    Note->setWordWrap(true);
    Note->hide();
    all->addWidget(Note);

    Caution = new QLabel(this);
    Caution->setObjectName("objectChangeCaution");
    Caution->setWordWrap(true);
    Caution->setStyleSheet("font-weight: bold; color: #d9822b;");
    Caution->hide();
    all->addWidget(Caution);

    QHBoxLayout *over = new QHBoxLayout;
    over->addWidget(new QLabel(tr("SQL preview"), this));
    over->addStretch();
    QPushButton *copy = new QPushButton(tr("Copy SQL"), this);
    copy->setObjectName("objectChangeCopy");
    copy->setAutoDefault(false);
    over->addWidget(copy);
    QVBoxLayout *preview = new QVBoxLayout;
    preview->setSpacing(4);
    preview->addLayout(over);
    Shown = new QPlainTextEdit(this);
    Shown->setObjectName("objectChangeSql");
    Shown->setReadOnly(true);
    Shown->setFont(toEditorTheme::fixedFont());
    Shown->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    // two to six lines before it scrolls
    const int line = Shown->fontMetrics().lineSpacing();
    Shown->setMinimumSize(578, 3 * line + 16);
    Shown->setMaximumHeight(7 * line + 16);
    preview->addWidget(Shown);
    Policy = new QLabel(this);
    Policy->setObjectName("objectChangePolicy");
    Policy->setEnabled(false);
    preview->addWidget(Policy);
    all->addLayout(preview);
    connect(copy, &QPushButton::clicked, this, [this]() { QGuiApplication::clipboard()->setText(Shown->toPlainText()); });

    Said = new QLabel(this);
    Said->setObjectName("objectChangeSaid");
    Said->setWordWrap(true);
    Said->setTextInteractionFlags(Qt::TextSelectableByMouse);
    Said->hide();
    all->addWidget(Said);
    all->addStretch();

    QDialogButtonBox *buttons = new QDialogButtonBox(this);
    Apply = buttons->addButton(apply, QDialogButtonBox::AcceptRole);
    Apply->setObjectName("objectChangeApply");
    Cancel = buttons->addButton(QDialogButtonBox::Cancel);
    Cancel->setObjectName("objectChangeCancel");
    Apply->setDefault(true);
    all->addWidget(buttons);
    connect(Apply, &QPushButton::clicked, this, &toObjectChange::send);
    connect(Cancel, &QPushButton::clicked, this, &toObjectChange::reject);
    // the connection going: nothing of it may be used after this
    connect(&connection, &toConnection::closing, this, [this]()
    {
        delete Running;
        for (toEventQuery *read : findChildren<toEventQuery*>())
            delete read;
        QDialog::reject();
    });
}

void toObjectChange::reject()
{
    // Cancel, Escape and the window's own close: while a statement runs they
    // end that statement and the window stays, to say what became of it
    if (Running)
    {
        if (Stopping)
            return;
        Stopping = true;
        Left.clear();
        Said->setStyleSheet(QString());
        Said->setText(tr("Stopping..."));
        Said->show();
        Running->stop();
        return;
    }
    QDialog::reject();
}

void toObjectChange::setNote(const QString &text)
{
    Note->setText(text);
    Note->setVisible(!text.isEmpty());
}

void toObjectChange::setTarget(const QString &object)
{
    Target->setTextFormat(Qt::RichText);
    Target->setText(tr("On %1<br><tt>%2</tt>").arg(Connection.description(false).toHtmlEscaped(), object.toHtmlEscaped()));
    Target->show();
}

void toObjectChange::setDestructive()
{
    Destructive = true;
    toQuestion::destroys(Apply);
    Apply->setDefault(false);
    Apply->setAutoDefault(false);
    Cancel->setDefault(true);
    Cancel->setFocus();
    Apply->setStyleSheet("QPushButton:enabled { background: #c2362f; border-color: #c2362f; color: white; }"
                         "QPushButton:enabled:hover { background: #d4453d; }");
}

void toObjectChange::say(const QString &text)
{
    Said->setStyleSheet("color: #e5484d;");
    Said->setText(text);
    Said->show();
}

void toObjectChange::read(const QString &sql, const toQueryParams &params, int values, std::function<void(const QList<QStringList> &)> then)
{
    toEventQuery *query = nullptr;
    try
    {
        query = new toEventQuery(this, Connection, sql, params, toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        say(why);
        return;
    }
    Reads++;
    auto rows = std::make_shared<QList<QStringList>>();
    connect(query, &toEventQuery::dataAvailable, this, [rows, values](toEventQuery *from)
    {
        try
        {
            while (from->hasMore())
            {
                QStringList row;
                for (int i = 0; i < values; i++)
                    row << (QString) from->readValue();
                rows->append(row);
            }
        }
        catch (...)
        {
            // rows that could not be taken are not a result
            from->setProperty("toReadBroken", true);
        }
    });
    connect(query, &toEventQuery::error, this, [this, query](toEventQuery *, const toConnection::exception &why)
    {
        // an error ends the read; done is not to count it again
        if (query->property("toReadOver").toBool())
            return;
        query->setProperty("toReadOver", true);
        Reads--;
        Failed++;
        say(why);
        made();
    });
    connect(query, &toEventQuery::done, this, [this, query, rows, then]()
    {
        query->deleteLater();
        if (query->property("toReadOver").toBool())
            return;
        query->setProperty("toReadOver", true);
        Reads--;
        if (query->property("toReadBroken").toBool())
        {
            Failed++;
            say(tr("What the database answered could not be read."));
        }
        else
            then(*rows);
        made();
    });
    made();
    query->start();
}

QLineEdit *toObjectChange::addText(const QString &label, const QString &value)
{
    QLineEdit *field = new QLineEdit(value, this);
    Fields->addRow(label, field);
    connect(field, &QLineEdit::textChanged, this, &toObjectChange::made);
    return field;
}

QCheckBox *toObjectChange::addCheck(const QString &label, bool on)
{
    QCheckBox *field = new QCheckBox(label, this);
    field->setChecked(on);
    Fields->addRow(QString(), field);
    connect(field, &QCheckBox::toggled, this, &toObjectChange::made);
    return field;
}

QComboBox *toObjectChange::addChoice(const QString &label, const QStringList &choices)
{
    QComboBox *field = new QComboBox(this);
    field->addItems(choices);
    Fields->addRow(label, field);
    connect(field, &QComboBox::currentIndexChanged, this, &toObjectChange::made);
    return field;
}

QSpinBox *toObjectChange::addNumber(const QString &label, int low, int high, int value)
{
    QSpinBox *field = new QSpinBox(this);
    field->setRange(low, high);
    field->setValue(value);
    Fields->addRow(label, field);
    connect(field, &QSpinBox::valueChanged, this, &toObjectChange::made);
    return field;
}

void toObjectChange::setCaution(const QString &text)
{
    Caution->setText(text);
    Caution->setVisible(!text.isEmpty());
}

void toObjectChange::setStatements(std::function<QStringList()> make)
{
    Make = std::move(make);
    made();
}

void toObjectChange::usable(bool on)
{
    for (int i = 0; i < Fields->count(); i++)
        if (QWidget *field = Fields->itemAt(i)->widget())
            field->setEnabled(on);
    Cancel->setText(on ? tr("Cancel") : tr("Stop"));
}

void toObjectChange::stopped()
{
    Stopping = false;
    Left.clear();
    // not an error and not a result: in the window's own text color
    Said->setStyleSheet(QString());
    Said->setText(tr("Stop requested. Check the object before retrying."));
    Said->show();
    usable(true);
    made();
}

void toObjectChange::made()
{
    if (!Make || Running)
        return;
    Now = Make();
    QString text;
    for (const QString &one : std::as_const(Now))
        // a block ends itself: shown as a script would hold it
        text += one + (one.trimmed().endsWith(QLatin1Char(';')) ? QLatin1String("\n/\n") : QLatin1String(";\n"));
    Shown->setPlainText(text);
    // a field whose start could not be read would send a guess
    Policy->setText(Failed ? tr("Something this window needs could not be read. Close it and open it again.")
                    : Reads ? tr("Reading from the database...")
                    : !Stated.isEmpty() ? Stated
                    : Now.size() > 1 ? tr("Each statement commits separately.") : tr("Committed as soon as it is done."));
    Apply->setEnabled(!Now.isEmpty() && !Reads && !Failed);
}

void toObjectChange::send()
{
    if (Running || Now.isEmpty() || Reads || Failed)
        return;
    Left = Now;
    Stopping = false;
    Said->setStyleSheet(QString());
    Said->setText(tr("Running..."));
    Said->show();
    Apply->setEnabled(false);
    usable(false);
    next();
}

void toObjectChange::next()
{
    if (Left.isEmpty())
    {
        accept();
        return;
    }
    const QString one = Left.takeFirst();
    try
    {
        Running = new toEventQuery(this, Connection, one, toQueryParams(), toEventQuery::READ_ALL);
    }
    catch (const QString &why)
    {
        failed(why);
        return;
    }
    // a definition joins the transaction on some databases: it is ours to end
    Running->setCommitWhenDone();
    Answered.clear();
    connect(Running, &toEventQuery::dataAvailable, this, [this](toEventQuery *query)
    {
        if (query != Running)
            return;
        try
        {
            const int values = int(query->columnCount());
            while (values > 0 && query->hasMore())
            {
                QStringList row;
                for (int i = 0; i < values; i++)
                    row << (QString) query->readValue();
                Answered << row;
            }
        }
        catch (...)
        {
        }
    });
    connect(Running, &toEventQuery::error, this, [this](toEventQuery *query, const toConnection::exception &why)
    {
        if (query != Running)
            return;
        query->deleteLater();
        Running = nullptr;
        if (Stopping)
            stopped();
        else
            failed(why);
    });
    connect(Running, &toEventQuery::done, this, [this](toEventQuery *query)
    {
        if (query != Running)
            return;
        query->deleteLater();
        Running = nullptr;
        // a stopped statement ends as a finished one does: it is not a success
        if (Stopping)
        {
            stopped();
            return;
        }
        // some statements end without an error and tell their failure in rows
        const QString wrong = Check ? Check(Answered) : QString();
        if (wrong.isEmpty())
            next();
        else
            failed(wrong);
    });
    Running->start();
}

void toObjectChange::failed(const QString &why)
{
    const int sent = Now.size() - Left.size();
    Left.clear();
    Said->setStyleSheet("color: #e5484d;");
    Said->setText(sent > 1 ? tr("Statement %1 failed, the ones before it were carried out:\n%2").arg(sent).arg(why) : why);
    Said->show();
    usable(true);
    made();
}
