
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
 * as published by the Free Software Foundation;  only version 2 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * http://www.gnu.org/licenses/old-licenses/gpl-2.0.txt.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#include "editor/todifftext.h"
#include <QtCore/QRegularExpression>
#include "core/toconfiguration.h"
#include "core/toeditorconfiguration.h"

#include "core/todiff.h"

#include <QListWidget>
#include <QVBoxLayout>
#include <QApplication>

#include <Qsci/qscilexerdiff.h>
#include <Qsci/qscilexercustom.h>

#define declareStyle(style,color, paper, font) styleNames[style] = tr(#style); \
    setColor(color, style); \
    setPaper(paper, style); \
    setFont(font, style);

class DiffLexer: public QsciLexerCustom
{
public:
    typedef QsciLexerCustom super;
    enum Style
    {
        Default = 0,
        LineRemoved = QsciLexerDiff::LineRemoved,
        LineAdded = QsciLexerDiff::LineAdded,
        LineChanged =QsciLexerDiff::LineChanged
    };

    DiffLexer(QObject *parent) : QsciLexerCustom(parent)
    {
        using namespace ToConfiguration;
        QFont mono = QFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(Editor::ConfCodeFont).toString()));
        declareStyle(Default,
                     QColor(Qt::black),
                     QColor("white"),
                     mono);
        declareStyle(LineRemoved,
                     QColor(Qt::black),
                     QColor(toDiffText::lightCyan),
                     mono);
        declareStyle(LineAdded,
                     QColor(Qt::black),
                     QColor(toDiffText::lightMagenta),
                     mono);
        declareStyle(LineChanged,
                     QColor(0x0, 0x80, 0x0),
                     QColor(Qt::cyan),
                     mono);
    }

    QString description(int style) const override
    {
        if (styleNames.contains(style))
        {
            return styleNames[style];
        }
        else
        {
            return QString("");
        }
    }

    const char* language() const override
    {
        return "ToraDiff";
    }

    void styleText(int,int) override
    {
    }

    QMap<int,QString> styleNames;
}
;

toDiffText::toDiffText(QWidget *parent, const char *name)
    : toScintilla(parent)
{
    using namespace ToConfiguration;
    if (name)
        setObjectName(name);
    QFont mono = QFont(Utils::toStringToFont(toConfigurationNewSingle::Instance().option(Editor::ConfCodeFont).toString()));
    toScintilla::setFont(mono);

    QsciLexer *lexer = new DiffLexer(this);
    toScintilla::setLexer(lexer);
    SendScintilla(QsciScintillaBase::SCI_STYLESETEOLFILLED, QsciLexerDiff::LineRemoved, true);
    SendScintilla(QsciScintillaBase::SCI_STYLESETEOLFILLED, QsciLexerDiff::LineAdded, true);
    SendScintilla(QsciScintillaBase::SCI_STYLESETEOLFILLED, QsciLexerDiff::LineChanged, true);
}

void toDiffText::setText (const QString& oldTxt, const QString& newTxt)
{
    toScintilla::clear();

    static const QRegularExpression newline("\r\n|\n|\r");
    const QList<toDiffLine> lines = toDiffLines(oldTxt.split(newline), newTxt.split(newline));

    int lineNumber = 0;
    for (const toDiffLine &line : lines)
    {
        long pos = toScintilla::positionFromLineIndex(lineNumber, 0);
        toScintilla::append(line.text);
        toScintilla::append("\n");

        toScintilla::SendScintilla(QsciScintillaBase::SCI_STARTSTYLING, pos, 0x1f);
        switch (line.kind)
        {
            case toDiffLine::Removed:
                toScintilla::SendScintilla(QsciScintillaBase::SCI_SETSTYLING, line.text.length() + 1, QsciLexerDiff::LineRemoved);
                break;
            case toDiffLine::Added:
                toScintilla::SendScintilla(QsciScintillaBase::SCI_SETSTYLING, line.text.length() + 1, QsciLexerDiff::LineAdded);
                break;
            case toDiffLine::Common:
                toScintilla::SendScintilla(QsciScintillaBase::SCI_SETSTYLING, line.text.length(), QsciLexerDiff::Default);
                break;
        }
        lineNumber++;
    }
}

QColor toDiffText::lightCyan =  QColor(Qt::cyan).lighter(180);
QColor toDiffText::lightMagenta = QColor (Qt::magenta).lighter(180);
