/* This file is part of KGraphViewer.
   Copyright (C) 2006-2007 Gael de Chalendar <kleag@free.fr>

   KGraphViewer is free software; you can redistribute it and/or
   modify it under the terms of the GNU General Public
   License as published by the Free Software Foundation, version 2.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
   General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program; if not, write to the Free Software
   Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA
   02110-1301, USA
*/

/*
 * Reads what Graphviz writes: a graph in the DOT language, and the drawing
 * operations, number lists and colors in its xdot attributes.
 */

#ifndef DOT_GRAMMAR_H
#define DOT_GRAMMAR_H

#include "dotrenderop.h"

#include <QColor>

#include <string>
#include <vector>

/**
 * Reads a graph in the DOT language and builds it through the global
 * DotGraphParsingHelper, which the caller sets up first.
 * @return true if the whole text was a graph
 */
bool parse(const std::string& str);

/**
 * @return true if the text starts as an undirected graph ("graph", after an
 * optional "strict") and not as a "digraph"
 */
bool dotSourceIsUndirected(const std::string& str);

/**
 * Reads numbers separated by commas, as in the attribute "bb". The numbers
 * read are added to v, also when the text as a whole is not such a list.
 */
bool parse_reals(char const* str, std::vector<double>& v);

/**
 * Reads the drawing operations of an xdot attribute such as "_draw_". The
 * operations read are added to arenderopvec, also when a later one is not
 * understood.
 * @return true if the whole text was understood
 */
bool parse_renderop(const std::string& str, DotRenderOpVec& arenderopvec);

/**
 * Reads a color given as "#rrggbb", "#rrggbbaa" or as three numbers for hue,
 * saturation and value.
 */
bool parse_numeric_color(char const* str, QColor& c);

#endif
