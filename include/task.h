#pragma once
#include <glib.h>

typedef struct _task_t task_t;

task_t *TASK_New(guint id, gint priority, const gchar *title) G_GNUC_WARN_UNUSED_RESULT;
void TASK_Free(gpointer data);

guint TASK_GetID(const task_t *task);
const gchar *TASK_GetTitle(const task_t *task);
gint TASK_GetPriority(const task_t *task);
GPtrArray *TASK_GetTags(const task_t *task);
gint64 TASK_GetCreatedAt(const task_t *task);

void TASK_AddTag(const task_t *task, gpointer tag);
gboolean TASK_RemoveTag(const task_t *task, gpointer tag);

gint TASK_Compare(gconstpointer a, gconstpointer b, gpointer user_data);
