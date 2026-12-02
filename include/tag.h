#pragma once
#include "task.h"

typedef struct _tag_storage_t tag_storage_t;

tag_storage_t *Tag_CreateStorage();
void Tag_DeleteStorage(tag_storage_t *tag_storage);

gboolean Tag_AddToTask(tag_storage_t *tag_storage, const task_t *task, const char *tag_name);
gboolean Tag_RemoveFromTask(tag_storage_t *tag_storage, const task_t *task, const char *tag_name);
gboolean Tag_RemoveAllFromTask(tag_storage_t *tag_storage, const task_t *task);
GPtrArray *Tag_GetAllTasks(tag_storage_t *tag_storage, const char *tag_name) G_GNUC_WARN_UNUSED_RESULT;
guint Tag_GetCount(const tag_storage_t *tag_storage);
