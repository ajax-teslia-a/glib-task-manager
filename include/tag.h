#pragma once
#include <glib.h>

typedef gchar tag_t;
typedef struct _tag_storage_t tag_storage_t;

tag_storage_t *Tag_CreateStorage();
void Tag_DeleteStorage(tag_storage_t *tag_storage);

const tag_t *Tag_AddToTask(tag_storage_t *tag_storage, guint task_id, const char *tag_name);
gpointer Tag_RemoveFromTask(tag_storage_t *tag_storage, guint task_id, const char *tag_name);
GPtrArray *Tag_GetAllTasks(tag_storage_t *tag_storage, const char *tag_name) G_GNUC_WARN_UNUSED_RESULT;
guint Tag_GetCount(const tag_storage_t *tag_storage);
