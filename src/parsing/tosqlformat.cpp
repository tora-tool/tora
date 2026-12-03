// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

// Before any Qt header: ANTLR has members named "emit"
#include "PlSqlLexer.h"
#include "PlSqlParser.h"

#include "parsing/tosqlformat.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QSet>
#include <QtCore/QStringList>

#include <memory>
#include <vector>

/* How this works
 *
 * 1. The text is parsed with the grammar in extlibs/plsql-grammar.
 * 2. The parse tree is turned into a "document": the tokens, with a note
 *    between them of what may stand there. The notes are few:
 *      - a space, or nothing where tokens belong together: "f(", "a.b";
 *      - a line: a space if what it is part of fits on the line, and a
 *        line break otherwise;
 *      - a group: its lines break all together or not at all;
 *      - a fill: its lines break one by one, only where the line is full;
 *      - a nest: line breaks inside it are followed by more indentation.
 *    What a construct looks like is thus said once, by its rule in the
 *    grammar, and holds wherever it appears and however deep.
 * 3. The printer writes the document out, deciding for each group and
 *    fill whether it fits. This is the method of Wadler's "A prettier
 *    printer", which most formatters of other languages use.
 * 4. The result is read again and compared with the input.
 */
namespace
{

// Whether a token is made of the characters that operators of several
// characters are made of. The grammar reads some of those operators as
// several tokens: "<<" of a label, "<=", "=>", "||". A sign is not one of
// them: in "a<=-1" the "-" belongs to the number.
bool isOperatorPart(const QString &word)
{
    for (const QChar c : word)
        if (!QStringLiteral("<>=!^~|:*").contains(c))
            return false;
    return !word.isEmpty();
}

struct Doc;
typedef std::shared_ptr<const Doc> DocPtr;

struct Doc
{
    enum Kind
    {
        Text,       // text, written as it is
        Line,       // a space, or a line break if the group around it breaks
        SoftLine,   // nothing, or a line break if the group around it breaks
        HardLine,   // a line break
        BlankLine,  // an empty line; where it stands a HardLine follows or precedes it
        LineSuffix, // text for the end of the current line: a "--" comment
        Comment,    // a comment on a line of its own; the code goes on below it
        Concat,
        Group,
        Fill,       // parts are content, separator, content, separator, ...
        Nest,       // line breaks inside are followed by one more level of indentation
        Align,      // line breaks inside are followed by spaces up to where this started
        IfBreak     // text, written only if the group around it breaks
    };

    Kind kind = Text;
    QString text;
    std::vector<DocPtr> parts;
    // True if this cannot be written on one line
    bool breaks = false;
    // True if this starts with a comment on a line of its own. That alone
    // does not break it: the comment stands above it.
    bool commentFirst = false;
    // False for a Concat of comments only, as built while it is put together
    bool hasContent = false;
    // True if this ends with a LineSuffix: what follows it starts a line
    bool suffixLast = false;
    // Of a Fill: lines after the first are indented
    bool hanging = false;
};

DocPtr text(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::Text;
    doc->text = string;
    doc->breaks = string.contains('\n');
    return doc;
}

DocPtr leaf(Doc::Kind kind)
{
    static const DocPtr line = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::Line; return d; }();
    static const DocPtr softLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::SoftLine; return d; }();
    static const DocPtr hardLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::HardLine; d->breaks = true; return d; }();
    static const DocPtr blankLine = [] { auto d = std::make_shared<Doc>(); d->kind = Doc::BlankLine; d->breaks = true; return d; }();
    switch (kind)
    {
        case Doc::Line:      return line;
        case Doc::SoftLine:  return softLine;
        case Doc::BlankLine: return blankLine;
        default:             return hardLine;
    }
}

DocPtr comment(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::Comment;
    doc->text = string;
    doc->commentFirst = true;
    return doc;
}

DocPtr lineSuffix(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::LineSuffix;
    doc->text = string;
    doc->suffixLast = true;
    return doc;
}

DocPtr container(Doc::Kind kind, std::vector<DocPtr> parts)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = kind;
    for (const DocPtr &part : parts)
        if (part)
        {
            // a comment line anywhere but at the start splits what it is in
            doc->breaks = doc->breaks || part->breaks || (part->commentFirst && !doc->parts.empty() && kind != Doc::Concat)
                          || (part->commentFirst && kind == Doc::Concat && doc->hasContent)
                          || doc->suffixLast; // something follows a comment that ends its line
            doc->suffixLast = part->suffixLast;
            if (doc->parts.empty())
                doc->commentFirst = part->commentFirst;
            doc->hasContent = doc->hasContent || part->kind != Doc::Comment;
            doc->parts.push_back(part);
        }
    return doc;
}

DocPtr concat(std::vector<DocPtr> parts) { return container(Doc::Concat, std::move(parts)); }
DocPtr group(DocPtr part)                { return container(Doc::Group, { std::move(part) }); }
DocPtr nest(DocPtr part)                 { return container(Doc::Nest, { std::move(part) }); }

DocPtr align(DocPtr part)                { return container(Doc::Align, { std::move(part) }); }

DocPtr ifBreak(const QString &string)
{
    auto doc = std::make_shared<Doc>();
    doc->kind = Doc::IfBreak;
    doc->text = string;
    return doc;
}

DocPtr fill(std::vector<DocPtr> parts, bool hanging)
{
    DocPtr doc = container(Doc::Fill, std::move(parts));
    std::const_pointer_cast<Doc>(doc)->hanging = hanging;
    return doc;
}

/** Writes a document out */
class Printer
{
    public:
        Printer(int lineWidth, int indentWidth) : m_lineWidth(lineWidth), m_indentWidth(indentWidth) {}

        QString print(const DocPtr &doc)
        {
            m_stack.push_back({ 0, Break, doc.get(), 0 });
            while (!m_stack.empty())
            {
                const Command command = m_stack.back();
                m_stack.pop_back();
                const Doc &doc = *command.doc;
                switch (doc.kind)
                {
                    case Doc::Text:
                        // a comment that ends the line stays where it was: behind its token
                        if (!m_suffix.isEmpty())
                            newLine(command.indent);
                        if (m_pendingIndent < 0 || doc.text != QLatin1String(" "))
                            write(doc.text);
                        break;
                    case Doc::LineSuffix:
                        m_suffix += doc.text;
                        break;
                    case Doc::Comment:
                    {
                        // above the code, indented like the line it is put before
                        if (m_pendingIndent < 0 && !m_out.isEmpty())
                            newLine(command.indent);
                        const int indent = m_pendingIndent < 0 ? 0 : m_pendingIndent;
                        if (!doc.text.isEmpty())
                            write(doc.text);
                        newLine(indent);
                        break;
                    }
                    case Doc::Line:
                    case Doc::SoftLine:
                        // a comment waiting for the end of the line ends it here
                        if (command.mode == Break || !m_suffix.isEmpty())
                            newLine(command.indent);
                        else if (doc.kind == Doc::Line)
                            write(" ");
                        break;
                    case Doc::HardLine:
                        newLine(command.indent);
                        break;
                    case Doc::BlankLine:
                        newLine(command.indent);
                        break;
                    case Doc::Concat:
                        for (auto part = doc.parts.rbegin(); part != doc.parts.rend(); ++part)
                            m_stack.push_back({ command.indent, command.mode, part->get(), 0 });
                        break;
                    case Doc::Nest:
                        m_stack.push_back({ command.indent + m_indentWidth, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::Align:
                        m_stack.push_back({ m_pendingIndent >= 0 ? m_pendingIndent : m_column, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::IfBreak:
                        if (command.mode == Break)
                            write(doc.text);
                        break;
                    case Doc::Group:
                    {
                        const Command flat = { command.indent, Flat, doc.parts[0].get(), 0 };
                        if (!doc.breaks && (command.mode == Flat || fits(flat, false)))
                            m_stack.push_back(flat);
                        else
                            m_stack.push_back({ command.indent, Break, doc.parts[0].get(), 0 });
                        break;
                    }
                    case Doc::Fill:
                        fill(command);
                        break;
                }
            }
            flushSuffix();
            return m_out;
        }

    private:
        // Loose is for measuring only: like Break, and groups inside are taken
        // to break too, so that only what comes before the first line counts
        enum Mode { Flat, Break, Loose };
        struct Command
        {
            int indent;
            Mode mode;
            const Doc *doc;
            size_t offset; // of a Fill: the part to go on with
            bool hung = false; // of a hanging Fill: a line was broken already
        };

        void write(const QString &string)
        {
            if (m_pendingIndent >= 0)
            {
                m_out += QString(m_pendingIndent, ' ');
                m_column = m_pendingIndent;
                m_pendingIndent = -1;
            }
            m_out += string;
            const qsizetype lineEnd = string.lastIndexOf('\n');
            m_column = lineEnd < 0 ? m_column + int(string.size()) : int(string.size() - lineEnd - 1);
        }

        void flushSuffix()
        {
            if (m_suffix.isEmpty())
                return;
            m_out += m_suffix;
            m_suffix.clear();
        }

        void newLine(int indent)
        {
            flushSuffix();
            while (m_out.endsWith(' '))
                m_out.chop(1);
            m_out += '\n';
            // written with the first text of the line, so that an empty line has no spaces
            m_pendingIndent = indent;
            m_column = indent;
        }

        // Content and separator by turns; a separator breaks only if the
        // content after it does not fit on the line any more. One step is
        // taken at a time, so that a separator is decided when the content
        // before it has been written and the place on the line is known.
        void fill(const Command &command)
        {
            const std::vector<DocPtr> &parts = command.doc->parts;
            const size_t at = command.offset;
            if (at >= parts.size())
                return;
            if (command.mode == Flat)
            {
                for (size_t i = parts.size(); i > at; --i)
                    m_stack.push_back({ command.indent, Flat, parts[i - 1].get(), 0 });
                return;
            }
            const int hang = command.doc->hanging ? m_indentWidth : 0;
            if (at % 2 == 0)
            {
                // content
                const int indent = command.indent + (command.hung ? hang : 0);
                const Command flat = { indent, Flat, parts[at].get(), 0 };
                m_stack.push_back({ command.indent, command.mode, command.doc, at + 1, command.hung });
                if (!parts[at]->breaks && fits(flat, true))
                    m_stack.push_back(flat);
                else
                    m_stack.push_back({ indent, Break, parts[at].get(), 0 });
                return;
            }
            // Separator: does the next content fit behind it? If that can
            // break itself, its start is enough: "x IN (" stays together and
            // the list breaks.
            bool fitsBehind = m_suffix.isEmpty() && !parts[at]->breaks && at + 1 < parts.size() && !parts[at + 1]->commentFirst;
            if (fitsBehind)
            {
                m_stack.push_back({ command.indent, Loose, command.doc, at + 2 });
                m_stack.push_back({ command.indent, Loose, parts[at + 1].get(), 0 });
                fitsBehind = fits({ command.indent, Flat, parts[at].get(), 0 }, false);
                m_stack.pop_back();
                m_stack.pop_back();
            }
            m_stack.push_back({ command.indent, command.mode, command.doc, at + 1, command.hung || !fitsBehind });
            m_stack.push_back({ command.indent + hang, fitsBehind ? Flat : Break, parts[at].get(), 0 });
        }

        // Whether the command fits on what is left of the line. Unless alone,
        // what follows it up to the next possible line break has to fit too.
        bool fits(const Command &first, bool alone) const
        {
            int remaining = m_lineWidth - (m_pendingIndent >= 0 ? m_pendingIndent : m_column);
            // a comment that ends the line was met: nothing may follow on this line
            bool lineEnded = false;
            std::vector<Command> todo { first };
            size_t rest = m_stack.size();
            while (remaining >= 0)
            {
                if (todo.empty())
                {
                    if (alone || rest == 0)
                        return true;
                    todo.push_back(m_stack[--rest]);
                }
                const Command command = todo.back();
                todo.pop_back();
                const Doc &doc = *command.doc;
                switch (doc.kind)
                {
                    case Doc::Text:
                        if (doc.breaks || lineEnded)
                            return command.mode != Flat;
                        remaining -= int(doc.text.size());
                        break;
                    case Doc::Comment:
                        break; // stands above the line
                    case Doc::LineSuffix:
                        lineEnded = true;
                        break;
                    case Doc::HardLine:
                    case Doc::BlankLine:
                        return command.mode != Flat;
                    case Doc::Line:
                    case Doc::SoftLine:
                        if (command.mode != Flat || lineEnded)
                            return true;
                        if (doc.kind == Doc::Line)
                            --remaining;
                        break;
                    case Doc::Group:
                        if (command.mode == Loose || doc.breaks)
                            todo.push_back({ command.indent, command.mode == Flat ? Flat : Loose, doc.parts[0].get(), 0 });
                        else
                            todo.push_back({ command.indent, Flat, doc.parts[0].get(), 0 });
                        break;
                    case Doc::Nest:
                    case Doc::Align:
                        todo.push_back({ command.indent, command.mode, doc.parts[0].get(), 0 });
                        break;
                    case Doc::IfBreak:
                        if (command.mode != Flat)
                            remaining -= int(doc.text.size());
                        break;
                    case Doc::Concat:
                        for (auto part = doc.parts.rbegin(); part != doc.parts.rend(); ++part)
                            todo.push_back({ command.indent, command.mode, part->get(), 0 });
                        break;
                    case Doc::Fill:
                        // The part still to be written; in break mode a fill can break at its first separator
                        for (size_t i = doc.parts.size(); i > command.offset; --i)
                        {
                            const bool separator = (i - 1) % 2 == 1;
                            const Mode mode = command.mode == Flat ? Flat : (separator || command.mode == Loose ? Loose : Flat);
                            todo.push_back({ command.indent, mode, doc.parts[i - 1].get(), 0 });
                        }
                        break;
                }
            }
            return false;
        }

        const int m_lineWidth;
        const int m_indentWidth;
        std::vector<Command> m_stack;
        QString m_out;
        QString m_suffix;
        int m_column = 0;
        int m_pendingIndent = -1;
};

typedef antlr4::tree::ParseTree Node;
typedef antlr4::tree::TerminalNode Terminal;
typedef antlr4::ParserRuleContext Rule;

QString text(const antlr4::Token *token)
{
    const std::string utf8 = token->getText();
    return QString::fromUtf8(utf8.data(), qsizetype(utf8.size()));
}

bool isComment(const antlr4::Token *token)
{
    const size_t type = token->getType();
    return type == PlSqlLexer::SINGLE_LINE_COMMENT || type == PlSqlLexer::MULTI_LINE_COMMENT || type == PlSqlLexer::REMARK_COMMENT;
}

/** What is known of a token of the text besides the token itself */
struct TokenInfo
{
    // comments on lines of their own before the token
    QStringList leading;
    // comments behind the token on its line
    QStringList trailing;
    // an empty line stands before the token, or before its leading comments
    bool blankBefore = false;
    // a word of the language, not a name
    bool keyword = false;
    // a name that is not in double quotes, so that its case does not matter
    bool name = false;
    // the grammar rule the token is a direct part of
    size_t rule = size_t(-1);
};

/** Turns a parse tree into a document */
class Builder
{
    public:
        Builder(antlr4::CommonTokenStream &tokens, const std::vector<std::string> &ruleNames, const toSqlFormatOptions &options)
            : m_tokens(tokens.getTokens())
            , m_options(options)
            , m_info(m_tokens.size())
        {
            // The rules whose opening parenthesis follows a name without a
            // space: calls, the arguments of built-in functions, the
            // precision of a type. All others get one: "emp (empno)".
            static const char *const callLike[] = {
                "function", "argument", "element_part", "datatype", "precision", "type_spec", "outer_join", "cursor_loop",
                "open_statement", "constant", "collection_expression", "xml", "json", "cast", "pragma"
            };
            for (size_t i = 0; i < ruleNames.size(); ++i)
                for (const char *part : callLike)
                    if (ruleNames[i].find(part) != std::string::npos)
                        m_callRules.insert(i);
            // The declarations of procedures, functions and methods: their
            // parameter list is the one parenthesis directly in the rule
            static const char *const declarations[] = {
                "create_procedure_body", "create_function_body", "procedure_body", "function_body", "procedure_spec",
                "function_spec", "proc_decl_in_type", "func_decl_in_type", "constructor_declaration", "constructor_spec",
                "type_procedure_spec", "type_function_spec"
            };
            for (size_t i = 0; i < ruleNames.size(); ++i)
                for (const char *name : declarations)
                    if (ruleNames[i] == name)
                        m_declarationRules.insert(i);
            // The rules whose list in parentheses is long by nature and goes
            // on lines of its own in both styles: the partitions of a table
            for (size_t i = 0; i < ruleNames.size(); ++i)
                if (ruleNames[i].find("partitions") != std::string::npos || ruleNames[i].find("subpartition_template") != std::string::npos)
                    m_blockRules.insert(i);
            attachComments();
        }

        DocPtr build(PlSqlParser::Sql_scriptContext *script)
        {
            classify(script);
            return script_(script);
        }

        /** Whether the case of the token at this index of the stream may have been changed; valid after build */
        bool caseMayChange(size_t index) const
        {
            return m_info[index].keyword || m_info[index].name;
        }

    private:
        /** A part of a rule: a token, a rule, or several of them laid out already */
        struct Item
        {
            DocPtr doc;
            const antlr4::Token *first = nullptr;
            const antlr4::Token *last = nullptr;
            Node *node = nullptr; // null for several

            bool is(const char *tokenText) const
            {
                return node && first == last && dynamic_cast<Terminal*>(node) && first->getText() == tokenText;
            }
            size_t rule() const
            {
                const Rule *rule = dynamic_cast<Rule*>(node);
                return rule ? rule->getRuleIndex() : size_t(-1);
            }
            bool isTerminal() const
            {
                return dynamic_cast<Terminal*>(node) != nullptr;
            }
        };
        typedef std::vector<Item> Items;

        // Comments are not in the parse tree. Each is given to a token: to
        // the one before it if it stands behind that on the same line, else
        // to the one after it.
        void attachComments()
        {
            qsizetype previous = -1; // the token of the text before the hidden ones
            bool newLine = true;
            int emptyLines = 0;
            QStringList pending;
            bool pendingBlank = false;
            for (size_t i = 0; i < m_tokens.size(); ++i)
            {
                const antlr4::Token *token = m_tokens[i];
                if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                {
                    m_info[i].leading = pending;
                    m_info[i].blankBefore = previous >= 0 && (pendingBlank || emptyLines > 0);
                    pending.clear();
                    pendingBlank = false;
                    previous = qsizetype(i);
                    newLine = false;
                    emptyLines = 0;
                    continue;
                }
                QString string = text(token);
                if (!isComment(token))
                {
                    const int lineEnds = int(string.count('\n'));
                    if (lineEnds > 0)
                    {
                        emptyLines += newLine ? lineEnds : lineEnds - 1;
                        newLine = true;
                    }
                    continue;
                }
                // a comment up to the end of the line holds that line end
                const bool toLineEnd = token->getType() != PlSqlLexer::MULTI_LINE_COMMENT;
                while (!string.isEmpty() && string.back().isSpace())
                    string.chop(1);
                if (!newLine && previous >= 0)
                    m_info[size_t(previous)].trailing << string;
                else
                {
                    if (pending.isEmpty())
                        pendingBlank = emptyLines > 0;
                    else if (emptyLines > 0)
                        pending << QString(); // an empty line between comments stays
                    pending << string;
                }
                emptyLines = 0;
                newLine = toLineEnd;
            }

            // "a -- c" before a comma or semicolon: the comment goes behind
            // that, where it will be when the text is laid out again
            for (size_t i = 0; i < m_tokens.size(); ++i)
            {
                if (m_info[i].trailing.isEmpty())
                    continue;
                size_t next = i + 1;
                while (next < m_tokens.size() && m_tokens[next]->getChannel() != antlr4::Token::DEFAULT_CHANNEL)
                    ++next;
                if (next >= m_tokens.size() || !m_info[next].leading.isEmpty())
                    continue;
                const std::string nextText = m_tokens[next]->getText();
                if (nextText == "," || nextText == ";")
                {
                    m_info[next].trailing = m_info[i].trailing + m_info[next].trailing;
                    m_info[i].trailing.clear();
                }
            }
        }

        // Tells keywords from names: a word like NAME or TYPE is a token of
        // its own to the lexer and may still be the name of a column.
        void classify(Node *node)
        {
            if (Terminal *terminal = dynamic_cast<Terminal*>(node))
            {
                static const QSet<size_t> nameRules = {
                    PlSqlParser::RuleRegular_id, PlSqlParser::RuleId_expression,
                    PlSqlParser::RuleNon_reserved_keywords_pre12c, PlSqlParser::RuleNon_reserved_keywords_in_12c,
                    PlSqlParser::RuleNon_reserved_keywords_in_18c,
                    PlSqlParser::RuleTora_extra_names // see extlibs/plsql-grammar/README.md
                };
                const antlr4::Token *token = terminal->getSymbol();
                const size_t index = token->getTokenIndex();
                if (index >= m_info.size())
                    return;
                const Rule *parent = dynamic_cast<Rule*>(terminal->parent);
                m_info[index].rule = parent ? parent->getRuleIndex() : size_t(-1);
                const QString word = text(token);
                bool isWord = !word.isEmpty() && (word[0].isLetter() || word[0] == '_');
                for (const QChar c : word)
                    isWord = isWord && (c.isLetterOrNumber() || c == '_' || c == '$' || c == '#');
                // %TYPE, %ROWTYPE, %FOUND and their like are one token with the percent sign
                if (word.size() > 1 && word[0] == '%' && token->getType() != PlSqlLexer::REGULAR_ID)
                {
                    m_info[index].keyword = true;
                    return;
                }
                m_info[index].keyword = isWord && token->getType() != PlSqlLexer::REGULAR_ID
                                        && !nameRules.contains(m_info[index].rule);
                m_info[index].name = isWord && !m_info[index].keyword;
                return;
            }
            for (Node *child : node->children)
                classify(child);
        }

        const TokenInfo &info(const antlr4::Token *token) const
        {
            return m_info[token->getTokenIndex()];
        }

        bool isKeyword(const antlr4::Token *token, const char *word) const
        {
            return info(token).keyword && text(token).compare(QLatin1String(word), Qt::CaseInsensitive) == 0;
        }

        // The token before this one in the text, or null
        const antlr4::Token *before(const antlr4::Token *token) const
        {
            for (size_t i = token->getTokenIndex(); i > 0; --i)
                if (m_tokens[i - 1]->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                    return m_tokens[i - 1];
            return nullptr;
        }

        static bool isOperator(const QString &word)
        {
            static const QSet<QString> operators = {
                "+", "-", "*", "/", "=", "<", ">", "!", "^", "~", "|", ",", "(", "[", ":=", "=>", "<=", ">=", "<>", "!=", "^=", "~=", "||", "**", ";"
            };
            return operators.contains(word);
        }

        // A sign, not a subtraction: what stands before it cannot be a value
        bool isSign(const antlr4::Token *token) const
        {
            const QString word = text(token);
            if (word != "-" && word != "+")
                return false;
            const antlr4::Token *previous = before(token);
            return !previous || isOperator(text(previous)) || info(previous).keyword;
        }

        /** Whether the two tokens, one after the other in the text, are written without a space between them */
        bool joined(const antlr4::Token *left, const antlr4::Token *right) const
        {
            static const QSet<QString> noSpaceBefore = { ",", ";", ")", ".", "]", "..", "@" };
            static const QSet<QString> noSpaceAfter = { "(", ".", "[", "..", "@" };
            // operators that the grammar reads as two tokens
            static const QSet<QString> pairs = { "=>", "||", "<=", ">=", "<>", "!=", "^=", "~=" };
            // keywords that a parenthesis follows after a space; after other words it is a call
            static const QSet<QString> spaced = {
                "ALL", "AND", "ANY", "AS", "BETWEEN", "BY", "CASE", "CHECK", "DEFAULT", "DELETE", "DISTINCT", "ELSE", "ELSIF",
                "ESCAPE", "EXCEPT", "EXISTS", "FOR", "FROM", "GROUP", "HAVING", "IF", "IMMEDIATE", "IN", "INSERT", "INTERSECT",
                "INTO", "IS", "JOIN", "KEEP", "KEY", "LIKE", "LOOP", "MATCHED", "MERGE", "MINUS", "NOT", "OF", "ON", "ONLY",
                "OR", "OVER", "PRIOR", "RECORD", "RETURN", "RETURNING", "SELECT", "SET", "SOME", "THEN", "TO", "UNION", "UNIQUE",
                "UPDATE", "USING", "VALUES", "WHEN", "WHERE", "WHILE", "WITH"
            };

            const QString l = text(left), r = text(right);
            if (noSpaceBefore.contains(r) || noSpaceAfter.contains(l) || r.startsWith('%'))
                return true;
            if (isSign(left))
                return true;
            if (r == "(")
            {
                // A parameter list after the name of a procedure or function
                // being declared: Toad writes "PROCEDURE p (a NUMBER)", the
                // modern style as a call, "PROCEDURE p(a NUMBER)"
                if (m_declarationRules.contains(info(right).rule))
                    return m_options.style != toSqlFormatOptions::Toad;
                if (!m_callRules.contains(info(right).rule) || isOperator(l))
                    return false;
                return !(info(left).keyword && spaced.contains(l.toUpper()));
            }
            // <<label>>
            if ((info(left).rule == PlSqlParser::RuleLabel_declaration && l == "<")
                    || (info(right).rule == PlSqlParser::RuleLabel_declaration && r == ">"))
                return true;
            if (l == ":" && right->getType() == PlSqlLexer::UNSIGNED_INTEGER)
                return true;
            if (pairs.contains(l + r) && left->getStopIndex() + 1 == right->getStartIndex())
                return true;
            // Other operators and marks of several tokens, such as the "<<" of
            // a label: what was written without a space stays so
            if (left->getStopIndex() + 1 == right->getStartIndex() && isOperatorPart(l) && isOperatorPart(r))
                return true;
            return false;
        }

        // The comments on lines of their own above a token, or null
        DocPtr leadingComments(const antlr4::Token *token) const
        {
            std::vector<DocPtr> parts;
            for (const QString &comment : info(token).leading)
                parts.push_back(::comment(comment));
            return parts.empty() ? nullptr : concat(std::move(parts));
        }

        DocPtr terminal(Terminal *node, bool withComments = true)
        {
            const antlr4::Token *token = node->getSymbol();
            const TokenInfo &about = info(token);
            std::vector<DocPtr> parts;
            if (withComments)
                parts.push_back(leadingComments(token));
            QString word = text(token);
            if (about.keyword && m_options.keywordCase == toSqlFormatOptions::Upper)
                word = word.toUpper();
            else if (about.keyword && m_options.keywordCase == toSqlFormatOptions::Lower)
                word = word.toLower();
            else if (about.name && m_options.identifierCase == toSqlFormatOptions::Upper)
                word = word.toUpper();
            else if (about.name && m_options.identifierCase == toSqlFormatOptions::Lower)
                word = word.toLower();
            parts.push_back(text(word));
            for (const QString &comment : about.trailing)
            {
                if (comment.startsWith("/*") && !comment.contains('\n'))
                    parts.push_back(text(" " + comment));
                else
                    parts.push_back(lineSuffix(" " + comment));
            }
            return concat(std::move(parts));
        }

        Item item(Node *node)
        {
            Item result;
            result.node = node;
            if (Terminal *leafNode = dynamic_cast<Terminal*>(node))
            {
                if (leafNode->getSymbol()->getType() == antlr4::Token::EOF)
                    return result;
                result.first = result.last = leafNode->getSymbol();
                result.doc = terminal(leafNode);
                return result;
            }
            Rule *rule = dynamic_cast<Rule*>(node);
            if (!rule || !rule->getStart() || !rule->getStop() || rule->children.empty()
                    || rule->getStop()->getTokenIndex() < rule->getStart()->getTokenIndex())
                return result; // a rule that matched nothing
            result.first = rule->getStart();
            result.last = rule->getStop();
            result.doc = this->rule(rule);
            return result;
        }

        Items items(Rule *rule, size_t from = 0)
        {
            Items result;
            for (size_t i = from; i < rule->children.size(); ++i)
            {
                Item child = item(rule->children[i]);
                if (child.doc)
                    result.push_back(std::move(child));
            }
            return result;
        }

        static Item merged(const Items &all, size_t from, size_t to, DocPtr doc)
        {
            Item result;
            result.doc = std::move(doc);
            result.first = all[from].first;
            result.last = all[to - 1].last;
            return result;
        }

        // Parts one after the other, with a line between them where they are
        // not joined. The lines break where the text line is full.
        DocPtr plain(const Items &all, size_t from, size_t to)
        {
            std::vector<DocPtr> parts;
            std::vector<DocPtr> piece;
            for (size_t i = from; i < to; ++i)
            {
                if (i > from && !joined(all[i - 1].last, all[i].first))
                {
                    parts.push_back(concat(std::move(piece)));
                    parts.push_back(leaf(Doc::Line));
                    piece.clear();
                }
                piece.push_back(all[i].doc);
            }
            if (piece.empty())
                return nullptr;
            if (parts.empty())
                return concat(std::move(piece));
            parts.push_back(concat(std::move(piece)));
            return fill(std::move(parts), true);
        }

        // The general layout of the parts of a rule:
        //  - what is in parentheses goes on lines of its own, indented, if
        //    it does not fit behind the opening one;
        //  - the elements of a list with commas go on a line each if they
        //    do not fit on one, or fill the lines if they are many and small.
        DocPtr sequence(const Items &all, size_t from, size_t to)
        {
            // parentheses first: each pair becomes one part
            Items parts;
            for (size_t i = from; i < to; ++i)
            {
                if (!all[i].is("("))
                {
                    parts.push_back(all[i]);
                    continue;
                }
                size_t close = i + 1;
                for (int depth = 1; close < to; ++close)
                {
                    if (all[close].is("("))
                        ++depth;
                    else if (all[close].is(")") && --depth == 0)
                        break;
                }
                if (close >= to)
                {
                    parts.push_back(all[i]); // not closed within this rule
                    continue;
                }
                DocPtr inner = close > i + 1 ? sequence(all, i + 1, close) : nullptr;
                // Modern: the content on lines of its own, indented. Toad: behind
                // the parenthesis, and further lines below where it starts.
                DocPtr doc;
                if (!inner)
                    doc = concat({ all[i].doc, all[close].doc });
                else if (toad() && !(m_blockRules.contains(info(all[i].first).rule) && inner->kind == Doc::Group))
                    doc = group(concat({ all[i].doc, align(inner), all[close].doc }));
                else
                    doc = group(concat({ all[i].doc, nest(concat({ leaf(Doc::SoftLine), inner })), leaf(Doc::SoftLine), all[close].doc }));
                parts.push_back(merged(all, i, close + 1, doc));
                i = close;
            }

            bool commas = false;
            for (const Item &part : parts)
                commas = commas || part.is(",");
            if (!commas)
                return plain(parts, 0, parts.size());

            // the elements between the commas
            std::vector<DocPtr> elements;
            bool allShort = true;
            size_t begin = 0;
            for (size_t i = 0; i <= parts.size(); ++i)
            {
                if (i < parts.size() && !parts[i].is(","))
                    continue;
                DocPtr element = plain(parts, begin, i);
                allShort = allShort && i - begin == 1 && parts[begin].first == parts[begin].last;
                if (i < parts.size())
                    element = concat({ element, parts[i].doc });
                elements.push_back(element);
                begin = i + 1;
            }
            std::vector<DocPtr> list;
            for (size_t i = 0; i < elements.size(); ++i)
            {
                if (i > 0)
                    list.push_back(leaf(Doc::Line));
                list.push_back(elements[i]);
            }
            if (allShort && elements.size() > 4)
                return fill(std::move(list), false);
            return group(concat(std::move(list)));
        }

        DocPtr sequence(const Items &all)
        {
            return sequence(all, 0, all.size());
        }

        /** A clause of a statement: its keywords and what they govern */
        struct Clause
        {
            DocPtr comments;   // comment lines above it
            DocPtr head;       // the keywords
            int headWidth = 0;
            DocPtr body;       // what they govern; may be missing
            DocPtr whole;      // instead of head and body: a part that is laid out already
            bool hard = false; // starts a line even if the statement would fit on one
        };
        typedef std::vector<Clause> Series;

        bool toad() const
        {
            return m_options.style == toSqlFormatOptions::Toad;
        }

        // The parts from..to as a clause: the keywords they start with are
        // its head, at most maxHead of them.
        Clause clauseOf(const Items &all, size_t from, size_t to, size_t maxHead = size_t(-1))
        {
            Clause result;
            size_t body = from;
            while (body < to && body - from < maxHead && all[body].isTerminal() && info(all[body].first).keyword)
                ++body;
            if (body == from)
            {
                result.whole = sequence(all, from, to);
                return result;
            }
            std::vector<DocPtr> head;
            for (size_t i = from; i < body; ++i)
            {
                if (i > from)
                {
                    head.push_back(text(" "));
                    ++result.headWidth;
                }
                // the comments above the first keyword go above the clause
                head.push_back(i == from ? terminal(dynamic_cast<Terminal*>(all[i].node), false) : all[i].doc);
                result.headWidth += int(text(all[i].first).size());
            }
            result.comments = leadingComments(all[from].first);
            result.head = concat(std::move(head));
            if (body < to)
                result.body = sequence(all, body, to);
            return result;
        }

        Clause clauseOf(const Items &all)
        {
            return clauseOf(all, 0, all.size());
        }

        static Clause wholeClause(DocPtr doc, bool hard = false)
        {
            Clause result;
            result.whole = std::move(doc);
            result.hard = hard;
            return result;
        }

        // Clauses become a statement.
        //
        // Modern: each clause on one line if it fits, else what it governs
        // below its keywords, indented.
        //   WHERE a = 1          WHERE
        //                            a = 1
        //                            AND b = 2
        //
        // Toad: the keywords end in one column, the "river", and what they
        // govern starts behind it and stays there on further lines.
        //     SELECT a,
        //            b
        //       FROM t
        //   ORDER BY a
        // The river is as wide as the longest keywords, or as the first
        // ones for a statement that is not a query (firstSetsRiver).
        DocPtr finalize(const Series &series, bool firstSetsRiver = false)
        {
            // keywords longer than this stand out to the left instead of widening the river
            const int widest = 10;
            int river = 0;
            if (toad() && firstSetsRiver && !series.empty() && series[0].head)
                river = series[0].headWidth;
            else if (toad())
                for (const Clause &part : series)
                    if (part.head && part.headWidth <= widest)
                        river = qMax(river, part.headWidth);

            std::vector<DocPtr> parts;
            for (size_t i = 0; i < series.size(); ++i)
            {
                const Clause &part = series[i];
                if (i > 0)
                    parts.push_back(leaf(part.hard ? Doc::HardLine : Doc::Line));
                parts.push_back(part.comments);
                if (part.whole)
                    parts.push_back(part.whole);
                else if (toad())
                {
                    if (river > part.headWidth)
                        parts.push_back(ifBreak(QString(river - part.headWidth, ' ')));
                    parts.push_back(part.head);
                    if (part.body)
                    {
                        parts.push_back(text(" "));
                        parts.push_back(align(part.body));
                    }
                }
                else if (part.body)
                    parts.push_back(group(concat({ part.head, nest(concat({ leaf(Doc::Line), part.body })) })));
                else
                    parts.push_back(part.head);
            }
            DocPtr all = concat(std::move(parts));
            return group(toad() ? align(all) : all);
        }

        // A clause that stands for itself
        DocPtr clause(const Items &all, size_t from, size_t to)
        {
            return finalize({ clauseOf(all, from, to) });
        }

        // Parts one below the other if they do not fit on one line
        DocPtr lines(const Items &all, const QSet<size_t> &hardBefore = {})
        {
            std::vector<DocPtr> parts;
            for (size_t i = 0; i < all.size(); ++i)
            {
                if (i > 0 && !joined(all[i - 1].last, all[i].first))
                    parts.push_back(leaf(hardBefore.contains(all[i].rule()) ? Doc::HardLine : Doc::Line));
                parts.push_back(all[i].doc);
            }
            return group(concat(std::move(parts)));
        }

        static Rule *onlyChild(Rule *rule)
        {
            Rule *found = nullptr;
            for (Node *child : rule->children)
            {
                Rule *childRule = dynamic_cast<Rule*>(child);
                if (!childRule || found)
                    return nullptr;
                found = childRule;
            }
            return found;
        }

        // The clauses of a rule, added to the series. False, and nothing
        // added, if the rule is not laid out as clauses. A query gives its
        // clauses to the statement it is in, so that ORDER BY, which the
        // grammar has outside the query, stands in the same river.
        bool seriesOf(Rule *rule, Series &series)
        {
            switch (rule->getRuleIndex())
            {
                case PlSqlParser::RuleFrom_clause:
                case PlSqlParser::RuleWhere_clause:
                case PlSqlParser::RuleHaving_clause:
                case PlSqlParser::RuleOrder_by_clause:
                case PlSqlParser::RuleStart_part:
                case PlSqlParser::RuleUpdate_set_clause:
                case PlSqlParser::RuleInto_clause:
                    series.push_back(clauseOf(items(rule)));
                    return true;

                case PlSqlParser::RuleValues_clause:
                case PlSqlParser::RuleOffset_clause:
                case PlSqlParser::RuleFetch_clause:
                case PlSqlParser::RuleFor_update_clause:
                case PlSqlParser::RuleError_logging_clause:
                case PlSqlParser::RuleModel_clause:
                    // In the river these have their keywords in it. Otherwise
                    // they go on behind them: "VALUES (" and the list below.
                    if (toad())
                        series.push_back(clauseOf(items(rule), 0, items(rule).size(), 2));
                    else
                        series.push_back(wholeClause(sequence(items(rule))));
                    return true;

                case PlSqlParser::RuleStatic_returning_clause:
                {
                    // RETURNING a, b INTO x, y
                    const Items all = items(rule);
                    size_t into = 0;
                    while (into < all.size() && all[into].rule() != PlSqlParser::RuleInto_clause)
                        ++into;
                    if (toad() || into >= all.size())
                    {
                        series.push_back(clauseOf(all));
                        return true;
                    }
                    series.push_back(wholeClause(group(concat({ clause(all, 0, into), leaf(Doc::Line), all[into].doc }))));
                    return true;
                }

                case PlSqlParser::RuleGroup_by_clause:
                case PlSqlParser::RuleHierarchical_query_clause:
                {
                    // Two clauses in one rule: GROUP BY with HAVING, CONNECT BY with START WITH
                    Items run;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        const bool inner = childRule && (childRule->getRuleIndex() == PlSqlParser::RuleHaving_clause
                                                         || childRule->getRuleIndex() == PlSqlParser::RuleStart_part);
                        if (!inner)
                        {
                            Item part = item(child);
                            if (part.doc)
                                run.push_back(std::move(part));
                            continue;
                        }
                        if (!run.empty())
                            series.push_back(clauseOf(run));
                        run.clear();
                        seriesOf(childRule, series);
                    }
                    if (!run.empty())
                        series.push_back(clauseOf(run));
                    return true;
                }

                case PlSqlParser::RuleQuery_block:
                {
                    // SELECT and what is selected are the first clause
                    Items first;
                    size_t i = 0;
                    for (; i < rule->children.size(); ++i)
                    {
                        Item part = item(rule->children[i]);
                        const bool list = part.rule() == PlSqlParser::RuleSelected_list;
                        if (part.doc)
                            first.push_back(std::move(part));
                        if (list)
                            break;
                    }
                    if (toad() && first.size() > 2)
                    {
                        // SELECT DISTINCT a,
                        //                 b
                        Clause select = clauseOf(first, 0, 1);
                        std::vector<DocPtr> body;
                        for (size_t k = 1; k + 1 < first.size(); ++k)
                        {
                            body.push_back(first[k].doc);
                            body.push_back(text(" "));
                        }
                        body.push_back(align(first.back().doc));
                        select.body = concat(std::move(body));
                        series.push_back(select);
                    }
                    else
                        series.push_back(clauseOf(first));
                    for (++i; i < rule->children.size(); ++i)
                        addClauses(rule->children[i], series);
                    return true;
                }

                case PlSqlParser::RuleSubquery_basic_elements:
                case PlSqlParser::RuleSelect_only_statement:
                {
                    Rule *child = onlyChild(rule);
                    return child && seriesOf(child, series);
                }

                case PlSqlParser::RuleSubquery:
                case PlSqlParser::RuleSubquery_no_with:
                {
                    if (Rule *child = onlyChild(rule))
                        return seriesOf(child, series);
                    // WITH, and the parts of UNION and its like: each starts a line
                    bool hard = false;
                    for (Node *child : rule->children)
                    {
                        const Item part = item(child);
                        if (!part.doc)
                            continue;
                        series.push_back(wholeClause(part.doc, hard || part.rule() == PlSqlParser::RuleSubquery_operation_part));
                        hard = part.rule() == PlSqlParser::RuleWith_clause;
                    }
                    return true;
                }

                case PlSqlParser::RuleSelect_statement:
                    for (Node *child : rule->children)
                        addClauses(child, series);
                    return true;

                case PlSqlParser::RuleUpdate_statement:
                case PlSqlParser::RuleDelete_statement:
                {
                    // UPDATE t, DELETE FROM t: the first clause; the others are rules of their own
                    static const QSet<size_t> clauseRules = {
                        PlSqlParser::RuleUpdate_set_clause, PlSqlParser::RuleWhere_clause,
                        PlSqlParser::RuleStatic_returning_clause, PlSqlParser::RuleError_logging_clause
                    };
                    Items first;
                    for (Node *child : rule->children)
                    {
                        Rule *childRule = dynamic_cast<Rule*>(child);
                        if (childRule && clauseRules.contains(childRule->getRuleIndex()))
                        {
                            if (!first.empty())
                                series.push_back(clauseOf(first));
                            first.clear();
                            addClauses(child, series);
                            continue;
                        }
                        Item part = item(child);
                        if (part.doc)
                            first.push_back(std::move(part));
                    }
                    if (!first.empty())
                        series.push_back(clauseOf(first));
                    return true;
                }

                case PlSqlParser::RuleInsert_statement:
                {
                    // INSERT INTO t (a, b) / VALUES (...) or a query
                    Rule *single = rule->children.size() == 2 ? dynamic_cast<Rule*>(rule->children[1]) : nullptr;
                    Rule *into = single && single->getRuleIndex() == PlSqlParser::RuleSingle_table_insert && !single->children.empty()
                                 ? dynamic_cast<Rule*>(single->children[0]) : nullptr;
                    if (!into || into->getRuleIndex() != PlSqlParser::RuleInsert_into_clause)
                        return false;
                    const Item insert = item(rule->children[0]);
                    Clause first = clauseOf(items(into), 0, items(into).size(), 1);
                    if (!first.head)
                        return false;
                    first.head = concat({ insert.doc, text(" "), first.head });
                    first.headWidth += int(text(insert.first).size()) + 1;
                    series.push_back(first);
                    for (size_t i = 1; i < single->children.size(); ++i)
                    {
                        // In the river the clauses of a query that is inserted
                        // stand in that of INSERT INTO; otherwise the query is one part.
                        Rule *query = dynamic_cast<Rule*>(single->children[i]);
                        if (!toad() && query && query->getRuleIndex() == PlSqlParser::RuleSelect_statement)
                            series.push_back(wholeClause(item(query).doc));
                        else
                            addClauses(single->children[i], series);
                    }
                    return true;
                }

                case PlSqlParser::RuleMerge_statement:
                {
                    // MERGE INTO a / USING b / ON (...) / WHEN ...
                    const Items all = items(rule);
                    size_t begin = 0;
                    for (size_t i = 0; i <= all.size(); ++i)
                    {
                        const bool branch = i < all.size() && !all[i].isTerminal()
                                            && (all[i].rule() == PlSqlParser::RuleMerge_update_clause
                                                || all[i].rule() == PlSqlParser::RuleMerge_insert_clause
                                                || all[i].rule() == PlSqlParser::RuleError_logging_clause
                                                || all[i].rule() == PlSqlParser::RuleStatic_returning_clause);
                        const bool starts = i < all.size() && all[i].isTerminal() && i > begin
                                            && (isKeyword(all[i].first, "USING") || isKeyword(all[i].first, "ON"));
                        if (i < all.size() && !branch && !starts)
                            continue;
                        if (i > begin)
                            series.push_back(clauseOf(all, begin, i));
                        if (branch)
                        {
                            series.push_back(wholeClause(all[i].doc));
                            begin = i + 1;
                        }
                        else
                            begin = i;
                    }
                    return true;
                }

                default:
                    return false;
            }
        }

        // The clauses of a part of a statement; if it is not laid out as clauses it is one as a whole
        void addClauses(Node *node, Series &series)
        {
            Rule *childRule = dynamic_cast<Rule*>(node);
            if (childRule && (!childRule->getStart() || !childRule->getStop() || childRule->children.empty()
                              || childRule->getStop()->getTokenIndex() < childRule->getStart()->getTokenIndex()))
                return; // matched nothing
            if (childRule && seriesOf(childRule, series))
                return;
            const Item part = item(node);
            if (part.doc)
                series.push_back(wholeClause(part.doc));
        }

        // A line break before a part. An empty line that stood before the part stays.
        void hardLine(std::vector<DocPtr> &parts, const Item &next) const
        {
            parts.push_back(leaf(Doc::HardLine));
            if (info(next.first).blankBefore)
                parts.push_back(leaf(Doc::BlankLine));
        }

        // Statements or declarations: each on a line of its own
        DocPtr statements(Rule *rule)
        {
            const Items all = items(rule);
            std::vector<DocPtr> parts;
            for (size_t i = 0; i < all.size(); ++i)
            {
                if (i > 0 && !all[i].is(";"))
                    hardLine(parts, all[i]);
                parts.push_back(all[i].doc);
            }
            return concat(std::move(parts));
        }

        // A block and what is built like one: a procedure, a package, an
        // object type body and its methods.
        //   PROCEDURE p (a NUMBER) IS      the header, up to IS or AS
        //       n NUMBER;                  what is declared, indented
        //   BEGIN
        //       ...                        the statements, indented
        //   EXCEPTION
        //       WHEN ...                   the handlers, indented
        //   END p;
        DocPtr sectioned(Rule *rule)
        {
            const Items all = items(rule);
            std::vector<DocPtr> parts, inside;
            Items header;
            enum { Header, Inside, Tail } mode = Header;
            const auto flush = [&]
            {
                if (!header.empty())
                    parts.push_back(sequence(header));
                header.clear();
                if (!inside.empty())
                    parts.push_back(nest(concat(std::move(inside))));
                inside.clear();
            };
            const auto ownLine = [&](const Item &part)
            {
                flush();
                if (!parts.empty())
                    hardLine(parts, part);
                parts.push_back(part.doc);
            };
            for (const Item &part : all)
            {
                const bool keyword = part.isTerminal() && info(part.first).keyword;
                if (part.is(";"))
                {
                    flush();
                    parts.push_back(part.doc);
                }
                else if (keyword && mode == Header && (isKeyword(part.first, "IS") || isKeyword(part.first, "AS"))
                         && !(header.size() > 0 && header.back().isTerminal() && isKeyword(header.back().first, "SELF")))
                {   // not the AS of a constructor's RETURN SELF AS RESULT
                    header.push_back(part);
                    flush();
                    mode = Inside;
                }
                else if (keyword && (isKeyword(part.first, "DECLARE") || isKeyword(part.first, "BEGIN") || isKeyword(part.first, "EXCEPTION")))
                {
                    ownLine(part);
                    mode = Inside;
                }
                else if (keyword && isKeyword(part.first, "END"))
                {
                    ownLine(part);
                    mode = Tail;
                }
                else if (part.rule() == PlSqlParser::RuleBody || part.rule() == PlSqlParser::RuleTiming_point_section)
                    ownLine(part); // BEGIN ... END of a procedure: not indented below its header
                else if (mode == Header)
                    header.push_back(part);
                else if (mode == Inside)
                {
                    hardLine(inside, part);
                    inside.push_back(part.doc);
                }
                else
                {
                    parts.push_back(text(" "));
                    parts.push_back(part.doc);
                }
            }
            flush();
            return concat(std::move(parts));
        }

        // A statement with statements inside: IF, a loop, CASE, and their branches.
        //   IF a THEN            the header
        //       ...              the statements, indented
        //   ELSIF b THEN         a branch, built the same way
        //       ...
        //   END IF;
        // The branches of CASE are indented below it.
        DocPtr headed(Rule *rule)
        {
            static const QSet<size_t> branches = {
                PlSqlParser::RuleElsif_part, PlSqlParser::RuleElse_part, PlSqlParser::RuleSimple_case_when_part_statement,
                PlSqlParser::RuleSearched_case_when_part_statement, PlSqlParser::RuleCase_else_part_statement
            };
            const bool isCase = rule->getRuleIndex() == PlSqlParser::RuleSimple_case_statement
                                || rule->getRuleIndex() == PlSqlParser::RuleSearched_case_statement;
            const Items all = items(rule);
            std::vector<DocPtr> parts;
            Items header;
            bool tail = false;
            const auto flush = [&]
            {
                if (!header.empty())
                    parts.push_back(sequence(header));
                header.clear();
            };
            for (const Item &part : all)
            {
                if (part.rule() == PlSqlParser::RuleSeq_of_statements)
                {
                    flush();
                    std::vector<DocPtr> body;
                    hardLine(body, part);
                    body.push_back(part.doc);
                    parts.push_back(nest(concat(std::move(body))));
                }
                else if (branches.contains(part.rule()))
                {
                    flush();
                    std::vector<DocPtr> branch;
                    hardLine(branch, part);
                    branch.push_back(part.doc);
                    parts.push_back(isCase ? nest(concat(std::move(branch))) : concat(std::move(branch)));
                }
                else if (part.isTerminal() && isKeyword(part.first, "END"))
                {
                    flush();
                    parts.push_back(leaf(Doc::HardLine));
                    parts.push_back(part.doc);
                    tail = true;
                }
                else if (tail)
                {
                    parts.push_back(text(" "));
                    parts.push_back(part.doc);
                }
                else
                    header.push_back(part);
            }
            flush();
            return concat(std::move(parts));
        }

        // Conditions joined by AND and OR: on one line, or a line for each
        void logicalOperands(Rule *rule, std::vector<DocPtr> &parts)
        {
            if (rule->getRuleIndex() == PlSqlParser::RuleLogical_expression && rule->children.size() == 3)
            {
                Rule *left = dynamic_cast<Rule*>(rule->children[0]);
                Terminal *op = dynamic_cast<Terminal*>(rule->children[1]);
                Rule *right = dynamic_cast<Rule*>(rule->children[2]);
                if (left && op && right)
                {
                    // "a AND b OR c": the AND is a part of the OR, not one more of its operands
                    Terminal *leftOp = left->getRuleIndex() == PlSqlParser::RuleLogical_expression && left->children.size() == 3
                                       ? dynamic_cast<Terminal*>(left->children[1]) : nullptr;
                    if (leftOp && leftOp->getSymbol()->getType() != op->getSymbol()->getType())
                        parts.push_back(toad() ? align(this->rule(left)) : this->rule(left));
                    else
                        logicalOperands(left, parts);
                    parts.push_back(leaf(Doc::Line));
                    // the right side of AND is never a chain of its own: the grammar nests to the left
                    parts.push_back(concat({ terminal(op), text(" "), this->rule(right) }));
                    return;
                }
            }
            parts.push_back(this->rule(rule));
        }

        DocPtr rule(Rule *rule)
        {
            switch (rule->getRuleIndex())
            {
                case PlSqlParser::RuleTerminator:
                {
                    // ";" and a "/" on the next line
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleSeq_of_statements:
                case PlSqlParser::RuleSeq_of_declare_specs:
                    return statements(rule);

                case PlSqlParser::RuleAnonymous_block:
                case PlSqlParser::RuleBlock:
                case PlSqlParser::RuleBody:
                case PlSqlParser::RuleTrigger_block:
                case PlSqlParser::RuleTps_block:
                case PlSqlParser::RuleCompound_trigger_block:
                case PlSqlParser::RuleCreate_procedure_body:
                case PlSqlParser::RuleCreate_function_body:
                case PlSqlParser::RuleProcedure_body:
                case PlSqlParser::RuleFunction_body:
                case PlSqlParser::RuleCreate_package:
                case PlSqlParser::RuleCreate_package_body:
                case PlSqlParser::RuleType_body:
                case PlSqlParser::RuleProc_decl_in_type:
                case PlSqlParser::RuleFunc_decl_in_type:
                case PlSqlParser::RuleConstructor_declaration:
                    return sectioned(rule);

                case PlSqlParser::RuleIf_statement:
                case PlSqlParser::RuleElsif_part:
                case PlSqlParser::RuleElse_part:
                case PlSqlParser::RuleLoop_statement:
                case PlSqlParser::RuleSimple_case_statement:
                case PlSqlParser::RuleSearched_case_statement:
                case PlSqlParser::RuleSimple_case_when_part_statement:
                case PlSqlParser::RuleSearched_case_when_part_statement:
                case PlSqlParser::RuleCase_else_part_statement:
                case PlSqlParser::RuleException_handler:
                    return headed(rule);

                case PlSqlParser::RuleCursor_declaration:
                case PlSqlParser::RuleForall_statement:
                case PlSqlParser::RuleCreate_view:
                case PlSqlParser::RuleCreate_trigger:
                {
                    // A header and a statement: CURSOR c IS / SELECT ..., on
                    // one line if they fit. The body of a trigger always
                    // starts a line.
                    static const QSet<size_t> statementRules = {
                        PlSqlParser::RuleSelect_statement, PlSqlParser::RuleSelect_only_statement,
                        PlSqlParser::RuleData_manipulation_language_statements, PlSqlParser::RuleExecute_immediate,
                        PlSqlParser::RuleTrigger_body
                    };
                    const Items all = items(rule);
                    size_t at = 0;
                    while (at < all.size() && !statementRules.contains(all[at].rule()))
                        ++at;
                    if (at == 0 || at >= all.size())
                        break;
                    DocPtr tail = at + 1 < all.size() ? sequence(all, at + 1, all.size()) : nullptr;
                    const bool glued = at + 1 < all.size() && joined(all[at].last, all[at + 1].first);
                    if (all[at].rule() == PlSqlParser::RuleTrigger_body)
                        return concat({ sequence(all, 0, at), leaf(Doc::HardLine), all[at].doc, tail && !glued ? text(" ") : nullptr, tail });
                    return group(concat({ sequence(all, 0, at), nest(concat({ leaf(Doc::Line), all[at].doc })),
                                          tail && !glued ? leaf(Doc::Line) : nullptr, tail }));
                }

                case PlSqlParser::RuleCreate_table:
                {
                    // CREATE TABLE t (            Toad: the parenthesis on a line of its own
                    //     a NUMBER,
                    //     b DATE
                    // )
                    // TABLESPACE users
                    const Items all = items(rule);
                    size_t table = 0;
                    while (table < all.size() && all[table].rule() != PlSqlParser::RuleRelational_table)
                        ++table;
                    if (table == 0 || table >= all.size() || !all[table].first || text(all[table].first) != "(")
                        break;
                    std::vector<DocPtr> parts { sequence(all, 0, table), toad() ? leaf(Doc::HardLine) : text(" "), all[table].doc };
                    for (size_t i = table + 1; i < all.size(); ++i)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleRelational_table_properties:
                case PlSqlParser::RulePhysical_properties:
                {
                    // TABLESPACE ..., PARTITION BY ... and their like: a line each
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleRelational_table:
                {
                    // The columns and constraints: always a line each
                    const Items all = items(rule);
                    size_t close = 0;
                    for (int depth = 0; close < all.size(); ++close)
                    {
                        if (all[close].is("("))
                            ++depth;
                        else if (all[close].is(")") && --depth == 0)
                            break;
                    }
                    if (all.empty() || !all[0].is("(") || close >= all.size())
                        break;
                    std::vector<DocPtr> inside;
                    size_t begin = 1;
                    for (size_t i = 1; i <= close; ++i)
                    {
                        if (i < close && !all[i].is(","))
                            continue;
                        inside.push_back(leaf(Doc::HardLine));
                        inside.push_back(sequence(all, begin, i));
                        if (i < close)
                            inside.push_back(all[i].doc);
                        begin = i + 1;
                    }
                    std::vector<DocPtr> parts { all[0].doc, nest(concat(std::move(inside))), leaf(Doc::HardLine), all[close].doc };
                    for (size_t i = close + 1; i < all.size(); ++i)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleLogical_expression:
                    if (rule->children.size() == 3)
                    {
                        std::vector<DocPtr> parts;
                        logicalOperands(rule, parts);
                        if (toad())
                        {
                            // Toad:  WHERE     a = 1
                            //              AND b = 2
                            Terminal *op = dynamic_cast<Terminal*>(rule->children[1]);
                            if (op)
                                parts.insert(parts.begin(), ifBreak(QString(text(op->getSymbol()).size() + 1, ' ')));
                            return group(align(concat(std::move(parts))));
                        }
                        return group(concat(std::move(parts)));
                    }
                    break;

                case PlSqlParser::RuleSubquery_operation_part:
                {
                    // UNION ALL on a line of its own
                    const Items all = items(rule);
                    std::vector<DocPtr> parts;
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(all[i].isTerminal() ? text(" ") : leaf(Doc::HardLine));
                        parts.push_back(all[i].doc);
                    }
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleTable_ref:
                {
                    // A table and its joins. Two joins or more get a line each.
                    const Items all = items(rule);
                    int joins = 0;
                    for (const Item &part : all)
                        joins += part.rule() == PlSqlParser::RuleJoin_clause;
                    return lines(all, joins > 1 ? QSet<size_t> { PlSqlParser::RuleJoin_clause } : QSet<size_t>());
                }

                case PlSqlParser::RuleMulti_table_insert:
                    // ALL / INTO a ... / INTO b ... / SELECT ...
                    return lines(items(rule));

                case PlSqlParser::RuleUpdate_statement:
                case PlSqlParser::RuleDelete_statement:
                case PlSqlParser::RuleInsert_statement:
                case PlSqlParser::RuleMerge_statement:
                {
                    Series series;
                    if (seriesOf(rule, series))
                        return finalize(series, true);
                    break;
                }

                case PlSqlParser::RuleWith_clause:
                case PlSqlParser::RuleQuery_partition_clause:
                {
                    const Items all = items(rule);
                    return clause(all, 0, all.size());
                }

                case PlSqlParser::RuleMerge_update_clause:
                case PlSqlParser::RuleMerge_insert_clause:
                {
                    // WHEN MATCHED THEN UPDATE SET a = 1, b = 2
                    //     WHERE ...
                    static const QSet<size_t> inner = { PlSqlParser::RuleWhere_clause, PlSqlParser::RuleMerge_update_delete_part };
                    const Items all = items(rule);
                    size_t first = 0;
                    while (first < all.size() && !inner.contains(all[first].rule()))
                        ++first;
                    size_t body = 0;
                    while (body < first && all[body].isTerminal() && info(all[body].first).keyword)
                        ++body;
                    std::vector<DocPtr> head;
                    for (size_t i = 0; i < body; ++i)
                    {
                        if (i > 0)
                            head.push_back(text(" "));
                        head.push_back(all[i].doc);
                    }
                    std::vector<DocPtr> parts;
                    parts.push_back(body < first
                                    ? group(concat({ concat(std::move(head)), nest(concat({ leaf(Doc::Line), sequence(all, body, first) })) }))
                                    : concat(std::move(head)));
                    for (size_t i = first; i < all.size(); ++i)
                        parts.push_back(nest(concat({ leaf(Doc::Line), all[i].doc })));
                    return concat(std::move(parts));
                }

                case PlSqlParser::RuleOver_clause:
                {
                    // OVER (PARTITION BY ... / ORDER BY ... / ROWS ...)
                    const Items all = items(rule);
                    std::vector<DocPtr> head, inner;
                    DocPtr close;
                    for (const Item &part : all)
                    {
                        if (part.is(")"))
                            close = part.doc;
                        else if (part.is("("))
                            head.push_back(concat({ text(" "), part.doc }));
                        else if (head.size() < 2)
                            head.push_back(part.doc); // OVER
                        else
                        {
                            inner.push_back(leaf(inner.empty() ? Doc::SoftLine : Doc::Line));
                            inner.push_back(part.doc);
                        }
                    }
                    if (!close || head.size() != 2)
                        break;
                    if (toad())
                    {
                        if (!inner.empty())
                            inner.erase(inner.begin());
                        return group(concat({ concat(std::move(head)), align(concat(std::move(inner))), close }));
                    }
                    return group(concat({ concat(std::move(head)), nest(concat(std::move(inner))), leaf(Doc::SoftLine), close }));
                }

                case PlSqlParser::RuleSearched_case_expression:
                case PlSqlParser::RuleSimple_case_expression:
                {
                    // CASE ... END on one line, or WHEN and ELSE on a line each
                    const Items all = items(rule);
                    std::vector<DocPtr> head, body, tail;
                    for (const Item &part : all)
                    {
                        if (part.isTerminal() && isKeyword(part.first, "END"))
                            tail.push_back(part.doc);
                        else if (!tail.empty())
                        {
                            tail.push_back(text(" "));
                            tail.push_back(part.doc);
                        }
                        else if (part.isTerminal() || part.rule() == PlSqlParser::RuleExpression)
                        {
                            if (!head.empty())
                                head.push_back(text(" "));
                            head.push_back(part.doc);
                        }
                        else
                        {
                            body.push_back(leaf(Doc::Line));
                            body.push_back(part.doc);
                        }
                    }
                    DocPtr all_ = concat({ concat(std::move(head)), nest(concat(std::move(body))), leaf(Doc::Line), concat(std::move(tail)) });
                    return group(toad() ? align(all_) : all_);
                }

                default:
                {
                    Series series;
                    if (seriesOf(rule, series))
                        return finalize(series);
                    break;
                }
            }
            return sequence(items(rule));
        }

        // The statements of a script, each starting a line. An empty line
        // between two of them stays.
        DocPtr script_(PlSqlParser::Sql_scriptContext *script)
        {
            std::vector<DocPtr> parts;
            const antlr4::Token *last = nullptr;
            for (Node *child : script->children)
            {
                Terminal *leafNode = dynamic_cast<Terminal*>(child);
                if (leafNode && leafNode->getSymbol()->getType() == antlr4::Token::EOF)
                {
                    // comments after the last statement
                    const TokenInfo &about = info(leafNode->getSymbol());
                    if (!about.leading.isEmpty() && last)
                    {
                        parts.push_back(leaf(Doc::HardLine));
                        if (about.blankBefore)
                            parts.push_back(leaf(Doc::BlankLine));
                    }
                    for (qsizetype i = 0; i < about.leading.size(); ++i)
                    {
                        if (i > 0)
                            parts.push_back(leaf(about.leading[i].isEmpty() || about.leading[i - 1].isEmpty() ? Doc::BlankLine : Doc::HardLine));
                        if (!about.leading[i].isEmpty())
                            parts.push_back(text(about.leading[i]));
                    }
                    continue;
                }
                const Item part = item(child);
                if (!part.doc)
                    continue;
                if (last && !(text(part.first) == ";"))
                {
                    parts.push_back(leaf(Doc::HardLine));
                    if (info(part.first).blankBefore)
                        parts.push_back(leaf(Doc::BlankLine));
                }
                parts.push_back(part.doc);
                last = part.last;
            }
            return concat(std::move(parts));
        }

        const std::vector<antlr4::Token*> m_tokens;
        const toSqlFormatOptions m_options;
        QSet<size_t> m_callRules;
        QSet<size_t> m_declarationRules;
        QSet<size_t> m_blockRules;
        std::vector<TokenInfo> m_info;
};

/** Notes the first syntax error */
class ErrorListener : public antlr4::BaseErrorListener
{
    public:
        void syntaxError(antlr4::Recognizer *, antlr4::Token *, size_t line, size_t column, const std::string &message, std::exception_ptr) override
        {
            if (!first.isEmpty())
                return;
            // without the list of what could have stood there: it has hundreds of words
            QString what = QString::fromStdString(message);
            const qsizetype expecting = what.indexOf(" expecting ");
            if (expecting >= 0)
                what.truncate(expecting);
            first = QCoreApplication::translate("toSqlFormat", "line %1, column %2: %3").arg(line).arg(column + 1).arg(what);
        }
        QString first;
};

/** The tokens of a text, for the comparison of the text before and after */
struct Lexed
{
    struct Token
    {
        size_t type;
        QString text;
        size_t index; // in the stream
        size_t start, stop; // in the text
    };
    QList<Token> tokens;
    QStringList comments;

    explicit Lexed(const QString &sql)
    {
        const QByteArray utf8 = sql.toUtf8();
        antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
        PlSqlLexer lexer(&input);
        lexer.removeErrorListeners();
        antlr4::CommonTokenStream stream(&lexer);
        stream.fill();
        for (const antlr4::Token *token : stream.getTokens())
        {
            if (token->getType() == antlr4::Token::EOF)
                continue;
            QString string = ::text(token);
            if (token->getChannel() == antlr4::Token::DEFAULT_CHANNEL)
                tokens << Token { token->getType(), string, token->getTokenIndex(), token->getStartIndex(), token->getStopIndex() };
            else if (isComment(token))
            {
                while (!string.isEmpty() && string.back().isSpace())
                    string.chop(1);
                comments << string;
            }
        }
    }
};

}

toSqlFormatResult toSqlFormat(const QString &sql, const toSqlFormatOptions &options)
{
    toSqlFormatResult result;
    result.text = sql;

    const bool windowsLineEnds = sql.contains("\r\n");
    QString source = sql;
    if (windowsLineEnds)
        source.replace("\r\n", "\n");

    const QByteArray utf8 = source.toUtf8();
    antlr4::ANTLRInputStream input(std::string_view(utf8.constData(), size_t(utf8.size())));
    ErrorListener errors;
    PlSqlLexer lexer(&input);
    lexer.removeErrorListeners();
    lexer.addErrorListener(&errors);
    antlr4::CommonTokenStream tokens(&lexer);
    tokens.fill();

    PlSqlParser parser(&tokens);
    parser.removeErrorListeners();
    // As in the statement parser: the fast prediction first, the full one if that fails
    PlSqlParser::Sql_scriptContext *tree = nullptr;
    parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::SLL);
    parser.setErrorHandler(std::make_shared<antlr4::BailErrorStrategy>());
    try
    {
        tree = parser.sql_script();
    }
    catch (antlr4::ParseCancellationException const &)
    {
        tokens.seek(0);
        parser.reset();
        parser.addErrorListener(&errors);
        parser.setErrorHandler(std::make_shared<antlr4::DefaultErrorStrategy>());
        parser.getInterpreter<antlr4::atn::ParserATNSimulator>()->setPredictionMode(antlr4::atn::PredictionMode::LL);
        tree = parser.sql_script();
    }
    if (!errors.first.isEmpty())
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: its syntax is not understood at %1").arg(errors.first);
        return result;
    }

    Builder builder(tokens, parser.getRuleNames(), options);
    QString laidOut = Printer(options.lineWidth, options.indentWidth).print(builder.build(tree));
    if (source.endsWith('\n'))
        laidOut += '\n';

    // Only white space and the case of keywords and names may have changed
    const Lexed before(source), after(laidOut);
    bool same = before.tokens.size() == after.tokens.size() && before.comments == after.comments;
    for (qsizetype i = 0; same && i < before.tokens.size(); ++i)
    {
        const Lexed::Token &was = before.tokens[i], &is = after.tokens[i];
        same = was.type == is.type
               && (was.text == is.text
                   || (builder.caseMayChange(was.index) && was.text.compare(is.text, Qt::CaseInsensitive) == 0));
        // The grammar reads some operators as several tokens, "<<" for
        // one. A space between them would make them something else.
        if (same && i > 0 && before.tokens[i - 1].stop + 1 == was.start
                && isOperatorPart(before.tokens[i - 1].text) && isOperatorPart(was.text))
            same = after.tokens[i - 1].stop + 1 == is.start;
    }
    if (!same)
    {
        result.error = QCoreApplication::translate("toSqlFormat", "The text was not laid out: the result would not have been the same statement.");
        return result;
    }

    if (windowsLineEnds)
        laidOut.replace("\n", "\r\n");
    result.ok = true;
    result.text = laidOut;
    return result;
}
