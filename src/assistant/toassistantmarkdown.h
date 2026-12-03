// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <QtCore/QString>

// An agent's answer, written in Markdown, as the HTML of Qt's rich text
// (what goes between <body> and </body>), for the chat window.
//
// Raw HTML in the answer is not taken as HTML: an answer that writes
// "Now on <connection>" means those words. Read as HTML, such a tag is
// never closed and hides everything after it.
namespace toAssistantMarkdown
{
    QString toHtml(const QString &markdown);
}
