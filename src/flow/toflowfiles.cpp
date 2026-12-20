// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#include "flow/toflowfiles.h"

#include "flow/toflowicons.h"
#include "core/tolooktokens.h"
#include "docklets/toviewdirectory.h"

#include <QtCore/QDir>
#include <QtCore/QElapsedTimer>
#include <QtCore/QIdentityProxyModel>
#include <QtGui/QPainter>
#include <QtWidgets/QFileDialog>
#include <QtGui/QFileSystemModel>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>

namespace
{
    // The panel's files with the workspace's own marks for a folder and a file
    class Marked : public QIdentityProxyModel
    {
        public:
            explicit Marked(QFileSystemModel *files, QObject *parent)
                : QIdentityProxyModel(parent)
                , Files(files)
            {
                setSourceModel(files);
            }

            QVariant data(const QModelIndex &index, int role) const override
            {
                if (role == Qt::DecorationRole && index.column() == 0)
                {
                    const toLookTokens &t = toLook::tokens();
                    const bool folder = Files->isDir(mapToSource(index));
                    return QIcon(toFlowIcons::pixmap(folder ? "folder" : "file", folder ? t.soft : t.blue, 17));
                }
                return QIdentityProxyModel::data(index, role);
            }

        private:
            QFileSystemModel *Files;
    };

    // The sheet's own branch background takes the style's arrows away
    class Branches : public QTreeView
    {
        public:
            using QTreeView::QTreeView;
        protected:
            void drawBranches(QPainter *painter, const QRect &rect, const QModelIndex &index) const override
            {
                QTreeView::drawBranches(painter, rect, index);
                // the row for the folder above is a way up, not a folder to open here
                if (!model()->hasChildren(index) || index.data().toString() == QLatin1String(".."))
                    return;
                const int extent = 13;
                const QPixmap arrow = toFlowIcons::pixmap(isExpanded(index) ? "down" : "next", toLook::tokens().soft, extent);
                painter->drawPixmap(QRect(rect.right() - indentation() + (indentation() - extent) / 2 + 1,
                                          rect.center().y() - extent / 2, extent, extent), arrow);
            }
    };
}

toFlowFiles::toFlowFiles(toViewDirectory *panel, QWidget *parent)
    : QWidget(parent)
    , Panel(panel)
{
    setObjectName("flowFiles");
    QVBoxLayout *down = new QVBoxLayout(this);
    down->setContentsMargins(11, 13, 11, 8);
    down->setSpacing(9);
    QHBoxLayout *top = new QHBoxLayout;
    top->setSpacing(4);
    Path = new QLineEdit(this);
    Path->setObjectName("flowFilesPath");
    Path->setToolTip(tr("The folder shown. Type a path and press Enter to go there."));
    top->addWidget(Path, 1);
    const auto button = [&](const QString &tip)
    {
        QToolButton *one = new QToolButton(this);
        one->setObjectName("flowFilesButton");
        one->setAutoRaise(true);
        one->setIconSize(QSize(17, 17));
        one->setFixedSize(30, 30);
        one->setToolTip(tip);
        top->addWidget(one);
        return one;
    };
    Up = button(tr("The folder above"));
    Choose = button(tr("Choose a folder"));
    All = button(tr("Show all files, not only SQL files (the kinds are set in Preferences, Editor, File extensions)"));
    All->setCheckable(true);
    All->setChecked(panel->allFiles());
    down->addLayout(top);

    Tree = new Branches(this);
    Tree->setObjectName("flowFilesTree");
    Marked *files = new Marked(panel->files(), this);
    Tree->setModel(files);
    Tree->setHeaderHidden(true);
    for (int column = 1; column < files->columnCount(); ++column)
        Tree->hideColumn(column);
    Tree->setIndentation(18);
    Tree->setIconSize(QSize(17, 17));
    Tree->setUniformRowHeights(true);
    Tree->setFrameShape(QFrame::NoFrame);
    Tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    Tree->setExpandsOnDoubleClick(false);
    Tree->setSortingEnabled(true);
    Tree->sortByColumn(0, Qt::AscendingOrder);
    down->addWidget(Tree, 1);

    connect(Path, &QLineEdit::returnPressed, this, [this]()
    {
        const QFileInfo typed(QDir::fromNativeSeparators(Path->text().trimmed()));
        if (typed.isDir())
            Panel->findRoot(typed);
        else
            root(Panel->files()->rootPath());
    });
    connect(Up, &QToolButton::clicked, this, [this]()
    {
        QDir above(Panel->files()->rootPath());
        if (above.cdUp())
            Panel->findRoot(QFileInfo(above.absolutePath()));
    });
    connect(Choose, &QToolButton::clicked, this, [this]()
    {
        const QString folder = QFileDialog::getExistingDirectory(this, tr("Choose a folder"), Panel->files()->rootPath());
        if (!folder.isEmpty())
            Panel->findRoot(QFileInfo(folder));
    });
    connect(All, &QToolButton::toggled, Panel, &toViewDirectory::setAllFiles);
    connect(Panel, &toViewDirectory::rootChanged, this, &toFlowFiles::root);
    // a folder opens in place; a file opens as the panel opens it
    connect(Tree, &QAbstractItemView::activated, this, [this, files](const QModelIndex &index)
    {
        const QModelIndex source = files->mapToSource(index);
        if (Panel->files()->fileName(source) == QLatin1String(".."))
        {
            // one step for a click, a double click, or the arrow: whichever tells first
            static QElapsedTimer last;
            if (last.isValid() && last.elapsed() < 500)
                return;
            last.start();
            QDir above(Panel->files()->rootPath());
            if (above.cdUp())
                Panel->findRoot(QFileInfo(above.absolutePath()));
        }
        else if (Panel->files()->isDir(source))
            Tree->setExpanded(index, !Tree->isExpanded(index));
        else
            Panel->handleActivated(source);
    });
    connect(Tree, &QAbstractItemView::clicked, this, [this](const QModelIndex &index)
    {
        if (index.data().toString() == QLatin1String(".."))
            emit Tree->activated(index);
    });
    connect(Tree, &QTreeView::expanded, this, [this](const QModelIndex &index)
    {
        if (index.data().toString() == QLatin1String(".."))
        {
            Tree->collapse(index);
            emit Tree->activated(index);
        }
    });
    root(panel->files()->rootPath());
    restyle();
}

void toFlowFiles::root(const QString &folder)
{
    QIdentityProxyModel *files = static_cast<QIdentityProxyModel*>(Tree->model());
    Tree->setRootIndex(files->mapFromSource(Panel->files()->index(folder)));
    Path->setText(QDir::toNativeSeparators(folder));
    Path->setCursorPosition(0);
}

void toFlowFiles::restyle()
{
    const toLookTokens &t = toLook::tokens();
    const auto c = [](const QColor &color) { return color.name(); };
    Up->setIcon(QIcon(toFlowIcons::pixmap("up", t.soft, 17)));
    Choose->setIcon(QIcon(toFlowIcons::pixmap("folder", t.soft, 17)));
    All->setIcon(QIcon(toFlowIcons::pixmap("layers", All->isChecked() ? t.mint : t.soft, 17)));
    setStyleSheet(QStringLiteral(
        "QWidget#flowFiles { background: %1; }"
        "QLineEdit#flowFilesPath { background: %2; color: %3; border: 1px solid %4; border-radius: 6px; padding: 7px 9px; }"
        "QLineEdit#flowFilesPath:focus { border-color: %5; }"
        "QToolButton#flowFilesButton { background: transparent; border: none; border-radius: 5px; }"
        "QToolButton#flowFilesButton:hover, QToolButton#flowFilesButton:checked { background: %6; }"
        "QTreeView#flowFilesTree { background: %1; color: %3; border: none; outline: none; show-decoration-selected: 1; }"
        "QTreeView#flowFilesTree::item { height: 29px; border: none; padding-left: 2px; }"
        "QTreeView#flowFilesTree::item:hover { background: %6; }"
        "QTreeView#flowFilesTree::item:selected { background: %7; color: %8; }"
        "QTreeView#flowFilesTree::branch { background: %1; }")
        .arg(c(t.panel), c(t.paper), c(t.ink), c(t.line), c(t.blue), c(t.hover), c(t.on), c(t.mint)));
    Tree->viewport()->update();
}
