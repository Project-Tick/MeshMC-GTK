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

#include "mesh-modrinth-content-model.h"
#include "mesh-modrinth-api.h"

#include <hoedown/document.h>
#include <hoedown/html.h>

static const gchar *
field (JsonObject *object, const gchar *key)
{
  return object ? mesh_json_require_string (json_object_get_member (object, key), key, NULL) : NULL;
}

MeshContentProject *
mesh_modrinth_parse_project (JsonObject *object)
{
  const gchar *id = field (object, "project_id");
  if (!id || !*id)
    id = field (object, "id");
  const gchar *name = field (object, "title");
  if (!id || !*id || !name || !*name)
    return NULL;
  const gchar *slug = field (object, "slug");
  const gchar *icon = field (object, "icon_url");
  if (!icon || !*icon)
    icon = field (object, "raw_icon_url");
  g_autofree gchar *site = mesh_modrinth_project_page_uri (slug && *slug ? slug : id);
  const MeshContentProjectInfo info = {
    id,
    name,
    slug,
    field (object, "description"),
    field (object, "author"),
    site,
    icon,
  };
  return mesh_content_project_new (&info);
}

JsonObject *
mesh_modrinth_primary_file (JsonObject *version)
{
  JsonArray *files = mesh_json_require_array (json_object_get_member (version, "files"), "files", NULL);
  for (guint i = 0; files && i < json_array_get_length (files); ++i)
    {
      JsonObject *file = mesh_json_require_object (json_array_get_element (files, i), "version file", NULL);
      if (file && (json_array_get_length (files) == 1 || json_object_get_boolean_member_with_default (file, "primary", FALSE)))
        return file;
    }
  return NULL;
}

MeshDownloadItem *
mesh_modrinth_parse_version (JsonObject *version, const MeshContentProjectInfo *project)
{
  JsonObject *file = mesh_modrinth_primary_file (version);
  const gchar *url = field (file, "url");
  const gchar *filename = field (file, "filename");
  const gchar *id = field (version, "id");
  if (!url || !*url || !filename || !*filename || !id || !*id)
    return NULL;
  JsonObject *hashes = mesh_json_require_object (json_object_get_member (file, "hashes"), "hashes", NULL);
  MeshModOrigin origin = {
    .filename = (gchar *) filename,
    .platform = "modrinth",
    .project_id = (gchar *) (project && project->id ? project->id : field (version, "project_id")),
    .version_id = (gchar *) id,
    .name = (gchar *) (project && project->name ? project->name : field (version, "name")),
    .slug = project ? (gchar *) project->slug : NULL,
    .download_url = (gchar *) url,
    .version_number = (gchar *) field (version, "version_number"),
    .sha1 = (gchar *) field (hashes, "sha1"),
    .file_size = json_object_get_int_member_with_default (file, "size", 0),
  };
  const MeshDownloadItem item = { .origin = &origin, .version_type = (gchar *) field (version, "version_type") };
  return mesh_download_item_copy (&item);
}

gchar *
mesh_modrinth_render_description (const gchar *markdown)
{
  if (!markdown || !*markdown)
    return g_strdup ("");
  hoedown_renderer *renderer = hoedown_html_renderer_new (0, 0);
  hoedown_document *document = hoedown_document_new (renderer,
                                                     HOEDOWN_EXT_TABLES | HOEDOWN_EXT_FENCED_CODE |
                                                         HOEDOWN_EXT_AUTOLINK | HOEDOWN_EXT_STRIKETHROUGH |
                                                         HOEDOWN_EXT_NO_INTRA_EMPHASIS,
                                                     16);
  hoedown_buffer *body = hoedown_buffer_new (4096);
  hoedown_document_render (document, body, (const uint8_t *) markdown, strlen (markdown));
  gchar *html = g_strdup (hoedown_buffer_cstr (body));
  hoedown_buffer_free (body);
  hoedown_document_free (document);
  hoedown_html_renderer_free (renderer);
  return html;
}
