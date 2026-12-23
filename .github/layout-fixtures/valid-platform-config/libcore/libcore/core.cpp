#include <libcore/private/platform_config.hpp>

// Flags through LIBCORE_IS(), standard feature tests anywhere (PLAT-4,
// PLAT-5); a word like __linux__ in a comment is no test.
#if LIBCORE_IS(OS_LINUX) && __has_include(<unistd.h>) && \
    __cplusplus >= 202002L
#  include <unistd.h>
#endif  // not on _WIN32
