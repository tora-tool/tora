// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "widgets/tologpane.h"

#include "core/tolog.h"
#include "core/utils.h"
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"
#include "debugger/todebuglog.h"

#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtWidgets/QCheckBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QVBoxLayout>

toLogPane::toLogPane(QWidget *parent)
    : QWidget(parent)
    , Debugger(new QCheckBox(tr("Log the PL/SQL debugger"), this))
    , Lines(new QPlainTextEdit(this))
{
    Lines->setReadOnly(true);
    Lines->setMaximumBlockCount(toLog::Limit);
    Lines->setLineWrapMode(QPlainTextEdit::NoWrap);
    Lines->setFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(ToConfiguration::Editor::ConfCodeFont).toString()));
    // takes the room there is, and asks for little: docked under the tools
    // it may not make a small window taller
    Lines->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    Lines->setMinimumSize(80, 3 * QFontMetrics(Lines->font()).lineSpacing());
    // what was logged before this was made, then what follows; the lines
    // come from any thread, and are added in this one
    Lines->setPlainText(toLog::instance().lines().join(QLatin1Char('\n')));
    connect(&toLog::instance(), &toLog::lineAdded, Lines, &QPlainTextEdit::appendPlainText, Qt::QueuedConnection);

    // The debugger's log is off unless wanted: the switch takes effect at
    // once and is remembered
    Debugger->setObjectName(QStringLiteral("debuggerLog"));
    Debugger->setToolTip(tr("Records every request, reply and change of state of the PL/SQL debugger here, with the time and the thread."));
    Debugger->setChecked(toDebugLog::enabled());
    connect(Debugger, &QCheckBox::toggled, this, [](bool on)
    {
        toDebugLog::setEnabled(on);
        QSettings().setValue(QStringLiteral("Debugger/Log"), on);
    });

    QVBoxLayout *layout = new QVBoxLayout(this);
    layout->setSpacing(4);
    layout->setContentsMargins(6, 4, 0, 0);
    // (its whole height in the smallest pane: the lines give way, not the box)
    Debugger->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    Debugger->setMinimumHeight(Debugger->sizeHint().height());
    layout->addWidget(Debugger);
    layout->addWidget(Lines);
}

void toLogPane::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // switched elsewhere meanwhile: this one shows what holds
    if (Debugger->isChecked() != toDebugLog::enabled())
    {
        const QSignalBlocker quiet(Debugger);
        Debugger->setChecked(toDebugLog::enabled());
    }
}
