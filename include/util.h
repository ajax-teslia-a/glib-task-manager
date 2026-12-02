#pragma once
#include <glib.h>

static inline gboolean string_is_valid(const gchar *str) { return (str != NULL && *str != '\0'); }

/**
*************************************************************************************************
* @brief Format timestamp value to GDateTime string
* @param Timestamp in microseconds
* @retval Transfer full gchar string in "h:m:s:ms:us" format.
          Handle like: g_autofree gchar *str = format_timestamp(ts);
*************************************************************************************************
**/
G_GNUC_WARN_UNUSED_RESULT static inline gchar *format_timestamp(gint64 ts_us)
{
    const gchar *sign = (ts_us < 0) ? "-" : "";
    guint64 abs_us = (ts_us < 0) ? (guint64)(-(ts_us + 1)) + 1 : (guint64)ts_us;

    guint64 total_sec = abs_us / G_USEC_PER_SEC;
    guint64 hours = total_sec / 3600;
    guint64 minutes = (total_sec % 3600) / 60;
    guint64 seconds = total_sec % 60;

    guint64 sub_sec = abs_us % G_USEC_PER_SEC;
    guint64 millis = sub_sec / 1000;
    guint64 micros = sub_sec % 1000;

    return g_strdup_printf("%s%" G_GUINT64_FORMAT ":%02" G_GUINT64_FORMAT ":%02" G_GUINT64_FORMAT "<%03" G_GUINT64_FORMAT
                           ":%03" G_GUINT64_FORMAT ">",
        sign, hours, minutes, seconds, millis, micros);
}

static gboolean parse_uint(const gchar *s, guint *out, GError **error)
{
    guint64 v;
    if (!g_ascii_string_to_unsigned(s, 10, 0, G_MAXUINT, &v, error)) {
        return FALSE;
    }
    *out = (guint)v;
    return TRUE;
}
