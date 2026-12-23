#pragma once

// The one file of libcore that tests the build target (PLAT-4).
#define LIBCORE_IS(flag) (LIBCORE_FLAG_##flag())
#if defined(__linux__)
#  define LIBCORE_FLAG_OS_LINUX() true
#else
#  define LIBCORE_FLAG_OS_LINUX() false
#endif
