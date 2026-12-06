#pragma once

#include "mesh-instance-list.h"
#include "mesh-widgets.h"

G_BEGIN_DECLS

void mesh_gui_remove_closed_popover (GtkPopover *popover);
void mesh_gui_configure_text_focus (GdkDisplay *display);

void mesh_gui_restore_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key);
gboolean mesh_gui_save_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key, GError **error);

GtkWindow *mesh_page_dialog_new (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id);

GtkWindow *mesh_page_dialog_new_full (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages,
                                      gsize count, const gchar *default_id, const gchar *geometry_key);
GtkWidget *mesh_page_dialog_container (GtkWindow *window);

void mesh_gui_set_window_theme (GtkWindow *window, MeshThemeManager *themes);
MeshThemeManager *mesh_gui_window_theme (GtkWindow *window);

void mesh_gui_copy_text (GtkWidget *widget, const gchar *text);
void mesh_gui_upload_paste_async (GtkWidget *parent, SoupSession *session, MeshSettings *settings, const gchar *text,
                                 GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_gui_upload_paste_finish (GAsyncResult *result, GError **error);

void mesh_gui_run_instance_task_async (GtkWidget *parent, MeshInstanceList *instances, MeshInstanceTask *child,
                                        const gchar *status, const gchar *abort_label, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_gui_run_instance_task_finish (GAsyncResult *result, GError **error);

G_END_DECLS
