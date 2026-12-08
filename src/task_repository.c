#include "task_repository.h"
#include "tag_repository.h"
#include "task.h"

#include "util.h"

struct _task_repository_t
{
    GSequence *tasks;        // owns task_t* instances
    GHashTable *task_by_id;  // maps task id to sequence iter
    guint next_task_id;      // id cannot be 0, valid range is [1 ... G_MAXUINT]
    tag_repository_t *tags;  // maps tags to ids
};

guint TR_Add(task_repository_t *task_repo, gint priority, const gchar *title)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(title);

    // in order to deal with G_MAXUINT id pool limitation we could increase id pool to 2^64 (G_MAXUINT64)
    // or reuse id pool with task_by_id validation which is O(n)
    if (task_repo->next_task_id == INVALID_TASK_ID) {  // catch overflow
        return INVALID_TASK_ID;
    }

    task_t *task = TASK_New(task_repo->next_task_id, priority, title);

    // Task_Compare sorts tasks with the same priority by created_at as well
    GSequenceIter *it = g_sequence_insert_sorted(task_repo->tasks, task, TASK_Compare, NULL);
    g_hash_table_insert(task_repo->task_by_id, GUINT_TO_POINTER(task_repo->next_task_id), it);
    task_repo->next_task_id++;
    return TASK_GetID(task);
}

gboolean TR_Remove(task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);

    GSequenceIter *it = g_hash_table_lookup(task_repo->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return FALSE;
    }

    task_t *task = g_sequence_get(it);
    GPtrArray *task_tags = TASK_GetTags(task);
    for (guint i = 0; i < task_tags->len; i++) {
        TAGR_RemoveFromTask(task_repo->tags, id, g_ptr_array_index(task_tags, i));
    }
    g_hash_table_remove(task_repo->task_by_id, GUINT_TO_POINTER(id));
    g_sequence_remove(it);
    return TRUE;
}

static const task_t *get_task_by_id(const task_repository_t *task_repo, guint id)
{
    GSequenceIter *it = g_hash_table_lookup(task_repo->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return NULL;
    }
    return (task_t *)g_sequence_get(it);
}

gboolean TR_TaskExists(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return get_task_by_id(task_repo, id) != NULL;
}

const gchar *TR_TaskGetTitle(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return TASK_GetTitle(get_task_by_id(task_repo, id));
}

gint TR_TaskGetPriority(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return TASK_GetPriority(get_task_by_id(task_repo, id));
}

const GPtrArray *TR_TaskGetTags(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return TASK_GetTags(get_task_by_id(task_repo, id));
}

gint64 TR_TaskGetCreatedAt(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return TASK_GetCreatedAt(get_task_by_id(task_repo, id));
}

GPtrArray *TR_GetTopByPriority(const task_repository_t *task_repo, guint n)
{
    g_assert_nonnull(task_repo);

    GPtrArray *tasks = g_ptr_array_sized_new(MIN(n, TR_GetTaskCount(task_repo)));
    GSequenceIter *task_it = g_sequence_get_begin_iter(task_repo->tasks);
    for (guint i = 0; i < n; i++) {
        if (!task_it || g_sequence_iter_is_end(task_it)) {
            break;
        }

        const task_t *task = g_sequence_get(task_it);
        if (!task) {
            break;
        }

        g_ptr_array_add(tasks, GUINT_TO_POINTER(TASK_GetID(task)));
        task_it = g_sequence_iter_next(task_it);
    }

    return tasks;
}

gboolean TR_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    const task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return FALSE;
    }

    const tag_t *tag = TAGR_AddToTask(task_repo->tags, id, tag_name);
    if (!tag) {
        return FALSE;
    }

    TASK_AddTag(task, (gpointer)tag);
    return TRUE;
}

gboolean TR_AddTagArray(task_repository_t *task_repo, guint id, GPtrArray *tags)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tags);

    for (guint i = 0; i < tags->len; i++) {
        if (!TR_AddTag(task_repo, id, g_ptr_array_index(tags, i))) {
            TR_Remove(task_repo, id);
            return FALSE;
        }
    }

    return TRUE;
}

gboolean TR_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    const task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return FALSE;
    }

    guintptr removed_tag = TAGR_RemoveFromTask(task_repo->tags, id, tag_name);
    if (!removed_tag) {
        return FALSE;
    }

    return TASK_RemoveTag(task, (gpointer)removed_tag);
}

GPtrArray *TR_FindByTag(task_repository_t *task_repo, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    return TAGR_GetAllTasks(task_repo->tags, tag_name);
}

guint TR_GetTaskCount(const task_repository_t *task_repo)
{
    g_assert_nonnull(task_repo);
    return g_sequence_get_length(task_repo->tasks);
}

guint TR_GetTagCount(const task_repository_t *task_repo)
{
    g_assert_nonnull(task_repo);
    return TAGR_GetCount(task_repo->tags);
}

task_repository_t *TR_Create(void)
{
    task_repository_t *task_repo = g_new0(task_repository_t, 1);
    task_repo->tasks = g_sequence_new(TASK_Free);
    task_repo->task_by_id = g_hash_table_new(g_direct_hash, g_direct_equal);
    task_repo->next_task_id = 1;
    task_repo->tags = TAGR_Create();

    return task_repo;
}

void TR_Delete(task_repository_t *task_repo)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(task_repo->tasks);
    g_assert_nonnull(task_repo->task_by_id);

    TAGR_Delete(task_repo->tags);
    g_hash_table_destroy(task_repo->task_by_id);
    g_sequence_free(task_repo->tasks);
    g_free(task_repo);
}
