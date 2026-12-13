// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.
// Tests of the JSON layout of the cell editor (core/tojsonpretty).

#include "core/tojsonpretty.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QJsonDocument>
#include <cstdio>

static int failed = 0, checks = 0;

static void check(bool good, const char *what, const QString &detail = QString())
{
    ++checks;
    if (!good)
    {
        ++failed;
        printf("FAIL %s %s\n", what, qPrintable(detail));
    }
}

static QString laid(const QString &text)
{
    QString out, why;
    return toJsonPretty::format(text, out, &why) ? out : "NOT: " + why;
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);

    check(laid("{\"a\":1,\"b\":[1,2,{\"c\":null}],\"d\":{}}")
          == "{\n  \"a\": 1,\n  \"b\": [\n    1,\n    2,\n    {\n      \"c\": null\n    }\n  ],\n  \"d\": {}\n}", "an object is laid out", laid("{\"a\":1,\"b\":[1,2,{\"c\":null}],\"d\":{}}"));
    check(laid(" [ ] ") == "[]", "an empty array", laid(" [ ] "));
    check(laid("[true,false,null,-1.5e+10,\"x\"]") == "[\n  true,\n  false,\n  null,\n  -1.5e+10,\n  \"x\"\n]", "the plain values");

    // kept as written: digits, the order of the members, a name given twice, escapes, what is inside a string
    const QString digits = laid("{\"n\":1234567890123456789012345.000000000000000000001,\"z\":1,\"a\":2,\"a\":3}");
    check(digits.contains("1234567890123456789012345.000000000000000000001"), "a long number keeps its digits", digits);
    check(digits.indexOf("\"z\"") < digits.indexOf("\"a\"") && digits.count("\"a\"") == 2, "order and a name given twice stay", digits);
    const QString text = laid("{\"s\":\"a \\\" } ] , : \\\\ \\u00e9 {[\"}");
    check(text == "{\n  \"s\": \"a \\\" } ] , : \\\\ \\u00e9 {[\"\n}", "a string is copied as it is", text);
    check(laid(QString::fromUtf8("[\"é€ 中\"]")) == QString::fromUtf8("[\n  \"é€ 中\"\n]"), "letters outside ASCII");
    // laid out already: the same again
    const QString once = laid("{\"a\":[1,{\"b\":2}]}");
    check(laid(once) == once, "what is laid out stays as it is", laid(once));
    // and still the same JSON
    check(QJsonDocument::fromJson(once.toUtf8()) == QJsonDocument::fromJson(QByteArray("{\"a\":[1,{\"b\":2}]}")), "the same document after it");

    // not JSON: said, with the place
    check(laid("select 1 from dual").startsWith("NOT: Not a JSON"), "plain text is not JSON");
    check(laid("{a:1}").startsWith("NOT: The name of a member is missing at character 2"), "a name without quotes", laid("{a:1}"));
    check(laid("[1,2").startsWith("NOT:"), "an array without its end", laid("[1,2"));
    check(laid("[1 2]").startsWith("NOT: A comma or the end is missing"), "a missing comma", laid("[1 2]"));
    check(laid("[01x]").startsWith("NOT:"), "no JSON value", laid("[01x]"));
    check(laid("{\"a\":1} x}").startsWith("NOT: Text after the end"), "text after the value", laid("{\"a\":1} x}"));
    check(laid("[\"abc]").startsWith("NOT:"), "a string without its end", laid("[\"abc]"));
    check(laid("[1,]").startsWith("NOT: A value is missing"), "a comma before the end", laid("[1,]"));
    check(laid("{TORA_X}").startsWith("NOT:"), "a placeholder in braces is not JSON", laid("{TORA_X}"));
    check(laid("{SYS.XMLTYPE}").startsWith("NOT:"), "nor the name of a type in braces");
    check(laid(QString(600, '[') + QString(600, ']')).startsWith("NOT: Nested deeper"), "nested too deep is refused, not followed");
    check(!toJsonPretty::looksLike("") && !toJsonPretty::looksLike("{") && toJsonPretty::looksLike(" {} ") && toJsonPretty::looksLike("[1]\n"), "the quick look");

    // a long one: in time
    QString longer = "[";
    for (int i = 0; i < 200000; ++i)
        longer += QString("{\"id\":%1,\"name\":\"row %1\",\"tags\":[\"a\",\"b\"]},").arg(i);
    longer.chop(1);
    longer += "]";
    QString out;
    check(toJsonPretty::format(longer, out) && out.count('\n') > 1000000, "a long document");

    if (failed)
        printf("%d of %d checks failed\n", failed, checks);
    else
        printf("all %d checks passed\n", checks);
    return failed ? 1 : 0;
}
