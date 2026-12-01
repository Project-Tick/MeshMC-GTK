#pragma once

#include "ui/Widgets.h"

G_BEGIN_DECLS

void mesh_gui_restore_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key);
gboolean mesh_gui_save_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key, GError **error);

GtkWindow *mesh_page_dialog_new (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id);

G_END_DECLS
