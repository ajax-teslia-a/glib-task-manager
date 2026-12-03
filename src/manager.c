#include "manager.h"
#include "util.h"

// clang-format off
G_DEFINE_QUARK(tm-error-quark, tm_error)
// clang-format on

struct _task_manager_t
{
    task_storage_t *task_storage;
    GQueue *run_queue;
    gint min_task_priority;
    gint max_task_priority;
};

static gboolean tm_is_valid(task_manager_t *tm) { return (tm != NULL && tm->task_storage != NULL && tm->run_queue != NULL); }

gboolean TM_HandleAddCmd(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error)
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

    const guint *task_id = TaskStorage_Add(tm->task_storage, priority, title);
    if (!task_id) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "Failed to create task due to internal error");
        return FALSE;
    }

    if (tags) {
        for (guint i = 0; i < tags->len; i++) {
            if (!TaskStorage_AddTag(tm->task_storage, *task_id, g_ptr_array_index(tags, i))) {
                g_set_error(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Found duplicate tag (%c%s) or other internal error occurred",
                    TAG_START_TOKEN, (gchar *)g_ptr_array_index(tags, i));
                TaskStorage_Remove(tm->task_storage, *task_id);
                return FALSE;
            }
        }
    }

    return TRUE;
}

gboolean TM_HandleDelCmd(task_manager_t *tm, guint id, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!TaskStorage_Remove(tm->task_storage, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found or internal error occurred", id);
        return FALSE;
    }

    g_queue_remove(tm->run_queue, GUINT_TO_POINTER(id));
    return TRUE;
}

gboolean TM_HandleTagCmd(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return FALSE;
    }

    if (!TaskStorage_TaskExists(tm->task_storage, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    if (!TaskStorage_AddTag(tm->task_storage, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Found duplicate tag: \"%c%s\"", TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

gboolean TM_HandleUntagCmd(task_manager_t *tm, guint id, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return FALSE;
    }

    if (!TaskStorage_TaskExists(tm->task_storage, id)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    if (!TaskStorage_RemoveTag(tm->task_storage, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) has no tag \"%c%s\" attached", id, TAG_START_TOKEN, tag_name);
        return FALSE;
    }

    return TRUE;
}

static void list_tasks(const task_storage_t *task_storage, GPtrArray *task_ids, GString *out)
{
    for (guint i = 0; i < task_ids->len; i++) {
        guint task_id = GPOINTER_TO_UINT(g_ptr_array_index(task_ids, i));
        g_autofree gchar *created_at_str = format_timestamp(*TaskStorage_TaskGetCreatedAt(task_storage, task_id));
        g_string_append_printf(out, "\t%u. (%u) - \"%s\", priority=(%d), created at=(%s)", i + 1, task_id,
            TaskStorage_TaskGetTitle(task_storage, task_id), *TaskStorage_TaskGetPriority(task_storage, task_id), created_at_str);

        const GPtrArray *task_tags = TaskStorage_TaskGetTags(task_storage, task_id);
        if (task_tags->len > 0) {
            g_string_append_printf(out, ", tags: ");
            for (guint j = 0; j < task_tags->len; j++) {
                g_string_append_printf(out, "%c%s ", TAG_START_TOKEN, (gchar *)g_ptr_array_index(task_tags, j));
            }
        }

        g_string_append_printf(out, "\n");
    }
}

/**
*************************************************************************************************
* @brief Creates GString listing all tasks with specific tag
* @param ...
* @retval Transfer full GString. Handle like: g_autoptr(GString) output = TM_HandleFindCmd(...);
*************************************************************************************************
**/
GString *TM_HandleFindCmd(task_manager_t *tm, const gchar *tag_name, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    if (!string_is_valid(tag_name)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Tag name must not be empty");
        return NULL;
    }

    GString *find_out = g_string_new(NULL);
    g_autoptr(GPtrArray) task_ids = TaskStorage_FindByTag(tm->task_storage, tag_name);
    if (!task_ids || task_ids->len == 0) {
        g_string_append_printf(find_out, "Not found any references to tag: %c%s\n", TAG_START_TOKEN, tag_name);
        return find_out;
    }

    g_string_append_printf(find_out, "Task list for tag (%c%s):\n", TAG_START_TOKEN, tag_name);
    list_tasks(tm->task_storage, task_ids, find_out);
    return find_out;
}

/**
*************************************************************************************************
* @brief Creates GString listing N tasks by highest priority in insert order
* @param ...
* @retval Transfer full GString. Handle like: g_autoptr(GString) output = TM_HandleTopCmd(...);
*************************************************************************************************
**/
GString *TM_HandleTopCmd(task_manager_t *tm, guint n, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    GString *top_out = g_string_new(NULL);
    g_autoptr(GPtrArray) task_ids = TaskStorage_GetTop(tm->task_storage, n);
    if (!task_ids || task_ids->len == 0) {
        g_string_append_printf(top_out, "Task list is empty\n");
        return top_out;
    }

    g_string_append_printf(top_out, "Top task list:\n");
    list_tasks(tm->task_storage, task_ids, top_out);
    return top_out;
}

gboolean TM_HandleEnqueueCmd(task_manager_t *tm, guint id, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!TaskStorage_TaskExists(tm->task_storage, id)) {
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

/**
*************************************************************************************************
* @brief Creates GString with task execution output
* @param ...
* @retval Transfer full GString. Handle like: g_autoptr(GString) output = TM_HandleRunCmd(...);
*************************************************************************************************
**/
GString *TM_HandleRunCmd(task_manager_t *tm, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return NULL;
    }

    GString *run_out = g_string_new(NULL);
    if (!g_queue_is_empty(tm->run_queue)) {
        guint id_to_run = GPOINTER_TO_UINT(g_queue_pop_head(tm->run_queue));
        if (TaskStorage_TaskExists(tm->task_storage, id_to_run)) {
            g_string_append_printf(run_out, "Run task (%u) - \"%s\", with priority=(%d)\n", id_to_run,
                TaskStorage_TaskGetTitle(tm->task_storage, id_to_run), *TaskStorage_TaskGetPriority(tm->task_storage, id_to_run));
            TaskStorage_Remove(tm->task_storage, id_to_run);
        }
    }

    if (run_out->len == 0) {
        g_string_append_printf(run_out, "Run queue is empty\n");
    }

    return run_out;
}

gboolean TM_HandleStatsCmd(task_manager_t *tm, tm_stats_t *out, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    if (!out) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "tm_stats_t must not be NULL");
        return FALSE;
    }

    out->task_n = TaskStorage_GetTaskCount(tm->task_storage);
    out->unique_tags_n = TaskStorage_GetTagCount(tm->task_storage);
    out->queue_size = tm->run_queue->length;
    return TRUE;
}

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error)
{
    if (min_task_priority >= max_task_priority) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "max_task_priority must be always bigger than min_task_priority");
        return NULL;
    }

    task_manager_t *tm = g_new0(task_manager_t, 1);
    tm->task_storage = TaskStorage_Create();
    tm->run_queue = g_queue_new();

    tm->min_task_priority = min_task_priority;
    tm->max_task_priority = max_task_priority;
    return tm;
}

void TM_Delete(task_manager_t *tm)
{
    g_return_if_fail(tm_is_valid(tm));

    TaskStorage_Delete(tm->task_storage);
    g_queue_free(tm->run_queue);
    g_free(tm);
}
