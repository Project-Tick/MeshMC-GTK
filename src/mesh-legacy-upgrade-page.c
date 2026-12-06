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

#include "mesh-dialogs.h"
#include "mesh-legacy-upgrade-task.h"
#include "mesh-pages.h"

typedef struct
{
  MeshLegacyInstance *instance;
  MeshInstanceList *list;
  gboolean upgrading;
  void (*close_page) (GtkWidget *, gpointer);
  gpointer data;
} LegacyPage;

static LegacyPage *
page_data (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-legacy-upgrade");
}

static void
free_view (gpointer data)
{
  LegacyPage *view = data;
  g_object_unref (view->instance);
  g_object_unref (view->list);
  g_free (view);
}

static gboolean
visible (GtkWidget *page)
{
  return !mesh_instance_is_running (MESH_INSTANCE (page_data (page)->instance));
}

static void
finished (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  LegacyPage *view = page_data (page);
  g_autoptr (GError) error = NULL;
  (void) source;
  g_autofree gchar *id = mesh_gui_run_instance_task_finish (result, &error);
  view->upgrading = FALSE;
  gtk_widget_set_sensitive (page, TRUE);
  if (!gtk_widget_get_root (page))
    return;
  if (id && view->close_page)
    view->close_page (page, view->data);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (page, C_ ("LegacyUpgradePage|", "Error"), error->message);
}

static void
upgrade (GtkButton *button, GtkWidget *page)
{
  (void) button;
  LegacyPage *view = page_data (page);
  if (view->upgrading || !visible (page))
    return;
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  g_autofree gchar *original = mesh_instance_name (instance);
  g_autofree gchar *name = mesh_format (C_ ("LegacyUpgradePage|", "%1 (Migrated)"), (const gchar *[]){ original, NULL });
  g_autofree gchar *icon = mesh_instance_icon (instance);
  g_autoptr (MeshInstanceTask) task = mesh_legacy_upgrade_task_new (view->instance);
  const MeshInstanceTaskOptions options = { .name = name, .icon = icon, .group = mesh_instance_list_group (view->list, mesh_instance_id (instance)) };
  mesh_instance_task_configure (task, &options);

  view->upgrading = TRUE;
  gtk_widget_set_sensitive (page, FALSE);
  mesh_gui_run_instance_task_async (page, view->list, task, C_ ("LegacyUpgradePage|", "Upgrade the instance"), C_ ("LegacyUpgradePage|", "Stop"), finished, g_object_ref (page));
}

MeshPageSpec
mesh_legacy_upgrade_page_new (MeshLegacyInstance *instance, MeshInstanceList *list, void (*close_page) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *button = gtk_button_new_with_label (C_ ("LegacyUpgradePage|", "Upgrade the instance"));
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (page), button);
  LegacyPage *view = g_new0 (LegacyPage, 1);
  view->instance = g_object_ref (instance);
  view->list = g_object_ref (list);
  view->close_page = close_page;
  view->data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-legacy-upgrade", view, free_view);
  g_signal_connect_object (button, "clicked", G_CALLBACK (upgrade), page, 0);
  return (MeshPageSpec){ .id = "upgrade", .title = C_ ("LegacyUpgradePage|", "Upgrade"), .help = "Legacy-upgrade", .should_display = visible, .content = page };
}
