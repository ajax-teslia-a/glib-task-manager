#include "util.h"

#define SEC_PER_HOUR 3600
#define SEC_PER_MIN 60
#define USEC_PER_MSEC 1000

gboolean string_is_valid(const gchar *str) { return (str != NULL && *str != '\0'); }

gchar *string_format_ts(gint64 ts_us)
{
    const gchar *sign = (ts_us < 0) ? "-" : "";
    guint64 abs_us = (ts_us < 0) ? (guint64)(-(ts_us + 1)) + 1 : (guint64)ts_us;

    guint64 total_sec = abs_us / G_USEC_PER_SEC;
    guint64 hours = total_sec / SEC_PER_HOUR;
    guint64 minutes = (total_sec % SEC_PER_HOUR) / SEC_PER_MIN;
    guint64 seconds = total_sec % SEC_PER_MIN;

    guint64 sub_sec = abs_us % G_USEC_PER_SEC;
    guint64 millis = sub_sec / USEC_PER_MSEC;
    guint64 micros = sub_sec % USEC_PER_MSEC;

    return g_strdup_printf("%s%" G_GUINT64_FORMAT ":%02" G_GUINT64_FORMAT ":%02" G_GUINT64_FORMAT "<%03" G_GUINT64_FORMAT
                           ":%03" G_GUINT64_FORMAT ">",
        sign, hours, minutes, seconds, millis, micros);
}

gboolean string_to_uint(const gchar *s, guint *out, GError **error)
{
    guint64 v;
    if (!g_ascii_string_to_unsigned(s, DECIMAL_BASE, 0, G_MAXUINT, &v, error)) {
        return FALSE;
    }
    *out = (guint)v;
    return TRUE;
}
