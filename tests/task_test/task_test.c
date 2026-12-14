/*
 * task_test.c
 *
 * Tests for the task module (src/task.c).
 *
 * Tests:
 *  - test_new_fields:                  TASK_New stores id, priority, title and starts with no tags
 *  - test_new_copies_title:            the title is copied, later changes of the source do not affect the task
 *  - test_created_at_monotonic:        a later task never has an earlier creation time
 *  - test_add_tag:                     TASK_AddTag appends borrowed pointers in order
 *  - test_tags_are_borrowed:           TASK_Free does not free the tag pointers
 *  - test_for_each_tag_empty:          TASK_ForEachTag does not invoke callback when task has no tags
 *  - test_for_each_tag:                TASK_ForEachTag visits every attached tag in order and passes user_data
 *  - test_remove_tag:                  TASK_RemoveTag detaches an attached tag and keeps others
 *  - test_remove_last_tag:             TASK_RemoveTag leaves an empty tag list when removing the only tag
 *  - test_remove_tag_empty:            TASK_RemoveTag returns FALSE on a task with no tags
 *  - test_remove_tag_multiple:         TASK_RemoveTag preserves remaining tags across fast-remove
 *  - test_remove_missing_tag:          TASK_RemoveTag returns FALSE for a tag that is not attached
 *  - test_compare_priority:            higher priority sorts first
 *  - test_compare_negative_priorities: negative, zero, and positive priorities sort correctly
 *  - test_compare_same_priority:       equal priority sorts by creation time (older first)
 *  - test_compare_equal:               comparing a task to itself returns 0
 *  - test_compare_antisymmetric:       swapping the arguments flips the sign
 *  - test_free_null:                   TASK_Free(NULL) is a no-op
 *  - test_null_arg_asserts:            NULL task/title/view/cb/tag arguments trigger g_assert_nonnull abort
 */

#include "task.h"
#include "test_helpers.h"

#define DEFAULT_TASK_ID (1U)
#define DEFAULT_TASK_PRIORITY (1)
#define DEFAULT_TASK_TITLE "test_task"

#define TAG_WORK "work"
#define TAG_HOME "home"
#define TAG_URGENT "urgent"

static void task_cleanup(task_t *t) { TASK_Free(t); }
G_DEFINE_AUTOPTR_CLEANUP_FUNC(task_t, task_cleanup)

static int setup_task(void **state)
{
    task_t *t = TASK_New(DEFAULT_TASK_ID, DEFAULT_TASK_PRIORITY, DEFAULT_TASK_TITLE);
    if (!t) {
        return -1;
    }
    *state = t;
    return 0;
}

static int teardown_task(void **state)
{
    TASK_Free(*state);
    *state = NULL;
    return 0;
}

static void collect_tag_cb(gconstpointer tag, gpointer user_data)
{
    GPtrArray *collected = user_data;
    g_ptr_array_add(collected, (gpointer)tag);
}

static void test_new_fields(void **state)
{
    const guint expected_id = 7;
    const gint expected_priority = 3;
    const gchar *expected_title = "write report";

    g_autoptr(task_t) t = TASK_New(expected_id, expected_priority, expected_title);

    assert_non_null(t);
    assert_int_equal(TASK_GetID(t), expected_id);
    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_int_equal(view.priority, expected_priority);
    assert_string_equal(view.title, expected_title);
    assert_non_null(view.tags);
    assert_int_equal(view.tags->len, 0);
    assert_true(view.created_at >= 0);
}

static void test_new_copies_title(void **state)
{
    const gchar *orig_title = "original";
    g_autofree gchar *title = g_strdup(orig_title);
    g_autoptr(task_t) t = TASK_New(DEFAULT_TASK_ID, DEFAULT_TASK_PRIORITY, title);

    title[0] = 'X';

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_ptr_not_equal(view.title, title);
    assert_string_equal(view.title, orig_title);
}

static void test_created_at_monotonic(void **state)
{
    g_autoptr(task_t) a = TASK_New(1, DEFAULT_TASK_PRIORITY, "a");
    g_autoptr(task_t) b = TASK_New(2, DEFAULT_TASK_PRIORITY, "b");

    task_view_t view_a = {0};
    task_view_t view_b = {0};
    TASK_FillView(a, &view_a);
    TASK_FillView(b, &view_b);

    assert_true(view_b.created_at >= view_a.created_at);
}

static void test_add_tag(void **state)
{
    task_t *t = *state;
    g_autofree gchar *work = g_strdup(TAG_WORK);
    g_autofree gchar *home = g_strdup(TAG_HOME);

    TASK_AddTag(t, work);
    TASK_AddTag(t, home);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_int_equal(view.tags->len, 2);
    assert_ptr_equal(g_ptr_array_index(view.tags, 0), work);
    assert_ptr_equal(g_ptr_array_index(view.tags, 1), home);
}

static void test_tags_are_borrowed(void **state)
{
    task_t *t = TASK_New(DEFAULT_TASK_ID, DEFAULT_TASK_PRIORITY, DEFAULT_TASK_TITLE);
    g_autofree gchar *tag = g_strdup(TAG_WORK);
    TASK_AddTag(t, tag);

    TASK_Free(t);

    // the tag must still be valid (valgrind would flag a free by the task)
    assert_string_equal(tag, TAG_WORK);
}

static void test_for_each_tag_empty(void **state)
{
    task_t *t = *state;
    g_autoptr(GPtrArray) collected = g_ptr_array_new();

    TASK_ForEachTag(t, collect_tag_cb, collected);

    assert_int_equal(collected->len, 0);
}

static void test_for_each_tag(void **state)
{
    task_t *t = *state;
    g_autofree gchar *work = g_strdup(TAG_WORK);
    g_autofree gchar *home = g_strdup(TAG_HOME);
    g_autofree gchar *urgent = g_strdup(TAG_URGENT);
    TASK_AddTag(t, work);
    TASK_AddTag(t, home);
    TASK_AddTag(t, urgent);
    g_autoptr(GPtrArray) collected = g_ptr_array_new();

    TASK_ForEachTag(t, collect_tag_cb, collected);

    assert_int_equal(collected->len, 3);
    assert_ptr_equal(g_ptr_array_index(collected, 0), work);
    assert_ptr_equal(g_ptr_array_index(collected, 1), home);
    assert_ptr_equal(g_ptr_array_index(collected, 2), urgent);
}

static void test_remove_tag(void **state)
{
    task_t *t = *state;
    g_autofree gchar *work = g_strdup(TAG_WORK);
    g_autofree gchar *home = g_strdup(TAG_HOME);
    TASK_AddTag(t, work);
    TASK_AddTag(t, home);

    gboolean removed = TASK_RemoveTag(t, work);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_true(removed);
    assert_int_equal(view.tags->len, 1);
    assert_ptr_equal(g_ptr_array_index(view.tags, 0), home);
}

static void test_remove_last_tag(void **state)
{
    task_t *t = *state;
    g_autofree gchar *work = g_strdup(TAG_WORK);
    TASK_AddTag(t, work);

    gboolean removed = TASK_RemoveTag(t, work);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_true(removed);
    assert_int_equal(view.tags->len, 0);
}

static void test_remove_tag_empty(void **state)
{
    task_t *t = *state;
    g_autofree gchar *tag = g_strdup(TAG_WORK);

    gboolean removed = TASK_RemoveTag(t, tag);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_false(removed);
    assert_int_equal(view.tags->len, 0);
}

static void test_remove_tag_multiple(void **state)
{
    task_t *t = *state;
    g_autofree gchar *work = g_strdup(TAG_WORK);
    g_autofree gchar *home = g_strdup(TAG_HOME);
    g_autofree gchar *urgent = g_strdup(TAG_URGENT);
    TASK_AddTag(t, work);
    TASK_AddTag(t, home);
    TASK_AddTag(t, urgent);

    gboolean removed = TASK_RemoveTag(t, work);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_true(removed);
    assert_int_equal(view.tags->len, 2);
    assert_true(g_ptr_array_find((GPtrArray *)view.tags, home, NULL));
    assert_true(g_ptr_array_find((GPtrArray *)view.tags, urgent, NULL));
    assert_false(g_ptr_array_find((GPtrArray *)view.tags, work, NULL));
}

static void test_remove_missing_tag(void **state)
{
    task_t *t = *state;
    g_autofree gchar *attached = g_strdup(TAG_WORK);
    // same text, different pointer: tags are compared by pointer.
    g_autofree gchar *other = g_strdup(TAG_WORK);
    TASK_AddTag(t, attached);

    gboolean removed = TASK_RemoveTag(t, other);

    task_view_t view = {0};
    TASK_FillView(t, &view);
    assert_false(removed);
    assert_int_equal(view.tags->len, 1);
}

static void test_compare_priority(void **state)
{
    g_autoptr(task_t) low = TASK_New(1, 2, "low");
    g_autoptr(task_t) high = TASK_New(2, 9, "high");

    gint high_vs_low = TASK_Compare(high, low, NULL);
    gint low_vs_high = TASK_Compare(low, high, NULL);

    assert_true(high_vs_low < 0);
    assert_true(low_vs_high > 0);
}

static void test_compare_negative_priorities(void **state)
{
    g_autoptr(task_t) neg_low = TASK_New(1, -10, "neg_low");
    g_autoptr(task_t) neg_high = TASK_New(2, -1, "neg_high");
    g_autoptr(task_t) zero = TASK_New(3, 0, "zero");
    g_autoptr(task_t) pos = TASK_New(4, 2, "pos");

    gint pos_vs_zero = TASK_Compare(pos, zero, NULL);
    gint zero_vs_neg_high = TASK_Compare(zero, neg_high, NULL);
    gint neg_high_vs_neg_low = TASK_Compare(neg_high, neg_low, NULL);

    assert_true(pos_vs_zero < 0);
    assert_true(zero_vs_neg_high < 0);
    assert_true(neg_high_vs_neg_low < 0);
}

static void test_compare_same_priority(void **state)
{
    const gint same_priority = 5;
    g_autoptr(task_t) first = TASK_New(1, same_priority, "first");
    task_view_t view_first = {0};
    TASK_FillView(first, &view_first);
    test_wait_next_tick(view_first.created_at);
    g_autoptr(task_t) second = TASK_New(2, same_priority, "second");

    gint first_vs_second = TASK_Compare(first, second, NULL);
    gint second_vs_first = TASK_Compare(second, first, NULL);

    assert_true(first_vs_second < 0);
    assert_true(second_vs_first > 0);
}

static void test_compare_equal(void **state)
{
    task_t *a = *state;

    gint cmp = TASK_Compare(a, a, NULL);

    assert_int_equal(cmp, 0);
}

static void test_compare_antisymmetric(void **state)
{
    const gint low_priority = 4;
    const gint high_priority = 6;
    g_autoptr(task_t) a = TASK_New(1, low_priority, "a");
    task_view_t view_a = {0};
    TASK_FillView(a, &view_a);
    test_wait_next_tick(view_a.created_at);

    g_autoptr(task_t) b = TASK_New(2, high_priority, "b");
    task_view_t view_b = {0};
    TASK_FillView(b, &view_b);
    test_wait_next_tick(view_b.created_at);

    g_autoptr(task_t) c = TASK_New(3, high_priority, "c");

    task_t *all[] = {a, b, c};
    for (gsize i = 0; i < G_N_ELEMENTS(all); i++) {
        for (gsize j = 0; j < G_N_ELEMENTS(all); j++) {
            if (i == j) {
                continue;
            }
            gint ij = TASK_Compare(all[i], all[j], NULL);
            gint ji = TASK_Compare(all[j], all[i], NULL);
            assert_true((ij < 0 && ji > 0) || (ij > 0 && ji < 0));
        }
    }

    // expected order: b (high, older), c (high, newer), a (low).
    assert_true(TASK_Compare(b, c, NULL) < 0);
    assert_true(TASK_Compare(c, a, NULL) < 0);
}

static void test_free_null(void **state) { TASK_Free(NULL); }

static void test_null_arg_asserts(void **state)
{
    task_t *t = *state;
    g_autofree gchar *tag = g_strdup(TAG_WORK);
    task_view_t view = {0};

    expect_assert_failure_ret(TASK_New(DEFAULT_TASK_ID, DEFAULT_TASK_PRIORITY, NULL));
    expect_assert_failure(TASK_GetID(NULL));
    expect_assert_failure(TASK_FillView(NULL, &view));
    expect_assert_failure(TASK_FillView(t, NULL));
    expect_assert_failure(TASK_ForEachTag(NULL, collect_tag_cb, NULL));
    expect_assert_failure(TASK_ForEachTag(t, NULL, NULL));

    expect_assert_failure(TASK_AddTag(NULL, tag));
    expect_assert_failure(TASK_AddTag(t, NULL));
    expect_assert_failure(TASK_RemoveTag(NULL, tag));
    expect_assert_failure(TASK_RemoveTag(t, NULL));

    expect_assert_failure(TASK_Compare(NULL, t, NULL));
    expect_assert_failure(TASK_Compare(t, NULL, NULL));
}

int main(void)
{
    const struct CMUnitTest tests[] = {
        cmocka_unit_test(test_new_fields),
        cmocka_unit_test(test_new_copies_title),
        cmocka_unit_test(test_created_at_monotonic),
        cmocka_unit_test_setup_teardown(test_add_tag, setup_task, teardown_task),
        cmocka_unit_test(test_tags_are_borrowed),
        cmocka_unit_test_setup_teardown(test_for_each_tag_empty, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_for_each_tag, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_remove_tag, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_remove_last_tag, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_remove_tag_empty, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_remove_tag_multiple, setup_task, teardown_task),
        cmocka_unit_test_setup_teardown(test_remove_missing_tag, setup_task, teardown_task),
        cmocka_unit_test(test_compare_priority),
        cmocka_unit_test(test_compare_negative_priorities),
        cmocka_unit_test(test_compare_same_priority),
        cmocka_unit_test_setup_teardown(test_compare_equal, setup_task, teardown_task),
        cmocka_unit_test(test_compare_antisymmetric),
        cmocka_unit_test(test_free_null),
        cmocka_unit_test_setup_teardown(test_null_arg_asserts, setup_task, teardown_task),
    };
    return cmocka_run_group_tests(tests, NULL, NULL);
}
