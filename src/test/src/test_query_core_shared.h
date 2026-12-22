#pragma once

// Helpers used by more than one test_query_core_*.cpp.

#include "test_common.h"

namespace {

	//! Marker type used by tests to request World::uquery().
	struct QueryUncached {};
} // namespace
