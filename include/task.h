#pragma once
#include <glib.h>

typedef struct _task_t task_t;

task_t *Task_New(guint id, gint priority, const gchar *title) G_GNUC_WARN_UNUSED_RESULT;
void Task_Free(gpointer data);

gboolean Task_IsValid(const task_t *task);

guint Task_GetID(const task_t *task);
const gchar *Task_GetTitle(const task_t *task);
gint Task_GetPriority(const task_t *task);
GPtrArray *Task_GetTags(const task_t *task);
gint64 Task_GetCreatedAt(const task_t *task);

void Task_AddTag(const task_t *task, gpointer tag);
gboolean Task_RemoveTag(const task_t *task, gpointer tag);

gint Task_Compare(gconstpointer a, gconstpointer b, gpointer user_data);
