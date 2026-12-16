#pragma once

#include "mtest_compat.hpp"

#if defined(_MSC_VER)
#  define ABIX_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#  define ABIX_NOINLINE __attribute__((noinline))
#else
#  define ABIX_NOINLINE
#endif
