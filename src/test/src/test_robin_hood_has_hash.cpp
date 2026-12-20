#include <cstddef>
#include <cstdint>

#include <gaia.h>

namespace {
	//! Lookup key exposing the hash as a DATA member.
	struct KeyHashMember {
		uint64_t hash;
	};

	//! Lookup key exposing the hash as a const METHOD. It must NOT be detected as a hash data member.
	struct KeyHashMethod {
		size_t hash() const {
			return 0;
		}
	};

	//! Key without any hash member.
	struct KeyNoHash {
		uint64_t value;
	};
} // namespace

// gaia::robin_hood::detail::has_hash selects the direct-hash path, which reads a hash DATA member.
static_assert(gaia::robin_hood::detail::has_hash<KeyHashMember>::value, "a hash data member must be detected");
static_assert(!gaia::robin_hood::detail::has_hash<KeyHashMethod>::value, "a hash() method must not be detected");
static_assert(!gaia::robin_hood::detail::has_hash<KeyNoHash>::value, "a key without hash must not be detected");

int main() {
	// All checks are compile-time.
	return 0;
}
