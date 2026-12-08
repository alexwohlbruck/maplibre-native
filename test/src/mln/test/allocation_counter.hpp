#pragma once

#include <cstdint>
#include <cstdio>

namespace mln::test {

/// Heap allocations made on the calling thread since it started: every `operator new` the program makes goes through
/// the counting replacement in allocation_counter.cpp, linked into the test runner and `mbgl-pan`.
uint64_t threadAllocations();

/// Writes the stack of every `every`th allocation the calling thread makes to `file` as collapsed stacks (symbol names,
/// outermost first, then a count of 1); a null file stops it.
void sampleThreadAllocations(std::FILE* file, uint64_t every);

} // namespace mln::test
