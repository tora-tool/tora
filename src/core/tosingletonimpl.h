// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams

#pragma once

#include "core/tosingleton.h"

#include <type_traits>

/** Definition of @ref toSingleton::Instance().
 *  Include this only in the source file that instantiates a singleton.
 */
template <class T, class Lifetime>
T& toSingleton<T, Lifetime>::Instance()
{
    if constexpr (std::is_same_v<Lifetime, toSingletonNoDestroy>)
    {
        static T * const instance = new T;
        return *instance;
    }
    else
    {
        static T instance;
        return instance;
    }
}
