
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
 * as published by the Free Software Foundation;  only version 3 of
 * the License is valid for this program.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program as the file COPYING.txt; if not, please see
 * https://www.gnu.org/licenses/.
 *
 *      As a special exception, you have permission to link this program
 *      with the Oracle Client libraries and distribute executables, as long
 *      as you follow the requirements of the GNU GPL in regard to all of the
 *      software in the executable aside from Oracle client libraries.
 *
 * All trademarks belong to their respective owners.
 *
 * END_COMMON_COPYRIGHT_HEADER */

#pragma once

#include "core/toconfenum.h"
#include "core/utils.h"
#include "core/utils.h"
namespace ToConfiguration
{
    class Database : public ConfigContext
    {
            Q_OBJECT;
        public:
            Database() : ConfigContext("Database", ENUM_REF(Database,OptionTypeEnum)) {};
            enum OptionTypeEnum
            {
                ObjectCacheInt   = 4000  // #define CONF_OBJECT_CACHE
                                   , CacheTimeout        // #define CONF_CACHE_TIMEOUT (invisible)
                , AutoCommitBool          // #define CONF_AUTO_COMMIT
                , FirewallModeBool    // #define CONF_FIREWALL_MODE
                , ConnTestIntervalInt // #define CONF_CONN_TEST_INTERVAL
                , CachedConnectionsInt
                , InitialFetchInt     // #define CONF_MAX_NUMBER (InitialFetch)
                , MaxContentInt       // #define CONF_MAX_CONTENT (InitialEditorContent)
                , MaxColDispInt       // #define CONF_MAX_COL_DISP
                , IndicateEmptyBool   // #define CONF_INDICATE_EMPTY
                , IndicateEmptyColor  // #define CONF_INDICATE_EMPTY_COLOR
                , NumberFormatInt     // #define CONF_NUMBER_FORMAT
                , NumberDecimalsInt   // #define CONF_NUMBER_DECIMALS
                , IncludeCodeBool          // #define CONF_EXT_INC_CODE
                , IncludeHeaderBool        // #define CONF_EXT_INC_HEADER
                , IncludePromptBool        // #define CONF_EXT_INC_PROMPT
                , IncludeParallelBool      // #define CONF_EXT_INC_PARALLEL
                // where the rows of a result grid are kept, in MiB
                , ResultMemoryInt      // in memory before they go to disk
                , ResultDiskInt        // on disk for one result
                , AllResultsDiskInt    // on disk for all results of this TOra
                , ResultReserveInt     // free space left on the volume
            };
            Q_ENUM(OptionTypeEnum)
            virtual QVariant defaultValue(int) const;

            // ranges of the result options, in MiB; the page and the store agree
            static constexpr int ResultMemoryMin = 4, ResultMemoryMax = 256;
            static constexpr int ResultDiskMin = 64, ResultDiskMax = 1 << 22;
            static constexpr int ResultReserveMax = 1 << 22;
    };
};
