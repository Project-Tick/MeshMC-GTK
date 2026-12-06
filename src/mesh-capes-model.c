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

#include "mesh-capes-model.h"

#include <string.h>

#include "mesh-json.h"
#include "mesh-i18n.h"
#include "mesh-skin-utils.h"

struct _MeshCapeEntry
{
  GObject parent;
  gchar *id;
  gchar *name;
  GdkTexture *preview;
};

G_DEFINE_TYPE (MeshCapeEntry, mesh_cape_entry, G_TYPE_OBJECT)
static void
entry_finalize (GObject *object)
{
  MeshCapeEntry *entry = MESH_CAPE_ENTRY (object);
  g_free (entry->id);
  g_free (entry->name);
  g_clear_object (&entry->preview);
  G_OBJECT_CLASS (mesh_cape_entry_parent_class)->finalize (object);
}
static void
mesh_cape_entry_class_init (MeshCapeEntryClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = entry_finalize;
}
static void
mesh_cape_entry_init (MeshCapeEntry *entry)
{
  (void) entry;
}
const gchar *
mesh_cape_entry_id (MeshCapeEntry *entry)
{
  return entry->id;
}
const gchar *
mesh_cape_entry_name (MeshCapeEntry *entry)
{
  return entry->name ? entry->name : C_ ("CapesModel|", "Nothing");
}
GdkTexture *
mesh_cape_entry_preview (MeshCapeEntry *entry)
{
  return entry->preview;
}

struct _MeshCapesModel
{
  GObject parent;
  MeshCapeCache *cache;
  GListStore *items;
};
G_DEFINE_TYPE (MeshCapesModel, mesh_capes_model, G_TYPE_OBJECT)
static void
finalize (GObject *object)
{
  MeshCapesModel *model = MESH_CAPES_MODEL (object);
  g_object_unref (model->cache);
  g_object_unref (model->items);
  G_OBJECT_CLASS (mesh_capes_model_parent_class)->finalize (object);
}
static void
mesh_capes_model_class_init (MeshCapesModelClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}
static void
mesh_capes_model_init (MeshCapesModel *model)
{
  model->items = g_list_store_new (MESH_TYPE_CAPE_ENTRY);
}

static MeshCapeEntry *
new_entry (MeshCapeCache *cache, const gchar *id, const gchar *name)
{
  MeshCapeEntry *entry = g_object_new (MESH_TYPE_CAPE_ENTRY, NULL);
  entry->id = g_strdup (id);
  entry->name = g_strdup (name);
  g_autoptr (GdkPixbuf) crop = NULL;
  if (!*id)
    crop = mesh_skin_placeholder ("no_cape.png");
  else
    {
      GdkPixbuf *cape = mesh_cape_cache_get (cache, id);
      if (cape)
        {
          const gint scale = gdk_pixbuf_get_height (cape) >= 34 ? 2 : 1;
          crop = gdk_pixbuf_new_subpixbuf (cape, scale, scale, 10 * scale, 16 * scale);
        }
    }
  if (crop)
    {
      g_autoptr (GdkPixbuf) scaled = gdk_pixbuf_scale_simple (crop, 40, 64, GDK_INTERP_NEAREST);
      entry->preview = gdk_texture_new_for_pixbuf (scaled);
    }
  return entry;
}

static void
updated (MeshCapeCache *cache, const gchar *id, MeshCapesModel *model)
{
  const guint length = g_list_model_get_n_items (G_LIST_MODEL (model->items));
  for (guint pos = 1; pos < length; ++pos)
    {
      g_autoptr (MeshCapeEntry) row = g_list_model_get_item (G_LIST_MODEL (model->items), pos);
      if (g_str_equal (id, row->id))
        {
          g_autoptr (MeshCapeEntry) new_row = new_entry (cache, id, row->name);
          gpointer inserted[] = { new_row };
          g_list_store_splice (model->items, pos, 1, inserted, 1);
          break;
        }
    }
}

MeshCapesModel *
mesh_capes_model_new (MeshCapeCache *cache)
{
  MeshCapesModel *model = g_object_new (MESH_TYPE_CAPES_MODEL, NULL);
  model->cache = g_object_ref (cache);
  g_signal_connect_object (cache, "cape-ready", G_CALLBACK (updated), model, G_CONNECT_DEFAULT);
  mesh_capes_model_set_profile (model, NULL);
  return model;
}

GListModel *
mesh_capes_model_items (MeshCapesModel *model)
{
  return G_LIST_MODEL (model->items);
}

static const gchar *
get_string (JsonObject *object, const gchar *key)
{
  return mesh_json_require_string (json_object_get_member (object, key), key, NULL);
}

void
mesh_capes_model_set_profile (MeshCapesModel *model, JsonArray *capes)
{
  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  g_ptr_array_add (rows, new_entry (model->cache, "", NULL));
  const guint length = capes ? json_array_get_length (capes) : 0;
  for (guint i = 0; i < length; ++i)
    {
      JsonObject *cape = mesh_json_require_object (json_array_get_element (capes, i), "cape", NULL);
      if (!cape)
        continue;
      const gchar *id = get_string (cape, "id");
      if (!id || !*id || g_hash_table_contains (seen, id))
        continue;
      g_hash_table_add (seen, (gpointer) id);
      const gchar *alias = get_string (cape, "alias");
      const gchar *encoded = get_string (cape, "data");
      gboolean supplied = FALSE;
      if (encoded && *encoded && strlen (encoded) <= (MESH_CAPE_MAX_BYTES / 3 + 1) * 4)
        {
          gsize size;
          guchar *raw = g_base64_decode (encoded, &size);
          g_autoptr (GBytes) png = g_bytes_new_take (raw, size);
          supplied = mesh_cape_cache_put (model->cache, id, png, NULL);
        }
      if (!supplied)
        mesh_cape_cache_request (model->cache, id, get_string (cape, "url"));
      g_ptr_array_add (rows, new_entry (model->cache, id, alias && *alias ? alias : id));
    }
  g_list_store_splice (model->items, 0, g_list_model_get_n_items (G_LIST_MODEL (model->items)), rows->pdata, rows->len);
}
