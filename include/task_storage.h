#pragma once
#include <glib.h>

typedef struct _task_storage_t task_storage_t;

task_storage_t *TaskStorage_Create(void) G_GNUC_WARN_UNUSED_RESULT;
void TaskStorage_Delete(task_storage_t *storage);

const guint *TaskStorage_Add(task_storage_t *storage, gint priority, const gchar *title);
gboolean TaskStorage_Remove(task_storage_t *storage, guint id);

gboolean TaskStorage_TaskExists(const task_storage_t *storage, guint id);
const gchar *TaskStorage_TaskGetTitle(const task_storage_t *storage, guint id);
const gint *TaskStorage_TaskGetPriority(const task_storage_t *storage, guint id);
const GPtrArray *TaskStorage_TaskGetTags(const task_storage_t *storage, guint id);
const gint64 *TaskStorage_TaskGetCreatedAt(const task_storage_t *storage, guint id);

gboolean TaskStorage_AddTag(task_storage_t *storage, guint id, const gchar *tag_name);
gboolean TaskStorage_RemoveTag(task_storage_t *storage, guint id, const gchar *tag_name);
GPtrArray *TaskStorage_FindByTag(task_storage_t *storage, const gchar *tag_name) G_GNUC_WARN_UNUSED_RESULT;
guint TaskStorage_GetTagCount(const task_storage_t *storage);

GPtrArray *TaskStorage_GetTop(const task_storage_t *storage, guint n) G_GNUC_WARN_UNUSED_RESULT;

guint TaskStorage_GetTaskCount(const task_storage_t *storage);
