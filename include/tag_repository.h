#pragma once
#include <glib.h>

typedef gchar tag_t;
typedef struct _tag_repository_t tag_repository_t;

const tag_t *Tag_AddToTask(tag_repository_t *tag_repo, guint task_id, const char *tag_name);
guintptr Tag_RemoveFromTask(tag_repository_t *tag_repo, guint task_id, const gchar *tag_name);
GPtrArray *Tag_GetAllTasks(tag_repository_t *tag_repo, const char *tag_name) G_GNUC_WARN_UNUSED_RESULT;
guint Tag_GetCount(const tag_repository_t *tag_repo);

tag_repository_t *Tag_CreateRepository() G_GNUC_WARN_UNUSED_RESULT;
void Tag_DeleteRepository(tag_repository_t *tag_repo);
