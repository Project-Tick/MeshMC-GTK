/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#include "mesh-time.h"

#include "mesh-i18n.h"

gchar *
mesh_time_format_duration (gint64 duration)
{
  const gint64 seconds = duration % 60;
  const gint64 minutes = duration / 60 % 60;
  const gint64 hours = duration / 3600 % 24;
  const gint64 days = duration / 86400;

  g_autofree gchar *m = g_strdup_printf ("%" G_GINT64_FORMAT, minutes);
  if (days || hours)
    {
      g_autofree gchar *h = g_strdup_printf ("%" G_GINT64_FORMAT, hours);
      if (days)
        {
          g_autofree gchar *d = g_strdup_printf ("%" G_GINT64_FORMAT, days);
          return mesh_format (C_ ("PlayTime", "%1d %2h %3m"), (const gchar *const[]){ d, h, m, NULL });
        }
      return mesh_format (C_ ("PlayTime", "%1h %2m"), (const gchar *const[]){ h, m, NULL });
    }
  g_autofree gchar *s = g_strdup_printf ("%" G_GINT64_FORMAT, seconds);
  return mesh_format (C_ ("PlayTime", "%1m %2s"), (const gchar *const[]){ m, s, NULL });
}

gchar *
mesh_time_format_hours (gint64 duration)
{
  const gint64 hours = duration / 3600;
  const gint64 remainder = duration % 3600;
  if (remainder <= -1800)
    return g_strdup_printf ("%" G_GINT64_FORMAT, hours - 1);
  if (remainder >= 1800)
    return g_strdup_printf ("%" G_GINT64_FORMAT, hours + 1);
  return g_strdup_printf ("%" G_GINT64_FORMAT, hours);
}
