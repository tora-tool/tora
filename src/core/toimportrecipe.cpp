// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#include "core/toimportrecipe.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDir>
#include <QtCore/QFileInfo>
#include <QtCore/QJsonDocument>
#include <QtCore/QRegularExpression>
#include <QtCore/QSet>

#include <cmath>

namespace
{
enum Type { Str, Int, Bool, List, Obj, Arr };

struct Key
{
    const char *name;
    Type type;
    bool required;
};

struct Operation
{
    const char *name;
    QList<Key> keys;
    bool whereRequired = false;
    bool noOn = false;      // makes a table of its own: no `on`
};

const QList<Operation> &table()
{
    static const QList<Operation> ops
    {
        { "skip_rows", { { "why", Str, true } }, true },
        { "drop_duplicates", { { "columns", List, true }, { "keep", Str, true } } },
        { "keep_columns", { { "columns", List, true } } },
        { "drop_columns", { { "columns", List, true } } },
        { "rename_column", { { "column", Str, true }, { "heading", Str, true } } },
        { "add_constant", { { "heading", Str, true }, { "value", Str, true }, { "makes", List, false } } },
        { "split_column", { { "column", Str, true }, { "by", Obj, true }, { "headings", List, true }, { "makes", List, false } } },
        { "join_columns", { { "columns", List, true }, { "separator", Str, true }, { "heading", Str, true }, { "makes", List, false } } },
        { "fill_down", { { "column", Str, true } } },
        { "trim", { { "columns", List, true }, { "what", Str, true } } },
        { "clean_characters", { { "columns", List, true }, { "remove", List, false }, { "to_space", List, false }, { "to_plain", List, false } } },
        { "normalize", { { "columns", List, true }, { "form", Str, true } } },
        { "change_case", { { "columns", List, true }, { "to", Str, true } } },
        { "replace_pattern", { { "column", Str, true }, { "pattern", Str, true }, { "with", Str, true } } },
        { "date_format", { { "column", Str, true }, { "from", List, true }, { "to", Str, true }, { "two_digit_year", Int, false } } },
        { "serial_date", { { "column", Str, true }, { "system", Str, true }, { "to", Str, true } } },
        { "number_format", { { "column", Str, true }, { "decimal", Str, true }, { "thousands", Str, true }, { "currency", List, false },
                             { "parentheses", Bool, false }, { "trailing_minus", Bool, false }, { "percent", Str, false } } },
        { "empty_words", { { "columns", List, true }, { "words", List, true } } },
        { "map", { { "column", Str, true }, { "pairs", Arr, true } } },
        { "pad", { { "column", Str, true }, { "width", Int, true }, { "with", Str, true }, { "side", Str, true } } },
        { "stack", { { "sources", List, true }, { "into", Str, true }, { "columns", Arr, true } }, false, true },
        { "lookup", { { "column", Str, false }, { "columns", List, false }, { "from", Obj, true }, { "compare", List, true },
                      { "unmatched", Str, true }, { "matches", Arr, false }, { "makes", List, false } } },
        { "combine", { { "into", Str, true }, { "sql", Str, true }, { "reads", List, true } }, false, true },
    };
    return ops;
}

const Operation *operation(const QString &name)
{
    for (const Operation &op : table())
        if (name == QLatin1String(op.name))
            return &op;
    return nullptr;
}

bool whole(const QJsonValue &value)
{
    if (!value.isDouble())
        return false;
    const double d = value.toDouble();
    return std::floor(d) == d && std::fabs(d) < 9.0e15;
}

bool strings(const QJsonValue &value)
{
    if (!value.isArray())
        return false;
    for (const QJsonValue &v : value.toArray())
        if (!v.isString())
            return false;
    return true;
}

bool isType(const QJsonValue &value, Type type)
{
    switch (type)
    {
        case Str: return value.isString();
        case Int: return whole(value);
        case Bool: return value.isBool();
        case List: return strings(value);
        case Obj: return value.isObject();
        case Arr: return value.isArray();
    }
    return false;
}

const char *typeName(Type type)
{
    switch (type)
    {
        case Str: return "a text";
        case Int: return "a whole number";
        case Bool: return "true or false";
        case List: return "a list of texts";
        case Obj: return "an object";
        case Arr: return "a list";
    }
    return "";
}

// No number of a recipe has a fraction, at any depth
bool fractions(const QJsonValue &value)
{
    if (value.isDouble())
        return !whole(value);
    if (value.isArray())
    {
        for (const QJsonValue &v : value.toArray())
            if (fractions(v))
                return true;
    }
    else if (value.isObject())
    {
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it)
            if (fractions(it.value()))
                return true;
    }
    return false;
}

// Reads the keys of an object one by one and knows which were never asked for
class Reader
{
    public:
        Reader(const QJsonObject &object, const QString &where) : Object(object), Where(where) {}
        bool has(const char *key)
        {
            Seen << QLatin1String(key);
            return Object.contains(QLatin1String(key));
        }
        bool take(const char *key, Type type, bool required, QJsonValue &value)
        {
            Seen << QLatin1String(key);
            const auto it = Object.constFind(QLatin1String(key));
            if (it == Object.constEnd())
            {
                if (required && Error.isEmpty())
                    Error = QStringLiteral("%1: \"%2\" is missing").arg(Where, QLatin1String(key));
                return false;
            }
            if (!isType(it.value(), type))
            {
                if (Error.isEmpty())
                    Error = QStringLiteral("%1: \"%2\" is not %3").arg(Where, QLatin1String(key), QLatin1String(typeName(type)));
                return false;
            }
            value = it.value();
            return true;
        }
        QString text(const char *key, bool required = true)
        {
            QJsonValue v;
            return take(key, Str, required, v) ? v.toString() : QString();
        }
        qint64 number(const char *key, bool required = true, qint64 otherwise = 0)
        {
            QJsonValue v;
            return take(key, Int, required, v) ? qint64(v.toDouble()) : otherwise;
        }
        QJsonObject object(const char *key, bool required = true)
        {
            QJsonValue v;
            return take(key, Obj, required, v) ? v.toObject() : QJsonObject();
        }
        QJsonArray array(const char *key, bool required = true)
        {
            QJsonValue v;
            return take(key, Arr, required, v) ? v.toArray() : QJsonArray();
        }
        QStringList list(const char *key, bool required = true)
        {
            QJsonValue v;
            QStringList result;
            if (take(key, List, required, v))
                for (const QJsonValue &one : v.toArray())
                    result << one.toString();
            return result;
        }
        // Empty when every key was known and sound
        QString finish()
        {
            if (!Error.isEmpty())
                return Error;
            for (auto it = Object.begin(); it != Object.end(); ++it)
                if (!Seen.contains(it.key()))
                    return QStringLiteral("%1: \"%2\" is not a key of the format").arg(Where, it.key());
            return QString();
        }
    private:
        QJsonObject Object;
        QString Where, Error;
        QSet<QString> Seen;
};

// ------------------------------------------------------------------ writing

bool hidden(char32_t c)
{
    return c < 0x20 || (c >= 0x7f && c <= 0xa0) || c == 0xad || c == 0x1680 || (c >= 0x2000 && c <= 0x200f)
           || (c >= 0x2028 && c <= 0x202f) || (c >= 0x205f && c <= 0x2064) || c == 0x3000 || c == 0xfeff
           || (c >= 0xd800 && c <= 0xdfff);
}

QByteArray quote(const QString &text)
{
    QByteArray out("\"");
    const QList<uint> points = text.toUcs4();
    for (const uint c : points)
    {
        if (c == '"')
            out += "\\\"";
        else if (c == '\\')
            out += "\\\\";
        else if (c == '\n')
            out += "\\n";
        else if (c == '\r')
            out += "\\r";
        else if (c == '\t')
            out += "\\t";
        else if (c < 0x10000 && hidden(c))
            out += "\\u" + QByteArray::number(c, 16).rightJustified(4, '0');
        else
        {
            const char32_t one = c;
            out += QString::fromUcs4(&one, 1).toUtf8();
        }
    }
    return out + '"';
}

// What an object of the file is, which decides the order of its keys
enum Shape { Top, SourceShape, ColumnShape, StepShape, EvidenceShape, ApprovalShape, LoadShape, OutputShape, SampleShape, TableShape, Other };

// The keys of an object in the order the format lists them; a key it does
// not list follows in the alphabet, so that the same object is always the
// same text
QStringList ordered(const QJsonObject &object, Shape shape)
{
    QStringList first, last;
    switch (shape)
    {
        case Top:
            first = { "tora_recipe", "name", "written_by", "created", "modified", "sources", "steps", "load", "outputs", "replays" };
            break;
        case SourceShape:
            first = { "id", "kind", "file", "sha256", "size", "sheet", "csv", "table", "header_row", "first_row", "last_row", "columns" };
            break;
        case ColumnShape:
            first = { "id", "position", "heading", "kind" };
            break;
        case StepShape:
            first = { "id", "op", "on" };
            if (const Operation *op = operation(object.value("op").toString()))
                for (const Key &key : op->keys)
                    first << QLatin1String(key.name);
            last = { "where", "note", "class", "evidence", "approved" };
            break;
        case EvidenceShape:
            first = { "test", "at", "rows_in", "rows_matched", "rows_changed", "rows_failed", "rows_out", "samples" };
            break;
        case ApprovalShape:
            first = { "at", "how", "digest", "sources" };
            break;
        case LoadShape:
            first = { "id", "from", "table", "mode", "keys", "columns", "options", "evidence", "approved" };
            break;
        case OutputShape:
            first = { "id", "kind", "from", "file" };
            break;
        case SampleShape:
            first = { "row", "column", "before", "after" };
            break;
        case TableShape:
            first = { "schema", "name", "columns", "session" };
            break;
        case Other:
            // the items of a map and of a lookup, and a lookup's "from"
            first = { "from", "to", "here", "there", "source", "key", "take", "rows" };
            last = { "approved" };
            break;
    }
    QStringList keys;
    for (const QString &key : first)
        if (object.contains(key) && !keys.contains(key) && !last.contains(key))
            keys << key;
    for (auto it = object.begin(); it != object.end(); ++it)    // in the alphabet
        if (!keys.contains(it.key()) && !last.contains(it.key()))
            keys << it.key();
    for (const QString &key : last)
        if (object.contains(key))
            keys << key;
    return keys;
}

Shape child(Shape shape, const QString &key)
{
    if (key == QLatin1String("approved"))
        return ApprovalShape;
    switch (shape)
    {
        case Top:
            return key == QLatin1String("sources") ? SourceShape : key == QLatin1String("steps") ? StepShape
                   : key == QLatin1String("load") ? LoadShape : key == QLatin1String("outputs") ? OutputShape : Other;
        case SourceShape:
            return key == QLatin1String("columns") ? ColumnShape : key == QLatin1String("table") ? TableShape : Other;
        case StepShape:
        case LoadShape:
            return key == QLatin1String("evidence") ? EvidenceShape : key == QLatin1String("table") ? TableShape : Other;
        case EvidenceShape:
            return key == QLatin1String("samples") ? SampleShape : Other;
        default:
            return Other;
    }
}

bool plain(const QJsonValue &value)
{
    return !value.isArray() && !value.isObject();
}

void print(QByteArray &out, const QJsonValue &value, int depth, Shape shape)
{
    const QByteArray pad(2 * depth, ' ');
    switch (value.type())
    {
        case QJsonValue::Null:
            out += "null";
            break;
        case QJsonValue::Bool:
            out += value.toBool() ? "true" : "false";
            break;
        case QJsonValue::Double:
            out += QByteArray::number(qint64(value.toDouble()));
            break;
        case QJsonValue::String:
            out += quote(value.toString());
            break;
        case QJsonValue::Array:
        {
            const QJsonArray array = value.toArray();
            if (array.isEmpty())
            {
                out += "[ ]";
                break;
            }
            bool simple = true;
            for (const QJsonValue &v : array)
                simple = simple && (plain(v) || (v.isArray() && v.toArray().size() == 2 && plain(v.toArray().at(0)) && plain(v.toArray().at(1))));
            if (simple)
            {
                // a list of values on one line; a pair in it is a range of rows
                out += "[ ";
                for (qsizetype i = 0; i < array.size(); ++i)
                {
                    if (i)
                        out += ", ";
                    print(out, array.at(i), 0, Other);
                }
                out += " ]";
                break;
            }
            out += "[\n";
            for (qsizetype i = 0; i < array.size(); ++i)
            {
                out += pad + "  ";
                print(out, array.at(i), depth + 1, shape);
                out += i + 1 < array.size() ? ",\n" : "\n";
            }
            out += pad + "]";
            break;
        }
        case QJsonValue::Object:
        {
            const QJsonObject object = value.toObject();
            if (object.isEmpty())
            {
                out += "{ }";
                break;
            }
            const QStringList keys = ordered(object, shape);
            out += "{\n";
            for (qsizetype i = 0; i < keys.size(); ++i)
            {
                out += pad + "  " + quote(keys.at(i)) + ": ";
                print(out, object.value(keys.at(i)), depth + 1, child(shape, keys.at(i)));
                out += i + 1 < keys.size() ? ",\n" : "\n";
            }
            out += pad + "}";
            break;
        }
        default:
            out += "null";
    }
}

QJsonArray toArray(const QStringList &list)
{
    QJsonArray array;
    for (const QString &one : list)
        array << one;
    return array;
}

// without what an approval does not cover, at any depth
QJsonValue bare(const QJsonValue &value, bool item)
{
    if (value.isArray())
    {
        QJsonArray out;
        for (const QJsonValue &v : value.toArray())
            out << bare(v, true);
        return out;
    }
    if (value.isObject())
    {
        QJsonObject out;
        const QJsonObject object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it)
        {
            if (it.key() == QLatin1String("approved") || it.key() == QLatin1String("evidence") || it.key() == QLatin1String("note"))
                continue;
            if (item && it.key() == QLatin1String("rows"))  // the count TOra adds to an item
                continue;
            out.insert(it.key(), bare(it.value(), false));
        }
        return out;
    }
    return value;
}

QString sha(const QJsonObject &object)
{
    return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(object).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

bool isId(const QString &id, QChar letter)
{
    if (id.size() < 2 || id.at(0) != letter || id.at(1) == QLatin1Char('0'))
        return false;
    for (qsizetype i = 1; i < id.size(); ++i)
        if (id.at(i) < QLatin1Char('0') || id.at(i) > QLatin1Char('9'))
            return false;
    return id.size() <= 10;
}

bool isName(const QString &id)
{
    if (id.isEmpty() || id.size() > 30 || id.at(0) < QLatin1Char('a') || id.at(0) > QLatin1Char('z'))
        return false;
    for (const QChar c : id)
        if (!((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('0') && c <= QLatin1Char('9')) || c == QLatin1Char('_')))
            return false;
    return true;
}

bool isHash(const QString &text)
{
    static const QRegularExpression hex(QStringLiteral("^[0-9a-f]{64}$"));
    return hex.match(text).hasMatch();
}

QJsonObject loadToJson(const toImportRecipe::Load &load)
{
    QJsonObject object;
    object["id"] = load.id;
    object["from"] = load.from;
    object["table"] = QJsonObject { { "schema", load.schema }, { "name", load.name } };
    object["mode"] = load.mode;
    object["keys"] = toArray(load.keys);
    object["columns"] = load.columns;
    if (!load.options.isEmpty())
        object["options"] = load.options;
    if (!load.evidence.isEmpty())
        object["evidence"] = load.evidence;
    if (load.approved.given())
        object["approved"] = load.approved.toJson();
    return object;
}
}

// --------------------------------------------------------------- approvals

QJsonObject toImportRecipe::Approval::toJson() const
{
    QJsonObject object;
    object["at"] = at;
    object["how"] = how;
    object["digest"] = digest;
    QJsonObject hashes;
    for (auto it = sources.begin(); it != sources.end(); ++it)
        hashes.insert(it.key(), it.value());
    object["sources"] = hashes;
    return object;
}

toImportRecipe::Approval toImportRecipe::Approval::fromJson(const QJsonObject &object)
{
    Approval approval;
    approval.at = object.value("at").toString();
    approval.how = object.value("how").toString();
    approval.digest = object.value("digest").toString();
    const QJsonObject hashes = object.value("sources").toObject();
    for (auto it = hashes.begin(); it != hashes.end(); ++it)
        approval.sources.insert(it.key(), it.value().toString());
    return approval;
}

static bool readApproval(const QJsonObject &object, const QString &where, toImportRecipe::Approval &approval, QString &error)
{
    approval = toImportRecipe::Approval();
    if (object.isEmpty())
        return true;    // "approved": { } is not approved
    Reader reader(object, where);
    approval.at = reader.text("at");
    approval.how = reader.text("how");
    approval.digest = reader.text("digest");
    const QJsonObject hashes = reader.object("sources");
    error = reader.finish();
    if (!error.isEmpty())
        return false;
    if (approval.how != QLatin1String("one") && approval.how != QLatin1String("group") && approval.how != QLatin1String("replay"))
        error = QStringLiteral("%1: \"how\" is one, group or replay").arg(where);
    else if (!isHash(approval.digest))
        error = QStringLiteral("%1: \"digest\" is not a SHA-256").arg(where);
    for (auto it = hashes.begin(); error.isEmpty() && it != hashes.end(); ++it)
    {
        if (!it.value().isString() || !isHash(it.value().toString()))
            error = QStringLiteral("%1: the hash of \"%2\" is not a SHA-256").arg(where, it.key());
        approval.sources.insert(it.key(), it.value().toString());
    }
    return error.isEmpty();
}

// ------------------------------------------------------------------- steps

QStringList toImportRecipe::operations()
{
    QStringList names;
    for (const Operation &op : table())
        names << QLatin1String(op.name);
    return names;
}

bool toImportRecipe::knownOperation(const QString &op)
{
    return operation(op) != nullptr;
}

QString toImportRecipe::whereProblem(const QJsonObject &where)
{
    static const QSet<QString> letters { "t", "n", "d", "m", "i", "b", "e" };
    if (where.isEmpty())
        return tr("\"where\" is empty");
    if (where.contains("all") || where.contains("any"))
    {
        const QString word = where.contains("all") ? QStringLiteral("all") : QStringLiteral("any");
        if (where.size() != 1 || !where.value(word).isArray() || where.value(word).toArray().isEmpty())
            return tr("\"%1\" stands alone and is a list of conditions").arg(word);
        for (const QJsonValue &one : where.value(word).toArray())
        {
            if (!one.isObject())
                return tr("\"%1\" is a list of conditions").arg(word);
            const QString inner = whereProblem(one.toObject());
            if (!inner.isEmpty())
                return inner;
        }
        return QString();
    }
    if (where.contains("not"))
    {
        if (where.size() != 1 || !where.value("not").isObject())
            return tr("\"not\" stands alone and holds one condition");
        return whereProblem(where.value("not").toObject());
    }
    if (where.contains("rows"))
    {
        if (where.size() != 1 || !where.value("rows").isArray() || where.value("rows").toArray().isEmpty())
            return tr("\"rows\" stands alone and is a list of row numbers");
        for (const QJsonValue &one : where.value("rows").toArray())
        {
            if (whole(one) && one.toDouble() >= 1)
                continue;
            const QJsonArray range = one.toArray();
            if (one.isArray() && range.size() == 2 && whole(range.at(0)) && whole(range.at(1)) && range.at(0).toDouble() >= 1
                    && range.at(1).toDouble() >= range.at(0).toDouble())
                continue;
            return tr("\"rows\" holds row numbers and ranges [from, to]");
        }
        return QString();
    }
    if (!where.value("column").isString() || where.size() != 2)
        return tr("A condition names one \"column\" and one test of it");
    if (!isId(where.value("column").toString(), QLatin1Char('c')))
        return tr("\"%1\" is not the id of a column").arg(where.value("column").toString());
    if (where.contains("is"))
        return where.value("is") == QLatin1String("empty") || where.value("is") == QLatin1String("not_empty")
               ? QString() : tr("\"is\" is empty or not_empty");
    if (where.contains("equals"))
        return where.value("equals").isString() ? QString() : tr("\"equals\" is a text");
    if (where.contains("in"))
        return strings(where.value("in")) && !where.value("in").toArray().isEmpty() ? QString() : tr("\"in\" is a list of texts");
    if (where.contains("format"))
        return where.value("format").isString() && !where.value("format").toString().isEmpty() ? QString() : tr("\"format\" is a date format");
    if (where.contains("shape"))
        return where.value("shape").isString() ? QString() : tr("\"shape\" is a text");
    if (where.contains("was"))
        return letters.contains(where.value("was").toString()) ? QString() : tr("\"was\" is one of t n d m i b e");
    if (where.contains("matches"))
    {
        const QString pattern = where.value("matches").toString();
        if (!where.value("matches").isString() || pattern.isEmpty() || pattern.size() > 500)
            return tr("\"matches\" is a pattern of at most 500 characters");
        const QRegularExpression expression(pattern, QRegularExpression::UseUnicodePropertiesOption);
        return expression.isValid() ? QString() : tr("The pattern is not sound: %1").arg(expression.errorString());
    }
    return tr("A condition tests with is, equals, in, format, shape, was or matches");
}

QString toImportRecipe::stepProblem(const Step &step)
{
    const Operation *op = operation(step.op);
    if (!op)
        return tr("\"%1\" is not an operation").arg(step.op);
    if (op->noOn ? !step.on.isEmpty() : !isName(step.on))
        return op->noOn ? tr("%1 makes a table of its own and is not \"on\" one").arg(step.op)
               : tr("%1 needs the source it is \"on\"").arg(step.op);
    QSet<QString> known;
    for (const Key &key : op->keys)
    {
        const QString name = QLatin1String(key.name);
        known << name;
        if (!step.keys.contains(name))
        {
            if (key.required)
                return tr("%1 needs \"%2\"").arg(step.op, name);
            continue;
        }
        if (!isType(step.keys.value(name), key.type))
            return tr("\"%1\" of %2 is not %3").arg(name, step.op, QLatin1String(typeName(key.type)));
        // the columns a step names are ids, whatever the operation
        if (name == QLatin1String("column") && !isId(step.keys.value(name).toString(), QLatin1Char('c')))
            return tr("\"%1\" is not the id of a column").arg(step.keys.value(name).toString());
        if ((name == QLatin1String("columns") && step.op != QLatin1String("stack")) || name == QLatin1String("makes"))
            for (const QJsonValue &one : step.keys.value(name).toArray())
                if (!isId(one.toString(), QLatin1Char('c')))
                    return tr("\"%1\" is not the id of a column").arg(one.toString());
    }
    for (auto it = step.keys.begin(); it != step.keys.end(); ++it)
        if (!known.contains(it.key()))
            return tr("\"%1\" is not a key of %2").arg(it.key(), step.op);
    if (fractions(step.keys) || fractions(step.where))
        return tr("A number of a recipe has no fraction: write it as a text");
    if (step.op == QLatin1String("lookup") && step.keys.contains("column") == step.keys.contains("columns"))
        return tr("lookup needs \"column\" or \"columns\", one of them");
    if ((step.op == QLatin1String("stack") || step.op == QLatin1String("combine")) && !isName(step.keys.value("into").toString()))
        return tr("\"%1\" is no name for a table").arg(step.keys.value("into").toString());
    for (const char *items : { "pairs", "matches" })
        if (step.keys.value(QLatin1String(items)).toArray().size() > MaxItems)
            return tr("%1 has more than %2 items").arg(step.op).arg(int(MaxItems));
    if (op->whereRequired && step.where.isEmpty())
        return tr("%1 needs a \"where\"").arg(step.op);
    if (!step.where.isEmpty())
    {
        const QString problem = whereProblem(step.where);
        if (!problem.isEmpty())
            return problem;
    }
    if (step.note.size() > MaxNote)
        return tr("A note has at most %1 characters").arg(int(MaxNote));
    if (!step.cls.isEmpty() && step.cls != QLatin1String("mechanical") && step.cls != QLatin1String("judgment"))
        return tr("\"class\" is mechanical or judgment");
    return QString();
}

QJsonObject toImportRecipe::stepToJson(const Step &step)
{
    QJsonObject object = step.keys;
    object["id"] = step.id;
    object["op"] = step.op;
    if (!step.on.isEmpty())
        object["on"] = step.on;
    if (!step.where.isEmpty())
        object["where"] = step.where;
    if (!step.note.isEmpty())
        object["note"] = step.note;
    if (!step.cls.isEmpty())
        object["class"] = step.cls;
    if (!step.evidence.isEmpty())
        object["evidence"] = step.evidence;
    if (step.approved.given())
        object["approved"] = step.approved.toJson();
    return object;
}

bool toImportRecipe::stepFromJson(const QJsonObject &object, Step &step, QString &error)
{
    step = Step();
    const QString where = QStringLiteral("step %1").arg(object.value("id").toString(QStringLiteral("?")));
    for (const char *key : { "id", "op" })
        if (!object.value(QLatin1String(key)).isString())
        {
            error = QStringLiteral("%1: \"%2\" is missing").arg(where, QLatin1String(key));
            return false;
        }
    for (const char *key : { "on", "note", "class" })
        if (object.contains(QLatin1String(key)) && !object.value(QLatin1String(key)).isString())
        {
            error = QStringLiteral("%1: \"%2\" is not a text").arg(where, QLatin1String(key));
            return false;
        }
    for (const char *key : { "where", "evidence", "approved" })
        if (object.contains(QLatin1String(key)) && !object.value(QLatin1String(key)).isObject())
        {
            error = QStringLiteral("%1: \"%2\" is not an object").arg(where, QLatin1String(key));
            return false;
        }
    step.id = object.value("id").toString();
    step.op = object.value("op").toString();
    step.on = object.value("on").toString();
    step.where = object.value("where").toObject();
    step.note = object.value("note").toString();
    step.cls = object.value("class").toString();
    step.evidence = object.value("evidence").toObject();
    if (object.contains("where") && step.where.isEmpty())
    {
        error = QStringLiteral("%1: \"where\" is empty").arg(where);
        return false;
    }
    if (!readApproval(object.value("approved").toObject(), where + QStringLiteral(", approved"), step.approved, error))
        return false;
    static const QSet<QString> common { "id", "op", "on", "where", "note", "class", "evidence", "approved" };
    for (auto it = object.begin(); it != object.end(); ++it)
        if (!common.contains(it.key()))
            step.keys.insert(it.key(), it.value());
    if (!isId(step.id, QLatin1Char('s')))
        error = QStringLiteral("%1: \"%2\" is not the id of a step").arg(where, step.id);
    else
    {
        const QString problem = stepProblem(step);
        if (!problem.isEmpty())
            error = where + QStringLiteral(": ") + problem;
    }
    return error.isEmpty();
}

QString toImportRecipe::digest(const Step &step)
{
    Step copy = step;
    copy.note.clear();
    copy.evidence = QJsonObject();
    copy.approved = Approval();
    return sha(bare(stepToJson(copy), false).toObject());
}

QString toImportRecipe::itemDigest(const Step &step, const QJsonObject &item)
{
    QJsonObject object;
    object["step"] = step.id;
    object["op"] = step.op;
    object["on"] = step.on;
    for (const char *key : { "column", "columns", "from", "compare" })
        if (step.keys.contains(QLatin1String(key)))
            object[QLatin1String(key)] = step.keys.value(QLatin1String(key));
    object["item"] = bare(item, true);
    return sha(object);
}

QString toImportRecipe::digest(const Load &load)
{
    Load copy = load;
    copy.evidence = QJsonObject();
    copy.approved = Approval();
    return sha(loadToJson(copy));
}

// ------------------------------------------------------------------ recipe

QByteArray toImportRecipe::write() const
{
    QJsonObject top;
    top["tora_recipe"] = int(Version);
    top["name"] = name;
    top["written_by"] = writtenBy;
    top["created"] = created;
    top["modified"] = modified;
    QJsonArray sourceArray;
    for (const Source &source : sources)
    {
        QJsonObject object;
        object["id"] = source.id;
        object["kind"] = source.kind;
        if (source.kind == QLatin1String("table"))
            object["table"] = source.table;
        else
        {
            object["file"] = source.file;
            object["sha256"] = source.sha256;
            object["size"] = source.size;
            if (source.kind == QLatin1String("xlsx"))
                object["sheet"] = source.sheet;
            else
                object["csv"] = source.csv;
        }
        object["header_row"] = source.headerRow;
        object["first_row"] = source.firstRow;
        object["last_row"] = source.lastRow;
        QJsonArray columns;
        for (const Column &column : source.columns)
            columns << QJsonObject { { "id", column.id }, { "position", column.position }, { "heading", column.heading }, { "kind", column.kind } };
        object["columns"] = columns;
        sourceArray << object;
    }
    top["sources"] = sourceArray;
    QJsonArray stepArray;
    for (const Step &step : steps)
        stepArray << stepToJson(step);
    top["steps"] = stepArray;
    QJsonArray loadArray;
    for (const Load &load : loads)
        loadArray << loadToJson(load);
    top["load"] = loadArray;
    QJsonArray outputArray;
    for (const Output &output : outputs)
        outputArray << QJsonObject { { "id", output.id }, { "kind", output.kind }, { "from", output.from }, { "file", output.file } };
    top["outputs"] = outputArray;
    if (!replays.isEmpty())
        top["replays"] = replays;
    QByteArray out;
    print(out, top, 0, Top);
    return out + '\n';
}

bool toImportRecipe::read(const QByteArray &text, QString &error)
{
    error.clear();
    if (text.startsWith("\xef\xbb\xbf"))
    {
        error = tr("A recipe has no byte order mark");
        return false;
    }
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(text, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject())
    {
        error = parse.error != QJsonParseError::NoError ? tr("Not sound JSON at character %1: %2").arg(parse.offset).arg(parse.errorString())
                : tr("A recipe is one JSON object");
        return false;
    }
    const QJsonObject top = document.object();
    if (!whole(top.value("tora_recipe")))
    {
        error = tr("This is not a TOra recipe: \"tora_recipe\" is missing");
        return false;
    }
    if (top.value("tora_recipe").toInt() != Version)
    {
        error = tr("This recipe is of format version %1; this TOra reads version %2").arg(top.value("tora_recipe").toInt()).arg(int(Version));
        return false;
    }
    if (fractions(top))
    {
        error = tr("A number of a recipe has no fraction: write it as a text");
        return false;
    }
    toImportRecipe recipe;
    Reader reader(top, QStringLiteral("recipe"));
    reader.has("tora_recipe");
    recipe.name = reader.text("name");
    recipe.writtenBy = reader.text("written_by");
    recipe.created = reader.text("created");
    recipe.modified = reader.text("modified");
    const QJsonArray sourceArray = reader.array("sources");
    const QJsonArray stepArray = reader.array("steps");
    const QJsonArray loadArray = reader.array("load");
    const QJsonArray outputArray = reader.array("outputs");
    recipe.replays = reader.array("replays", false);
    error = reader.finish();
    if (!error.isEmpty())
        return false;

    for (const QJsonValue &value : sourceArray)
    {
        if (!value.isObject())
        {
            error = QStringLiteral("sources: not an object");
            return false;
        }
        Source source;
        const QString where = QStringLiteral("source %1").arg(value.toObject().value("id").toString(QStringLiteral("?")));
        Reader one(value.toObject(), where);
        source.id = one.text("id");
        source.kind = one.text("kind");
        const bool table = source.kind == QLatin1String("table");
        source.file = one.text("file", !table);
        source.sha256 = one.text("sha256", !table);
        source.size = one.number("size", !table);
        source.sheet = one.text("sheet", source.kind == QLatin1String("xlsx"));
        source.csv = one.object("csv", source.kind == QLatin1String("csv"));
        source.table = one.object("table", table);
        source.headerRow = one.number("header_row");
        source.firstRow = one.number("first_row");
        source.lastRow = one.number("last_row");
        const QJsonArray columns = one.array("columns");
        error = one.finish();
        if (!error.isEmpty())
            return false;
        if (table ? one.has("file") || one.has("sha256") || one.has("size") : one.has("table"))
            error = QStringLiteral("%1: a %2 source has no \"%3\"").arg(where, source.kind, table ? QStringLiteral("file") : QStringLiteral("table"));
        if (!source.csv.isEmpty())
        {
            Reader csv(source.csv, where + QStringLiteral(", csv"));
            csv.text("delimiter");
            csv.text("quote");
            csv.text("encoding");
            csv.text("byte_order_mark", false);
            csv.text("line_ends", false);
            if (error.isEmpty())
                error = csv.finish();
        }
        if (!source.table.isEmpty())
        {
            Reader t(source.table, where + QStringLiteral(", table"));
            t.text("schema");
            t.text("name");
            t.list("columns");
            t.text("session", false);
            if (error.isEmpty())
                error = t.finish();
        }
        for (const QJsonValue &c : columns)
        {
            if (!error.isEmpty())
                break;
            if (!c.isObject())
            {
                error = where + QStringLiteral(": a column is not an object");
                break;
            }
            Reader col(c.toObject(), where + QStringLiteral(", column %1").arg(c.toObject().value("id").toString(QStringLiteral("?"))));
            Column column;
            column.id = col.text("id");
            column.position = int(col.number("position"));
            column.heading = col.text("heading");
            column.kind = col.text("kind");
            error = col.finish();
            source.columns << column;
        }
        if (!error.isEmpty())
            return false;
        recipe.sources << source;
    }
    for (const QJsonValue &value : stepArray)
    {
        Step step;
        if (!value.isObject())
            error = QStringLiteral("steps: not an object");
        else
            stepFromJson(value.toObject(), step, error);
        if (!error.isEmpty())
            return false;
        recipe.steps << step;
    }
    for (const QJsonValue &value : loadArray)
    {
        if (!value.isObject())
        {
            error = QStringLiteral("load: not an object");
            return false;
        }
        Load load;
        const QString where = QStringLiteral("load %1").arg(value.toObject().value("id").toString(QStringLiteral("?")));
        Reader one(value.toObject(), where);
        load.id = one.text("id");
        load.from = one.text("from");
        const QJsonObject table = one.object("table");
        load.mode = one.text("mode");
        load.keys = one.list("keys");
        load.columns = one.object("columns");
        load.options = one.object("options", false);
        load.evidence = one.object("evidence", false);
        const QJsonObject approved = one.object("approved", false);
        error = one.finish();
        if (error.isEmpty())
        {
            Reader t(table, where + QStringLiteral(", table"));
            load.schema = t.text("schema");
            load.name = t.text("name");
            error = t.finish();
        }
        for (auto it = load.columns.begin(); error.isEmpty() && it != load.columns.end(); ++it)
        {
            const QJsonObject how = it.value().toObject();
            if (how.size() != 1 || !(how.value("column").isString() || how.value("constant").isString() || how.value("sequence").isString()))
                error = QStringLiteral("%1: the column %2 is fed by one of \"column\", \"constant\", \"sequence\"").arg(where, it.key());
        }
        if (error.isEmpty())
            readApproval(approved, where + QStringLiteral(", approved"), load.approved, error);
        if (!error.isEmpty())
            return false;
        recipe.loads << load;
    }
    for (const QJsonValue &value : outputArray)
    {
        if (!value.isObject())
        {
            error = QStringLiteral("outputs: not an object");
            return false;
        }
        Output output;
        Reader one(value.toObject(), QStringLiteral("output %1").arg(value.toObject().value("id").toString(QStringLiteral("?"))));
        output.id = one.text("id");
        output.kind = one.text("kind");
        output.from = one.text("from");
        output.file = one.text("file");
        error = one.finish();
        if (!error.isEmpty())
            return false;
        recipe.outputs << output;
    }
    error = recipe.problem();
    if (!error.isEmpty())
        return false;
    *this = recipe;
    return true;
}

QString toImportRecipe::problem() const
{
    static const QSet<QString> sourceKinds { "xlsx", "csv", "table" };
    static const QSet<QString> columnKinds { "text", "number", "date", "datetime", "time", "boolean", "empty" };
    static const QSet<QString> modes { "insert", "update", "merge", "delete" };
    static const QSet<QString> outputKinds { "corrected", "fixit", "results" };
    static const QSet<QString> encodings { "UTF-8", "UTF-16LE", "UTF-16BE", "windows-1252" };
    if (sources.size() > MaxSources)
        return tr("A recipe has at most %1 sources").arg(int(MaxSources));
    if (steps.size() > MaxSteps)
        return tr("A recipe has at most %1 steps").arg(int(MaxSteps));
    QSet<QString> tables, files;
    for (const Source &source : sources)
    {
        const QString where = tr("source %1").arg(source.id);
        if (!isName(source.id))
            return tr("\"%1\" is no name for a source").arg(source.id);
        if (tables.contains(source.id))
            return tr("Two sources are called %1").arg(source.id);
        tables << source.id;
        if (!sourceKinds.contains(source.kind))
            return tr("%1: \"%2\" is not a kind of source").arg(where, source.kind);
        if (source.kind != QLatin1String("table"))
        {
            if (!validFile(source.file))
                return tr("%1: \"%2\" is not a file inside the recipe's folder").arg(where, source.file);
            if (!isHash(source.sha256) || source.size < 0)
                return tr("%1: the hash or the size of the file is not sound").arg(where);
            files << source.file;
        }
        else if (source.table.value("session").toString(QStringLiteral("own")) != QLatin1String("own")
                 && source.table.value("session").toString() != QLatin1String("rehearsal"))
            return tr("%1: \"session\" is own or rehearsal").arg(where);
        if (source.kind == QLatin1String("csv")
                && (source.csv.value("delimiter").toString().size() != 1 || !encodings.contains(source.csv.value("encoding").toString())))
            return tr("%1: the delimiter is one character and the encoding one of UTF-8, UTF-16LE, UTF-16BE, windows-1252").arg(where);
        if (source.headerRow < 0 || source.firstRow < 1 || source.lastRow < 0 || (source.lastRow && source.lastRow < source.firstRow))
            return tr("%1: the rows of the block of data are not sound").arg(where);
        QSet<QString> ids;
        for (const Column &column : source.columns)
        {
            if (!isId(column.id, QLatin1Char('c')) || ids.contains(column.id))
                return tr("%1: \"%2\" is not the id of a column, or is there twice").arg(where, column.id);
            ids << column.id;
            if (!columnKinds.contains(column.kind))
                return tr("%1, column %2: \"%3\" is not a kind").arg(where, column.id, column.kind);
        }
    }
    QSet<QString> ids;
    for (const Step &step : steps)
    {
        if (!isId(step.id, QLatin1Char('s')) || ids.contains(step.id))
            return tr("\"%1\" is not the id of a step, or is there twice").arg(step.id);
        ids << step.id;
        const QString problem = stepProblem(step);
        if (!problem.isEmpty())
            return tr("step %1: %2").arg(step.id, problem);
        if (!step.on.isEmpty() && !tables.contains(step.on))
            return tr("step %1 is on \"%2\", which no source and no earlier step makes").arg(step.id, step.on);
        QStringList read;
        if (step.op == QLatin1String("lookup"))
            read << step.keys.value("from").toObject().value("source").toString();
        for (const char *key : { "sources", "reads" })
            for (const QJsonValue &one : step.keys.value(QLatin1String(key)).toArray())
                read << one.toString();
        for (const QString &one : read)
            if (!tables.contains(one))
                return tr("step %1 reads \"%2\", which no source and no earlier step makes").arg(step.id, one);
        const QString into = step.keys.value("into").toString();
        if (!into.isEmpty())
        {
            if (tables.contains(into))
                return tr("step %1 makes \"%2\", which is there already").arg(step.id, into);
            tables << into;
        }
    }
    ids.clear();
    for (const Load &load : loads)
    {
        if (!isId(load.id, QLatin1Char('l')) || ids.contains(load.id))
            return tr("\"%1\" is not the id of a load, or is there twice").arg(load.id);
        ids << load.id;
        if (!tables.contains(load.from))
            return tr("load %1 is from \"%2\", which the recipe does not make").arg(load.id, load.from);
        if (!modes.contains(load.mode))
            return tr("load %1: \"%2\" is not a mode").arg(load.id, load.mode);
        if (load.name.isEmpty())
            return tr("load %1 names no table").arg(load.id);
    }
    ids.clear();
    for (const Output &output : outputs)
    {
        if (!isId(output.id, QLatin1Char('o')) || ids.contains(output.id))
            return tr("\"%1\" is not the id of an output, or is there twice").arg(output.id);
        ids << output.id;
        if (!outputKinds.contains(output.kind))
            return tr("output %1: \"%2\" is not a kind of output").arg(output.id, output.kind);
        if (!tables.contains(output.from))
            return tr("output %1 is from \"%2\", which the recipe does not make").arg(output.id, output.from);
        if (!validFile(output.file))
            return tr("output %1: \"%2\" is not a file inside the recipe's folder").arg(output.id, output.file);
        // rule one, in the format itself: an output is never a source
        for (const QString &file : files)
            if (file.compare(output.file, Qt::CaseInsensitive) == 0)
                return tr("output %1 would be written over the source file %2").arg(output.id, file);
    }
    return QString();
}

const toImportRecipe::Source *toImportRecipe::source(const QString &id) const
{
    for (const Source &source : sources)
        if (source.id == id)
            return &source;
    return nullptr;
}

toImportRecipe::Source *toImportRecipe::source(const QString &id)
{
    for (Source &source : sources)
        if (source.id == id)
            return &source;
    return nullptr;
}

const toImportRecipe::Step *toImportRecipe::step(const QString &id) const
{
    for (const Step &step : steps)
        if (step.id == id)
            return &step;
    return nullptr;
}

toImportRecipe::Step *toImportRecipe::step(const QString &id)
{
    for (Step &step : steps)
        if (step.id == id)
            return &step;
    return nullptr;
}

QString toImportRecipe::nextStepId() const
{
    qint64 highest = 0;
    for (const Step &step : steps)
        highest = qMax(highest, step.id.mid(1).toLongLong());
    return QStringLiteral("s%1").arg(highest + 1);
}

QStringList toImportRecipe::tablesBefore(int before) const
{
    QStringList tables;
    for (const Source &source : sources)
        tables << source.id;
    const int end = before < 0 ? int(steps.size()) : qMin(before, int(steps.size()));
    for (int i = 0; i < end; ++i)
        if (steps.at(i).keys.contains("into"))
            tables << steps.at(i).keys.value("into").toString();
    return tables;
}

QStringList toImportRecipe::reads(const Step &step) const
{
    // what a made table was made from counts as read too
    QMap<QString, QStringList> made;
    for (const Step &one : steps)
    {
        if (!one.keys.contains("into"))
            continue;
        QStringList from;
        for (const char *key : { "sources", "reads" })
            for (const QJsonValue &v : one.keys.value(QLatin1String(key)).toArray())
                from << v.toString();
        made.insert(one.keys.value("into").toString(), from);
    }
    QStringList direct;
    if (!step.on.isEmpty())
        direct << step.on;
    if (step.op == QLatin1String("lookup"))
        direct << step.keys.value("from").toObject().value("source").toString();
    for (const char *key : { "sources", "reads" })
        for (const QJsonValue &v : step.keys.value(QLatin1String(key)).toArray())
            direct << v.toString();
    QStringList result;
    while (!direct.isEmpty())
    {
        const QString one = direct.takeFirst();
        if (made.contains(one))
            direct << made.take(one);
        else if (source(one) && !result.contains(one))
            result << one;
    }
    result.sort();
    return result;
}

// ------------------------------------------------------------------- files

bool toImportRecipe::validFile(const QString &file)
{
    if (file.isEmpty() || file.size() > 1000 || file.startsWith(QLatin1Char('/')) || file.contains(QLatin1Char('\\'))
            || file.contains(QChar(0)) || (file.size() > 1 && file.at(1) == QLatin1Char(':')))
        return false;
    const QStringList parts = file.split(QLatin1Char('/'));
    for (const QString &part : parts)
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..") || part.trimmed() != part)
            return false;
    return true;
}

QString toImportRecipe::resolve(const QString &folder, const QString &file, QString &error)
{
    error.clear();
    if (!validFile(file))
    {
        error = tr("\"%1\" is not a file inside the recipe's folder").arg(file);
        return QString();
    }
    const QString root = QFileInfo(folder).canonicalFilePath();
    if (root.isEmpty())
    {
        error = tr("The folder %1 is not there").arg(QDir::toNativeSeparators(folder));
        return QString();
    }
    const QString path = QDir(root).filePath(file);
    // where the links on the way really lead: of the file when it is
    // there, else of the folder it would be made in
    const QFileInfo info(path);
    const QString real = info.exists() || info.isSymLink() ? info.canonicalFilePath() : QFileInfo(info.path()).canonicalFilePath();
    if (real.isEmpty() || !(real == root || real.startsWith(root + QLatin1Char('/'))))
    {
        error = tr("\"%1\" leads out of the recipe's folder").arg(file);
        return QString();
    }
    return info.exists() ? real : path;
}
