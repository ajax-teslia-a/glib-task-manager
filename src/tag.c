#include "tag.h"
#include "util.h"

typedef gchar tag_t;

struct _tag_storage_t
{
    // a tag_t* must be removed from tasks_by_tag and tags_by_task BEFORE it is removed from tags_by_name
    GHashTable *tags_by_name;  // name (string) -> tag_t*; owns the tag_t
    GHashTable *tasks_by_tag;  // tag_t* -> set of task ids; owns the set
    GHashTable *tags_by_task;  // task id -> set of tag_t*; owns the set
};

static gboolean tag_index_is_valid(const tag_storage_t *tag_storage)
{
    return (tag_storage != NULL && tag_storage->tags_by_name && tag_storage->tags_by_task != NULL && tag_storage->tasks_by_tag != NULL);
}

static gboolean tag_is_valid(const tag_t *tag) { return (tag != NULL && string_is_valid(tag) == TRUE); }

static tag_t *tag_new(const gchar *name) { return g_strdup(name); }

static void tag_free(gpointer data)
{
    tag_t *t = (tag_t *)data;
    if (!t) {
        return;
    }

    g_free(t);
}

static tag_t *tag_get(tag_storage_t *tag_storage, const gchar *name) { return g_hash_table_lookup(tag_storage->tags_by_name, name); }

static tag_t *tag_get_or_create(tag_storage_t *tag_storage, const gchar *name)
{
    tag_t *tag = tag_get(tag_storage, name);
    if (!tag) {
        tag = tag_new(name);
        g_hash_table_add(tag_storage->tags_by_name, tag);
    }
    return tag;
}

/**
 *************************************************************************************************
 * @brief Free the tag. Callers must first drop it from tasks_by_tag and tags_by_task.
 * @param ...
 * @retval g_hash_table_remove result
 *************************************************************************************************
 **/
static gboolean tag_delete(tag_storage_t *tag_storage, const gchar *name) { return g_hash_table_remove(tag_storage->tags_by_name, name); }

/**
 *************************************************************************************************
 * @brief Add tag to the task and update tags array. Create tag if it does not exist.
 * @param ...
 * @retval TRUE if tag was successfully attached, FALSE otherwise
 *************************************************************************************************
 **/
gboolean Tag_AddToTask(tag_storage_t *tag_storage, const task_t *task, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), FALSE);
    g_return_val_if_fail(Task_IsValid(task), FALSE);
    g_return_val_if_fail(string_is_valid(tag_name), FALSE);

    tag_t *tag = tag_get_or_create(tag_storage, tag_name);

    gpointer task_id_ptr = GUINT_TO_POINTER(*Task_GetID(task));
    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (!task_set) {
        task_set = g_hash_table_new(g_direct_hash, g_direct_equal);
        g_hash_table_insert(tag_storage->tasks_by_tag, tag, task_set);
    }
    g_hash_table_add(task_set, task_id_ptr);

    GHashTable *tag_set = g_hash_table_lookup(tag_storage->tags_by_task, task_id_ptr);
    if (!tag_set) {
        tag_set = g_hash_table_new(g_direct_hash, g_direct_equal);
        g_hash_table_insert(tag_storage->tags_by_task, task_id_ptr, tag_set);
    }

    if (g_hash_table_add(tag_set, tag) == TRUE) {  // ignore duplicates
        g_ptr_array_add(Task_GetTags(task), tag);
    }

    return TRUE;
}

/**
 *************************************************************************************************
 * @brief Detaches tag from a task. Deletes tags with no bindings
 * @param ...
 * @retval TRUE if tag was removed or does not exist, FALSE otherwise
 *************************************************************************************************
 **/
gboolean Tag_RemoveFromTask(tag_storage_t *tag_storage, const task_t *task, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), FALSE);
    g_return_val_if_fail(Task_IsValid(task), FALSE);
    g_return_val_if_fail(string_is_valid(tag_name), FALSE);

    tag_t *tag = tag_get(tag_storage, tag_name);
    if (!tag) {
        return TRUE;  // nothing to remove
    }

    g_ptr_array_remove_fast(Task_GetTags(task), tag);  // disrupts tag order (ok in our case)

    gpointer task_id_ptr = GUINT_TO_POINTER(*Task_GetID(task));
    GHashTable *tag_set = g_hash_table_lookup(tag_storage->tags_by_task, task_id_ptr);
    if (tag_set) {
        g_hash_table_remove(tag_set, tag);
        if (g_hash_table_size(tag_set) == 0) {
            g_hash_table_remove(tag_storage->tags_by_task, task_id_ptr);
        }
    }

    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (task_set) {
        g_hash_table_remove(task_set, task_id_ptr);
        if (g_hash_table_size(task_set) == 0) {
            g_hash_table_remove(tag_storage->tasks_by_tag, tag);  // do not store detached tags
            tag_delete(tag_storage, tag_name);
        }
    }

    return TRUE;
}

typedef struct
{
    gpointer task_id_ptr;
    tag_storage_t *tag_storage;
} task_to_tag_binding;

static void task_remove_tag_bindings(gpointer data, gpointer user_data)
{
    const task_to_tag_binding *binding = user_data;
    tag_storage_t *tag_storage = binding->tag_storage;
    tag_t *tag = tag_get(tag_storage, (gchar *)data);
    if (!tag) {
        return;
    }

    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (task_set) {
        g_hash_table_remove(task_set, GUINT_TO_POINTER(binding->task_id_ptr));
        if (g_hash_table_size(task_set) == 0) {
            g_hash_table_remove(tag_storage->tasks_by_tag, tag);  // do not store detached tags
            tag_delete(tag_storage, tag);
        }
    }
}

/**
 *************************************************************************************************
 * @brief Detaches all tags from a task. Deletes tags with no bindings
 * @param ...
 * @retval TRUE if tags were removed or do not exist, FALSE otherwise
 *************************************************************************************************
 **/
gboolean Tag_RemoveAllFromTask(tag_storage_t *tag_storage, const task_t *task)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), FALSE);
    g_return_val_if_fail(Task_IsValid(task), FALSE);

    gpointer task_id_ptr = GUINT_TO_POINTER(*Task_GetID(task));
    g_hash_table_remove(tag_storage->tags_by_task, task_id_ptr);

    task_to_tag_binding binding = {
        .task_id_ptr = task_id_ptr,
        .tag_storage = tag_storage,
    };

    GPtrArray *task_tags = Task_GetTags(task);
    g_ptr_array_foreach(task_tags, task_remove_tag_bindings, &binding);
    g_ptr_array_set_size(task_tags, 0);

    return TRUE;
}

/**
 *************************************************************************************************
 * @brief Return all task_id bind to tag_name as GPtrArray
 * @param ...
 * @retval Filled GPtrArray pointer, NULL otherwise
 * @note Function allows to automate memory management: g_autoptr(GPtrArray) ids = Tag_GetAllTasks(...)
 *************************************************************************************************
 **/
GPtrArray *Tag_GetAllTasks(tag_storage_t *tag_storage, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    const tag_t *tag = g_hash_table_lookup(tag_storage->tags_by_name, tag_name);
    if (!tag) {
        return NULL;
    }

    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (!task_set || g_hash_table_size(task_set) == 0) {
        return NULL;
    }

    return g_hash_table_get_values_as_ptr_array(task_set);
}

guint Tag_GetCount(const tag_storage_t *tag_storage)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), 0);
    return g_hash_table_size(tag_storage->tags_by_name);
}

tag_storage_t *Tag_CreateStorage(void)
{
    tag_storage_t *ts = g_new0(tag_storage_t, 1);

    ts->tags_by_name = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, tag_free);
    ts->tasks_by_tag = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)g_hash_table_destroy);
    ts->tags_by_task = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)g_hash_table_destroy);
    return ts;
}

void Tag_DeleteStorage(tag_storage_t *ts)
{
    g_return_if_fail(tag_index_is_valid(ts));

    g_hash_table_destroy(ts->tags_by_name);
    g_hash_table_destroy(ts->tasks_by_tag);
    g_hash_table_destroy(ts->tags_by_task);

    g_free(ts);
}
