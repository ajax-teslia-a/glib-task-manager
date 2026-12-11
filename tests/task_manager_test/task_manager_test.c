/*
 * task_manager_test.c
 *
 * Tests for the task_manager_test module (src/task_manager_test.c).
 *
 * Tests:
 *  - test_:           text
 */

#include "task_manager.h"
#include "test_helpers.h"

int main(void)
{
    const struct CMUnitTest tests[] = {};
    return cmocka_run_group_tests(tests, NULL, NULL);
}
