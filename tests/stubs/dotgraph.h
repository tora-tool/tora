// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

#pragma once
#include <QtCore/QMap>
#include <QtCore/QString>
#include <iostream>
/* Stands in for the DotGraph of extlibs/libermodel in the tests: instead of
 * drawing, it prints what toASTWalk asks it to draw.
 */
class DotGraph
{
public:
    QMap<QString, QString>& attributes() { return m_attributes; }
    void addNewNode(QMap<QString, QString> a) { *out << "NODE " << a["id"].toStdString() << " label=" << a["label"].toStdString() << "\n"; }
    void addNewSubgraph(QMap<QString, QString> a) { *out << "SUBGRAPH " << a["id"].toStdString() << " label=" << a["label"].toStdString() << "\n"; }
    void addNewNodeToSubgraph(QMap<QString, QString> a, QString sub) { *out << "NODE " << a["id"].toStdString() << " label=" << a["label"].toStdString() << " in " << sub.toStdString() << "\n"; }
    void addNewEdge(QString a, QString b, QMap<QString, QString>) { *out << "EDGE " << a.toStdString() << " -- " << b.toStdString() << "\n"; }
    void update() {}
    std::ostream *out = &std::cout;
private:
    QMap<QString, QString> m_attributes;
};
