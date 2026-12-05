#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

gboolean mesh_instance_shortcuts_record (const gchar *instance_root, const gchar *shortcut, GError **error);
guint mesh_instance_shortcuts_count (const gchar *instance_root);
void mesh_instance_shortcuts_remove (const gchar *instance_root);

G_END_DECLS
