#include "MMCTime.h"

#include <glib/gi18n.h>

static gchar *format_parts(const gchar *pattern, const gint64 *parts, guint count)
{
    GString *result = g_string_new(NULL);
    const gchar *translated = g_dpgettext2(NULL, "QObject|", pattern);
    for (const gchar *p = translated; *p; ++p)
    {
        if (*p == '%' && p[1] >= '1' && p[1] <= '0' + (gint)count)
        {
            ++p;
            g_string_append_printf(result, "%" G_GINT64_FORMAT, parts[*p - '1']);
        }
        else
            g_string_append_c(result, *p);
    }
    return g_string_free(result, FALSE);
}

gchar *mesh_time_format_duration(gint64 duration)
{
    const gint64 seconds = duration % 60;
    const gint64 minutes = duration / 60 % 60;
    const gint64 hours = duration / 3600 % 24;
    const gint64 days = duration / 86400;

    if (days)
        return format_parts("%1d %2h %3m", (gint64[]){days, hours, minutes}, 3);
    if (hours)
        return format_parts("%1h %2m", (gint64[]){hours, minutes}, 2);
    return format_parts("%1m %2s", (gint64[]){minutes, seconds}, 2);
}

gchar *mesh_time_format_hours(gint64 duration)
{
    const gint64 hours = duration / 3600;
    const gint64 remainder = duration % 3600;
    if (remainder <= -1800)
        return g_strdup_printf("%" G_GINT64_FORMAT, hours - 1);
    if (remainder >= 1800)
        return g_strdup_printf("%" G_GINT64_FORMAT, hours + 1);
    return g_strdup_printf("%" G_GINT64_FORMAT, hours);
}
