#include "manager.h"
#include "util.h"

// clang-format off
G_DEFINE_QUARK(tm-error-quark, tm_error)
// clang-format on

static gboolean tm_is_valid(task_manager_t *tm) { return (tm != NULL && tm->task_db != NULL && tm->run_queue != NULL); }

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

    const task_t *task = TaskDB_Add(tm->task_db, priority, title);
    if (!task) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INTERNAL, "Failed to create task due to internal error");
        return FALSE;
    }

    if (tags) {
        for (guint i = 0; i < tags->len; i++) {
            if (!TaskDB_AddTag(tm->task_db, task->id, g_ptr_array_index(tags, i))) {
                // Virtually unreachable
                g_set_error(error, TM_ERROR, TM_ERROR_INTERNAL, "Error occurred while processing task tag (%c%s)", TAG_START_TOKEN,
                    (gchar *)g_ptr_array_index(tags, i));
                TaskDB_Remove(tm->task_db, task->id);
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

    if (!TaskDB_Remove(tm->task_db, id)) {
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

    if (!TaskDB_AddTag(tm->task_db, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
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

    if (!TaskDB_RemoveTag(tm->task_db, id, tag_name)) {
        g_set_error(error, TM_ERROR, TM_ERROR_NOT_FOUND, "Task with id=(%u) not found", id);
        return FALSE;
    }

    return TRUE;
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
    g_autoptr(GPtrArray) tasks = TaskDB_FindByTag(tm->task_db, tag_name);
    if (!tasks || tasks->len == 0) {
        g_string_append_printf(find_out, "Not found any references to tag: %c%s\n", TAG_START_TOKEN, tag_name);
        return find_out;
    }

    g_string_append_printf(find_out, "Task list for tag (%c%s):\n", TAG_START_TOKEN, tag_name);
    for (guint i = 0; i < tasks->len; i++) {
        const task_t *task = g_ptr_array_index(tasks, i);
        g_autofree gchar *created_at_str = format_timestamp(task->created_at);
        g_string_append_printf(
            find_out, "\t%u. (%u) - \"%s\", priority=(%d), created at=(%s)", i + 1, task->id, task->title, task->priority, created_at_str);
        if (task->tags->len > 1) {
            g_string_append_printf(find_out, ", other tags: ");
            for (guint j = 0; j < task->tags->len; j++) {
                if (g_strcmp0(tag_name, g_ptr_array_index(task->tags, j)) != 0) {
                    g_string_append_printf(find_out, "%c%s ", TAG_START_TOKEN, (gchar *)g_ptr_array_index(task->tags, j));
                }
            }
        }

        g_string_append_printf(find_out, "\n");
    }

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
    g_autoptr(GPtrArray) tasks = TaskDB_GetTop(tm->task_db, n);
    if (!tasks || tasks->len == 0) {
        g_string_append_printf(top_out, "Task list is empty\n");
        return top_out;
    }

    g_string_append_printf(top_out, "Top task list:\n");
    for (guint i = 0; i < tasks->len; i++) {
        const task_t *task = g_ptr_array_index(tasks, i);
        g_autofree gchar *created_at_str = format_timestamp(task->created_at);
        g_string_append_printf(
            top_out, "\t%u. (%u) - \"%s\", priority=(%d), created at=(%s)", i + 1, task->id, task->title, task->priority, created_at_str);
        if (task->tags->len > 0) {
            g_string_append_printf(top_out, ", tags: ");
            for (guint j = 0; j < task->tags->len; j++) {
                g_string_append_printf(top_out, "%c%s ", TAG_START_TOKEN, (gchar *)g_ptr_array_index(task->tags, j));
            }
        }

        g_string_append_printf(top_out, "\n");
    }

    return top_out;
}

gboolean TM_HandleEnqueueCmd(task_manager_t *tm, guint id, GError **error)
{
    if (!tm_is_valid(tm)) {
        g_set_error_literal(error, TM_ERROR, TM_ERROR_INVALID_ARG, "Invalid task_manager_t instance");
        return FALSE;
    }

    const task_t *task = TaskDB_GetById(tm->task_db, id);
    if (!task) {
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
        const task_t *task = TaskDB_GetById(tm->task_db, id_to_run);
        if (task) {
            g_string_append_printf(run_out, "Run task (%u) - \"%s\", with priority=(%d)\n", task->id, task->title, task->priority);
            TaskDB_Remove(tm->task_db, id_to_run);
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

    out->task_n = TaskDB_GetTaskCount(tm->task_db);
    out->unique_tags_n = TaskDB_GetTagCount(tm->task_db);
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
    tm->task_db = TaskDB_Create();
    tm->run_queue = g_queue_new();

    tm->min_task_priority = min_task_priority;
    tm->max_task_priority = max_task_priority;
    return tm;
}

void TM_Delete(task_manager_t *tm)
{
    g_return_if_fail(tm_is_valid(tm));

    TaskDB_Delete(tm->task_db);
    g_queue_free(tm->run_queue);
    g_free(tm);
}
