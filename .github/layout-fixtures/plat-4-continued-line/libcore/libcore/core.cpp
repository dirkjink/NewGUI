#include <libcore/private/platform_config.hpp>

#if LIBCORE_IS(OS_LINUX) && \
    __has_include(<unistd.h>) && __cplusplus >= 202002L && !defined(__ANDROID__)
#  include <unistd.h>
#endif
