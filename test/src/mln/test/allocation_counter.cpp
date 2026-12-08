#include <mln/test/allocation_counter.hpp>

#include <cstdio>
#include <cstdlib>
#include <new>

#include <dlfcn.h>
#include <execinfo.h>

namespace {

thread_local uint64_t allocations = 0;
thread_local std::FILE* samples = nullptr;
thread_local uint64_t sampleEvery = 0;
thread_local bool sampling = false;

/// Writes the calling stack as one `;`-separated line, a collapsed stack for a flame graph
void sample() {
    if (!samples || sampling || allocations % sampleEvery != 0) return;
    sampling = true;
    void* frames[32];
    const int count = backtrace(frames, 32);
    for (int i = count - 1; i >= 2; i--) {
        Dl_info info;
        std::fprintf(samples, "%s%s", dladdr(frames[i], &info) && info.dli_sname ? info.dli_sname : "?", i > 2 ? ";" : " 1\n");
    }
    sampling = false;
}

void* allocate(std::size_t size) {
    allocations++;
    sample();
    if (void* p = std::malloc(size ? size : 1)) return p;
    throw std::bad_alloc();
}

void* allocateAligned(std::size_t size, std::align_val_t alignment) {
    allocations++;
    const auto align = static_cast<std::size_t>(alignment);
    if (void* p = std::aligned_alloc(align, (size + align - 1) / align * align)) return p;
    throw std::bad_alloc();
}

} // namespace

namespace mln::test {

uint64_t threadAllocations() {
    return allocations;
}

void sampleThreadAllocations(std::FILE* file, uint64_t every) {
    samples = file;
    sampleEvery = every ? every : 1;
}

} // namespace mln::test

void* operator new(std::size_t size) {
    return allocate(size);
}
void* operator new[](std::size_t size) {
    return allocate(size);
}
void* operator new(std::size_t size, const std::nothrow_t&) noexcept {
    allocations++;
    return std::malloc(size ? size : 1);
}
void* operator new[](std::size_t size, const std::nothrow_t&) noexcept {
    allocations++;
    return std::malloc(size ? size : 1);
}
void* operator new(std::size_t size, std::align_val_t alignment) {
    return allocateAligned(size, alignment);
}
void* operator new[](std::size_t size, std::align_val_t alignment) {
    return allocateAligned(size, alignment);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}
void operator delete(void* p, std::align_val_t) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::align_val_t) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t, std::align_val_t) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t, std::align_val_t) noexcept {
    std::free(p);
}
