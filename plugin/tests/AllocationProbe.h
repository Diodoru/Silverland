#pragma once

#include <cstddef>

// ThreadSanitizer brings its own operators, and two do not link. There the probe counts nothing:
// the other builds do, and that one is after something else.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define SILVERLAND_KEEPS_OPERATORS 1
#endif
#endif

/// Counts the heap allocations and releases made by the current thread while it is alive.
///
/// Sees operator new and delete in every build. In MSVC debug builds it also sees malloc and free,
/// which is what the JUCE containers use: the debug run of the tests is the complete one. Counts
/// nothing with ThreadSanitizer.
class AllocationProbe {
public:
    AllocationProbe() noexcept;
    ~AllocationProbe();

    AllocationProbe(const AllocationProbe&) = delete;
    AllocationProbe& operator=(const AllocationProbe&) = delete;

    [[nodiscard]] std::size_t count() const noexcept;
};
