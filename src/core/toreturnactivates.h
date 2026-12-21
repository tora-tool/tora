// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QEvent>
#include <QtGui/QKeyEvent>
#include <QtWidgets/QAbstractItemView>

/** Return on a row activates it on every platform.
 *
 * On macOS Qt keeps Return for editing a row and activates with a double click
 * only, so a list that opens or connects on activation did nothing for the key.
 * Elsewhere Qt activates by itself and this adds nothing.
 */
class toReturnActivates : public QObject
{
    public:
        explicit toReturnActivates(QAbstractItemView *view) : QObject(view), View(view)
        {
#ifdef Q_OS_MACOS
            view->installEventFilter(this);
#endif
        }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if (watched == View && event->type() == QEvent::KeyPress)
            {
                const QKeyEvent *key = static_cast<QKeyEvent*>(event);
                const bool plain = !(key->modifiers() & ~Qt::KeypadModifier);
                if (plain && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)
                        && View->currentIndex().isValid()
                        && !(View->model()->flags(View->currentIndex()) & Qt::ItemIsEditable))
                {
                    emit View->activated(View->currentIndex());
                    return true;
                }
            }
            return QObject::eventFilter(watched, event);
        }

    private:
        QAbstractItemView *View;
};
