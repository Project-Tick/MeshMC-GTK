#pragma once

#include <glib.h>

G_BEGIN_DECLS

gint mesh_strings_natural_compare (const gchar *left, const gchar *right, gboolean case_sensitive);
gboolean mesh_strings_set (gchar **target, const gchar *text);

G_END_DECLS
