#pragma once
#include "task_view.h"
#include <glib.h>

typedef struct _task_t task_t;

typedef void (*task_tag_cb)(gconstpointer tag, gpointer user_data);

task_t *TASK_New(guint id, gint priority, const gchar *title) G_GNUC_WARN_UNUSED_RESULT;
void TASK_Free(gpointer data);

void TASK_ForEachTag(const task_t *task, task_tag_cb cb, gpointer user_data);
void TASK_FillView(const task_t *task, task_view_t *view);
guint TASK_GetID(const task_t *task);

void TASK_AddTag(task_t *task, gpointer tag);
gboolean TASK_RemoveTag(task_t *task, gpointer tag);

gint TASK_Compare(gconstpointer a, gconstpointer b, gpointer user_data);
