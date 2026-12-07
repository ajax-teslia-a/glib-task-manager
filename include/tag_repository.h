#pragma once
#include <glib.h>

typedef gchar tag_t;
typedef struct _tag_repository_t tag_repository_t;

const tag_t *TAG_AddToTask(tag_repository_t *tag_repo, guint task_id, const char *tag_name);
guintptr TAG_RemoveFromTask(tag_repository_t *tag_repo, guint task_id, const gchar *tag_name);
GPtrArray *TAG_GetAllTasks(tag_repository_t *tag_repo, const char *tag_name) G_GNUC_WARN_UNUSED_RESULT;
guint TAG_GetCount(const tag_repository_t *tag_repo);

tag_repository_t *TAGR_Create() G_GNUC_WARN_UNUSED_RESULT;
void TAGR_Delete(tag_repository_t *tag_repo);
