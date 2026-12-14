/*
 * tag_repository_test.c
 *
 * Tests for the tag_repository module (src/tag_repository.c).
 *
 * Tests:
 *  - test_create_empty:                        fresh repository has count 0 and returns NULL for unknown tags
 *  - test_add_single_tag:                      adding a tag interns it, increments count, and indexes task ID
 *  - test_remove_single_tag:                   removing the only tag returns matching token and clears index
 *  - test_add_copies_tag_name:                 tag_name is copied on interning; later source mutations do not affect repo
 *  - test_tag_interning_across_tasks:          same tag name across tasks shares one interned pointer and aggregates IDs
 *  - test_add_duplicate_to_same_task:          adding the same tag twice to one task returns NULL without duplicating
 *  - test_multiple_tags_per_task:              one task can hold multiple distinct tags with accurate unique count
 *  - test_remove_shared_tag_keeps_interned:    detaching one task from a shared tag keeps it alive for remaining tasks
 *  - test_remove_last_task_prunes_tag:         detaching the last task prunes the tag completely
 *  - test_readd_pruned_tag:                    re-adding a previously pruned tag name succeeds cleanly
 *  - test_remove_unknown_tag:                  removing a non-existent tag returns 0 and leaves repo intact
 *  - test_delete_with_active_tags:             TAGR_Delete cleanly frees non-empty repository (valgrind-checked)
 *  - test_null_arg_asserts:                    all interfaces trigger g_assert_nonnull abort on NULL arguments
 */

#include "tag_repository.h"
#include "test_helpers.h"

#define TEST_TASK_ID_1 (1U)
#define TEST_TASK_ID_2 (2U)
#define TEST_TASK_ID_3 (3U)

#define TEST_TAG_WORK "work"
#define TEST_TAG_HOME "home"
#define TEST_TAG_URGENT "urgent"
#define TEST_TAG_UNKNOWN "nonexistent"

static int setup_repo(void **state)
{
    tag_repository_t *tr = TAGR_Create();
    if (!tr) {
        return -1;
    }
    *state = tr;
    return 0;
}

static int teardown_repo(void **state)
{
    TAGR_Delete((tag_repository_t *)*state);
    *state = NULL;
    return 0;
}

static void test_create_empty(void **state)
{
    tag_repository_t *tr = *state;

    guint count = TAGR_GetCount(tr);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_UNKNOWN);

    assert_int_equal(count, 0);
    assert_null(tasks);
}

static void test_add_single_tag(void **state)
{
    tag_repository_t *tr = *state;

    const tag_t *tag = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    assert_non_null(tag);
    assert_string_equal(tag, TEST_TAG_WORK);
    assert_int_equal(TAGR_GetCount(tr), 1);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(tasks);
    assert_int_equal(tasks->len, 1);
    assert_true(test_ptr_array_contains_id(tasks, TEST_TASK_ID_1));
}

static void test_remove_single_tag(void **state)
{
    tag_repository_t *tr = *state;
    const tag_t *tag = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    guintptr removed_token = TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    assert_int_equal(removed_token, (guintptr)tag);
    assert_int_equal(TAGR_GetCount(tr), 0);
    g_autoptr(GPtrArray) after = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_null(after);
}

static void test_add_copies_tag_name(void **state)
{
    tag_repository_t *tr = *state;
    g_autofree gchar *buf = g_strdup(TEST_TAG_WORK);
    const tag_t *tag = TAGR_AddToTask(tr, TEST_TASK_ID_1, buf);

    buf[0] = 'X';

    assert_non_null(tag);
    assert_ptr_not_equal(tag, buf);
    assert_string_equal(tag, TEST_TAG_WORK);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(tasks);
    assert_int_equal(tasks->len, 1);
}

static void test_tag_interning_across_tasks(void **state)
{
    tag_repository_t *tr = *state;
    g_autofree gchar *copy1 = g_strdup(TEST_TAG_WORK);
    g_autofree gchar *copy2 = g_strdup(TEST_TAG_WORK);

    const tag_t *t1 = TAGR_AddToTask(tr, TEST_TASK_ID_1, copy1);
    const tag_t *t2 = TAGR_AddToTask(tr, TEST_TASK_ID_2, copy2);

    assert_non_null(t1);
    assert_ptr_equal(t1, t2);
    assert_int_equal(TAGR_GetCount(tr), 1);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(tasks);
    assert_int_equal(tasks->len, 2);
    assert_true(test_ptr_array_contains_id(tasks, TEST_TASK_ID_1));
    assert_true(test_ptr_array_contains_id(tasks, TEST_TASK_ID_2));
}

static void test_add_duplicate_to_same_task(void **state)
{
    tag_repository_t *tr = *state;
    TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    const tag_t *dup = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    assert_null(dup);
    assert_int_equal(TAGR_GetCount(tr), 1);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(tasks);
    assert_int_equal(tasks->len, 1);
    assert_true(test_ptr_array_contains_id(tasks, TEST_TASK_ID_1));
}

static void test_multiple_tags_per_task(void **state)
{
    tag_repository_t *tr = *state;

    const tag_t *work = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);
    const tag_t *home = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_HOME);
    const tag_t *urgent = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_URGENT);

    assert_non_null(work);
    assert_non_null(home);
    assert_non_null(urgent);
    assert_ptr_not_equal(work, home);
    assert_ptr_not_equal(work, urgent);
    assert_ptr_not_equal(home, urgent);
    assert_int_equal(TAGR_GetCount(tr), 3);

    g_autoptr(GPtrArray) work_tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    g_autoptr(GPtrArray) home_tasks = TAGR_GetAllTasks(tr, TEST_TAG_HOME);
    g_autoptr(GPtrArray) urgent_tasks = TAGR_GetAllTasks(tr, TEST_TAG_URGENT);
    assert_int_equal(work_tasks->len, 1);
    assert_int_equal(home_tasks->len, 1);
    assert_int_equal(urgent_tasks->len, 1);
    assert_true(test_ptr_array_contains_id(work_tasks, TEST_TASK_ID_1));
    assert_true(test_ptr_array_contains_id(home_tasks, TEST_TASK_ID_1));
    assert_true(test_ptr_array_contains_id(urgent_tasks, TEST_TASK_ID_1));
}

static void test_remove_shared_tag_keeps_interned(void **state)
{
    tag_repository_t *tr = *state;
    const tag_t *tag = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);
    TAGR_AddToTask(tr, TEST_TASK_ID_2, TEST_TAG_WORK);

    guintptr removed = TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    assert_int_equal(removed, (guintptr)tag);
    assert_int_equal(TAGR_GetCount(tr), 1);
    g_autoptr(GPtrArray) remaining = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(remaining);
    assert_int_equal(remaining->len, 1);
    assert_true(test_ptr_array_contains_id(remaining, TEST_TASK_ID_2));
    assert_false(test_ptr_array_contains_id(remaining, TEST_TASK_ID_1));
}

static void test_remove_last_task_prunes_tag(void **state)
{
    tag_repository_t *tr = *state;
    const tag_t *tag = TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);
    TAGR_AddToTask(tr, TEST_TASK_ID_2, TEST_TAG_WORK);
    TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    guintptr removed = TAGR_RemoveFromTask(tr, TEST_TASK_ID_2, TEST_TAG_WORK);

    assert_int_equal(removed, (guintptr)tag);
    assert_int_equal(TAGR_GetCount(tr), 0);
    g_autoptr(GPtrArray) after = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_null(after);
}

static void test_readd_pruned_tag(void **state)
{
    tag_repository_t *tr = *state;
    TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);
    TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    const tag_t *readded = TAGR_AddToTask(tr, TEST_TASK_ID_3, TEST_TAG_WORK);

    assert_non_null(readded);
    assert_string_equal(readded, TEST_TAG_WORK);
    assert_int_equal(TAGR_GetCount(tr), 1);
    g_autoptr(GPtrArray) tasks = TAGR_GetAllTasks(tr, TEST_TAG_WORK);
    assert_non_null(tasks);
    assert_int_equal(tasks->len, 1);
    assert_true(test_ptr_array_contains_id(tasks, TEST_TASK_ID_3));
}

static void test_remove_unknown_tag(void **state)
{
    tag_repository_t *tr = *state;
    TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);

    guintptr removed = TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, TEST_TAG_UNKNOWN);

    assert_int_equal(removed, (guintptr)NULL);
    assert_int_equal(TAGR_GetCount(tr), 1);
}

static void test_delete_with_active_tags(void **state)
{
    tag_repository_t *tr = TAGR_Create();
    TAGR_AddToTask(tr, TEST_TASK_ID_1, TEST_TAG_WORK);
    TAGR_AddToTask(tr, TEST_TASK_ID_2, TEST_TAG_WORK);
    TAGR_AddToTask(tr, TEST_TASK_ID_2, TEST_TAG_HOME);

    // valgrind verifies no leaks when deleting a populated repository
    TAGR_Delete(tr);
}

static void test_null_arg_asserts(void **state)
{
    tag_repository_t *tr = *state;

    expect_assert_failure(TAGR_AddToTask(NULL, TEST_TASK_ID_1, TEST_TAG_WORK));
    expect_assert_failure(TAGR_AddToTask(tr, TEST_TASK_ID_1, NULL));

    expect_assert_failure(TAGR_RemoveFromTask(NULL, TEST_TASK_ID_1, TEST_TAG_WORK));
    expect_assert_failure(TAGR_RemoveFromTask(tr, TEST_TASK_ID_1, NULL));

    expect_assert_failure_ret(TAGR_GetAllTasks(NULL, TEST_TAG_WORK));
    expect_assert_failure_ret(TAGR_GetAllTasks(tr, NULL));

    expect_assert_failure(TAGR_GetCount(NULL));
    expect_assert_failure(TAGR_Delete(NULL));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test_setup_teardown(test_create_empty, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_single_tag, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_single_tag, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_copies_tag_name, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_tag_interning_across_tasks, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_duplicate_to_same_task, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_multiple_tags_per_task, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_shared_tag_keeps_interned, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_last_task_prunes_tag, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_readd_pruned_tag, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_unknown_tag, setup_repo, teardown_repo),
        cmocka_unit_test(test_delete_with_active_tags),
        cmocka_unit_test_setup_teardown(test_null_arg_asserts, setup_repo, teardown_repo),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
