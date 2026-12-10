#include "task_manager.h"
#include "task_repository.h"
#include "util.h"

// clang-format off
G_DEFINE_QUARK(tm-error-quark, tm_error)
// clang-format on

struct _task_manager_t
{
    task_repository_t *task_repository;
    GQueue *run_queue;
    gint min_task_priority;
    gint max_task_priority;
};

static gboolean validate_tag(const gchar *tag_name, GError **error)
{
    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return FALSE;
    }

    return TRUE;
}

static gboolean validate_tags_array(const GPtrArray *tags, GError **error)
{
    g_autoptr(GHashTable) tag_set = g_hash_table_new(g_str_hash, g_str_equal);
    for (guint i = 0; i < tags->len; i++) {
        const gchar *tag = g_ptr_array_index(tags, i);
        if (!validate_tag(tag, error)) {
            return FALSE;
        }

        if (!g_hash_table_add(tag_set, (gpointer)tag)) {
            g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag in list: \"%s\"", tag);
            return FALSE;
        }
    }

    return TRUE;
}

static gboolean validate_priority(task_manager_t *tm, gint priority, GError **error)
{
    if (priority < tm->min_task_priority || priority > tm->max_task_priority) {
        g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Priority must be between %d and %d, got %d", tm->min_task_priority,
            tm->max_task_priority, priority);
        return FALSE;
    }

    return TRUE;
}

static gboolean validate_title(const gchar *title, GError **error)
{
    if (!string_is_valid(title)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Title must not be empty");
        return FALSE;
    }

    return TRUE;
}

gboolean TM_AddTask(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_priority(tm, priority, error) || !validate_title(title, error)) {
        return FALSE;
    }

    guint task_id = 0;
    if (tags) {
        if (!validate_tags_array(tags, error)) {
            return FALSE;
        }

        task_id = TR_AddWithTags(tm->task_repository, priority, title, tags);
    } else {
        task_id = TR_Add(tm->task_repository, priority, title);
    }

    if (task_id == INVALID_TASK_ID) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "ID pool exhausted. New task cannot be created");
        return FALSE;
    }

    return TRUE;
}

gboolean TM_DeleteTask(task_manager_t *tm, guint id, GError **error)
{
    g_assert_nonnull(tm);

    if (!TR_Remove(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found or internal error occurred", id);
        return FALSE;
    }

    g_queue_remove(tm->run_queue, GUINT_TO_POINTER(id));
    return TRUE;
}

static gboolean set_task_not_found(guint id, GError **error)
{
    g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found", id);
    return FALSE;
}

gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    switch (TR_AddTag(tm->task_repository, id, tag_name)) {
        case TR_STATUS_OK:
            return TRUE;
        case TR_STATUS_TASK_NOT_FOUND:
            return set_task_not_found(id, error);
        case TR_STATUS_TAG_ALREADY_ATTACHED:
            g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag: \"%s\"", tag_name);
            return FALSE;
        default:
            g_assert_not_reached();
    }
}

gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    switch (TR_RemoveTag(tm->task_repository, id, tag_name)) {
        case TR_STATUS_OK:
            return TRUE;
        case TR_STATUS_TASK_NOT_FOUND:
            return set_task_not_found(id, error);
        case TR_STATUS_TAG_NOT_ATTACHED:
            g_set_error(error, TM_ERROR, TM_ERROR_TAG_NOT_FOUND, "Task with id=(%u) has no tag \"%s\" attached", id, tag_name);
            return FALSE;
        default:
            g_assert_not_reached();
    }
}

GPtrArray *TM_FindByTag(const task_manager_t *tm, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return NULL;
    }

    return TR_FindByTag(tm->task_repository, tag_name);
}

GPtrArray *TM_GetTopByPriority(const task_manager_t *tm, guint n)
{
    g_assert_nonnull(tm);
    return TR_GetTopByPriority(tm->task_repository, n);
}

gboolean TM_EnqueueTask(task_manager_t *tm, guint id, GError **error)
{
    g_assert_nonnull(tm);

    if (!TR_TaskExists(tm->task_repository, id)) {
        return set_task_not_found(id, error);
    }

    // requeue
    GList *it = g_queue_find(tm->run_queue, GUINT_TO_POINTER(id));
    if (it) {
        g_queue_delete_link(tm->run_queue, it);
    }

    g_queue_push_tail(tm->run_queue, GUINT_TO_POINTER(id));
    return TRUE;
}

gboolean TM_RunTask(task_manager_t *tm, tm_run_result_t *result, GError **error)
{
    g_assert_nonnull(tm);
    g_assert_nonnull(result);

    if (g_queue_is_empty(tm->run_queue)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_RUN_QUEUE_EMPTY, "Run queue is empty");
        return FALSE;
    }

    guint id_to_run = GPOINTER_TO_UINT(g_queue_pop_head(tm->run_queue));
    task_view_t view;
    if (!TM_GetTaskView(tm, id_to_run, &view, error)) {
        return FALSE;
    }

    result->id = id_to_run;
    result->title = g_strdup(view.title);
    result->priority = view.priority;
    TR_Remove(tm->task_repository, id_to_run);
    return TRUE;
}

gboolean TM_GetStats(const task_manager_t *tm, tm_stats_t *out)
{
    g_assert_nonnull(tm);
    g_assert_nonnull(out);

    out->task_n = TR_GetTaskCount(tm->task_repository);
    out->unique_tags_n = TR_GetTagCount(tm->task_repository);
    out->queue_size = tm->run_queue->length;
    return TRUE;
}

gboolean TM_GetTaskView(const task_manager_t *tm, guint id, task_view_t *view, GError **error)
{
    g_assert_nonnull(tm);
    g_assert_nonnull(view);

    if (!TR_GetTaskView(tm->task_repository, id, view)) {
        g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    return TRUE;
}

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error)
{
    if (min_task_priority >= max_task_priority) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "max_task_priority must be always bigger than min_task_priority");
        return NULL;
    }

    task_manager_t *tm = g_new0(task_manager_t, 1);
    tm->task_repository = TR_Create();
    tm->run_queue = g_queue_new();

    tm->min_task_priority = min_task_priority;
    tm->max_task_priority = max_task_priority;
    return tm;
}

void TM_Delete(task_manager_t *tm)
{
    g_assert_nonnull(tm);

    TR_Delete(tm->task_repository);
    g_queue_free(tm->run_queue);
    g_free(tm);
}
