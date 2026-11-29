// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

/** Lifetime of a @ref toSingleton instance.
 *  toSingletonAtExit: destroyed when the program exits.
 *  toSingletonNoDestroy: never destroyed. Use it for objects owned by
 *  something else, such as widgets deleted by their Qt parent.
 */
struct toSingletonAtExit {};
struct toSingletonNoDestroy {};

/** Access to the only instance of T, created on first use.
 *
 *  Instance() is deliberately not defined here. Every singleton is
 *  instantiated in exactly one source file of the tora executable:
 *
 *      #include "core/tosingletonimpl.h"
 *      template class toSingleton<toFoo>;
 *
 *  This way the connection provider plugins, which resolve their symbols
 *  from the executable, share its instances and can never get their own.
 */
template <class T, class Lifetime = toSingletonAtExit>
class toSingleton
{
    public:
        typedef T ObjectType;

        static T& Instance();
};
