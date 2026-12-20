// "Third-party" side: includes ONLY the stand-in robin_hood (no gaia.h).
#include "other/robin_hood.h"
#define GAIA_NOINLINE __attribute__((noinline))
#include "registry.h"

Registry::Registry() = default;
Registry::~Registry() = default;

Registry* create_registry_other() {
	return new Registry();
}
