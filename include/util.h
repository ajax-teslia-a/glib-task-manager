#pragma once
#include <glib.h>

#define DECIMAL_BASE 10

gboolean string_is_valid(const gchar *str);

gchar *string_format_ts(gint64 ts_us) G_GNUC_WARN_UNUSED_RESULT;

gboolean string_to_uint(const gchar *s, guint *out, GError **error);
