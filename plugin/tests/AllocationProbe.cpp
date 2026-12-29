#include "AllocationProbe.h"

#include <cstdlib>
#include <new>

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#define SILVERLAND_HAS_CRT_HOOK 1
#else
#define SILVERLAND_HAS_CRT_HOOK 0
#endif

// ThreadSanitizer brings its own operators, and two do not link. There the probe counts nothing:
// the other builds do, and that one is after something else.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SILVERLAND_KEEPS_OPERATORS 1
#endif
#endif

namespace {

thread_local bool isActive = false;
thread_local std::size_t events = 0;

void record() noexcept {
    if (isActive)
        ++events;
}

#if SILVERLAND_HAS_CRT_HOOK
int crtHook(int, void*, std::size_t, int, long, const unsigned char*, int) {
    record();
    return 1;
}
#endif

} // namespace

AllocationProbe::AllocationProbe() noexcept {
#if SILVERLAND_HAS_CRT_HOOK
    _CrtSetAllocHook(crtHook);
#endif
    events = 0;
    isActive = true;
}

AllocationProbe::~AllocationProbe() {
    isActive = false;
}

std::size_t AllocationProbe::count() const noexcept {
    return events;
}

// The debug runtime hook already sees these. Everywhere else, replace the global operators.
#if !SILVERLAND_HAS_CRT_HOOK && !defined(SILVERLAND_KEEPS_OPERATORS)

#if defined(_MSC_VER)
// The Microsoft headers declare these operators with annotations that are not portable.
#pragma warning(disable : 28251)
#endif

void* operator new(std::size_t size) {
    record();
    if (void* memory = std::malloc(size == 0 ? 1 : size))
        return memory;
    throw std::bad_alloc();
}

void operator delete(void* memory) noexcept {
    record();
    std::free(memory);
}

void operator delete(void* memory, std::size_t) noexcept {
    record();
    std::free(memory);
}

#endif
