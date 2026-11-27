#pragma once
#include "tag.h"
#include "task.h"

typedef struct
{
    GSequence *tasks;        // owns Task* instances
    GHashTable *task_by_id;  // maps task id to sequence iter
    guint next_task_id;
    tag_index_t tags;  // maps tags to ids bidirectionally
} task_db_t;

task_db_t *TaskDB_Create(void) G_GNUC_WARN_UNUSED_RESULT;
void TaskDB_Delete(task_db_t *db);

const task_t *TaskDB_Add(task_db_t *db, gint priority, const gchar *title);
gboolean TaskDB_Remove(task_db_t *db, guint id);
const task_t *TaskDB_GetById(task_db_t *db, guint id);
gboolean TaskDB_AddTag(task_db_t *db, guint id, const gchar *tag_name);
gboolean TaskDB_RemoveTag(task_db_t *db, guint id, const gchar *tag_name);
GPtrArray *TaskDB_FindByTag(task_db_t *db, const gchar *tag_name) G_GNUC_WARN_UNUSED_RESULT;
GPtrArray *TaskDB_GetTop(task_db_t *db, guint n) G_GNUC_WARN_UNUSED_RESULT;
guint TaskDB_GetTaskCount(const task_db_t *db);
guint TaskDB_GetTagCount(const task_db_t *db);
