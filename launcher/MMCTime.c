#include "MMCTime.h"

#include "translations/POTranslator.h"

gchar *mesh_time_format_duration(gint64 duration)
{
    const gint64 seconds = duration % 60;
    const gint64 minutes = duration / 60 % 60;
    const gint64 hours = duration / 3600 % 24;
    const gint64 days = duration / 86400;

    g_autofree gchar *m = g_strdup_printf("%" G_GINT64_FORMAT, minutes);
    if (days || hours)
    {
        g_autofree gchar *h = g_strdup_printf("%" G_GINT64_FORMAT, hours);
        if (days)
        {
            g_autofree gchar *d = g_strdup_printf("%" G_GINT64_FORMAT, days);
            return mesh_tr_format("QObject|", "%1d %2h %3m", (const gchar *const[]){d, h, m, NULL});
        }
        return mesh_tr_format("QObject|", "%1h %2m", (const gchar *const[]){h, m, NULL});
    }
    g_autofree gchar *s = g_strdup_printf("%" G_GINT64_FORMAT, seconds);
    return mesh_tr_format("QObject|", "%1m %2s", (const gchar *const[]){m, s, NULL});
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
