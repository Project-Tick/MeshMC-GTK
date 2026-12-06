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

#include "mesh-ftb-pack-fetch-task.h"
#include "mesh-config.h"
#include "mesh-pack-contents.h"

void
mesh_ftb_pack_free (MeshFtbPack *pack)
{
  g_free (pack->name);
  g_free (pack->description);
  g_free (pack->author);
  g_strfreev (pack->old_versions);
  g_free (pack->version);
  g_free (pack->minecraft);
  g_free (pack->mods);
  g_free (pack->logo);
  g_free (pack->directory);
  g_free (pack->file);
  g_free (pack->code);
  g_free (pack);
}

typedef struct
{
  GPtrArray *items;
  MeshFtbPackType type;
  gchar *code;
} Catalogue;

static const gchar *
attribute (const gchar **keys, const gchar **values, const gchar *key)
{
  for (guint i = 0; keys[i]; ++i)
    if (g_str_equal (keys[i], key))
      return values[i];
  return "";
}

static void
element (GMarkupParseContext *context, const gchar *name, const gchar **keys, const gchar **values, gpointer data, GError **error)
{
  (void) context;
  (void) error;
  if (!g_str_equal (name, "modpack"))
    return;
  Catalogue *catalogue = data;
  MeshFtbPack *pack = g_new0 (MeshFtbPack, 1);
  pack->type = catalogue->type;
  pack->code = g_strdup (catalogue->code);
  pack->name = g_strdup (attribute (keys, values, "name"));
  pack->description = g_strdup (attribute (keys, values, "description"));
  pack->author = g_strdup (attribute (keys, values, "author"));
  pack->version = g_strdup (attribute (keys, values, "version"));
  pack->minecraft = g_strdup (attribute (keys, values, "mcVersion"));
  pack->mods = g_strdup (attribute (keys, values, "mods"));
  pack->logo = g_strdup (attribute (keys, values, "logo"));
  pack->directory = g_strdup (attribute (keys, values, "dir"));
  pack->file = g_strdup (attribute (keys, values, "url"));
  g_auto (GStrv) versions = g_strsplit (attribute (keys, values, "oldVersions"), ";", -1);
  g_autoptr (GPtrArray) history = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; versions[i]; ++i)
    if (*versions[i])
      g_ptr_array_add (history, g_strdup (versions[i]));
    else
      pack->bugged = TRUE;
  if (!history->len && *pack->version)
    g_ptr_array_add (history, g_strdup (pack->version));
  pack->broken = !history->len || !*pack->directory || !*pack->file;
  g_ptr_array_add (history, NULL);
  pack->old_versions = (gchar **) g_ptr_array_steal (history, NULL);
  g_ptr_array_add (catalogue->items, pack);
}

GPtrArray *
mesh_ftb_catalogue_parse (GBytes *bytes, MeshFtbPackType type, const gchar *code, GError **error)
{
  const GMarkupParser parser = { .start_element = element };
  g_autoptr (GPtrArray) items = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_ftb_pack_free);
  Catalogue catalogue = { items, type, (gchar *) code };
  g_autoptr (GMarkupParseContext) context = g_markup_parse_context_new (&parser, G_MARKUP_TREAT_CDATA_AS_TEXT, &catalogue, NULL);
  gsize length;
  const gchar *xml = g_bytes_get_data (bytes, &length);
  if (!g_markup_parse_context_parse (context, xml, length, error) ||
      !g_markup_parse_context_end_parse (context, error))
    return NULL;
  return g_steal_pointer (&items);
}

static void
worker (GTask *task, gpointer object, gpointer data, GCancellable *cancel)
{
  (void) object;
  const Catalogue *query = data;
  if (query->type == MESH_FTB_PRIVATE && (!query->code || !*query->code))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "A private pack code is required");
      return;
    }
  g_autofree gchar *code = query->code ? g_uri_escape_string (query->code, NULL, FALSE) : NULL;
  g_autofree gchar *file = query->type == MESH_FTB_PRIVATE ? g_strconcat (code, ".xml", NULL) : g_strdup (query->type == MESH_FTB_PUBLIC ? "modpacks.xml" : "thirdparty.xml");
  g_autofree gchar *url = g_strconcat (mesh_build_config.legacy_ftb_cdn_base_url, "static/", file, NULL);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (url, FALSE, cancel, &error);
  GPtrArray *items = bytes ? mesh_ftb_catalogue_parse (bytes, query->type, query->code, &error) : NULL;
  if (items)
    g_task_return_pointer (task, items, (GDestroyNotify) g_ptr_array_unref);
  else
    g_task_return_error (task, g_steal_pointer (&error));
}

static void
query_free (gpointer data)
{
  Catalogue *query = data;
  g_free (query->code);
  g_free (query);
}

void
mesh_ftb_catalogue_fetch_async (MeshFtbPackType type, const gchar *code, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  Catalogue *query = g_new0 (Catalogue, 1);
  query->type = type;
  query->code = g_strdup (code);
  g_task_set_task_data (task, query, query_free);
  g_task_run_in_thread (task, worker);
}

GPtrArray *
mesh_ftb_catalogue_fetch_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
