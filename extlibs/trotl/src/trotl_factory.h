// Copyright (c) 2026 Mark Williams

/*

  All rights reserved.

  Redistribution and use in source and binary forms, with or without
  modification, are permitted provided that the following conditions are met:

  * Redistributions of source code must retain the above copyright
	notice, this list of conditions and the following disclaimer.
  * Redistributions in binary form must reproduce the above copyright
	notice, this list of conditions and the following disclaimer in
	the documentation and/or other materials provided with the
	distribution.

  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
  ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
  LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
  CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
  SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
  INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
  CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
  ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
  POSSIBILITY OF SUCH DAMAGE.

*/

/*
 * Object factory and double dispatch helpers for trotl.
 * Standard C++ replacements for the Loki based GenericFactory,
 * SingletonHolder and StaticDispatcher this library used to depend on.
 */
#ifndef TROTL_FACTORY_H_
#define TROTL_FACTORY_H_

#include <map>
#include <memory>
#include <vector>

namespace trotl
{

/** Maps a key to a function creating a class derived from Base.
 *  Args are the constructor argument types, passed on exactly as declared.
 *  create() returns an empty pointer when the key is not registered.
 **/
template <class Base, class Key, class... Args>
class GenericFactory
{
public:
	typedef Key key_type;
	typedef std::unique_ptr<Base> (*CreateFct)(Args...);

	GenericFactory() = default;
	GenericFactory(const GenericFactory&) = delete;
	GenericFactory& operator=(const GenericFactory&) = delete;

	template <class Derived>
	void registerInFactory(const Key &id)
	{
		_registry[id] = [](Args... args) -> std::unique_ptr<Base>
		{
			return std::unique_ptr<Base>(new Derived(args...));
		};
	}

	std::unique_ptr<Base> create(const Key &id, Args... args) const
	{
		auto entry = _registry.find(id);
		if (entry == _registry.end())
			return nullptr;
		return entry->second(args...);
	}

	std::vector<Key> keys() const
	{
		std::vector<Key> retval;
		retval.reserve(_registry.size());
		for (auto const &entry : _registry)
			retval.push_back(entry.first);
		return retval;
	}

private:
	std::map<Key, CreateFct> _registry;
};

/** Registers Derived in the factory returned by Singleton::Instance().
 *  Meant to be instantiated as a namespace scope object in the
 *  implementation file of Derived.
 **/
template <class Derived, class Singleton>
class RegisterInFactory
{
public:
	typedef typename Singleton::Factory::key_type key_type;

	RegisterInFactory(const key_type &id)
	{
		Singleton::Instance().template registerInFactory<Derived>(id);
	}
	RegisterInFactory(const RegisterInFactory&) = delete;
	RegisterInFactory& operator=(const RegisterInFactory&) = delete;
};

template <class... Ts>
struct TypeList {};

/** Double dispatch over two closed lists of types.
 *  Go() finds the first type in LhsList and the first type in RhsList that
 *  the arguments can be dynamic_cast to and calls exec.Fire() with both
 *  casted. When either argument matches nothing, exec.OnError() is called
 *  with the arguments as passed. In each list a derived class has to
 *  precede its bases.
 **/
template <class Executor, class BaseLhs, class LhsList, class BaseRhs, class RhsList>
struct StaticDispatcher;

template <class Executor, class BaseLhs, class... Lhs, class BaseRhs, class... Rhs>
struct StaticDispatcher<Executor, BaseLhs, TypeList<Lhs...>, BaseRhs, TypeList<Rhs...> >
{
	static void Go(BaseLhs &lhs, BaseRhs &rhs, Executor exec)
	{
		if (!(DispatchLhs<Lhs>(lhs, rhs, exec) || ...))
			exec.OnError(lhs, rhs);
	}

private:
	template <class SomeLhs>
	static bool DispatchLhs(BaseLhs &lhs, BaseRhs &rhs, Executor &exec)
	{
		SomeLhs *l = dynamic_cast<SomeLhs*>(&lhs);
		if (!l)
			return false;
		if (!(DispatchRhs<SomeLhs, Rhs>(*l, rhs, exec) || ...))
			exec.OnError(lhs, rhs);
		return true;
	}

	template <class SomeLhs, class SomeRhs>
	static bool DispatchRhs(SomeLhs &lhs, BaseRhs &rhs, Executor &exec)
	{
		SomeRhs *r = dynamic_cast<SomeRhs*>(&rhs);
		if (!r)
			return false;
		exec.Fire(lhs, *r);
		return true;
	}
};

}

#endif /*TROTL_FACTORY_H_*/
