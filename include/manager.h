#pragma once
#include "task_storage.h"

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

typedef struct
{
    task_storage_t *task_storage;
    GQueue *run_queue;
    gint min_task_priority;
    gint max_task_priority;
} task_manager_t;

typedef struct
{
    guint task_n;
    guint unique_tags_n;
    guint queue_size;
} tm_stats_t;

task_manager_t *TM_Create(gint min_task_priority, gint max_task_priority, GError **error) G_GNUC_WARN_UNUSED_RESULT;
void TM_Delete(task_manager_t *tm);

gboolean TM_HandleAddCmd(task_manager_t *tm, gint priority, const gchar *title, GPtrArray *tags, GError **error);
gboolean TM_HandleDelCmd(task_manager_t *tm, guint id, GError **error);
gboolean TM_HandleTagCmd(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
gboolean TM_HandleUntagCmd(task_manager_t *tm, guint id, const gchar *tag_name, GError **error);
GString *TM_HandleFindCmd(task_manager_t *tm, const gchar *tag_name, GError **error) G_GNUC_WARN_UNUSED_RESULT;
GString *TM_HandleTopCmd(task_manager_t *tm, guint n, GError **error) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_HandleEnqueueCmd(task_manager_t *tm, guint id, GError **error);
GString *TM_HandleRunCmd(task_manager_t *tm, GError **error) G_GNUC_WARN_UNUSED_RESULT;
gboolean TM_HandleStatsCmd(task_manager_t *tm, tm_stats_t *out, GError **error);

// Register the cleanup function for g_autoptr(task_manager_t)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(task_manager_t, TM_Delete)
