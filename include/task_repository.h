#pragma once
#include <glib.h>

typedef struct _task_repository_t task_repository_t;

gboolean TaskRepository_Add(task_repository_t *task_repo, gint priority, const gchar *title, guint *out_task_id);
gboolean TaskRepository_Remove(task_repository_t *task_repo, guint id);

gboolean TaskRepository_TaskExists(const task_repository_t *task_repo, guint id);
const gchar *TaskRepository_TaskGetTitle(const task_repository_t *task_repo, guint id);
const gint *TaskRepository_TaskGetPriority(const task_repository_t *task_repo, guint id);
const GPtrArray *TaskRepository_TaskGetTags(const task_repository_t *task_repo, guint id);
const gint64 *TaskRepository_TaskGetCreatedAt(const task_repository_t *task_repo, guint id);
GPtrArray *TaskRepository_GetTopByPriority(const task_repository_t *task_repo, guint n) G_GNUC_WARN_UNUSED_RESULT;

gboolean TaskRepository_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
gboolean TaskRepository_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
GPtrArray *TaskRepository_FindByTag(task_repository_t *task_repo, const gchar *tag_name) G_GNUC_WARN_UNUSED_RESULT;

guint TaskRepository_GetTagCount(const task_repository_t *task_repo);
guint TaskRepository_GetTaskCount(const task_repository_t *task_repo);

task_repository_t *TaskRepository_Create(void) G_GNUC_WARN_UNUSED_RESULT;
void TaskRepository_Delete(task_repository_t *task_repo);
