/*
 * task_repository_test.c
 *
 * Tests for the task_repository module (src/task_repository.c).
 *
 * Tests:
 *  - test_create_empty:                    fresh repo has 0 tasks/tags and empty query results
 *  - test_add_without_tags:                TR_Add creates tasks with sequential valid IDs and populates views
 *  - test_add_with_tags:                   TR_Add attaches tags and indexes them in tag_repository
 *  - test_add_duplicate_tags_rolls_back:   TR_Add with duplicate tags rolls back task and partial tags
 *  - test_remove_task_detaches_tags:       TR_Remove deletes task, prunes exclusive tags, keeps shared tags
 *  - test_remove_nonexistent_task:         TR_Remove returns FALSE for invalid, unknown, or already-deleted IDs
 *  - test_ids_not_reused_after_remove:     removing a task does not recycle its ID for subsequent adds
 *  - test_get_top_by_priority:             TR_GetTopByPriority orders by priority desc, created_at asc, and caps at n
 *  - test_add_tag_statuses:                TR_AddTag returns OK, TAG_ALREADY_ATTACHED, or TASK_NOT_FOUND
 *  - test_add_tag_array_statuses:          TR_AddTagArray attaches tags and reports missing task or duplicate tag
 *  - test_remove_tag_statuses:             TR_RemoveTag detaches, prunes detached tags, and reports error statuses
 *  - test_find_by_tag:                     TR_FindByTag returns matching task IDs or NULL for unknown tags
 *  - test_delete_with_active_data:         TR_Delete cleanly frees populated repo (valgrind-checked)
 *  - test_null_arg_asserts:                all TR_* functions trigger g_assert_nonnull abort on NULL arguments
 */

#include "task_repository.h"
#include "test_helpers.h"

#define DEFAULT_PRIORITY (5)
#define LOW_PRIORITY (2)
#define HIGH_PRIORITY (9)

#define TITLE_ALPHA "alpha"
#define TITLE_BETA "beta"
#define TITLE_GAMMA "gamma"

#define TAG_WORK "work"
#define TAG_HOME "home"
#define TAG_URGENT "urgent"
#define TAG_UNKNOWN "nonexistent"

#define UNKNOWN_TASK_ID (999U)

static int setup_repo(void **state)
{
    task_repository_t *tr = TR_Create();
    if (!tr) {
        return -1;
    }
    *state = tr;
    return 0;
}

static int teardown_repo(void **state)
{
    TR_Delete((task_repository_t *)*state);
    *state = NULL;
    return 0;
}

static GPtrArray *make_tag_array(const gchar *first, ...)
{
    GPtrArray *tags = g_ptr_array_new();
    va_list ap;
    va_start(ap, first);
    for (const gchar *tag = first; tag != NULL; tag = va_arg(ap, const gchar *)) {
        g_ptr_array_add(tags, (gpointer)tag);
    }
    va_end(ap);
    return tags;
}

static void test_create_empty(void **state)
{
    task_repository_t *tr = *state;
    assert_int_equal(TR_GetTaskCount(tr), 0);
    assert_int_equal(TR_GetTagCount(tr), 0);
    assert_false(TR_TaskExists(tr, 1));

    task_view_t view = {0};
    assert_false(TR_GetTaskView(tr, 1, &view));

    g_autoptr(GPtrArray) top = TR_GetTopByPriority(tr, 5);
    assert_non_null(top);
    assert_int_equal(top->len, 0);

    g_autoptr(GPtrArray) found = TR_FindByTag(tr, TAG_WORK);
    assert_null(found);
}

static void test_add_without_tags(void **state)
{
    task_repository_t *tr = *state;

    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    guint id2 = TR_Add(tr, HIGH_PRIORITY, TITLE_BETA, NULL);

    assert_int_not_equal(id1, INVALID_TASK_ID);
    assert_int_not_equal(id2, INVALID_TASK_ID);
    assert_int_not_equal(id1, id2);
    assert_int_equal(TR_GetTaskCount(tr), 2);
    assert_int_equal(TR_GetTagCount(tr), 0);
    assert_true(TR_TaskExists(tr, id1));
    assert_true(TR_TaskExists(tr, id2));

    task_view_t view = {0};
    assert_true(TR_GetTaskView(tr, id1, &view));
    assert_string_equal(view.title, TITLE_ALPHA);
    assert_int_equal(view.priority, DEFAULT_PRIORITY);
    assert_non_null(view.tags);
    assert_int_equal(view.tags->len, 0);
}

static void test_add_with_tags(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_URGENT, NULL);

    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags);
    assert_int_not_equal(id, INVALID_TASK_ID);
    assert_int_equal(TR_GetTaskCount(tr), 1);
    assert_int_equal(TR_GetTagCount(tr), 2);

    task_view_t view = {0};
    assert_true(TR_GetTaskView(tr, id, &view));
    assert_int_equal(view.tags->len, 2);

    g_autoptr(GPtrArray) work_tasks = TR_FindByTag(tr, TAG_WORK);
    g_autoptr(GPtrArray) urgent_tasks = TR_FindByTag(tr, TAG_URGENT);
    assert_non_null(work_tasks);
    assert_non_null(urgent_tasks);
    assert_int_equal(work_tasks->len, 1);
    assert_int_equal(urgent_tasks->len, 1);
    assert_true(test_ptr_array_contains_id(work_tasks, id));
    assert_true(test_ptr_array_contains_id(urgent_tasks, id));
}

static void test_add_duplicate_tags_rolls_back(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) dup_tags = make_tag_array(TAG_WORK, TAG_HOME, TAG_WORK, NULL);

    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, dup_tags);
    assert_int_equal(id, INVALID_TASK_ID);
    assert_int_equal(TR_GetTaskCount(tr), 0);
    assert_int_equal(TR_GetTagCount(tr), 0);

    g_autoptr(GPtrArray) work_tasks = TR_FindByTag(tr, TAG_WORK);
    g_autoptr(GPtrArray) home_tasks = TR_FindByTag(tr, TAG_HOME);
    assert_null(work_tasks);
    assert_null(home_tasks);
}

static void test_remove_task_detaches_tags(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) tags1 = make_tag_array(TAG_WORK, TAG_URGENT, NULL);
    g_autoptr(GPtrArray) tags2 = make_tag_array(TAG_WORK, TAG_HOME, NULL);

    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags1);
    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, tags2);
    assert_int_equal(TR_GetTaskCount(tr), 2);
    assert_int_equal(TR_GetTagCount(tr), 3);

    assert_true(TR_Remove(tr, id1));
    assert_false(TR_TaskExists(tr, id1));
    assert_true(TR_TaskExists(tr, id2));
    assert_int_equal(TR_GetTaskCount(tr), 1);
    // TAG_URGENT was exclusive to id1 and must be pruned; TAG_WORK and TAG_HOME remain
    assert_int_equal(TR_GetTagCount(tr), 2);

    g_autoptr(GPtrArray) urgent_tasks = TR_FindByTag(tr, TAG_URGENT);
    assert_null(urgent_tasks);

    g_autoptr(GPtrArray) work_tasks = TR_FindByTag(tr, TAG_WORK);
    assert_non_null(work_tasks);
    assert_int_equal(work_tasks->len, 1);
    assert_true(test_ptr_array_contains_id(work_tasks, id2));
}

static void test_remove_nonexistent_task(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    assert_false(TR_Remove(tr, INVALID_TASK_ID));
    assert_false(TR_Remove(tr, UNKNOWN_TASK_ID));
    assert_int_equal(TR_GetTaskCount(tr), 1);

    assert_true(TR_Remove(tr, id));
    assert_false(TR_Remove(tr, id));
    assert_int_equal(TR_GetTaskCount(tr), 0);
}

static void test_ids_not_reused_after_remove(void **state)
{
    task_repository_t *tr = *state;

    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    assert_true(TR_Remove(tr, id1));

    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, NULL);
    assert_true(id2 > id1);
    assert_false(TR_TaskExists(tr, id1));
    assert_true(TR_TaskExists(tr, id2));
}

static void test_get_top_by_priority(void **state)
{
    task_repository_t *tr = *state;

    guint id_low = TR_Add(tr, LOW_PRIORITY, TITLE_ALPHA, NULL);
    guint id_mid_older = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, NULL);
    task_view_t view = {0};
    assert_true(TR_GetTaskView(tr, id_mid_older, &view));
    test_wait_next_tick(view.created_at);

    guint id_mid_newer = TR_Add(tr, DEFAULT_PRIORITY, TITLE_GAMMA, NULL);
    guint id_high = TR_Add(tr, HIGH_PRIORITY, "highest", NULL);

    // n == 0 returns empty
    g_autoptr(GPtrArray) top0 = TR_GetTopByPriority(tr, 0);
    assert_int_equal(top0->len, 0);

    // n < count returns exact top-2
    g_autoptr(GPtrArray) top2 = TR_GetTopByPriority(tr, 2);
    assert_int_equal(top2->len, 2);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top2, 0)), id_high);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top2, 1)), id_mid_older);

    // n > count caps at task count in exact priority + created_at order
    g_autoptr(GPtrArray) top_all = TR_GetTopByPriority(tr, 100);
    assert_int_equal(top_all->len, 4);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 0)), id_high);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 1)), id_mid_older);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 2)), id_mid_newer);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 3)), id_low);
}

static void test_add_tag_statuses(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    assert_int_equal(TR_AddTag(tr, id, TAG_WORK), TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 1);

    assert_int_equal(TR_AddTag(tr, id, TAG_WORK), TR_STATUS_TAG_ALREADY_ATTACHED);
    assert_int_equal(TR_GetTagCount(tr), 1);

    assert_int_equal(TR_AddTag(tr, UNKNOWN_TASK_ID, TAG_HOME), TR_STATUS_TASK_NOT_FOUND);
    assert_int_equal(TR_GetTagCount(tr), 1);
}

static void test_add_tag_array_statuses(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);
    assert_int_equal(TR_AddTagArray(tr, id, tags), TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 2);

    assert_int_equal(TR_AddTagArray(tr, id, tags), TR_STATUS_TAG_ALREADY_ATTACHED);
    assert_int_equal(TR_AddTagArray(tr, UNKNOWN_TASK_ID, tags), TR_STATUS_TASK_NOT_FOUND);
}

static void test_remove_tag_statuses(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) shared = make_tag_array(TAG_WORK, NULL);
    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, shared);
    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, shared);

    assert_int_equal(TR_RemoveTag(tr, UNKNOWN_TASK_ID, TAG_WORK), TR_STATUS_TASK_NOT_FOUND);
    assert_int_equal(TR_RemoveTag(tr, id1, TAG_UNKNOWN), TR_STATUS_TAG_NOT_ATTACHED);

    // detach from id1: tag stays alive because id2 still has it
    assert_int_equal(TR_RemoveTag(tr, id1, TAG_WORK), TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 1);
    assert_int_equal(TR_RemoveTag(tr, id1, TAG_WORK), TR_STATUS_TAG_NOT_ATTACHED);

    // detach from id2: last holder removed, tag is pruned
    assert_int_equal(TR_RemoveTag(tr, id2, TAG_WORK), TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 0);

    task_view_t view = {0};
    assert_true(TR_GetTaskView(tr, id2, &view));
    assert_int_equal(view.tags->len, 0);
}

static void test_find_by_tag(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) tags1 = make_tag_array(TAG_WORK, TAG_URGENT, NULL);
    g_autoptr(GPtrArray) tags2 = make_tag_array(TAG_WORK, NULL);

    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags1);
    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, tags2);

    g_autoptr(GPtrArray) work_tasks = TR_FindByTag(tr, TAG_WORK);
    assert_non_null(work_tasks);
    assert_int_equal(work_tasks->len, 2);
    assert_true(test_ptr_array_contains_id(work_tasks, id1));
    assert_true(test_ptr_array_contains_id(work_tasks, id2));

    g_autoptr(GPtrArray) missing = TR_FindByTag(tr, TAG_UNKNOWN);
    assert_null(missing);
}

static void test_delete_with_active_data(void **state)
{
    (void)state;
    task_repository_t *tr = TR_Create();
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);

    assert_int_not_equal(TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags), INVALID_TASK_ID);
    assert_int_not_equal(TR_Add(tr, HIGH_PRIORITY, TITLE_BETA, tags), INVALID_TASK_ID);

    // valgrind verifies no leaks when deleting a populated repository
    TR_Delete(tr);
}

static void test_null_arg_asserts(void **state)
{
    task_repository_t *tr = *state;
    task_view_t view = {0};
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, NULL);

    expect_assert_failure(TR_Add(NULL, DEFAULT_PRIORITY, TITLE_ALPHA, NULL));
    expect_assert_failure(TR_Add(tr, DEFAULT_PRIORITY, NULL, NULL));
    expect_assert_failure(TR_Remove(NULL, 1));
    expect_assert_failure(TR_TaskExists(NULL, 1));
    expect_assert_failure(TR_GetTaskView(NULL, 1, &view));
    expect_assert_failure(TR_GetTaskView(tr, 1, NULL));
    expect_assert_failure_ret(TR_GetTopByPriority(NULL, 1));

    expect_assert_failure(TR_AddTag(NULL, 1, TAG_WORK));
    expect_assert_failure(TR_AddTag(tr, 1, NULL));
    expect_assert_failure(TR_AddTagArray(NULL, 1, tags));
    expect_assert_failure(TR_AddTagArray(tr, 1, NULL));
    expect_assert_failure(TR_RemoveTag(NULL, 1, TAG_WORK));
    expect_assert_failure(TR_RemoveTag(tr, 1, NULL));
    expect_assert_failure_ret(TR_FindByTag(NULL, TAG_WORK));
    expect_assert_failure_ret(TR_FindByTag(tr, NULL));

    expect_assert_failure(TR_GetTaskCount(NULL));
    expect_assert_failure(TR_GetTagCount(NULL));
    expect_assert_failure(TR_Delete(NULL));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test_setup_teardown(test_create_empty, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_without_tags, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_with_tags, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_duplicate_tags_rolls_back, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_task_detaches_tags, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_nonexistent_task, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_ids_not_reused_after_remove, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_get_top_by_priority, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_statuses, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_array_statuses, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_tag_statuses, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_find_by_tag, setup_repo, teardown_repo),
        cmocka_unit_test(test_delete_with_active_data),
        cmocka_unit_test_setup_teardown(test_null_arg_asserts, setup_repo, teardown_repo),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
