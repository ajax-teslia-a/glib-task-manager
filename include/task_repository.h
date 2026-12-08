#pragma once
#include <glib.h>

#define INVALID_TASK_ID 0

typedef struct _task_repository_t task_repository_t;

guint TR_Add(task_repository_t *task_repo, gint priority, const gchar *title);
gboolean TR_Remove(task_repository_t *task_repo, guint id);

gboolean TR_TaskExists(const task_repository_t *task_repo, guint id);
const gchar *TR_TaskGetTitle(const task_repository_t *task_repo, guint id);
gint TR_TaskGetPriority(const task_repository_t *task_repo, guint id);
const GPtrArray *TR_TaskGetTags(const task_repository_t *task_repo, guint id);
gint64 TR_TaskGetCreatedAt(const task_repository_t *task_repo, guint id);
GPtrArray *TR_GetTopByPriority(const task_repository_t *task_repo, guint n) G_GNUC_WARN_UNUSED_RESULT;

gboolean TR_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
gboolean TR_AddTagArray(task_repository_t *task_repo, guint id, GPtrArray *tags);
gboolean TR_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
GPtrArray *TR_FindByTag(task_repository_t *task_repo, const gchar *tag_name) G_GNUC_WARN_UNUSED_RESULT;

guint TR_GetTagCount(const task_repository_t *task_repo);
guint TR_GetTaskCount(const task_repository_t *task_repo);

task_repository_t *TR_Create(void) G_GNUC_WARN_UNUSED_RESULT;
void TR_Delete(task_repository_t *task_repo);
