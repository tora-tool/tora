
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

// Reads statements from standard input, separated by lines holding only "@@",
// and prints what trotl's statement scanner makes of each: whether it accepts
// it, the text it passes on to Oracle, and the bind variables it declares.
#include "binaryio.h"
#include "trotl_parser.h"

#include <iostream>
#include <sstream>
#include <string>

int main()
{
    useBinaryStandardStreams();
    std::stringstream buffer;
    buffer << std::cin.rdbuf();
    std::string all = buffer.str();
    // the same on every platform
    for (size_t at; (at = all.find("\r\n")) != std::string::npos;)
        all.erase(at, 1);
    if (!all.empty() && all.back() == '\n')
        all.pop_back();

    size_t pos = 0;
    int number = 0;
    while (pos <= all.size())
    {
        const size_t next = all.find("\n@@\n", pos);
        const std::string statement = all.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
        pos = next == std::string::npos ? all.size() + 1 : next + 4;

        trotl::SimplePlsqlParser parser;
        const bool accepted = parser.parse(statement);
        std::cout << "#" << number++ << (accepted ? " accepted" : " rejected") << "\n[" << parser.getNonColored() << "]\n";
        for (const trotl::BindVarDecl &bind : parser._bindvars)
            std::cout << "bind " << bind.bindname << " type=" << bind.bindtype << " direction=" << bind.inout
                      << " size=" << bind.bracket[0] << "," << bind.bracket[1] << "\n";
    }
    return 0;
}
