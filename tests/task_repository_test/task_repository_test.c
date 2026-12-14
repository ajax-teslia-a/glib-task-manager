/*
 * task_repository_test.c
 *
 * Tests for the task_repository module (src/task_repository.c).
 *
 * Tests:
 *  - test_create_empty:                                fresh repo has 0 tasks/tags and empty query results
 *  - test_add_without_tags:                            TR_Add creates tasks with distinct valid IDs and populates views
 *  - test_add_with_tags:                               TR_Add attaches tags and indexes them in tag_repository
 *  - test_add_duplicate_tags_rolls_back:               TR_Add with duplicate tags rolls back task and partial tags
 *  - test_remove_task_detaches_tags:                   TR_Remove deletes task, prunes exclusive tags, keeps shared tags
 *  - test_remove_unknown_task_returns_false:           TR_Remove returns FALSE for invalid or unknown IDs
 *  - test_remove_already_deleted_task_returns_false:   TR_Remove returns FALSE on a second removal of the same ID
 *  - test_ids_not_reused_after_remove:                 removing a task does not recycle its ID for subsequent adds
 *  - test_get_top_zero_returns_empty:                  TR_GetTopByPriority(tr, 0) returns an empty array
 *  - test_get_top_limits_to_n:                         TR_GetTopByPriority caps output length at n
 *  - test_get_top_orders_by_priority_and_age:          TR_GetTopByPriority orders by priority desc, created_at asc
 *  - test_add_tag_returns_ok:                          TR_AddTag attaches a new tag and returns TR_STATUS_OK
 *  - test_add_tag_duplicate_returns_already_attached:  TR_AddTag returns TR_STATUS_TAG_ALREADY_ATTACHED on duplicate
 *  - test_add_tag_unknown_task_returns_not_found:      TR_AddTag returns TR_STATUS_TASK_NOT_FOUND for unknown ID
 *  - test_add_tag_array_attaches_all:                  TR_AddTagArray attaches all tags and returns TR_STATUS_OK
 *  - test_add_tag_array_duplicate_returns_status:      TR_AddTagArray returns TR_STATUS_TAG_ALREADY_ATTACHED on duplicate
 *  - test_add_tag_array_unknown_task_returns_status:   TR_AddTagArray returns TR_STATUS_TASK_NOT_FOUND for unknown ID
 *  - test_remove_tag_unknown_task_returns_not_found:   TR_RemoveTag returns TR_STATUS_TASK_NOT_FOUND for unknown ID
 *  - test_remove_tag_not_attached_returns_status:      TR_RemoveTag returns TR_STATUS_TAG_NOT_ATTACHED for missing tag
 *  - test_remove_shared_tag_keeps_tag_for_other_task:  TR_RemoveTag keeps tag alive while another task still holds it
 *  - test_remove_last_tag_prunes_tag:                  TR_RemoveTag prunes tag when detached from its last task
 *  - test_find_by_tag:                                 TR_FindByTag returns matching task IDs or NULL for unknown tags
 *  - test_delete_with_active_data:                     TR_Delete cleanly frees populated repo (valgrind-checked)
 *  - test_null_arg_asserts:                            all TR_* functions trigger g_assert_nonnull abort on NULL arguments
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
    task_view_t view = {0};

    guint task_count = TR_GetTaskCount(tr);
    guint tag_count = TR_GetTagCount(tr);
    gboolean exists = TR_TaskExists(tr, 1);
    gboolean has_view = TR_GetTaskView(tr, 1, &view);
    g_autoptr(GPtrArray) top = TR_GetTopByPriority(tr, 5);
    g_autoptr(GPtrArray) found = TR_FindByTag(tr, TAG_WORK);

    assert_int_equal(task_count, 0);
    assert_int_equal(tag_count, 0);
    assert_false(exists);
    assert_false(has_view);
    assert_non_null(top);
    assert_int_equal(top->len, 0);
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

    gboolean removed = TR_Remove(tr, id1);

    assert_true(removed);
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

static void test_remove_unknown_task_returns_false(void **state)
{
    task_repository_t *tr = *state;
    TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    gboolean removed_invalid = TR_Remove(tr, INVALID_TASK_ID);
    gboolean removed_unknown = TR_Remove(tr, UNKNOWN_TASK_ID);

    assert_false(removed_invalid);
    assert_false(removed_unknown);
    assert_int_equal(TR_GetTaskCount(tr), 1);
}

static void test_remove_already_deleted_task_returns_false(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    TR_Remove(tr, id);

    gboolean removed_again = TR_Remove(tr, id);

    assert_false(removed_again);
    assert_int_equal(TR_GetTaskCount(tr), 0);
}

static void test_ids_not_reused_after_remove(void **state)
{
    task_repository_t *tr = *state;
    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    TR_Remove(tr, id1);

    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, NULL);

    assert_true(id2 > id1);
    assert_false(TR_TaskExists(tr, id1));
    assert_true(TR_TaskExists(tr, id2));
}

static void test_get_top_zero_returns_empty(void **state)
{
    task_repository_t *tr = *state;
    TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    g_autoptr(GPtrArray) top = TR_GetTopByPriority(tr, 0);

    assert_non_null(top);
    assert_int_equal(top->len, 0);
}

static void test_get_top_limits_to_n(void **state)
{
    task_repository_t *tr = *state;
    TR_Add(tr, LOW_PRIORITY, TITLE_ALPHA, NULL);
    guint id_mid = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, NULL);
    guint id_high = TR_Add(tr, HIGH_PRIORITY, TITLE_GAMMA, NULL);

    g_autoptr(GPtrArray) top = TR_GetTopByPriority(tr, 2);

    assert_int_equal(top->len, 2);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top, 0)), id_high);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top, 1)), id_mid);
}

static void test_get_top_orders_by_priority_and_age(void **state)
{
    task_repository_t *tr = *state;
    guint id_low = TR_Add(tr, LOW_PRIORITY, TITLE_ALPHA, NULL);
    guint id_mid_older = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, NULL);
    task_view_t view = {0};
    TR_GetTaskView(tr, id_mid_older, &view);
    test_wait_next_tick(view.created_at);
    guint id_mid_newer = TR_Add(tr, DEFAULT_PRIORITY, TITLE_GAMMA, NULL);
    guint id_high = TR_Add(tr, HIGH_PRIORITY, "highest", NULL);

    g_autoptr(GPtrArray) top_all = TR_GetTopByPriority(tr, 100);

    assert_int_equal(top_all->len, 4);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 0)), id_high);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 1)), id_mid_older);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 2)), id_mid_newer);
    assert_int_equal(GPOINTER_TO_UINT(g_ptr_array_index(top_all, 3)), id_low);
}

static void test_add_tag_returns_ok(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    tr_status_t status = TR_AddTag(tr, id, TAG_WORK);

    assert_int_equal(status, TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 1);
}

static void test_add_tag_duplicate_returns_already_attached(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    TR_AddTag(tr, id, TAG_WORK);

    tr_status_t status = TR_AddTag(tr, id, TAG_WORK);

    assert_int_equal(status, TR_STATUS_TAG_ALREADY_ATTACHED);
    assert_int_equal(TR_GetTagCount(tr), 1);
}

static void test_add_tag_unknown_task_returns_not_found(void **state)
{
    task_repository_t *tr = *state;

    tr_status_t status = TR_AddTag(tr, UNKNOWN_TASK_ID, TAG_HOME);

    assert_int_equal(status, TR_STATUS_TASK_NOT_FOUND);
    assert_int_equal(TR_GetTagCount(tr), 0);
}

static void test_add_tag_array_attaches_all(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);

    tr_status_t status = TR_AddTagArray(tr, id, tags);

    assert_int_equal(status, TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 2);
}

static void test_add_tag_array_duplicate_returns_status(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);
    TR_AddTagArray(tr, id, tags);

    tr_status_t status = TR_AddTagArray(tr, id, tags);

    assert_int_equal(status, TR_STATUS_TAG_ALREADY_ATTACHED);
}

static void test_add_tag_array_unknown_task_returns_status(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);

    tr_status_t status = TR_AddTagArray(tr, UNKNOWN_TASK_ID, tags);

    assert_int_equal(status, TR_STATUS_TASK_NOT_FOUND);
}

static void test_remove_tag_unknown_task_returns_not_found(void **state)
{
    task_repository_t *tr = *state;

    tr_status_t status = TR_RemoveTag(tr, UNKNOWN_TASK_ID, TAG_WORK);

    assert_int_equal(status, TR_STATUS_TASK_NOT_FOUND);
}

static void test_remove_tag_not_attached_returns_status(void **state)
{
    task_repository_t *tr = *state;
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, NULL);

    tr_status_t status = TR_RemoveTag(tr, id, TAG_UNKNOWN);

    assert_int_equal(status, TR_STATUS_TAG_NOT_ATTACHED);
}

static void test_remove_shared_tag_keeps_tag_for_other_task(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) shared = make_tag_array(TAG_WORK, NULL);
    guint id1 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, shared);
    guint id2 = TR_Add(tr, DEFAULT_PRIORITY, TITLE_BETA, shared);

    tr_status_t status = TR_RemoveTag(tr, id1, TAG_WORK);

    assert_int_equal(status, TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 1);
    g_autoptr(GPtrArray) found = TR_FindByTag(tr, TAG_WORK);
    assert_non_null(found);
    assert_int_equal(found->len, 1);
    assert_true(test_ptr_array_contains_id(found, id2));
}

static void test_remove_last_tag_prunes_tag(void **state)
{
    task_repository_t *tr = *state;
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, NULL);
    guint id = TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags);

    tr_status_t status = TR_RemoveTag(tr, id, TAG_WORK);

    assert_int_equal(status, TR_STATUS_OK);
    assert_int_equal(TR_GetTagCount(tr), 0);
    task_view_t view = {0};
    assert_true(TR_GetTaskView(tr, id, &view));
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
    g_autoptr(GPtrArray) missing = TR_FindByTag(tr, TAG_UNKNOWN);

    assert_non_null(work_tasks);
    assert_int_equal(work_tasks->len, 2);
    assert_true(test_ptr_array_contains_id(work_tasks, id1));
    assert_true(test_ptr_array_contains_id(work_tasks, id2));
    assert_null(missing);
}

static void test_delete_with_active_data(void **state)
{
    task_repository_t *tr = TR_Create();
    g_autoptr(GPtrArray) tags = make_tag_array(TAG_WORK, TAG_HOME, NULL);
    TR_Add(tr, DEFAULT_PRIORITY, TITLE_ALPHA, tags);
    TR_Add(tr, HIGH_PRIORITY, TITLE_BETA, tags);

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
        cmocka_unit_test_setup_teardown(test_remove_unknown_task_returns_false, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_already_deleted_task_returns_false, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_ids_not_reused_after_remove, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_get_top_zero_returns_empty, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_get_top_limits_to_n, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_get_top_orders_by_priority_and_age, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_returns_ok, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_duplicate_returns_already_attached, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_unknown_task_returns_not_found, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_array_attaches_all, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_array_duplicate_returns_status, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_add_tag_array_unknown_task_returns_status, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_tag_unknown_task_returns_not_found, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_tag_not_attached_returns_status, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_shared_tag_keeps_tag_for_other_task, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_remove_last_tag_prunes_tag, setup_repo, teardown_repo),
        cmocka_unit_test_setup_teardown(test_find_by_tag, setup_repo, teardown_repo),
        cmocka_unit_test(test_delete_with_active_data),
        cmocka_unit_test_setup_teardown(test_null_arg_asserts, setup_repo, teardown_repo),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
