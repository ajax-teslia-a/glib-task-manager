#pragma once
#include "task_view.h"
#include <glib.h>

#define INVALID_TASK_ID 0

typedef struct _task_repository_t task_repository_t;

typedef enum
{
    TR_STATUS_OK = 0,
    TR_STATUS_TASK_NOT_FOUND,
    TR_STATUS_TAG_ALREADY_ATTACHED,
    TR_STATUS_TAG_NOT_ATTACHED,
} tr_status_t;

guint TR_Add(task_repository_t *task_repo, gint priority, const gchar *title);
guint TR_AddWithTags(task_repository_t *task_repo, gint priority, const gchar *title, const GPtrArray *tags);
gboolean TR_Remove(task_repository_t *task_repo, guint id);

gboolean TR_TaskExists(const task_repository_t *task_repo, guint id);
gboolean TR_GetTaskView(const task_repository_t *task_repo, guint id, task_view_t *view);
GPtrArray *TR_GetTopByPriority(const task_repository_t *task_repo, guint n) G_GNUC_WARN_UNUSED_RESULT;

tr_status_t TR_AddTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
tr_status_t TR_AddTagArray(task_repository_t *task_repo, guint id, const GPtrArray *tags);
tr_status_t TR_RemoveTag(task_repository_t *task_repo, guint id, const gchar *tag_name);
GPtrArray *TR_FindByTag(const task_repository_t *task_repo, const gchar *tag_name) G_GNUC_WARN_UNUSED_RESULT;

guint TR_GetTagCount(const task_repository_t *task_repo);
guint TR_GetTaskCount(const task_repository_t *task_repo);

task_repository_t *TR_Create(void) G_GNUC_WARN_UNUSED_RESULT;
void TR_Delete(task_repository_t *task_repo);
