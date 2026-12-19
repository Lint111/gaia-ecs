#include <gaia.h>

#include "test_futex_tu.h"

void futex_tu2_wait(const std::atomic_uint32_t* pValue) {
	(void)gaia::mt::Futex::wait(pValue, 0, 1);
}
