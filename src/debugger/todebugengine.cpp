// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "debugger/todebugengine.h"

#include "debugger/todebuglog.h"

void toDebugRegisterTypes()
{
    qRegisterMetaType<toDebugUnit>();
    qRegisterMetaType<toDebugCall>();
    qRegisterMetaType<toDebugBreakpoint>();
    qRegisterMetaType<QList<toDebugBreakpoint>>();
    qRegisterMetaType<toDebugFrame>();
    qRegisterMetaType<QList<toDebugFrame>>();
    qRegisterMetaType<toDebugValue>();
    qRegisterMetaType<QList<toDebugValue>>();
    qRegisterMetaType<toDebugStop>();
    qRegisterMetaType<toDebugOutcome>();
}

toDebugEngine::toDebugEngine()
{
    toDebugRegisterTypes();
}

toDebugEngine::~toDebugEngine() = default;

void toDebugEngine::requestStop()
{
    m_stopRequested.store(true);
    TODEBUGLOG(QStringLiteral("engine"), QStringLiteral("break sent to the target"));
    interruptTarget();
}

void toDebugEngine::abandon()
{
    m_abandoned.store(true);
    TODEBUGLOG(QStringLiteral("engine"), QStringLiteral("target abandoned"));
    abandonTarget();
}

void toDebugEngine::begin(quint64 run, const toDebugCall &call, const QList<toDebugBreakpoint> &breakpoints)
{
    m_run = run;
    m_stopRequested.store(false);
    start(call, breakpoints);
}
