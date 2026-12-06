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

#include "mesh-pages.h"

typedef struct
{
  MeshMinecraftInstance *instance;
  MeshModFolder *folder;
  MeshSettings *settings;
  MeshMetaIndex *metadata;
  MeshHttpCache *cache;
#ifdef MESH_MINECRAFT_HTTP
  SoupSession *session;
#endif
  MeshPageSpec inner;
  void (*refresh) (GtkWidget *, gpointer);
  gpointer data;
  gboolean open, configured;
} GlobalDataPacks;

static const gchar *
title (void)
{
  return C_ ("DataPackPage|", "Data packs");
}

MeshPageSpec
mesh_data_pack_page_new (MeshMinecraftInstance *instance, MeshModFolder *folder, MeshSettings *settings, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache)
{
  return mesh_mod_folder_page_new (MESH_INSTANCE (instance), folder, settings, "datapacks", title (), "Data-packs",
                                   MESH_CONTENT_DATA_PACK, metadata, session, cache);
}

static GlobalDataPacks *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-global-data-packs");
}

static void
view_free (gpointer data)
{
  GlobalDataPacks *view = data;
  g_object_unref (view->instance);
  g_object_unref (view->settings);
  g_clear_object (&view->folder);
  g_clear_object (&view->metadata);
  g_clear_object (&view->cache);
#ifdef MESH_MINECRAFT_HTTP
  g_clear_object (&view->session);
#endif
  g_free (view);
}

static gboolean
visible (GtkWidget *page)
{
  return mesh_instance_setting_boolean (MESH_INSTANCE (view_for (page)->instance), "GlobalDataPacksEnabled");
}

static void
opened (GtkWidget *page)
{
  GlobalDataPacks *view = view_for (page);
  view->open = TRUE;
  if (view->inner.opened)
    view->inner.opened (view->inner.content);
}

static void
closed (GtkWidget *page)
{
  GlobalDataPacks *view = view_for (page);
  view->open = FALSE;
  if (view->inner.closed)
    view->inner.closed (view->inner.content);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  GlobalDataPacks *view = view_for (page);
  return !view->inner.apply || view->inner.apply (view->inner.content, error);
}

static void
updated (MeshInstance *instance, GtkWidget *page)
{
  (void) instance;
  GlobalDataPacks *view = view_for (page);
  gboolean show = visible (page);
  MeshModFolder *folder = mesh_minecraft_instance_mods (view->instance, MESH_MINECRAFT_DATA_PACKS);
  if (view->folder != folder)
    {
      if (view->inner.content)
        {
          if (view->open && view->inner.closed)
            view->inner.closed (view->inner.content);
          gtk_box_remove (GTK_BOX (page), view->inner.content);
          view->inner = (MeshPageSpec){ 0 };
        }
      g_set_object (&view->folder, folder);
      if (folder)
        {
#ifdef MESH_MINECRAFT_HTTP
          SoupSession *session = view->session;
#else
          SoupSession *session = NULL;
#endif
          view->inner = mesh_data_pack_page_new (view->instance, folder, view->settings, view->metadata, session, view->cache);
          gtk_widget_set_vexpand (view->inner.content, TRUE);
          gtk_box_append (GTK_BOX (page), view->inner.content);
          if (view->open && view->inner.opened)
            view->inner.opened (view->inner.content);
        }
    }
  if (view->configured != show)
    {
      view->configured = show;
      if (view->refresh && gtk_widget_get_parent (page))
        view->refresh (page, view->data);
    }
}

MeshPageSpec
mesh_global_data_pack_page_new (MeshMinecraftInstance *instance, MeshSettings *settings, MeshMetaIndex *metadata, SoupSession *session, MeshHttpCache *cache, void (*refresh) (GtkWidget *, gpointer), gpointer data)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GlobalDataPacks *view = g_new0 (GlobalDataPacks, 1);
  view->instance = g_object_ref (instance);
  view->settings = g_object_ref (settings);
  view->metadata = metadata ? g_object_ref (metadata) : NULL;
  view->cache = cache ? g_object_ref (cache) : NULL;
#ifdef MESH_MINECRAFT_HTTP
  view->session = session ? g_object_ref (session) : NULL;
#else
  (void) session;
#endif
  view->refresh = refresh;
  view->data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-global-data-packs", view, view_free);
  g_signal_connect_object (instance, "properties-changed", G_CALLBACK (updated), page, 0);
  updated (MESH_INSTANCE (instance), page);
  return (MeshPageSpec){ .id = "datapacks", .title = title (), .help = "Data-packs", .content = page, .should_display = visible, .opened = opened, .closed = closed, .apply = apply };
}
