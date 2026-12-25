// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
#pragma once

#include "core/tostoragesummary.h"

#include <QtCore/QList>
#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtCore/QStringList>
#include <QtWidgets/QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

/**
 * The Storage Manager's allocation view: what takes the space of a
 * tablespace, how full each data file is, and where the free space of one
 * file lies.
 *
 * The parts read nothing themselves: whoever shows them gives them what was
 * read, and for each section either its figures or the reason there are
 * none. They draw in the colors of the window, so they are the same in Light
 * and Dark. The two layouts (toStorageAllocation::Layout) arrange the same
 * parts and keep nothing in common beyond them.
 */
namespace toStorageSpace
{
    struct DataFile
    {
        int id = 0;
        QString name;
        qint64 bytes = 0;
        qint64 blocks = 0;
        qint64 freeBytes = -1;       // -1: not known
        bool temporary = false;
        bool offline = false;        // the database lists no free space for it
    };

    struct Segment
    {
        QString owner, name, partition, type;
        qint64 bytes = 0;
    };

    /** A tablespace as it was read. A section that could not be read says why in its "said". */
    struct Picture
    {
        QString tablespace;
        bool temporary = false;
        qint64 total = 0;
        qint64 free = -1;            // -1: not known
        bool kindsKnown = false;
        QString kindsSaid;
        QList<KindSum> kinds;
        QList<DataFile> files;
        bool segmentsKnown = false;
        QString segmentsSaid;
        QList<Segment> segments;     // the largest, in order
        qint64 segmentCount = -1;    // of the tablespace; -1: not known
    };

    QString kindName(Kind kind);
    QColor kindColor(Kind kind, const QPalette &palette);
}

/** Kinds of segment on one side, data files on the other, the used space between them */
class toStorageBalance : public QWidget
{
        Q_OBJECT;

    public:
        enum Middle { Box, Ring };

        explicit toStorageBalance(Middle middle, QWidget *parent = nullptr);

        void setPicture(const toStorageSpace::Picture &picture);
        int chosenFile() const { return Chosen; }

        /** The row of a file, for whoever drives it without a mouse; empty when it is not drawn */
        QRect fileRow(int file) const;
        /** What the middle says ("48 GB used", "75% used", "Used space not known") */
        QString middleText() const { return MiddleSaid; }

        QSize sizeHint() const override;
        QSize minimumSizeHint() const override;
        /** The room kept for a file's two sizes */
        int figuresWide() const;
        /** Where the parts of the picture stand at a width (the drawing's own figures) */
        struct Places
        {
            int leftRight = 0, ring = 0, boxWide = 0, middleX = 0, inLeft = 0, inRight = 0;
            int nameX = 0, nameWide = 0, barLeft = 0, barRight = 0, figureWide = 0;
        };
        Places places(int wide) const;
        int leftNeeds() const;

    public slots:
        void chooseFile(int file);

    signals:
        void fileChosen(int file);
        /** The user pressed a file's row (fileChosen has been told already) */
        void filePressed(int file);

    protected:
        void paintEvent(QPaintEvent *event) override;
        void mousePressEvent(QMouseEvent *event) override;

    private:
        int rowHeight() const;
        int rows() const;

        Middle Mid;
        toStorageSpace::Picture Shown;
        int Chosen = 0;
        QString MiddleSaid;
        QList<QPair<QRect, int>> Rows;
};

/** The free space of one data file: a strip of the file, the figures, and what lies at its end */
class toStorageFree : public QWidget
{
        Q_OBJECT;

    public:
        explicit toStorageFree(QWidget *parent = nullptr);

        /** The file and its free space; `said` in place of them when they could not be read or do not apply */
        void setFile(const toStorageSpace::DataFile &file, const toStorageSpace::FileFree &free, const QString &said = QString());
        /** The answer to "Which segment is last?", or why there is none. Empty clears it. */
        void setLastSegment(const QString &text);
        /** The question is on its way: the button offers to stop it */
        void setAsking(bool asking);

        int file() const { return File.id; }
        /** The figures as shown, for tests: "Free 4 GB", "Free ranges 12", "Largest 2 GB", "End of file 2 GB" */
        QStringList figures() const { return Figures; }
        QString lastSegment() const { return Last; }
        bool asking() const { return Asking; }
        /** The stretches drawn, left to right, free ones true */
        QList<bool> strip() const;

        QSize sizeHint() const override;
        QSize minimumSizeHint() const override;

    signals:
        /** The user asks which segment lies last in this file */
        void lastSegmentWanted(int file);
        void lastSegmentStopped(int file);

    protected:
        void paintEvent(QPaintEvent *event) override;
        void resizeEvent(QResizeEvent *event) override;

    private:
        void place();

        toStorageSpace::DataFile File;
        toStorageSpace::FileFree Free;
        QString Said, Last;
        bool Asking = false;
        QStringList Figures;
        QPushButton *Ask;
        int ButtonTop = 0;
};

/** The largest segments of the tablespace, each with a bar against the largest */
class toStorageSegments : public QWidget
{
        Q_OBJECT;

    public:
        explicit toStorageSegments(QWidget *parent = nullptr);

        void setPicture(const toStorageSpace::Picture &picture);
        /** Rows shown after the filter and the kind chosen */
        int shown() const;
        QString footer() const;
        QTreeWidget *list() const { return List; }

    private:
        void fill();

        toStorageSpace::Picture Shown;
        QLabel *Title, *Foot;
        QLineEdit *Filter;
        QComboBox *Kinds;
        QTreeWidget *List;
};

class toStorageAllocation : public QWidget
{
        Q_OBJECT;

    public:
        /** Classic: the segments beside the picture and the file. Flow: the picture across, segments and file below it. */
        enum Layout { Classic, Flow };

        explicit toStorageAllocation(Layout layout, QWidget *parent = nullptr);

        Layout layoutKind() const { return Kind; }
        void setPicture(const toStorageSpace::Picture &picture);
        /** In place of everything: being read, or nothing chosen */
        void setSaid(const QString &text);
        /** What stands in place of everything, if anything does */
        QString said() const;
        const toStorageSpace::Picture &picture() const { return Shown; }

        toStorageBalance *balance() const { return Balance; }
        toStorageFree *freeView() const { return FreeView; }
        toStorageSegments *segments() const { return Segments; }
        /** The line of totals above the picture */
        QString totals() const;

    signals:
        void fileChosen(int file);
        /** The user pressed a file's row (fileChosen has been told already) */
        void filePressed(int file);
        void lastSegmentWanted(int file);
        void lastSegmentStopped(int file);

    private:
        Layout Kind;
        toStorageSpace::Picture Shown;
        QLabel *Name, *Totals, *SaidLabel;
        QWidget *Body;
        toStorageBalance *Balance;
        toStorageFree *FreeView;
        toStorageSegments *Segments;
};
