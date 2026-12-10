#pragma once
#include <glib.h>

#define DECIMAL_BASE 10

gboolean string_is_valid(const gchar *str);

gchar *format_timestamp(gint64 ts_us) G_GNUC_WARN_UNUSED_RESULT;

gboolean parse_uint(const gchar *s, guint *out, GError **error);
