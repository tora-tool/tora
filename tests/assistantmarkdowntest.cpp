// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Checks how the chat window shows an agent's Markdown: the whole answer
// arrives, no list item is empty, lists in lists keep their items, bold and
// code inside items and long lines survive, and text that looks like HTML is
// shown as written.
#include "assistant/toassistantmarkdown.h"

#include <QtGui/QGuiApplication>
#include <QtGui/QTextBlock>
#include <QtGui/QTextDocument>
#include <QtGui/QTextList>

#include <iostream>

namespace
{
int failures = 0;

void check(bool ok, const char *what)
{
    if (!ok)
    {
        std::cout << "FAILED: " << what << "\n";
        ++failures;
    }
}

// What the chat window shows: the HTML set on a rich text document
struct Shown
{
    explicit Shown(const QString &markdown)
    {
        document.setHtml(toAssistantMarkdown::toHtml(markdown));
        for (QTextBlock block = document.begin(); block.isValid(); block = block.next())
        {
            if (!block.textList())
                continue;
            ++items;
            if (block.text().trimmed().isEmpty())
                ++emptyItems;
            if (block.textList()->format().indent() > 1)
                ++nestedItems;
        }
    }
    bool has(const QString &text) const { return document.toPlainText().contains(text); }
    QString itemText(int n) const
    {
        int seen = 0;
        for (QTextBlock block = document.begin(); block.isValid(); block = block.next())
            if (block.textList() && seen++ == n)
                return block.text().trimmed(); // Qt ends an item with a space before a list inside it
        return QString();
    }
    QTextDocument document;
    int items = 0, emptyItems = 0, nestedItems = 0;
};

// An answer an agent gave in TOra's chat window. Its "<connection>" was
// read as an HTML tag that never closed: the text stopped there and a dozen
// empty bullets followed.
const char *answer =
    "tora-13 has built everything you asked for as build bd2f8f54. It's not installed yet: close TOra and tell tora-13 \"install\" in its own session.\n"
    "\n"
    "What's in it:\n"
    "- **The chat follows your tab:** I switch to the connection of whatever tab is in front. Work already running finishes on its old connection first.\n"
    "- **I have to notice a switch:** my next action after a switch is refused until I've re-read where I am. The chat shows \"Now on <connection>, <type>.\" It also tells me if uncommitted work was left on the previous connection.\n"
    "- **Tools I open use the chat's connection:** the ER Schema and the like no longer open on the main window's.\n"
    "- **PROD sticks:** the type is now also stored per database, so another login or alias to the same database inherits it, and the stricter type wins. Lowering a Production connection asks first, with \"Keep it production\" as the default. The badge's tooltip names its connection.\n"
    "- **Per connection:** Test's \"ask once\" approvals and Undo last compile are tracked separately for each connection.\n"
    "- **Not yet handled:** if my connection is disconnected, I still just stop.\n"
    "\n"
    "After the install, I'll:\n"
    "- switch between the localhost and fedora tabs mid-task and check the refusal and the \"Now on…\" line;\n"
    "- check that the ER Schema opens on the chat's connection;\n"
    "- have you try lowering fedora from PROD, which should ask;\n"
    "- check that fedora stays PROD after the restart;\n"
    "- repeat the localhost Production INSERT, which should ask you.\n"
    "\n"
    "The whole list is saved, so after the install say \"resume testing\" in any conversation.";
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);

    {
        const Shown shown(QString::fromUtf8(answer));
        check(shown.items == 11, "the answer: eleven list items");
        check(shown.emptyItems == 0, "the answer: no empty list item");
        check(shown.has("The chat shows \"Now on <connection>, <type>.\" It also tells me"), "the answer: the tag-like words shown as written");
        check(shown.has("Not yet handled: if my connection is disconnected"), "the answer: items after the tag-like words");
        check(shown.has("say \"resume testing\" in any conversation."), "the answer: the last paragraph");
    }

    {
        const Shown shown(QString::fromUtf8(
            "Steps:\n"
            "1. **Compile** the package with `compile_object`:\n"
            "   - the spec first\n"
            "   - then the body, which holds `p_get_account(p_id => 1)` and a very long explanation that goes on well past the width of the chat window so that it has to wrap over several lines when shown\n"
            "     - and an item three levels deep with *emphasis*\n"
            "2. Read the errors\n"
            "\n"
            "- a < b and c > d, x <= 5\n"
            "- an item with <b>tags</b> and </i> and <br>\n"));
        check(shown.items == 7, "nested: seven list items");
        check(shown.emptyItems == 0, "nested: no empty list item");
        check(shown.nestedItems == 3, "nested: three items below the top level");
        check(shown.itemText(0) == "Compile the package with compile_object:", "nested: bold and code inside an item");
        check(shown.itemText(2).endsWith("so that it has to wrap over several lines when shown"), "nested: a long line kept whole");
        check(shown.itemText(3) == "and an item three levels deep with emphasis", "nested: third level");
        check(shown.itemText(4) == "Read the errors", "nested: back at the top level");
        check(shown.itemText(5) == "a < b and c > d, x <= 5", "comparisons shown as written");
        check(shown.itemText(6) == "an item with <b>tags</b> and </i> and <br>", "HTML tags shown as written");
    }

    {
        const Shown shown(QString::fromUtf8("```sql\nselect '<x>' from dual where a < b;\n```\n\nAfter the code.\n"));
        check(shown.has("select '<x>' from dual where a < b;"), "code block with a tag-like string");
        check(shown.has("After the code."), "text after a code block");
    }

    if (failures)
        return 1;
    std::cout << "all passed\n";
    return 0;
}
