#pragma once

/// Marks a function called from the audio thread. Clang's RealtimeSanitizer (Linux CI) stops the
/// tests as soon as such a function allocates, locks or makes a system call. Goes after `noexcept`.
#if defined(__clang__) && __clang_major__ >= 20
#define SILVERLAND_NONBLOCKING [[clang::nonblocking]]
#else
#define SILVERLAND_NONBLOCKING
#endif
