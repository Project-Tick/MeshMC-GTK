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

#include <glib/gstdio.h>

#include "mesh-dialogs.h"
#include "mesh-ftb-app-pages.h"

typedef struct
{
  GtkWindow *dialog;
  GListStore *rows;
  MeshPackCatalogControls controls;
  gchar *temporary_icon;
  gboolean open, loaded;
} FtbAppPage;

static FtbAppPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-ftba-page");
}

static void
clear_icon (FtbAppPage *view)
{
  if (view->temporary_icon)
    g_unlink (view->temporary_icon);
  g_clear_pointer (&view->temporary_icon, g_free);
}

static void
free_view (gpointer data)
{
  FtbAppPage *view = data;
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  clear_icon (view);
  g_object_unref (view->rows);
  g_free (view);
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, FtbAppPage *view)
{
  (void) property;
  MeshContentProject *row = gtk_single_selection_get_selected_item (selection);
  MeshFtbAppPack *pack = row ? g_object_get_data (G_OBJECT (row), "mesh-ftba-pack") : NULL;
  if (pack)
    {
      g_autofree gchar *authors = g_markup_escape_text (pack->authors, -1);
      g_autofree gchar *game = g_markup_escape_text (pack->minecraft, -1);
      g_autofree gchar *description = g_markup_escape_text (pack->description, -1);
      g_autofree gchar *text = g_strdup_printf ("Pack by <b>%s</b><br>Minecraft %s<br><br>%s", authors, game, description);
      mesh_project_description_page_set_html (view->controls.details, text, NULL);
    }
  else
    mesh_pack_catalog_message (&view->controls, "");
  if (!view->open || !view->dialog)
    return;
  clear_icon (view);
  g_autoptr (MeshInstanceTask) task = pack ? mesh_ftba_pack_install_new (pack) : NULL;
  mesh_new_instance_dialog_suggest (view->dialog, pack ? pack->name : NULL, task);
  if (!pack)
    return;
  mesh_new_instance_dialog_suggest_icon (view->dialog, "ftb_logo");
  const gchar *path = pack->icon_file;
  if (!path && pack->icon_bytes)
    {
      g_autoptr (GdkTexture) image = gdk_texture_new_from_bytes (pack->icon_bytes, NULL);
      gint fd = image ? g_file_open_tmp ("mesh-ftba-icon-XXXXXX.png", &view->temporary_icon, NULL) : -1;
      if (fd >= 0)
        {
          g_close (fd, NULL);
          if (gdk_texture_save_to_png (image, view->temporary_icon))
            path = view->temporary_icon;
        }
    }
  if (path)
    {
      g_autofree gchar *key = g_strconcat ("ftb_", pack->id, NULL);
      mesh_new_instance_dialog_suggest_icon_file (view->dialog, path, key);
    }
}

static void
opened (GtkWidget *page)
{
  FtbAppPage *view = view_for (page);
  view->open = TRUE;
  if (!view->loaded)
    {
      view->loaded = TRUE;
      g_autoptr (GPtrArray) catalogue = mesh_ftba_model_scan (NULL);
      g_list_store_splice (view->rows, 0, 0, catalogue->pdata, catalogue->len);
    }
  selection_changed (view->controls.selection, NULL, view);
}

static void
closed (GtkWidget *page)
{
  view_for (page)->open = FALSE;
}

MeshPageSpec
mesh_ftba_page_new (GtkWindow *dialog)
{
  FtbAppPage *view = g_new0 (FtbAppPage, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->rows = g_list_store_new (MESH_TYPE_CONTENT_PROJECT);
  view->controls = mesh_pack_catalog_controls_new (G_LIST_MODEL (view->rows), NULL, NULL, "ImportFTB::FTBAPage|", NULL, FALSE, FALSE);
  GtkWidget *page = view->controls.widget;
  g_object_set_data_full (G_OBJECT (page), "mesh-ftba-page", view, free_view);
  gtk_widget_set_visible (view->controls.header, FALSE);
  g_signal_connect (view->controls.selection, "notify::selected-item", G_CALLBACK (selection_changed), view);
  return (MeshPageSpec){ .id = "import_ftb", .title = C_ ("ImportFTB::FTBAPage|", "FTB App Import"), .help = "FTB-app", .content = page, .opened = opened, .closed = closed };
}
