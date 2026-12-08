#include "task_manager.h"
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

gboolean TM_AddTask(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error)
{
    g_assert_nonnull(tm);

    if (priority < tm->min_task_priority || priority > tm->max_task_priority) {
        g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Priority must be between %d and %d, got %d", tm->min_task_priority,
            tm->max_task_priority, priority);
        return FALSE;
    }

    if (!string_is_valid(title)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Title must not be empty");
        return FALSE;
    }

    if (tags) {  // optional
        for (guint i = 0; i < tags->len; i++) {
            if (!validate_tag(g_ptr_array_index(tags, i), error)) {
                return FALSE;
            }
        }
    }

    guint task_id = TR_Add(tm->task_repository, priority, title);
    if (task_id == INVALID_TASK_ID) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "ID pool exhausted. New task cannot be created");
        return FALSE;
    }

    if (tags && !TR_AddTagArray(tm->task_repository, task_id, tags)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag in list or other internal error occurred");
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

static gboolean check_task_exist(task_manager_t *tm, guint id, GError **error)
{
    if (!TR_TaskExists(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    return TRUE;
}

gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    if (!check_task_exist(tm, id, error)) {
        return FALSE;
    }

    if (!TR_AddTag(tm->task_repository, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag: \"%c%s\"", TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return FALSE;
    }

    if (!check_task_exist(tm, id, error)) {
        return FALSE;
    }

    if (!TR_RemoveTag(tm->task_repository, id, tag_name)) {
        g_set_error(
            error, TM_ERROR, TM_ERROR_TASK_NOT_FOUND, "Task with id=(%u) has no tag \"%c%s\" attached", id, TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

GPtrArray *TM_FindByTag(task_manager_t *tm, const gchar *tag_name, GError **error)
{
    g_assert_nonnull(tm);

    if (!validate_tag(tag_name, error)) {
        return NULL;
    }

    return TR_FindByTag(tm->task_repository, tag_name);
}

GPtrArray *TM_GetTopByPriority(task_manager_t *tm, guint n)
{
    g_assert_nonnull(tm);
    return TR_GetTopByPriority(tm->task_repository, n);
}

gboolean TM_EnqueueTask(task_manager_t *tm, guint id, GError **error)
{
    g_assert_nonnull(tm);

    if (!check_task_exist(tm, id, error)) {
        return FALSE;
    }

    // requeue
    GList *it = g_queue_find(tm->run_queue, GUINT_TO_POINTER(id));
    if (it) {
        g_queue_delete_link(tm->run_queue, it);
    }

    g_queue_push_tail(tm->run_queue, GUINT_TO_POINTER(id));
    return TRUE;
}

GString *TM_RunTask(task_manager_t *tm)
{
    g_assert_nonnull(tm);

    GString *run_out = g_string_new(NULL);
    if (!g_queue_is_empty(tm->run_queue)) {
        guint id_to_run = GPOINTER_TO_UINT(g_queue_pop_head(tm->run_queue));
        if (TR_TaskExists(tm->task_repository, id_to_run)) {
            g_string_append_printf(run_out, "Run task (%u) - \"%s\", with priority=(%d)\n", id_to_run,
                TR_TaskGetTitle(tm->task_repository, id_to_run), TR_TaskGetPriority(tm->task_repository, id_to_run));
            TR_Remove(tm->task_repository, id_to_run);
        }
    }

    if (run_out->len == 0) {
        g_string_append(run_out, "Run queue is empty\n");
    }

    return run_out;
}

gboolean TM_GetStats(task_manager_t *tm, tm_stats_t *out)
{
    g_assert_nonnull(tm);
    g_assert_nonnull(out);

    out->task_n = TR_GetTaskCount(tm->task_repository);
    out->unique_tags_n = TR_GetTagCount(tm->task_repository);
    out->queue_size = tm->run_queue->length;
    return TRUE;
}

const gchar *TM_TaskGetTitle(const task_manager_t *tm, guint id)
{
    g_assert_nonnull(tm);
    return TR_TaskGetTitle(tm->task_repository, id);
}

gint TM_TaskGetPriority(const task_manager_t *tm, guint id)
{
    g_assert_nonnull(tm);
    return TR_TaskGetPriority(tm->task_repository, id);
}

const GPtrArray *TM_TaskGetTags(const task_manager_t *tm, guint id)
{
    g_assert_nonnull(tm);
    return TR_TaskGetTags(tm->task_repository, id);
}

gint64 TM_TaskGetCreatedAt(const task_manager_t *tm, guint id)
{
    g_assert_nonnull(tm);
    return TR_TaskGetCreatedAt(tm->task_repository, id);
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
