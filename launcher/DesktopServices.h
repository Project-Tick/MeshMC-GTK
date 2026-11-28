#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

/* Launch an argv vector in the background. pid and working_directory are optional. */
gboolean mesh_desktop_run(const gchar *const *argv, const gchar *working_directory, gint64 *pid, GError **error);
gboolean mesh_desktop_open_with(const gchar *application, const gchar *path, const gchar *working_directory,
                               gint64 *pid, GError **error);
gboolean mesh_desktop_open_file(const gchar *path, GError **error);
gboolean mesh_desktop_open_directory(const gchar *path, GError **error);
gboolean mesh_desktop_open_uri(const gchar *uri, GError **error);

G_END_DECLS
