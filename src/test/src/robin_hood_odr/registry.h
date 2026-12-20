#pragma once
#include <cstddef>

// Shared by both TUs of the robin_hood ODR repro. The map type is spelled with every template argument
// so the mangled names of its members are identical whichever robin_hood copy provides it.
// add()/size() are inline (weak symbols) and noinline so every TU emits its own copy, as RmlUi's
// DataTypeRegister::GetDefinition<T> does in the real clash.
struct Registry {
	robin_hood::unordered_flat_map<int, int, robin_hood::hash<int>, std::equal_to<int>, 80> map;

	Registry();
	~Registry();

	GAIA_NOINLINE void add(int k, int v) {
		map.emplace(k, v);
	}
	GAIA_NOINLINE size_t size() const {
		return map.size();
	}
};

//! Implemented in the "other robin_hood" TU: allocates a Registry laid out by that TU's robin_hood.
Registry* create_registry_other();
