// Gaia side: includes gaia.h (Gaia's bundled robin_hood), then the shared Registry.
// Linked FIRST, so the linker keeps THIS TU's weak Registry::add / Registry::size.
#include <cstdio>
#include <gaia.h>

#include "registry.h"

// Defined in tu_other.cpp (stand-in robin_hood layout).
Registry* create_registry_other();

int main() {
	Registry* r = create_registry_other();
	for (int i = 0; i < 100; ++i)
		r->add(i, i * 2);
	const size_t n = r->size();
	std::printf("registry size = %zu (expected 100)\n", n);
	// Intentionally leaked: its destructor would run under yet another layout when the clash is present.
	return n == 100 ? 0 : 1;
}
