// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

// What the parts of the smoke test share: every header they use, and the
// helpers that are no members of toSmokeTest.

#include "core/toquestion.h"
#include "main/tosmoketest.h"
#include "tools/todescribe.h"
#include "tools/toinvalid.h"
#include "docklets/toquerymodel.h"
#include "core/tolook.h"
#include "core/toiconsizestyle.h"
#include "core/tomainwindow.h"
#include "widgets/toglobalsetting.h"
#include "tools/tostorage.h"
#include "tools/tostoragedata.h"
#include "tools/tolinechart.h"
#include "tools/toresultstorage.h"
#include "tools/tofilesize.h"
#include "tools/toimportassist.h"
#include "tools/toimportdata.h"
#include "tools/toimportpending.h"
#include "tools/toimportengine.h"
#include "core/topasswordstore.h"
#include "core/tosavedpasswords.h"
#include "core/topolicy.h"
#include "main/toconnectionexport.h"
#include "core/toglobalconfiguration.h"
#include "core/tographviz.h"
#include "core/toeditortheme.h"
#include <cmath>
#include <QToolBar>
#include <QProgressDialog>
#include <QTemporaryDir>
#include <QTreeView>
#include <QRadioButton>
#include <QProxyStyle>
#include <QtGui/QFontDatabase>
#include <QtWidgets/QSpinBox>
#include <QtGui/QStandardItemModel>
#include <QtCore/QXmlStreamReader>
#include <QtWidgets/QTreeView>
#include <QtCore/QProcess>
#include <QtCore/QStandardPaths>
#include "core/toxlsxwriter.h"
#include "main/tometadataindexdialog.h"
#include "widgets/tohelp.h"
#include "widgets/toabout.h"
#include "main/topreferences.h"
#include "main/tonewconnection.h"
#include "core/tofilemenu.h"
#include "core/toeditmenu.h"
#include "widgets/toresultlistformat.h"
#include "core/toconnectionmodel.h"

#include "assistant/toassistantlog.h"
#include "assistant/toassistantlogview.h"
#include "assistant/toassistantquestion.h"
#include "assistant/toassistantgui.h"
#include "assistant/toassistantsession.h"
#include "tools/toresultplan.h"
#include "tools/tosgastatement.h"
#include "tools/tooraclecluster.h"
#include "core/tooraclefacts.h"
#include "core/toconnectionlife.h"
#include <QtCore/QSemaphore>
#include "widgets/toresultcombo.h"
#include "core/toeventquery.h"
#include "core/todbaviews.h"
#include "tools/tosession.h"
#include "connection/tooracleconfiguration.h"
#include "templates/totemplate.h"
#include "widgets/tohelpsetup.h"
#include "widgets/tohelp.h"
#include "widgets/toworkingwidget.h"
#include "assistant/toassistanttools.h"
#include "result/toresulttabledata.h"
#include "tools/toresulttableviewedit.h"
#include "widgets/toresultmodeledit.h"
#include "core/todatabaseconfig.h"
#include "core/toconnectionprovider.h"
#include "core/tobugreport.h"
#include "core/toreleasecheck.h"
#include "core/toupdater.h"
#include "core/toraversion.h"
#include "core/tosql.h"
#include "core/utils.h"
#include "core/toquery.h"
#include "core/tolog.h"
#include "debugger/todebugenginedbmsdebug.h"
#include "debugger/todebugenginejdwp.h"
#include "debugger/todebugsettings.h"
#include "debugger/todebugtest.h"
#include <QWindow>
#include <bit>
#include "debugger/todebuglog.h"
#include "tools/toplsqltext.h"
#include "tools/toplsqleditor.h"
#include "core/tosettingtab.h"
#include "widgets/toresultschema.h"
#include "widgets/torefreshcombo.h"
#include "tools/totuning.h"
#include "tools/toprofiler.h"
#include "tools/totuningfileio.h"
#include <QtGui/QClipboard>
#include <QtCore/QMimeData>
#include <QtCore/QScopedValueRollback>
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QTableView>
#include "debugger/todebugsession.h"
#include "debugger/todebugcalldialog.h"
#include <QInputDialog>
#include <QTableWidget>
#include <QContextMenuEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QFileSystemModel>
#include <QToolButton>
#include <QTimer>
#include <QScrollBar>
#include "debugger/todebugwindow.h"
#include "editor/todebugtext.h"
#include "debugger/todebugroutines.h"
#include "core/toconnectionsubloan.h"
#include "core/toconnectionsub.h"
#include "core/tolistviewformatter.h"
#include "core/tolistviewformatteridentifier.h"
#include "core/tolistviewformatterfactory.h"
#include "parsing/toscriptsplit.h"
#include "core/tometadataindex.h"
#include "core/tometadataindexer.h"
#include "editor/tocomplpopup.h"
#include "editor/toworksheettext.h"
#include "core/toconnection.h"
#include "core/totunnel.h"
#include "core/toconnectionoptions.h"
#include "core/toconnectionregistry.h"
#include "core/tooracleconst.h"
#include "connection/toqsqlprovider.h"
#include "core/totool.h"
#include "editor/toworksheettext.h"
#include "main/tomessage.h"
#include "core/toxlsxreader.h"
#include "core/tocsvreader.h"
#include "core/toimportcopy.h"
#include "tools/toresultcode.h"
#include "core/toextract.h"
#include "tools/tobrowser.h"
#include "tools/toanalyze.h"
#include "tools/tosecurity.h"
#include "tools/tosecuritytreemodel.h"
#include "tools/tobrowsercodewidget.h"
#include "tools/tobrowserschemawidget.h"
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QLabel>
#include <QtWidgets/QTreeWidget>
#include "editor/tosqltext.h"
#include "editor/tomodeleditor.h"
#include "core/todocklet.h"
#include <QGraphicsView>
#include <QGraphicsScene>
#include <QPlainTextEdit>
#include <QTextEdit>
#include <QtWidgets/QAbstractItemView>
#include "tools/toresulttableindexes.h"
#include "tools/toresulttableview.h"
#include "tools/toresultcols.h"
#include "tools/toworksheet.h"
#include "core/toownlibrary.h"
#include "result/toresultlock.h"
#include "widgets/toworkspace.h"

#include <Qsci/qsciscintilla.h>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QElapsedTimer>
#include <QMainWindow>
#include <QStatusBar>
#include <functional>
#include <thread>
#include <atomic>
#include "dotgraph.h"
#include <QtCore/QTemporaryFile>
#include "graphexporter.h"
#include <QtCore/QTemporaryDir>
#include <QtWidgets/QPushButton>
#include <QtWidgets/QDialogButtonBox>
#ifdef Q_OS_LINUX
#include <sys/resource.h>
#include <csignal>
#endif
#include <QtCore/QEventLoop>
#include <QtCore/QPointer>
#include <QtCore/QRegularExpression>
#include <QtCore/QSettings>
#include <QtCore/QTimer>
#include <QtCore/QRandomGenerator>
#include <QtWidgets/QApplication>
#include <QtWidgets/QAbstractButton>
#include <QtWidgets/QMenu>
#include <QtWidgets/QToolButton>
#include <QtCore/QDir>
#include <QtWidgets/QListWidget>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QDialog>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QCheckBox>
#include "widgets/tosearch.h"
#include "editor/toeditglobals.h"
#include <QtWidgets/QComboBox>
#include <QtWidgets/QMainWindow>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QProgressDialog>
#include <QtWidgets/QTabWidget>
#include <QtWidgets/QTreeWidget>
#include <QtWidgets/QTableView>

#include <cstdio>
#include <cstdlib>


inline QString fromEnvironment(const char *name)
{
    return QString::fromLocal8Bit(qgetenv(name));
}

// The end of the test: without the questions of a program that is closed
// with work open, but not without stopping the tunnel it started.
[[noreturn]] inline void leave(int code)
{
    toTunnelProcess::instance().stop();
    fflush(stdout);
    std::_Exit(code);
}

// After Run Script the SQL Editor shows Script Output: a step that reads the
// grid or the list of messages puts that tab in front first, as a user would.
inline void frontTab(toToolWidget *tool, const QString &name)
{
    for (QTabWidget *tabs : tool->findChildren<QTabWidget*>())
        for (int i = 0; i < tabs->count(); i++)
            if (tabs->tabText(i).remove(QChar('&')) == name)
            {
                tabs->setCurrentIndex(i);
                return;
            }
}

// Run Script's question after a failed statement. By its words as well as
// its title: a message box has no title on macOS.
inline bool isScriptQuestion(const QWidget *dialog)
{
    if (dialog->windowTitle() == "Direct Execute Error")
        return true;
    const QMessageBox *box = qobject_cast<const QMessageBox*>(dialog);
    return box && box->text().contains("Stop the script here, or continue with the next statement?");
}
