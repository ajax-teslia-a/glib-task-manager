#include "tag.h"
#include "util.h"

struct _tag_storage_t
{
    // a tag_t* must be removed from tasks_by_tag BEFORE it is removed from tags_by_name
    GHashTable *tags_by_name;  // name (string) -> tag_t*; owns the tag_t
    GHashTable *tasks_by_tag;  // tag_t* -> set of task ids; owns the set
};

static gboolean tag_index_is_valid(const tag_storage_t *tag_storage)
{
    return (tag_storage != NULL && tag_storage->tags_by_name && tag_storage->tasks_by_tag != NULL);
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
 * @brief Free the tag. Callers must first drop it from tasks_by_tag.
 * @param ...
 * @retval g_hash_table_remove result
 *************************************************************************************************
 **/
static gboolean tag_delete(tag_storage_t *tag_storage, const gchar *name) { return g_hash_table_remove(tag_storage->tags_by_name, name); }

/**
 *************************************************************************************************
 * @brief Add tag to the task. Create tag if it does not exist.
 * @param ...
 * @retval Pointer to new valid tag, NULL otherwise
 *************************************************************************************************
 **/
const tag_t *Tag_AddToTask(tag_storage_t *tag_storage, guint task_id, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    tag_t *tag = tag_get_or_create(tag_storage, tag_name);

    gpointer task_id_ptr = GUINT_TO_POINTER(task_id);
    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (!task_set) {
        task_set = g_hash_table_new(g_direct_hash, g_direct_equal);
        g_hash_table_insert(tag_storage->tasks_by_tag, tag, task_set);
    }

    return g_hash_table_add(task_set, task_id_ptr) ? tag : NULL;
}

/**
 *************************************************************************************************
 * @brief Detaches tag from a task. Deletes tags with no bindings
 * @param ...
 * @retval Opaque pointer of deleted tag as a value (never dereference), NULL otherwise
 *************************************************************************************************
 **/
gpointer Tag_RemoveFromTask(tag_storage_t *tag_storage, guint task_id, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_storage), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    tag_t *tag = tag_get(tag_storage, tag_name);
    if (!tag) {
        return NULL;  // nothing to remove
    }

    GHashTable *task_set = g_hash_table_lookup(tag_storage->tasks_by_tag, tag);
    if (task_set) {
        g_hash_table_remove(task_set, GUINT_TO_POINTER(task_id));
        if (g_hash_table_size(task_set) == 0) {
            g_hash_table_remove(tag_storage->tasks_by_tag, tag);  // do not store detached tags
            tag_delete(tag_storage, tag_name);
        }
    }

    return (gpointer)tag;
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
    return ts;
}

void Tag_DeleteStorage(tag_storage_t *ts)
{
    g_return_if_fail(tag_index_is_valid(ts));

    g_hash_table_destroy(ts->tags_by_name);
    g_hash_table_destroy(ts->tasks_by_tag);

    g_free(ts);
}
