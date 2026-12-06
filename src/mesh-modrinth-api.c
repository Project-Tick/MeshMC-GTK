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

#include "mesh-modrinth-api.h"

#include "mesh-json.h"

#define API "https://api.modrinth.com/v2"

static const MeshContentSort sorts[] = {
  { "relevance", "Sort by Relevance" },
  { "downloads", "Sort by Downloads" },
  { "follows", "Sort by Follows" },
  { "newest", "Sort by Newest" },
  { "updated", "Sort by Last Updated" },
};

const MeshContentSort *
mesh_modrinth_sorts (gsize *length)
{
  if (length)
    *length = G_N_ELEMENTS (sorts);
  return sorts;
}

static JsonArray *
strings (const gchar *prefix, const gchar *const *values)
{
  JsonArray *array = json_array_new ();
  for (guint i = 0; values[i]; ++i)
    {
      g_autofree gchar *value = g_strconcat (prefix, values[i], NULL);
      json_array_add_string_element (array, value);
    }
  return array;
}

static void
group (JsonArray *facets, const gchar *prefix, const gchar *const *values)
{
  if (mesh_content_has_values (values))
    json_array_add_array_element (facets, strings (prefix, values));
}

static void
side_facets (JsonArray *facets, MeshContentSide side)
{
  switch (side)
    {
    case MESH_CONTENT_SIDE_CLIENT:
      group (facets, "client_side:", (const gchar *const[]){ "required", "optional", NULL });
      group (facets, "server_side:", (const gchar *const[]){ "optional", "unsupported", NULL });
      break;
    case MESH_CONTENT_SIDE_SERVER:
      group (facets, "server_side:", (const gchar *const[]){ "required", "optional", NULL });
      group (facets, "client_side:", (const gchar *const[]){ "optional", "unsupported", NULL });
      break;
    case MESH_CONTENT_SIDE_UNIVERSAL:
      group (facets, "", (const gchar *const[]){ "client_side:required", NULL });
      group (facets, "", (const gchar *const[]){ "server_side:required", NULL });
      break;
    case MESH_CONTENT_SIDE_ANY:
      break;
    }
}

static void
append_array (GString *uri, const gchar *parameter, JsonArray *array)
{
  g_autoptr (JsonNode) root = json_node_new (JSON_NODE_ARRAY);
  json_node_take_array (root, array);
  g_autofree gchar *data = json_to_string (root, FALSE);
  mesh_content_append_query (uri, parameter, data);
}

static gchar *
search (const gchar *term, guint sort, guint offset, guint limit, JsonArray *facets)
{
  GString *uri = g_string_new (API "/search");
  mesh_content_append_query (uri, "query", term);
  g_string_append_printf (uri, "&index=%s&offset=%u&limit=%u", sorts[sort < G_N_ELEMENTS (sorts) ? sort : 0].value, offset, limit);
  append_array (uri, "facets", facets);
  return g_string_free_and_steal (uri);
}

gchar *
mesh_modrinth_search_uri (const MeshContentSearch *query)
{
  JsonArray *facets = json_array_new ();
  group (facets, "project_type:", (const gchar *const[]){ mesh_content_type_id (query->type), NULL });
  group (facets, "versions:", query->filters.game_versions);
  if (mesh_content_type_uses_loader (query->type))
    group (facets, "categories:", query->filters.loaders);
  group (facets, "categories:", query->filters.category_ids);
  side_facets (facets, query->filters.side);
  if (query->filters.open_source_only)
    group (facets, "", (const gchar *const[]){ "open_source:true", NULL });
  return search (query->term, query->sort, query->offset, MESH_MODRINTH_PAGE_SIZE, facets);
}

gchar *
mesh_modrinth_modpack_search_uri (const gchar *term, guint sort, guint offset)
{
  JsonArray *facets = json_array_new ();
  group (facets, "", (const gchar *const[]){ "project_type:modpack", NULL });
  return search (term, sort, offset, MESH_MODRINTH_PAGE_SIZE, facets);
}

gchar *
mesh_modrinth_name_search_uri (const gchar *name, guint limit)
{
  JsonArray *facets = json_array_new ();
  group (facets, "", (const gchar *const[]){ "project_type:mod", NULL });
  return search (name, 0, 0, limit, facets);
}

static gchar *
with_id (const gchar *base, const gchar *id, const gchar *suffix)
{
  g_autofree gchar *encoded = g_uri_escape_string (id, NULL, FALSE);
  return g_strconcat (base, encoded, suffix, NULL);
}

gchar *
mesh_modrinth_project_uri (const gchar *project)
{
  return with_id (API "/project/", project, "");
}

gchar *
mesh_modrinth_project_page_uri (const gchar *project)
{
  return with_id ("https://modrinth.com/mod/", project, "");
}

gchar *
mesh_modrinth_versions_uri (const MeshContentVersions *query)
{
  g_autofree gchar *base = with_id (API "/project/", query->project_id, "/version");
  GString *uri = g_string_new (base);
  if (mesh_content_has_values (query->game_versions))
    append_array (uri, "game_versions", strings ("", query->game_versions));
  if (mesh_content_type_uses_loader (query->type) && mesh_content_has_values (query->loaders))
    append_array (uri, "loaders", strings ("", query->loaders));
  return g_string_free_and_steal (uri);
}

gchar *
mesh_modrinth_version_uri (const gchar *version)
{
  return with_id (API "/version/", version, "");
}

gchar *
mesh_modrinth_version_by_hash_uri (const gchar *sha1)
{
  g_autofree gchar *lower = g_ascii_strdown (sha1, -1);
  return with_id (API "/version_file/", lower, "?algorithm=sha1");
}

const gchar *
mesh_modrinth_categories_uri (void)
{
  return API "/tag/category";
}

const gchar *
mesh_modrinth_version_files_uri (void)
{
  return API "/version_files";
}

gboolean
mesh_modrinth_is_version_id (const gchar *candidate)
{
  return candidate && strlen (candidate) == 8 &&
         strspn (candidate, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") == 8;
}

gboolean
mesh_modrinth_is_mrpack_host (const gchar *host)
{
  static const gchar *const hosts[] = { MESH_MODRINTH_CDN_HOST, "github.com", "raw.githubusercontent.com", "gitlab.com", NULL };
  g_autofree gchar *lower = host ? g_ascii_strdown (host, -1) : NULL;
  return lower && g_strv_contains (hosts, lower);
}
