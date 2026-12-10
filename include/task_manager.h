#pragma once
#include "task_view.h"
#include <glib.h>

#define MIN_PRIORITY_VALUE_DEFAULT 1
#define MAX_PRIORITY_VALUE_DEFAULT 10

#define TM_ERROR tm_error_quark()
GQuark tm_error_quark(void);
typedef enum
{
    TM_ERROR_INVALID_ARG,     // empty title, bad priority, empty tag name...
    TM_ERROR_TASK_NOT_FOUND,  // no task exist with that id
    TM_ERROR_TAG_NOT_FOUND,   // no tag exist with that name
    TM_ERROR_RUN_QUEUE_EMPTY,
    TM_ERROR_INTERNAL,  // a lower layer failed unexpectedly
} tm_error_t;

typedef struct _task_manager_t task_manager_t;

typedef struct
{
    guint task_n;
    guint unique_tags_n;
    guint queue_size;
} tm_stats_t;

typedef struct
{
    guint id;
    gchar *title;  // owning copy
    gint priority;
} tm_run_result_t;

gboolean TM_AddTask(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error);
gboolean TM_DeleteTask(task_manager_t *tm, guint id, GError **error);
gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
GPtrArray *TM_FindByTag(const task_manager_t *tm, const gchar *tag_name, GError **error) G_GNUC_WARN_UNUSED_RESULT;
GPtrArray *TM_GetTopByPriority(const task_manager_t *tm, guint n) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_EnqueueTask(task_manager_t *tm, guint id, GError **error);
gboolean TM_RunTask(task_manager_t *tm, tm_run_result_t *result, GError **error) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_GetStats(const task_manager_t *tm, tm_stats_t *out);

gboolean TM_GetTaskView(const task_manager_t *tm, guint id, task_view_t *view, GError **error);

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error) G_GNUC_WARN_UNUSED_RESULT;
void TM_Delete(task_manager_t *tm);

// Register the cleanup function for g_autoptr(task_manager_t)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(task_manager_t, TM_Delete)
