#include "task_repository.h"
#include "tag_repository.h"
#include "task.h"

#include "util.h"

struct _task_repository_t
{
    GSequence *tasks;        // owns task_t* instances
    GHashTable *task_by_id;  // maps task id to sequence iter
    guint next_task_id;
    tag_repository_t *tags;  // maps tags to ids
};

static gboolean task_repository_is_valid(const task_repository_t *task_repo)
{
    return (task_repo != NULL && task_repo->tasks != NULL && task_repo->task_by_id != NULL);
}

guint TaskRepository_Add(task_repository_t *task_repo, gint priority, const gchar *title)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(title);

    // in order to deal with G_MAXUINT id pool limitation we could increase id pool to 2^64 (G_MAXUINT64)
    // or reuse id pool with task_by_id validation which is O(n)
    if (task_repo->next_task_id == 0) {  // catch overflow
        return 0;
    }

    task_t *task = Task_New(task_repo->next_task_id, priority, title);

    // Task_Compare sorts tasks with the same priority by created_at as well
    GSequenceIter *it = g_sequence_insert_sorted(task_repo->tasks, task, Task_Compare, NULL);
    g_hash_table_insert(task_repo->task_by_id, GUINT_TO_POINTER(task_repo->next_task_id), it);
    task_repo->next_task_id++;
    return Task_GetID(task);
}

gboolean TaskRepository_Remove(task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);

    GSequenceIter *it = g_hash_table_lookup(task_repo->task_by_id, GUINT_TO_POINTER(id));
    if (!it) {
        return FALSE;
    }

    task_t *task = g_sequence_get(it);
    GPtrArray *task_tags = Task_GetTags(task);
    for (guint i = 0; i < task_tags->len; i++) {
        Tag_RemoveFromTask(task_repo->tags, id, g_ptr_array_index(task_tags, i));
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

gboolean TaskRepository_TaskExists(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return get_task_by_id(task_repo, id) != NULL;
}

const gchar *TaskRepository_TaskGetTitle(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return Task_GetTitle(get_task_by_id(task_repo, id));
}

gint TaskRepository_TaskGetPriority(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return Task_GetPriority(get_task_by_id(task_repo, id));
}

const GPtrArray *TaskRepository_TaskGetTags(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return Task_GetTags(get_task_by_id(task_repo, id));
}

gint64 TaskRepository_TaskGetCreatedAt(const task_repository_t *task_repo, guint id)
{
    g_assert_nonnull(task_repo);
    return Task_GetCreatedAt(get_task_by_id(task_repo, id));
}

GPtrArray *TaskRepository_GetTopByPriority(const task_repository_t *task_repo, guint n)
{
    g_assert_nonnull(task_repo);

    GPtrArray *tasks = g_ptr_array_sized_new(MIN(n, TaskRepository_GetTaskCount(task_repo)));
    GSequenceIter *task_it = g_sequence_get_begin_iter(task_repo->tasks);
    for (guint i = 0; i < n; i++) {
        if (!task_it || g_sequence_iter_is_end(task_it)) {
            break;
        }

        const task_t *task = g_sequence_get(task_it);
        if (!task) {
            break;
        }

        g_ptr_array_add(tasks, GUINT_TO_POINTER(Task_GetID(task)));
        task_it = g_sequence_iter_next(task_it);
    }

    return tasks;
}

gboolean TaskRepository_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);

    const task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return FALSE;
    }

    const tag_t *tag = Tag_AddToTask(task_repo->tags, id, tag_name);
    if (!tag) {
        return FALSE;
    }

    Task_AddTag(task, (gpointer)tag);
    return TRUE;
}

gboolean TaskRepository_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);

    const task_t *task = get_task_by_id(task_repo, id);
    if (!task) {
        return FALSE;
    }

    guintptr removed_tag = Tag_RemoveFromTask(task_repo->tags, id, tag_name);
    if (!removed_tag) {
        return FALSE;
    }

    return Task_RemoveTag(task, (gpointer)removed_tag);
}

GPtrArray *TaskRepository_FindByTag(task_repository_t *task_repo, const gchar *tag_name)
{
    g_assert_nonnull(task_repo);
    g_assert_nonnull(tag_name);

    return Tag_GetAllTasks(task_repo->tags, tag_name);
}

guint TaskRepository_GetTaskCount(const task_repository_t *task_repo)
{
    g_assert_nonnull(task_repo);
    return g_sequence_get_length(task_repo->tasks);
}

guint TaskRepository_GetTagCount(const task_repository_t *task_repo)
{
    g_assert_nonnull(task_repo);
    return Tag_GetCount(task_repo->tags);
}

task_repository_t *TaskRepository_Create(void)
{
    task_repository_t *task_repo = g_new0(task_repository_t, 1);
    task_repo->tasks = g_sequence_new(Task_Free);
    task_repo->task_by_id = g_hash_table_new(g_direct_hash, g_direct_equal);
    task_repo->next_task_id = 1;  // id cannot be 0
    task_repo->tags = Tag_CreateRepository();

    return task_repo;
}

void TaskRepository_Delete(task_repository_t *task_repo)
{
    g_return_if_fail(task_repository_is_valid(task_repo));

    Tag_DeleteRepository(task_repo->tags);
    g_hash_table_destroy(task_repo->task_by_id);
    g_sequence_free(task_repo->tasks);
    g_free(task_repo);
}
