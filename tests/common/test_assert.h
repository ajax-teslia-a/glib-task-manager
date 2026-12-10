#pragma once
#include <glib.h>

extern void mock_assert(const int result, const char *const expression, const char *const file, const int line);

#undef g_assert_nonnull
#define g_assert_nonnull(expr) mock_assert((expr) != NULL, #expr " != NULL", __FILE__, __LINE__)
