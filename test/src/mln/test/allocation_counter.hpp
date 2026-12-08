#pragma once

#include <cstdint>

namespace mln::test {

/// Heap allocations made on the calling thread since it started: every `operator new` the program makes goes through
/// the counting replacement in allocation_counter.cpp, linked into the test runner and `mbgl-pan`.
uint64_t threadAllocations();

} // namespace mln::test
