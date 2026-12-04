#pragma once
#include <glib.h>

typedef struct _task_t task_t;

task_t *Task_New(guint id, gint priority, const gchar *title) G_GNUC_WARN_UNUSED_RESULT;
void Task_Free(gpointer data);

gboolean Task_IsValid(const task_t *task);

const guint *Task_GetID(const task_t *task);
const gchar *Task_GetTitle(const task_t *task);
const gint *Task_GetPriority(const task_t *task);
GPtrArray *Task_GetTags(const task_t *task);
const gint64 *Task_GetCreatedAt(const task_t *task);
