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

static gboolean tm_is_valid(const task_manager_t *tm) { return (tm != NULL && tm->task_repository != NULL && tm->run_queue != NULL); }

gboolean TM_AddTask(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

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
            if (!string_is_valid(g_ptr_array_index(tags, i))) {
                g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
                return FALSE;
            }
        }
    }

    guint task_id = 0;
    if (!TaskRepository_Add(tm->task_repository, priority, title, &task_id)) {
        if (task_id == G_MAXUINT) {
            g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "ID pool exhausted. New task cannot be created");
        } else {
            g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "Failed to create task due to internal error");
        }
        return FALSE;
    }

    if (tags) {
        for (guint i = 0; i < tags->len; i++) {
            if (!TaskRepository_AddTag(tm->task_repository, task_id, g_ptr_array_index(tags, i))) {
                g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag (%c%s) or other internal error occurred",
                    TAG_START_TOKEN, (gchar *)g_ptr_array_index(tags, i));
                TaskRepository_Remove(tm->task_repository, task_id);
                return FALSE;
            }
        }
    }

    return TRUE;
}

gboolean TM_DeleteTask(task_manager_t *tm, guint id, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!TaskRepository_Remove(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found or internal error occurred", id);
        return FALSE;
    }

    g_queue_remove(tm->run_queue, GUINT_TO_POINTER(id));
    return TRUE;
}

gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return FALSE;
    }

    if (!TaskRepository_TaskExists(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    if (!TaskRepository_AddTag(tm->task_repository, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Found duplicate tag: \"%c%s\"", TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return FALSE;
    }

    if (!TaskRepository_TaskExists(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    if (!TaskRepository_RemoveTag(tm->task_repository, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) has no tag \"%c%s\" attached", id, TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

GPtrArray *TM_FindByTag(task_manager_t *tm, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return NULL;
    }

    return TaskRepository_FindByTag(tm->task_repository, tag_name);
}

GPtrArray *TM_GetTopByPriority(task_manager_t *tm, guint n, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    return TaskRepository_GetTopByPriority(tm->task_repository, n);
}

gboolean TM_EnqueueTask(task_manager_t *tm, guint id, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!TaskRepository_TaskExists(tm->task_repository, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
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

GString *TM_RunTask(task_manager_t *tm, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    GString *run_out = g_string_new(NULL);
    if (!g_queue_is_empty(tm->run_queue)) {
        guint id_to_run = GPOINTER_TO_UINT(g_queue_pop_head(tm->run_queue));
        if (TaskRepository_TaskExists(tm->task_repository, id_to_run)) {
            g_string_append_printf(run_out, "Run task (%u) - \"%s\", with priority=(%d)\n", id_to_run,
                TaskRepository_TaskGetTitle(tm->task_repository, id_to_run),
                *TaskRepository_TaskGetPriority(tm->task_repository, id_to_run));
            TaskRepository_Remove(tm->task_repository, id_to_run);
        }
    }

    if (run_out->len == 0) {
        g_string_append_printf(run_out, "Run queue is empty\n");
    }

    return run_out;
}

gboolean TM_GetStats(task_manager_t *tm, tm_stats_t *out, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!out) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "tm_stats_t must not be NULL");
        return FALSE;
    }

    out->task_n = TaskRepository_GetTaskCount(tm->task_repository);
    out->unique_tags_n = TaskRepository_GetTagCount(tm->task_repository);
    out->queue_size = tm->run_queue->length;
    return TRUE;
}

const gchar *TM_TaskGetTitle(const task_manager_t *tm, guint id)
{
    return (tm_is_valid(tm)) ? TaskRepository_TaskGetTitle(tm->task_repository, id) : NULL;
}

const gint *TM_TaskGetPriority(const task_manager_t *tm, guint id)
{
    return (tm_is_valid(tm)) ? TaskRepository_TaskGetPriority(tm->task_repository, id) : NULL;
}

const GPtrArray *TM_TaskGetTags(const task_manager_t *tm, guint id)
{
    return (tm_is_valid(tm)) ? TaskRepository_TaskGetTags(tm->task_repository, id) : NULL;
}

const gint64 *TM_TaskGetCreatedAt(const task_manager_t *tm, guint id)
{
    return tm_is_valid(tm) ? TaskRepository_TaskGetCreatedAt(tm->task_repository, id) : NULL;
}

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error)
{
    if (min_task_priority >= max_task_priority) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "max_task_priority must be always bigger than min_task_priority");
        return NULL;
    }

    task_manager_t *tm = g_new0(task_manager_t, 1);
    tm->task_repository = TaskRepository_Create();
    tm->run_queue = g_queue_new();

    tm->min_task_priority = min_task_priority;
    tm->max_task_priority = max_task_priority;
    return tm;
}

void TM_Delete(task_manager_t *tm)
{
    g_return_if_fail(tm_is_valid(tm));

    TaskRepository_Delete(tm->task_repository);
    g_queue_free(tm->run_queue);
    g_free(tm);
}
