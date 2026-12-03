#pragma once

// Moved unchanged from ts_log/toostream.h, so that the TLOG stream needs no
// Qt Widgets: TOra 3's log widget, which toMain still creates. Since 4.x
// the Logging docklet reads toLog instead, and nothing writes here.

#include "core/tosingleton.h"
#include "core/tora_export.h"

#include <QtCore/QObject>
#include <QPlainTextEdit>

/** This widget holds logging information
 * It can we owned by Splash screen or MainWindow
 * The singleton does not control the lifetime of this widget. It is deleted by it's parent widget - if any
 * */
typedef toSingleton<QPlainTextEdit, toSingletonNoDestroy> toLoggingWidgetSingle;

class TORA_EXPORT toSender : public QObject
{
        Q_OBJECT;
    public:
        toSender()
            : QObject(NULL)
            , initialized(false)
        {
            QPlainTextEdit const& e = toLoggingWidgetSingle::Instance();
            connect(this, &toSender::send, &e, &QPlainTextEdit::appendPlainText, Qt::QueuedConnection);

            initialized = true;
        };

        void emit_send(QString const& s)
        {
            if (initialized)
                emit send(s);
        }

    signals:

        void send(QString const& s);
    private:
        bool initialized;
};

