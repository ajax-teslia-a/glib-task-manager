#pragma once

#include <glib.h>
#include <setjmp.h>
#include "cmocka.h"

#define WAIT_TICK_MAX_ATTEMPTS (1000)
#define WAIT_TICK_STEP_US (10)

// Wraps expect_assert_failure for functions marked G_GNUC_WARN_UNUSED_RESULT.
#define expect_assert_failure_ret(call) expect_assert_failure(__attribute__((unused)) __typeof__(call) _unused_res = (call))

static inline void test_wait_next_tick(gint64 prev)
{
    for (int i = 0; i < WAIT_TICK_MAX_ATTEMPTS && g_get_monotonic_time() <= prev; i++) {
        g_usleep(WAIT_TICK_STEP_US);
    }
}

static inline gboolean test_ptr_array_contains_id(const GPtrArray *ids, guint task_id)
{
    return g_ptr_array_find((GPtrArray *)ids, GUINT_TO_POINTER(task_id), NULL);
}
