#pragma once
#include <atomic>
#include <cstdint>

//! Implemented in test_futex_tu2.cpp, which includes futex.h independently of the caller's translation unit.
//! Waits while *pValue == 0. Returns once the wait ends (woken or value changed).
void futex_tu2_wait(const std::atomic_uint32_t* pValue);
