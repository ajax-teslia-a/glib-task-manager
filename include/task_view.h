#pragma once
#include <glib.h>

typedef struct
{
    const gchar *title;
    gint priority;
    const GPtrArray *tags;  // tag name pointers
    gint64 created_at;      // monotonic timestamp
} task_view_t;
