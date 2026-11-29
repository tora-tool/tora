// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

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
