#pragma once

// Helpers used by more than one test_storage_*.cpp.

#include "test_common.h"

namespace {
	struct DontFragmentEmptyTag {
		GAIA_STORAGE(DontFragment);
	};

	struct DontFragmentPayload {
		GAIA_STORAGE(DontFragment);
		float x = 0.0f;
	};
} // namespace
