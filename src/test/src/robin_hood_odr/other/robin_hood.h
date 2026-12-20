// Stand-in for a SECOND, unrelated robin_hood copy bundled by a third-party library
// (RmlUi bundles robin_hood 3.9). Test-only; NOT a download of that library.
//
// It mimics the two properties that matter for the ODR clash:
//  - the same include guard (ROBIN_HOOD_H_INCLUDED) and namespace (robin_hood) as upstream robin_hood,
//  - a Table layout that differs from Gaia's 3.11 copy (Gaia adds mHashMultiplier).
// Only the minimal API used by the repro is provided.
//
// Derived in spirit from robin_hood hashing, Copyright (c) 2018-2021 Martin Ankerl <http://martin.ankerl.com>,
// MIT License (https://opensource.org/licenses/MIT). Permission is hereby granted, free of charge, to any
// person obtaining a copy of this software, to deal in the Software without restriction, subject to the
// above copyright notice and this permission notice being included in all copies. THE SOFTWARE IS PROVIDED
// "AS IS", WITHOUT WARRANTY OF ANY KIND.
#ifndef ROBIN_HOOD_H_INCLUDED
#define ROBIN_HOOD_H_INCLUDED

#include <cstddef>
#include <cstdint>
#include <functional>

namespace robin_hood {
	template <typename T>
	struct hash {
		size_t operator()(const T& v) const noexcept {
			return (size_t)v;
		}
	};

	//! Stand-in 3.9 layout: [count][capacity][keys*][values*]. No hash multiplier member.
	template <
			typename Key, typename T, typename Hash = hash<Key>, typename KeyEqual = std::equal_to<Key>,
			size_t MaxLoadFactor100 = 80>
	class unordered_flat_map {
		size_t mNumElements = 0;
		size_t mCapacity = 0;
		Key* mKeys = nullptr;
		T* mValues = nullptr;

	public:
		unordered_flat_map() = default;

		void emplace(const Key& k, const T& v) {
			if (mNumElements == mCapacity) {
				const size_t cap = mCapacity == 0 ? 8 : mCapacity * 2;
				Key* nk = new Key[cap];
				T* nv = new T[cap];
				for (size_t i = 0; i < mNumElements; ++i) {
					nk[i] = mKeys[i];
					nv[i] = mValues[i];
				}
				delete[] mKeys;
				delete[] mValues;
				mKeys = nk;
				mValues = nv;
				mCapacity = cap;
			}
			mKeys[mNumElements] = k;
			mValues[mNumElements] = v;
			++mNumElements;
		}

		size_t size() const noexcept {
			return mNumElements;
		}
	};
} // namespace robin_hood

#endif
