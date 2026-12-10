#include "task.h"
#include "util.h"

struct _task_t
{
    guint id;
    gchar *title;
    gint priority;
    GPtrArray *tags;    // non-owning tag name pointers
    gint64 created_at;  // g_get_monotonic_time()
};

task_t *TASK_New(guint id, gint priority, const gchar *title)
{
    g_assert_nonnull(title);

    task_t *t = g_new0(task_t, 1);
    t->id = id;
    t->title = g_strdup(title);
    t->priority = priority;
    t->tags = g_ptr_array_new();
    t->created_at = g_get_monotonic_time();
    return t;
}

void TASK_Free(gpointer data)
{
    task_t *t = (task_t *)data;
    if (!t) {
        return;
    }

    g_free(t->title);
    g_ptr_array_free(t->tags, TRUE);
    g_free(t);
}

void TASK_ForEachTag(const task_t *task, task_tag_cb cb, gpointer user_data)
{
    g_assert_nonnull(task);
    g_assert_nonnull(cb);

    for (guint i = 0; i < task->tags->len; i++) {
        cb(g_ptr_array_index(task->tags, i), user_data);
    }
}

void TASK_FillView(const task_t *task, task_view_t *view)
{
    g_assert_nonnull(task);
    g_assert_nonnull(view);

    view->title = task->title;
    view->priority = task->priority;
    view->tags = task->tags;
    view->created_at = task->created_at;
}

guint TASK_GetID(const task_t *task)
{
    g_assert_nonnull(task);
    return task->id;
}

void TASK_AddTag(task_t *task, gpointer tag)
{
    g_assert_nonnull(task);
    g_assert_nonnull(tag);

    g_ptr_array_add(task->tags, tag);
}

gboolean TASK_RemoveTag(task_t *task, gpointer tag)
{
    g_assert_nonnull(task);
    g_assert_nonnull(tag);

    return g_ptr_array_remove_fast(task->tags, tag);  // disrupts tag order (ok in our case)
}

gint TASK_Compare(gconstpointer a, gconstpointer b, gpointer user_data)
{
    g_assert_nonnull(a);
    g_assert_nonnull(b);

    const task_t *task_a = (const task_t *)a;
    const task_t *task_b = (const task_t *)b;

    if (task_a->priority > task_b->priority) {
        return -1;
    }
    if (task_a->priority < task_b->priority) {
        return 1;
    }

    if (task_a->created_at < task_b->created_at) {
        return -1;
    }
    if (task_a->created_at > task_b->created_at) {
        return 1;
    }

    return 0;
}
