#include "task_storage.h"
#include "tag.h"
#include "task.h"

#include "util.h"

struct _task_storage_t
{
    GSequence *tasks;        // owns Task* instances
    GHashTable *task_by_id;  // maps task id to sequence iter
    guint next_task_id;
    tag_storage_t *tags;  // maps tags to ids bidirectionally
};

static gboolean task_storage_is_valid(const task_storage_t *storage)
{
    return (storage != NULL && storage->tasks != NULL && storage->task_by_id != NULL);
}

static gint compare_tasks(gconstpointer a, gconstpointer b, gpointer user_data)
{
    const task_t *task_a = (const task_t *)a;
    const task_t *task_b = (const task_t *)b;  // new task to insert

    // treat a new task with the same prio as a bigger one to keep tasks sorted in insertion order
    if (Task_GetPriority(task_a) >= Task_GetPriority(task_b)) {
        return -1;
    } else {
        return 1;
    }
}

/**
 *************************************************************************************************
 * @brief Add task to the tasks storage, bind id for quick access
 * @param ...
 * @retval Valid task_t pointer to the created task, NULL otherwise
 *************************************************************************************************
 **/
const guint *TaskStorage_Add(task_storage_t *storage, gint priority, const gchar *title)
{
    g_return_val_if_fail(task_storage_is_valid(storage), NULL);
    g_return_val_if_fail(string_is_valid(title), NULL);

    task_t *task = Task_New(storage->next_task_id, priority, title);
    GSequenceIter *it = g_sequence_insert_sorted(storage->tasks, task, compare_tasks, NULL);
    g_hash_table_insert(storage->task_by_id, GUINT_TO_POINTER(storage->next_task_id), it);
    storage->next_task_id++;
    return Task_GetID(task);
}

gboolean TaskStorage_Remove(task_storage_t *storage, guint id)
{
    g_return_val_if_fail(task_storage_is_valid(storage), FALSE);

    GSequenceIter *it = g_hash_table_lookup(storage->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return FALSE;
    }

    task_t *task = g_sequence_get(it);
    GPtrArray *task_tags = Task_GetTags(task);
    for (guint i = 0; i < task_tags->len; i++) {
        Tag_RemoveFromTask(storage->tags, id, g_ptr_array_index(task_tags, i));
    }
    g_hash_table_remove(storage->task_by_id, GUINT_TO_POINTER(id));
    g_sequence_remove(it);
    return TRUE;
}

static const task_t *get_task_by_id(const task_storage_t *storage, guint id)
{
    GSequenceIter *it = g_hash_table_lookup(storage->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return NULL;
    }
    return (task_t *)g_sequence_get(it);
}

gboolean TaskStorage_TaskExists(const task_storage_t *storage, guint id)
{
    return task_storage_is_valid(storage) && get_task_by_id(storage, id) != NULL;
}

const gchar *TaskStorage_TaskGetTitle(const task_storage_t *storage, guint id)
{
    return (task_storage_is_valid(storage)) ? Task_GetTitle(get_task_by_id(storage, id)) : NULL;
}

const gint *TaskStorage_TaskGetPriority(const task_storage_t *storage, guint id)
{
    return (task_storage_is_valid(storage)) ? Task_GetPriority(get_task_by_id(storage, id)) : NULL;
}

const GPtrArray *TaskStorage_TaskGetTags(const task_storage_t *storage, guint id)
{
    return (task_storage_is_valid(storage)) ? Task_GetTags(get_task_by_id(storage, id)) : NULL;
}

const gint64 *TaskStorage_TaskGetCreatedAt(const task_storage_t *storage, guint id)
{
    return task_storage_is_valid(storage) ? Task_GetCreatedAt(get_task_by_id(storage, id)) : NULL;
}

gboolean TaskStorage_AddTag(task_storage_t *storage, guint id, const gchar *tag_name)
{
    g_return_val_if_fail(task_storage_is_valid(storage), FALSE);

    const task_t *task = get_task_by_id(storage, id);
    if (!task) {
        return FALSE;
    }

    const tag_t *tag = Tag_AddToTask(storage->tags, id, tag_name);
    if (!tag) {
        return FALSE;
    }

    g_ptr_array_add(Task_GetTags(task), (gpointer)tag);
    return TRUE;
}

gboolean TaskStorage_RemoveTag(task_storage_t *storage, guint id, const gchar *tag_name)
{
    g_return_val_if_fail(task_storage_is_valid(storage), FALSE);

    const task_t *task = get_task_by_id(storage, id);
    if (!task) {
        return FALSE;
    }

    gpointer removed_tag = Tag_RemoveFromTask(storage->tags, id, tag_name);
    if (removed_tag == NULL) {
        return FALSE;
    }

    g_ptr_array_remove_fast(Task_GetTags(task), removed_tag);  // disrupts tag order (ok in our case)
    return TRUE;
}

/**
 *************************************************************************************************
 * @brief Return all valid task_t instances bind to tag_name as GPtrArray of const
 * @param ...
 * @retval Filled GPtrArray pointer, NULL otherwise
 * @note Function allows to automate memory management: g_autoptr(GPtrArray) ids = TaskStorage_FindByTag(...)
 *************************************************************************************************
 **/
GPtrArray *TaskStorage_FindByTag(task_storage_t *storage, const gchar *tag_name)
{
    g_return_val_if_fail(task_storage_is_valid(storage), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    return Tag_GetAllTasks(storage->tags, tag_name);
}

/**
 *************************************************************************************************
 * @brief Return N valid task_t instances by highest priority in insert order as GPtrArray of const
 * @param ...
 * @retval GPtrArray pointer, NULL otherwise
 * @note Function allows to automate memory management: g_autoptr(GPtrArray) ids = TaskStorage_GetTop(...)
 *************************************************************************************************
 **/
GPtrArray *TaskStorage_GetTop(const task_storage_t *storage, guint n)
{
    g_return_val_if_fail(task_storage_is_valid(storage), NULL);

    GPtrArray *tasks = g_ptr_array_sized_new(MIN(n, TaskStorage_GetTaskCount(storage)));
    GSequenceIter *task_it = g_sequence_get_begin_iter(storage->tasks);
    for (guint i = 0; i < n; i++) {
        if (!task_it || g_sequence_iter_is_end(task_it)) {
            break;
        }

        const task_t *task = g_sequence_get(task_it);
        if (!task) {
            break;
        }

        g_ptr_array_add(tasks, GUINT_TO_POINTER(*Task_GetID(task)));
        task_it = g_sequence_iter_next(task_it);
    }

    return tasks;
}

guint TaskStorage_GetTaskCount(const task_storage_t *storage)
{
    g_return_val_if_fail(task_storage_is_valid(storage), 0);
    return g_sequence_get_length(storage->tasks);
}

guint TaskStorage_GetTagCount(const task_storage_t *storage)
{
    g_return_val_if_fail(task_storage_is_valid(storage), 0);
    return Tag_GetCount(storage->tags);
}

task_storage_t *TaskStorage_Create(void)
{
    task_storage_t *tstorage = g_new0(task_storage_t, 1);
    tstorage->tasks = g_sequence_new(Task_Free);
    tstorage->task_by_id = g_hash_table_new(g_direct_hash, g_direct_equal);
    tstorage->tags = Tag_CreateStorage();

    return tstorage;
}

void TaskStorage_Delete(task_storage_t *storage)
{
    g_return_if_fail(task_storage_is_valid(storage));

    Tag_DeleteStorage(storage->tags);
    g_hash_table_destroy(storage->task_by_id);
    g_sequence_free(storage->tasks);
    g_free(storage);
}
