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

#include "mesh-flame-api.h"

#include "mesh-config.h"
#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-download.h"
#include "mesh-json-post.h"
#endif

#define API "https://" MESH_CURSEFORGE_API_HOST "/v1"
#define SITE "https://www.curseforge.com"
#define GAME_ID "432"
#define MODPACK_CLASS "4471"

static const MeshContentSort sorts[] = {
  { "1", "Sort by Featured" },
  { "2", "Sort by Popularity" },
  { "3", "Sort by Last Updated" },
  { "4", "Sort by Name" },
  { "5", "Sort by Author" },
  { "6", "Sort by Downloads" },
  { "7", "Sort by Category" },
  { "8", "Sort by Game Version" },
};

const MeshContentSort *
mesh_curseforge_sorts (gsize *length)
{
  if (length)
    *length = G_N_ELEMENTS (sorts);
  return sorts;
}

static const gchar *
class_id (MeshContentType type)
{
  static const gchar *const classes[] = { "6", "12", "6552", "6945" };
  return (guint) type < G_N_ELEMENTS (classes) ? classes[type] : classes[0];
}

static const gchar *
loader_id (const gchar *name)
{
  if (g_str_equal (name, "forge"))
    return "1";
  if (g_str_equal (name, "fabric"))
    return "4";
  if (g_str_equal (name, "quilt"))
    return "5";
  if (g_str_equal (name, "neoforge"))
    return "6";
  return NULL;
}

static gboolean
numeric_id (const gchar *text)
{
  return *text && strspn (text, "0123456789") == strlen (text);
}

static void
append_id_list (GString *uri, const gchar *key, const gchar *const *values, gboolean loaders)
{
  g_autoptr (GString) ids = g_string_new ("[");
  for (guint i = 0; values && values[i]; ++i)
    {
      const gchar *id = loaders ? loader_id (values[i]) : numeric_id (values[i]) ? values[i]
                                                                                 : NULL;
      if (id)
        {
          if (ids->len > 1)
            g_string_append_c (ids, ',');
          g_string_append (ids, id);
        }
    }
  if (ids->len > 1)
    {
      g_string_append_c (ids, ']');
      mesh_content_append_query (uri, key, ids->str);
    }
}

static GString *
search (const gchar *type, const gchar *term, guint sort, guint offset, guint limit)
{
  GString *uri = g_string_new (API "/mods/search?gameId=" GAME_ID);
  g_string_append_printf (uri, "&classId=%s&index=%u&pageSize=%u&sortField=%s&sortOrder=desc",
                          type, offset, limit, sorts[sort < G_N_ELEMENTS (sorts) ? sort : 0].value);
  mesh_content_append_query (uri, "searchFilter", term);
  return uri;
}

gchar *
mesh_curseforge_search_uri (const MeshContentSearch *query)
{
  GString *uri = search (class_id (query->type), query->term, query->sort, query->offset, MESH_CURSEFORGE_PAGE_SIZE);
  if (mesh_content_has_values (query->filters.game_versions))
    mesh_content_append_query (uri, "gameVersion", query->filters.game_versions[0]);
  if (mesh_content_type_uses_loader (query->type))
    append_id_list (uri, "modLoaderTypes", query->filters.loaders, TRUE);
  append_id_list (uri, "categoryIds", query->filters.category_ids, FALSE);
  return g_string_free_and_steal (uri);
}

static gchar *
project_path (const gchar *base, const gchar *project, const gchar *suffix)
{
  g_autofree gchar *encoded = g_uri_escape_string (project, NULL, FALSE);
  return g_strconcat (base, encoded, suffix, NULL);
}

gchar *
mesh_curseforge_versions_uri (const MeshContentVersions *query)
{
  g_autofree gchar *base = mesh_curseforge_all_files_uri (query->project_id);
  GString *uri = g_string_new (base);
  g_string_append (uri, "?pageSize=10000");
  if (mesh_content_has_values (query->game_versions))
    mesh_content_append_query (uri, "gameVersion", query->game_versions[0]);
  if (mesh_content_type_uses_loader (query->type) && mesh_content_has_values (query->loaders) && !query->loaders[1])
    {
      const gchar *loader = loader_id (query->loaders[0]);
      if (loader)
        mesh_content_append_query (uri, "modLoaderType", loader);
    }
  return g_string_free_and_steal (uri);
}

gchar *
mesh_curseforge_project_uri (const gchar *project)
{
  return project_path (API "/mods/", project, "");
}

gchar *
mesh_curseforge_description_uri (const gchar *project)
{
  return project_path (API "/mods/", project, "/description");
}

gchar *
mesh_curseforge_categories_uri (MeshContentType type)
{
  return g_strconcat (API "/categories?gameId=" GAME_ID "&classId=", class_id (type), NULL);
}

gchar *
mesh_curseforge_project_page_uri (const gchar *project)
{
  return project_path (SITE "/projects/", project, "");
}

gchar *
mesh_curseforge_all_files_uri (const gchar *project)
{
  return project_path (API "/mods/", project, "/files");
}

static gchar *
file_path (const gchar *base, const gchar *project, const gchar *file, const gchar *suffix)
{
  g_autofree gchar *prefix = project_path (base, project, "/files/");
  return project_path (prefix, file, suffix);
}

gchar *
mesh_curseforge_file_uri (const gchar *project, const gchar *file)
{
  return file_path (API "/mods/", project, file, "");
}

gchar *
mesh_curseforge_changelog_uri (const gchar *project, const gchar *file)
{
  return file_path (API "/mods/", project, file, "/changelog");
}

gchar *
mesh_curseforge_browser_download_uri (const gchar *project, const gchar *file)
{
  return file_path (SITE "/api/v1/mods/", project, file, "/download");
}

gchar *
mesh_curseforge_modpack_search_uri (const gchar *term, guint sort, guint offset)
{
  return g_string_free_and_steal (search (MODPACK_CLASS, term, sort, offset, MESH_CURSEFORGE_PAGE_SIZE));
}

gchar *
mesh_curseforge_name_search_uri (const gchar *name, guint limit)
{
  return g_string_free_and_steal (search (class_id (MESH_CONTENT_MOD), name, 1, 0, limit));
}

const gchar *
mesh_curseforge_fingerprints_uri (void)
{
  return API "/fingerprints";
}

const gchar *
mesh_curseforge_projects_uri (void)
{
  return API "/mods";
}

#ifdef MESH_MODPLATFORM_HTTP
MeshNetAction *
mesh_curseforge_get (SoupSession *session, const gchar *uri)
{
  const MeshDownloadOptions options = {
    .uri = uri,
    .flags = MESH_DOWNLOAD_NO_MIRRORS,
    .curseforge_key = mesh_build_config.curseforge_api_key,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 },
  };
  return mesh_download_new (session, &options);
}

void
mesh_curseforge_post_async (SoupSession *session, const gchar *uri, GBytes *body, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  const MeshJsonPostOptions options = { .uri = uri, .curseforge_key = mesh_build_config.curseforge_api_key };
  mesh_json_post_async (session, &options, body, cancellable, NULL, NULL, callback, data);
}

GBytes *
mesh_curseforge_post_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  return mesh_json_post_finish (session, result, error);
}
#endif
