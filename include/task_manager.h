#pragma once
#include "task_repository.h"

#define MIN_PRIORITY_VALUE_DEFAULT 1
#define MAX_PRIORITY_VALUE_DEFAULT 10
#define TAG_START_TOKEN '#'

#define TM_ERROR tm_error_quark()
GQuark tm_error_quark(void);
typedef enum
{
    TM_ERROR_INVALID_ARG,  // empty title, bad priority, empty tag name...
    TM_ERROR_NOT_FOUND,    // no task with that id
    TM_ERROR_INTERNAL,     // a lower layer failed unexpectedly
} tm_error_t;

typedef struct _task_manager_t task_manager_t;

typedef struct
{
    guint task_n;
    guint unique_tags_n;
    guint queue_size;
} tm_stats_t;

gboolean TM_AddTask(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error);
gboolean TM_DeleteTask(task_manager_t *tm, guint id, GError **error);
gboolean TM_TagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
gboolean TM_UntagTask(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
GPtrArray *TM_FindByTag(task_manager_t *tm, const gchar *tag_name, GError **error) G_GNUC_WARN_UNUSED_RESULT;
GPtrArray *TM_GetTopByPriority(task_manager_t *tm, guint n, GError **error) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_EnqueueTask(task_manager_t *tm, guint id, GError **error);
GString *TM_RunTask(task_manager_t *tm, GError **error) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_GetStats(task_manager_t *tm, tm_stats_t *out, GError **error);

const gchar *TM_TaskGetTitle(const task_manager_t *tm, guint id);
const gint *TM_TaskGetPriority(const task_manager_t *tm, guint id);
const GPtrArray *TM_TaskGetTags(const task_manager_t *tm, guint id);
const gint64 *TM_TaskGetCreatedAt(const task_manager_t *tm, guint id);

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error) G_GNUC_WARN_UNUSED_RESULT;
void TM_Delete(task_manager_t *tm);

// Register the cleanup function for g_autoptr(task_manager_t)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(task_manager_t, TM_Delete)
