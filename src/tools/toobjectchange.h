// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include <QtCore/QPointer>
#include <QtCore/QStringList>
#include <QtWidgets/QDialog>

#include "core/toqvalue.h"

#include <functional>

class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class toConnection;
class toEventQuery;

/** A change to one object of the database, asked for from a menu: a few
 * fields, the statements they make shown as they will be sent, and a button
 * that sends them. Nothing is sent before that button; an error stays in the
 * window with the fields as they were.
 *
 * The statements run in the background on a session of the connection's
 * pool and are committed when they are done.
 */
class toObjectChange : public QDialog
{
        Q_OBJECT;
    public:
        /** @param apply the word on the button that sends: "Drop", "Rename" */
        toObjectChange(toConnection &connection, const QString &title, const QString &apply, QWidget *parent);

        QLineEdit *addText(const QString &label, const QString &value = QString());
        QCheckBox *addCheck(const QString &label, bool on = false);
        QComboBox *addChoice(const QString &label, const QStringList &choices);
        QSpinBox *addNumber(const QString &label, int low, int high, int value);
        /** A line above the statements for a change that cannot be taken back */
        void setCaution(const QString &text);
        /** What stands under the statements in place of the line about committing: for
         * what changes nothing, or commits in a way of its own */
        void setPolicy(const QString &text)
        {
            Stated = text;
            made();
        }
        /** For a statement that answers with rows about how it went: what
         * reads them. A text back is the failure, shown as an error is, and
         * the window stays; an empty one is success. */
        void setResultCheck(std::function<QString(const QList<QStringList> &)> check)
        {
            Check = std::move(check);
        }
        /** The rows the last statement answered with */
        const QList<QStringList> &results() const
        {
            return Answered;
        }
        /** A quiet line about what the change covers */
        void setNote(const QString &text);
        /** The object the change is made to, as the statements name it; shown
         * with the connection, so that it is plain where the change goes */
        void setTarget(const QString &object);
        /** A change that removes something: giving up is the default button,
         * Enter does not send, and the sending button is marked */
        void setDestructive();

        /** Reads rows of the dictionary in the background for a field of
         * the window. Nothing can be sent until they are there; an error is
         * shown in the window. @param then gets the rows, each of that many values. */
        void read(const QString &sql, const toQueryParams &params, int values, std::function<void(const QList<QStringList> &)> then);
        /** The fields changed from outside: make the statements again */
        void remake()
        {
            made();
        }
        /** What cannot be done, said in the window in place of a result */
        void say(const QString &text);

        /** What makes the statements from the fields; none: the button is off.
         * Call after the fields are added. */
        void setStatements(std::function<QStringList()> make);

        /** The statements as they stand */
        QStringList statements() const
        {
            return Now;
        }
    public slots:
        void reject() override;
    private:
        void made();
        void stopped();
        void usable(bool on);
        void send();
        void next();
        void failed(const QString &why);

        toConnection &Connection;
        QFormLayout *Fields;
        QLabel *Target, *Note, *Caution, *Said, *Policy;
        bool Destructive = false, Stopping = false;
        // reads under way, and reads that failed: after one nothing is sent from this window
        int Reads = 0, Failed = 0;
        QPlainTextEdit *Shown;
        QPushButton *Apply, *Cancel;
        std::function<QStringList()> Make;
        QStringList Now, Left;
        QString Stated;
        std::function<QString(const QList<QStringList> &)> Check;
        QList<QStringList> Answered;
        QPointer<toEventQuery> Running;
};
