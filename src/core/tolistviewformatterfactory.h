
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

#ifndef TOLISTVIEWFORMATTERFACTORY_H
#define TOLISTVIEWFORMATTERFACTORY_H

#include "core/tosingleton.h"

#include <map>
#include <stdexcept>

class toListViewFormatter;

/** Creates list view formatters by their toListViewFormatterIdentifier. */
class toListViewFormatterRegistry
{
    public:
        typedef toListViewFormatter* (*Creator)();

        /** @return false if id was registered already */
        bool Register(int id, Creator creator)
        {
            return m_creators.emplace(id, creator).second;
        }

        /** The caller owns the returned object. */
        toListViewFormatter* CreateObject(int id) const
        {
            auto entry = m_creators.find(id);
            if (entry == m_creators.end())
                throw std::runtime_error("Unknown list view formatter type");
            return entry->second();
        }

    private:
        std::map<int, Creator> m_creators;
};

typedef toSingleton<toListViewFormatterRegistry, toSingletonNoDestroy> toListViewFormatterFactory;

#endif
