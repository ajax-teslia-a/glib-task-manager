#include "task_db.h"
#include "util.h"

static gboolean task_db_is_valid(const task_db_t *db) { return (db != NULL && db->tasks != NULL && db->task_by_id != NULL); }

static gint compare_tasks(gconstpointer a, gconstpointer b, gpointer user_data)
{
    const task_t *task_a = (const task_t *)a;
    const task_t *task_b = (const task_t *)b;  // new task to insert

    // treat a new task with the same prio as a bigger one to keep tasks sorted in insertion order
    if (task_a->priority >= task_b->priority) {
        return -1;
    } else {
        return 1;
    }
}

/**
 *************************************************************************************************
 * @brief Add task to the tasks db, bind id for quick access
 * @param ...
 * @retval Valid task_t pointer to the created task, NULL otherwise
 *************************************************************************************************
 **/
const task_t *TaskDB_Add(task_db_t *db, gint priority, const gchar *title)
{
    g_return_val_if_fail(task_db_is_valid(db), NULL);
    g_return_val_if_fail(string_is_valid(title), NULL);

    task_t *task = Task_New(db->next_task_id, priority, title);
    GSequenceIter *it = g_sequence_insert_sorted(db->tasks, task, compare_tasks, NULL);
    g_hash_table_insert(db->task_by_id, GUINT_TO_POINTER(db->next_task_id), it);
    db->next_task_id++;
    return task;
}

gboolean TaskDB_Remove(task_db_t *db, guint id)
{
    g_return_val_if_fail(task_db_is_valid(db), FALSE);

    GSequenceIter *it = g_hash_table_lookup(db->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return FALSE;
    }

    Tag_RemoveAllFromTask(&db->tags, g_sequence_get(it));
    g_hash_table_remove(db->task_by_id, GUINT_TO_POINTER(id));
    g_sequence_remove(it);
    return TRUE;
}

const task_t *TaskDB_GetById(task_db_t *db, guint id)
{
    g_return_val_if_fail(task_db_is_valid(db), NULL);

    GSequenceIter *it = g_hash_table_lookup(db->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return NULL;
    }
    return (task_t *)g_sequence_get(it);
}

gboolean TaskDB_AddTag(task_db_t *db, guint id, const gchar *tag_name)
{
    g_return_val_if_fail(task_db_is_valid(db), FALSE);
    g_return_val_if_fail(string_is_valid(tag_name), FALSE);

    const task_t *task = TaskDB_GetById(db, id);
    if (!task) {
        return FALSE;
    }
    return Tag_AddToTask(&db->tags, task, tag_name);
}

gboolean TaskDB_RemoveTag(task_db_t *db, guint id, const gchar *tag_name)
{
    g_return_val_if_fail(task_db_is_valid(db), FALSE);
    g_return_val_if_fail(string_is_valid(tag_name), FALSE);

    const task_t *task = TaskDB_GetById(db, id);
    if (!task) {
        return FALSE;
    }
    return Tag_RemoveFromTask(&db->tags, task, tag_name);
}

/**
 *************************************************************************************************
 * @brief Return all valid task_t instances bind to tag_name as GPtrArray of const
 * @param ...
 * @retval Filled GPtrArray pointer, NULL otherwise
 * @note Function allows to automate memory management: g_autoptr(GPtrArray) ids = TaskDB_FindByTag(...)
 *************************************************************************************************
 **/
GPtrArray *TaskDB_FindByTag(task_db_t *db, const gchar *tag_name)
{
    g_return_val_if_fail(task_db_is_valid(db), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    g_autoptr(GPtrArray) ids = Tag_GetAllTasks(&db->tags, tag_name);
    if (!ids) {
        return NULL;
    }

    GPtrArray *tasks = g_ptr_array_sized_new(ids->len);
    for (guint i = 0; i < ids->len; i++) {
        const task_t *task = TaskDB_GetById(db, GPOINTER_TO_UINT(g_ptr_array_index(ids, i)));
        if (task) {
            g_ptr_array_add(tasks, (gpointer)task);
        }
    }

    return tasks;
}

/**
 *************************************************************************************************
 * @brief Return N valid task_t instances by highest priority in insert order as GPtrArray of const
 * @param ...
 * @retval GPtrArray pointer, NULL otherwise
 * @note Function allows to automate memory management: g_autoptr(GPtrArray) ids = TaskDB_GetTop(...)
 *************************************************************************************************
 **/
GPtrArray *TaskDB_GetTop(task_db_t *db, guint n)
{
    g_return_val_if_fail(task_db_is_valid(db), NULL);

    GPtrArray *tasks = g_ptr_array_sized_new(MIN(n, TaskDB_GetTaskCount(db)));
    GSequenceIter *task_it = g_sequence_get_begin_iter(db->tasks);
    for (guint i = 0; i < n; i++) {
        if (!task_it || g_sequence_iter_is_end(task_it)) {
            break;
        }

        const task_t *task = g_sequence_get(task_it);
        if (!task) {
            break;
        }

        g_ptr_array_add(tasks, (gpointer)task);
        task_it = g_sequence_iter_next(task_it);
    }

    return tasks;
}

guint TaskDB_GetTaskCount(const task_db_t *db)
{
    g_return_val_if_fail(task_db_is_valid(db), 0);
    return g_sequence_get_length(db->tasks);
}

guint TaskDB_GetTagCount(const task_db_t *db)
{
    g_return_val_if_fail(task_db_is_valid(db), 0);
    return Tag_GetCount(&db->tags);
}

task_db_t *TaskDB_Create(void)
{
    task_db_t *tdb = g_new0(task_db_t, 1);
    tdb->tasks = g_sequence_new(Task_Free);
    tdb->task_by_id = g_hash_table_new(g_direct_hash, g_direct_equal);
    Tag_IndexInit(&tdb->tags);

    return tdb;
}

void TaskDB_Delete(task_db_t *db)
{
    g_return_if_fail(task_db_is_valid(db));

    Tag_IndexDestroy(&db->tags);
    g_hash_table_destroy(db->task_by_id);
    g_sequence_free(db->tasks);
    g_free(db);
}
