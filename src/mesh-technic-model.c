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

#include "mesh-config.h"
#include "mesh-json-format.h"
#include "mesh-technic-pages.h"

gchar *
mesh_technic_pack_uri (const gchar *slug)
{
  if (!mesh_meta_valid_segment (slug))
    return NULL;
  g_autofree gchar *encoded = g_uri_escape_string (slug, NULL, FALSE);
  return g_strdup_printf ("%smodpack/%s?build=%s", mesh_build_config.technic_api_base_url, encoded, mesh_build_config.technic_api_build);
}

gchar *
mesh_technic_search_uri (const gchar *term, gboolean *single)
{
  *single = FALSE;
  g_autoptr (GUri) uri = g_uri_parse (term, G_URI_FLAGS_PARSE_RELAXED, NULL);
  const gchar *host = uri ? g_uri_get_host (uri) : NULL;
  const gchar *path = uri ? g_uri_get_path (uri) : NULL;
  if (g_strcmp0 (host, "api.technicpack.net") == 0 && path && g_str_has_prefix (path, "/modpack/"))
    {
      gchar *pack = mesh_technic_pack_uri (path + strlen ("/modpack/"));
      if (pack)
        {
          *single = TRUE;
          return pack;
        }
    }
  if (!*term)
    return g_strdup_printf ("%strending?build=%s", mesh_build_config.technic_api_base_url, mesh_build_config.technic_api_build);
  g_autofree gchar *encoded = g_uri_escape_string (term, NULL, FALSE);
  return g_strdup_printf ("%ssearch?build=%s&q=%s", mesh_build_config.technic_api_base_url, mesh_build_config.technic_api_build, encoded);
}

static const gchar *
field (JsonObject *object, const gchar *key)
{
  const gchar *text = object ? mesh_json_require_string (json_object_get_member (object, key), key, NULL) : NULL;
  return text ? text : "";
}

static void
append_result (GPtrArray *rows, JsonObject *object, gboolean single)
{
  if (!object)
    return;
  const gchar *slug = field (object, single ? "name" : "slug");
  const gchar *name = field (object, single ? "displayName" : "name");
  if (!mesh_meta_valid_segment (slug) || !*name || g_str_equal (slug, "vanilla"))
    return;
  JsonObject *icon = mesh_json_require_object (json_object_get_member (object, "icon"), "icon", NULL);
  const MeshContentProjectInfo info = { .id = slug, .slug = slug, .name = name, .icon = single ? field (icon, "url") : field (object, "iconUrl") };
  g_ptr_array_add (rows, mesh_content_project_new (&info));
}

GPtrArray *
mesh_technic_model_parse_results (GBytes *bytes, gboolean single, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  JsonObject *object = root ? mesh_json_require_object (root, "Technic catalogue", error) : NULL;
  if (!object)
    return NULL;
  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (g_object_unref);
  if (single)
    append_result (rows, object, TRUE);
  else
    {
      JsonArray *items = mesh_json_require_array (json_object_get_member (object, "modpacks"), "Technic packs", error);
      if (!items)
        return NULL;
      for (guint i = 0; i < json_array_get_length (items); ++i)
        append_result (rows, mesh_json_require_object (json_array_get_element (items, i), "pack", NULL), FALSE);
    }
  return g_steal_pointer (&rows);
}

gboolean
mesh_technic_model_parse_detail (GBytes *bytes, const gchar *slug, MeshTechnicPack *pack, GError **error)
{
  g_autoptr (JsonNode) root = mesh_json_parse (bytes, TRUE, error);
  JsonObject *object = root ? mesh_json_require_object (root, "Technic pack", error) : NULL;
  if (!object)
    return FALSE;
  const gchar *url = field (object, "url"), *solder = field (object, "solder");
  const gchar *source = *url ? url : solder;
  g_autoptr (GUri) uri = g_uri_parse (source, G_URI_FLAGS_NONE, NULL);
  const gchar *scheme = uri ? g_uri_get_scheme (uri) : NULL;
  if (!uri || !g_uri_get_host (uri) || (g_strcmp0 (scheme, "https") && g_strcmp0 (scheme, "http")))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "No valid download URL for this Technic pack");
      return FALSE;
    }
  pack->url = g_strdup (source);
  if (!*url)
    {
      gsize length = strlen (source);
      while (length && source[length - 1] == '/')
        --length;
      g_autofree gchar *base = g_strndup (source, length);
      g_autofree gchar *encoded = g_uri_escape_string (slug, NULL, FALSE);
      pack->endpoint = g_strconcat (base, "/modpack/", encoded, NULL);
    }
  pack->minecraft = g_strdup (field (object, "minecraft"));
  pack->current = g_strdup (field (object, "version"));
  pack->website = g_strdup (field (object, "platformUrl"));
  pack->author = g_strdup (field (object, "user"));
  pack->description = g_strdup (field (object, "description"));
  return TRUE;
}

void
mesh_technic_pack_clear (MeshTechnicPack *pack)
{
  g_free (pack->url);
  g_free (pack->minecraft);
  g_free (pack->current);
  g_free (pack->endpoint);
  g_free (pack->website);
  g_free (pack->description);
  g_free (pack->author);
  g_strfreev (pack->versions);
  *pack = (MeshTechnicPack){ 0 };
}
