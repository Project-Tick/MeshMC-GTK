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

#pragma once

#include "mesh-instance-list.h"
#include "mesh-widgets.h"

G_BEGIN_DECLS

void mesh_gui_remove_closed_popover (GtkPopover *popover);
void mesh_gui_configure_text_focus (GdkDisplay *display);

void mesh_gui_restore_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key);
gboolean mesh_gui_save_window_geometry (GtkWindow *window, MeshSettings *settings, const gchar *key, GError **error);
gboolean mesh_gui_close_visible_dialog (GtkWindow *window);
GtkWidget *mesh_gui_adaptive_panes (GtkPaned *paned);

GtkWindow *mesh_page_dialog_new (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id);

GtkWindow *mesh_page_dialog_new_full (GtkWindow *parent, const gchar *title, MeshSettings *settings, const MeshPageSpec *pages, gsize count, const gchar *default_id, const gchar *geometry_key);
GtkWidget *mesh_page_dialog_container (GtkWindow *window);

void mesh_gui_set_window_theme (GtkWindow *window, MeshThemeManager *themes);
MeshThemeManager *mesh_gui_window_theme (GtkWindow *window);

void mesh_gui_copy_text (GtkWidget *widget, const gchar *text);
void mesh_gui_upload_paste_async (GtkWidget *parent, SoupSession *session, MeshSettings *settings, const gchar *text, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_gui_upload_paste_finish (GAsyncResult *result, GError **error);

void mesh_gui_run_instance_task_async (GtkWidget *parent, MeshInstanceList *instances, MeshInstanceTask *child, const gchar *status, const gchar *abort_label, GAsyncReadyCallback callback, gpointer data);
gchar *mesh_gui_run_instance_task_finish (GAsyncResult *result, GError **error);

G_END_DECLS
