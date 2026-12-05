#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* Compare dotted version strings using the launcher's numeric-prefix rules. */
gint mesh_version_compare (const gchar *left, const gchar *right);

G_END_DECLS
