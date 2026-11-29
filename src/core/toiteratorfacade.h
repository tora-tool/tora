// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Mark Williams
//
// As a special exception, you have permission to link this program with the
// Oracle Client libraries and distribute executables, as long as you follow
// the requirements of the GNU GPL in regard to all of the software in the
// executable aside from Oracle client libraries.

#pragma once

#include <cstddef>
#include <iterator>
#include <type_traits>

/** Lets toIteratorFacade reach the private members of an iterator class.
 * The iterator declares it a friend. */
class toIteratorCoreAccess
{
    public:
        template<class I> static decltype(auto) dereference(const I &i)
        {
            return i.dereference();
        }
        template<class I> static void increment(I &i)
        {
            i.increment();
        }
        template<class I> static void decrement(I &i)
        {
            i.decrement();
        }
        template<class I> static bool equal(const I &a, const I &b)
        {
            return a.equal(b);
        }
};

/** Gives an iterator class its operators. The class derives from this,
 * passing itself as Derived, and defines four private members:
 *
 *   Value& dereference() const;
 *   void increment();
 *   void decrement();                    // bidirectional iterators only
 *   bool equal(const Derived &other) const;
 *
 * Category is one of the standard iterator tags.
 */
template<class Derived, class Value, class Category>
class toIteratorFacade
{
    public:
        typedef Category iterator_category;
        typedef std::remove_const_t<Value> value_type;
        typedef std::ptrdiff_t difference_type;
        typedef Value *pointer;
        typedef Value &reference;

        reference operator*() const
        {
            return toIteratorCoreAccess::dereference(self());
        }
        pointer operator->() const
        {
            return &toIteratorCoreAccess::dereference(self());
        }
        Derived &operator++()
        {
            toIteratorCoreAccess::increment(self());
            return self();
        }
        Derived operator++(int)
        {
            Derived before(self());
            toIteratorCoreAccess::increment(self());
            return before;
        }
        Derived &operator--()
        {
            toIteratorCoreAccess::decrement(self());
            return self();
        }
        Derived operator--(int)
        {
            Derived before(self());
            toIteratorCoreAccess::decrement(self());
            return before;
        }
        friend bool operator==(const Derived &a, const Derived &b)
        {
            return toIteratorCoreAccess::equal(a, b);
        }
        friend bool operator!=(const Derived &a, const Derived &b)
        {
            return !toIteratorCoreAccess::equal(a, b);
        }

    private:
        Derived &self()
        {
            return static_cast<Derived&>(*this);
        }
        const Derived &self() const
        {
            return static_cast<const Derived&>(*this);
        }
};
