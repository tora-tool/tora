// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "assistant/toassistantmarkdown.h"

#include <QtGui/QTextDocument>

QString toAssistantMarkdown::toHtml(const QString &markdown)
{
    QTextDocument document;
    document.setMarkdown(markdown, QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub | QTextDocument::MarkdownNoHTML));
    const QString html = document.toHtml();
    const qsizetype body = html.indexOf("<body"), end = html.lastIndexOf("</body>");
    if (body < 0 || end < 0)
        return markdown.toHtmlEscaped();
    const qsizetype from = html.indexOf('>', body) + 1;
    return html.mid(from, end - from);
}
