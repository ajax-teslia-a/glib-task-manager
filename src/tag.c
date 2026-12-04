#include "tag.h"
#include "util.h"

struct _tag_repository_t
{
    // a tag_t* must be removed from tasks_by_tag BEFORE it is removed from tags_by_name
    GHashTable *tags_by_name;  // name (string) -> tag_t*; owns the tag_t
    GHashTable *tasks_by_tag;  // tag_t* -> set of task ids; owns the set
};

static gboolean tag_index_is_valid(const tag_repository_t *tag_repo)
{
    return (tag_repo != NULL && tag_repo->tags_by_name && tag_repo->tasks_by_tag != NULL);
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

static tag_t *tag_get(tag_repository_t *tag_repo, const gchar *name) { return g_hash_table_lookup(tag_repo->tags_by_name, name); }

static tag_t *tag_get_or_create(tag_repository_t *tag_repo, const gchar *name)
{
    tag_t *tag = tag_get(tag_repo, name);
    if (!tag) {
        tag = tag_new(name);
        g_hash_table_add(tag_repo->tags_by_name, tag);
    }
    return tag;
}

static gboolean tag_delete(tag_repository_t *tag_repo, const gchar *name) { return g_hash_table_remove(tag_repo->tags_by_name, name); }

const tag_t *Tag_AddToTask(tag_repository_t *tag_repo, guint task_id, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_repo), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    tag_t *tag = tag_get_or_create(tag_repo, tag_name);

    gpointer task_id_ptr = GUINT_TO_POINTER(task_id);
    GHashTable *task_set = g_hash_table_lookup(tag_repo->tasks_by_tag, tag);
    if (!task_set) {
        task_set = g_hash_table_new(g_direct_hash, g_direct_equal);
        g_hash_table_insert(tag_repo->tasks_by_tag, tag, task_set);
    }

    return g_hash_table_add(task_set, task_id_ptr) ? tag : NULL;
}

gpointer Tag_RemoveFromTask(tag_repository_t *tag_repo, guint task_id, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_repo), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    tag_t *tag = tag_get(tag_repo, tag_name);
    if (!tag) {
        return NULL;  // nothing to remove
    }

    GHashTable *task_set = g_hash_table_lookup(tag_repo->tasks_by_tag, tag);
    if (task_set) {
        g_hash_table_remove(task_set, GUINT_TO_POINTER(task_id));
        if (g_hash_table_size(task_set) == 0) {
            g_hash_table_remove(tag_repo->tasks_by_tag, tag);  // do not store detached tags
            tag_delete(tag_repo, tag_name);
        }
    }

    return (gpointer)tag;
}

GPtrArray *Tag_GetAllTasks(tag_repository_t *tag_repo, const gchar *tag_name)
{
    g_return_val_if_fail(tag_index_is_valid(tag_repo), NULL);
    g_return_val_if_fail(string_is_valid(tag_name), NULL);

    const tag_t *tag = g_hash_table_lookup(tag_repo->tags_by_name, tag_name);
    if (!tag) {
        return NULL;
    }

    GHashTable *task_set = g_hash_table_lookup(tag_repo->tasks_by_tag, tag);
    if (!task_set || g_hash_table_size(task_set) == 0) {
        return NULL;
    }

    return g_hash_table_get_values_as_ptr_array(task_set);
}

guint Tag_GetCount(const tag_repository_t *tag_repo)
{
    g_return_val_if_fail(tag_index_is_valid(tag_repo), 0);
    return g_hash_table_size(tag_repo->tags_by_name);
}

tag_repository_t *Tag_CreateRepository(void)
{
    tag_repository_t *tag_repo = g_new0(tag_repository_t, 1);

    tag_repo->tags_by_name = g_hash_table_new_full(g_str_hash, g_str_equal, NULL, tag_free);
    tag_repo->tasks_by_tag = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, (GDestroyNotify)g_hash_table_destroy);
    return tag_repo;
}

void Tag_DeleteRepository(tag_repository_t *ts)
{
    g_return_if_fail(tag_index_is_valid(ts));

    g_hash_table_destroy(ts->tags_by_name);
    g_hash_table_destroy(ts->tasks_by_tag);

    g_free(ts);
}
