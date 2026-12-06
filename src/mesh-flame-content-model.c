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

#include "mesh-flame-content-model.h"
#include "mesh-flame-api.h"

static const gchar *
field (JsonObject *object, const gchar *key)
{
  return object ? mesh_json_require_string (json_object_get_member (object, key), key, NULL) : NULL;
}

const gchar *
mesh_curseforge_sha1 (JsonObject *file)
{
  JsonArray *hashes = mesh_json_require_array (json_object_get_member (file, "hashes"), "hashes", NULL);
  for (guint i = 0; hashes && i < json_array_get_length (hashes); ++i)
    {
      JsonObject *hash = mesh_json_require_object (json_array_get_element (hashes, i), "hash", NULL);
      if (hash && json_object_get_int_member_with_default (hash, "algo", 0) == 1)
        return field (hash, "value");
    }
  return NULL;
}

MeshContentProject *
mesh_curseforge_parse_project (JsonObject *object)
{
  gint64 number;
  if (!mesh_json_require_integer (json_object_get_member (object, "id"), "project id", 1, G_MAXINT64, &number, NULL))
    return NULL;
  const gchar *name = field (object, "name");
  if (!name || !*name)
    return NULL;
  g_autofree gchar *id = g_strdup_printf ("%" G_GINT64_FORMAT, number);
  g_autoptr (GString) authors = g_string_new (NULL);
  JsonArray *rows = mesh_json_require_array (json_object_get_member (object, "authors"), "authors", NULL);
  for (guint i = 0; rows && i < json_array_get_length (rows); ++i)
    {
      JsonObject *author = mesh_json_require_object (json_array_get_element (rows, i), "author", NULL);
      const gchar *text = field (author, "name");
      if (text && *text)
        {
          if (authors->len)
            g_string_append (authors, ", ");
          g_string_append (authors, text);
        }
    }
  JsonObject *links = mesh_json_require_object (json_object_get_member (object, "links"), "links", NULL);
  JsonObject *logo = mesh_json_require_object (json_object_get_member (object, "logo"), "logo", NULL);
  const MeshContentProjectInfo info = {
    id, name, field (object, "slug"), field (object, "summary"), authors->str,
    field (links ? links : object, "websiteUrl"), field (logo, "thumbnailUrl")
  };
  return mesh_content_project_new (&info);
}

MeshDownloadItem *
mesh_curseforge_parse_version (JsonObject *file, const MeshContentProjectInfo *project)
{
  gint64 number;
  if (!mesh_json_require_integer (json_object_get_member (file, "id"), "file id", 1, G_MAXINT64, &number, NULL))
    return NULL;
  const gchar *filename = field (file, "fileName");
  if (!filename || !*filename)
    filename = field (file, "FileNameOnDisk");
  if (!filename || !*filename)
    return NULL;
  g_autofree gchar *id = g_strdup_printf ("%" G_GINT64_FORMAT, number);
  const gchar *url = field (file, "downloadUrl");
  if (!url || !*url)
    url = field (file, "DownloadURL");
  const gboolean browser = !url || !*url;
  g_autofree gchar *browser_url = browser && project && project->id ? mesh_curseforge_browser_download_uri (project->id, id) : NULL;
  static const gchar *const types[] = { "", "release", "beta", "alpha" };
  const guint64 release = json_object_get_int_member_with_default (file, "releaseType", 0);
  const gchar *display = field (file, "displayName");
  MeshModOrigin origin = {
    .filename = (gchar *) filename,
    .platform = "curseforge",
    .project_id = project ? (gchar *) project->id : NULL,
    .version_id = id,
    .name = project && project->name ? (gchar *) project->name : (gchar *) filename,
    .slug = project ? (gchar *) project->slug : NULL,
    .download_url = browser ? browser_url : (gchar *) url,
    .sha1 = (gchar *) mesh_curseforge_sha1 (file),
    .file_size = json_object_get_int_member_with_default (file, "fileLength", 0),
    .version_number = (gchar *) display,
  };
  const MeshDownloadItem item = { .origin = &origin, .browser_download_only = browser, .version_type = (gchar *) types[release < G_N_ELEMENTS (types) ? release : 0] };
  return mesh_download_item_copy (&item);
}
