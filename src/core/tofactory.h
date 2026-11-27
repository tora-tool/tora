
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


#pragma once

#include "core/tosingleton.h"

#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

/** Maps a key to a function creating a class derived from Base.
 *  Args are the constructor argument types, passed on exactly as declared.
 *  create() returns an empty pointer when the key is not registered.
 */
template <class Base, class Key, class... Args>
class toGenericFactory
{
    public:
        typedef Key key_type;
        typedef std::unique_ptr<Base> (*CreateFct)(Args...);

        toGenericFactory() = default;
        toGenericFactory(const toGenericFactory&) = delete;
        toGenericFactory& operator=(const toGenericFactory&) = delete;

        template <class Derived>
        void registerInFactory(const Key &id)
        {
            m_registry[id] = [](Args... args) -> std::unique_ptr<Base>
            {
                return std::unique_ptr<Base>(new Derived(args...));
            };
        }

        std::unique_ptr<Base> create(const Key &id, Args... args) const
        {
            auto entry = m_registry.find(id);
            if (entry == m_registry.end())
                return nullptr;
            return entry->second(args...);
        }

        /** Same as create(), the caller owns the returned object. */
        Base* createPtr(const Key &id, Args... args) const
        {
            return create(id, args...).release();
        }

        std::vector<Key> keys() const
        {
            std::vector<Key> retval;
            retval.reserve(m_registry.size());
            for (auto const &entry : m_registry)
                retval.push_back(entry.first);
            return retval;
        }

    private:
        std::map<Key, CreateFct> m_registry;
};

/** Registers Derived in the factory returned by Singleton::Instance().
 *  Meant to be instantiated as a namespace scope object in the source file
 *  of Derived.
 */
template <class Derived, class Singleton>
class toRegisterInFactory
{
    public:
        typedef std::remove_reference_t<decltype(Singleton::Instance())> Factory;

        toRegisterInFactory(typename Factory::key_type const &id)
        {
            Singleton::Instance().template registerInFactory<Derived>(id);
        }
        toRegisterInFactory(const toRegisterInFactory&) = delete;
        toRegisterInFactory& operator=(const toRegisterInFactory&) = delete;
};
