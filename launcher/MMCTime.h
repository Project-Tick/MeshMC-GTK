#pragma once

#include <glib.h>

G_BEGIN_DECLS

gchar *mesh_time_format_duration (gint64 duration);
gchar *mesh_time_format_hours (gint64 duration);

G_END_DECLS
