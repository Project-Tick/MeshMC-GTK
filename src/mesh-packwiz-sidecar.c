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

#include "mesh-packwiz-sidecar.h"

#include <stdlib.h>
#include <toml.h>

#include "mesh-json-format.h"

#define SUFFIX ".pw.toml"

G_DEFINE_AUTOPTR_CLEANUP_FUNC (toml_table_t, toml_free)

gboolean
mesh_packwiz_is_sidecar (const gchar *filename)
{
  gsize length = strlen (filename);
  return length > strlen (SUFFIX) && g_ascii_strcasecmp (filename + length - strlen (SUFFIX), SUFFIX) == 0;
}

gchar *
mesh_packwiz_slug (const gchar *filename)
{
  return mesh_packwiz_is_sidecar (filename) ? g_strndup (filename, strlen (filename) - strlen (SUFFIX)) : NULL;
}

static gchar *
safe_basename (const gchar *text)
{
  if (!text || !g_utf8_validate (text, -1, NULL))
    return NULL;
  g_autoptr (GString) value = g_string_new (NULL);
  for (const gchar *p = text; *p; p = g_utf8_next_char (p))
    {
      gunichar c = g_utf8_get_char (p);
      if (g_unichar_isalnum (c) || c == '_' || c == '.')
        g_string_append_unichar (value, g_unichar_tolower (c));
      else if (value->len && value->str[value->len - 1] != '-')
        g_string_append_c (value, '-');
    }
  if (value->len && value->str[value->len - 1] == '-')
    g_string_truncate (value, value->len - 1);
  return mesh_meta_valid_segment (value->str) ? g_string_free (g_steal_pointer (&value), FALSE) : NULL;
}

gchar *
mesh_packwiz_filename (const MeshModOrigin *origin, gboolean fallback)
{
  g_autofree gchar *slug = fallback ? NULL : safe_basename (origin->slug);
  if (!slug)
    {
      g_autofree gchar *base = mesh_mod_canonical_filename (origin->filename);
      gchar *extension = strrchr (base, '.');
      if (extension && extension != base)
        *extension = '\0';
      slug = safe_basename (base);
    }
  return slug ? g_strconcat (slug, SUFFIX, NULL) : NULL;
}

static void
write_string (GString *out, const gchar *key, const gchar *value)
{
  if (!value)
    return;
  g_string_append_printf (out, "%s = \"", key);
  for (const gchar *p = value; *p; ++p)
    {
      switch (*p)
        {
        case '"':
          g_string_append (out, "\\\"");
          break;
        case '\\':
          g_string_append (out, "\\\\");
          break;
        case '\n':
          g_string_append (out, "\\n");
          break;
        case '\r':
          g_string_append (out, "\\r");
          break;
        case '\t':
          g_string_append (out, "\\t");
          break;
        default:
          if ((guchar) *p < 0x20 || *p == 0x7f)
            g_string_append_printf (out, "\\u%04X", (guint) (guchar) *p);
          else
            g_string_append_c (out, *p);
          break;
        }
    }
  g_string_append (out, "\"\n");
}

GBytes *
mesh_packwiz_serialize (const MeshModOrigin *origin)
{
  if (!origin->filename || !*origin->filename)
    return NULL;
  g_autoptr (GString) out = g_string_new (NULL);
  const gboolean curseforge = origin->platform && g_ascii_strcasecmp (origin->platform, "curseforge") == 0;
  const gboolean modrinth = origin->platform && g_ascii_strcasecmp (origin->platform, "modrinth") == 0;
  gint64 project_num, version_num;
  const gboolean curse_ids = curseforge && origin->project_id && origin->version_id &&
                             g_ascii_string_to_signed (origin->project_id, 10, 1, G_MAXINT64, &project_num, NULL) &&
                             g_ascii_string_to_signed (origin->version_id, 10, 1, G_MAXINT64, &version_num, NULL);
  const gboolean modrinth_ids = modrinth && origin->project_id && *origin->project_id &&
                                origin->version_id && *origin->version_id;
  write_string (out, "name", origin->name ? origin->name : "");
  write_string (out, "filename", origin->filename);
  write_string (out, "side", origin->side && *origin->side ? origin->side : NULL);
  write_string (out, "x-meshmc-slug", origin->slug);
  write_string (out, "x-meshmc-version-number", origin->version_number);
  if (!curse_ids && !modrinth_ids)
    {
      write_string (out, "x-meshmc-platform", origin->platform);
      write_string (out, "x-meshmc-project-id", origin->project_id);
      write_string (out, "x-meshmc-version-id", origin->version_id);
    }
  if (curseforge)
    write_string (out, "x-meshmc-download-url", origin->download_url);
  if (origin->dependency)
    g_string_append (out, "x-meshmc-dependency = true\n");
  if (origin->file_size > 0)
    g_string_append_printf (out, "x-meshmc-file-size = %" G_GINT64_FORMAT "\n", origin->file_size);
  g_autoptr (GDateTime) now = origin->installed_at ? NULL : g_date_time_new_now_utc ();
  g_autofree gchar *stamp = g_date_time_format_iso8601 (now ? now : origin->installed_at);
  write_string (out, "x-meshmc-installed-at", stamp);
  g_string_append (out, "\n[download]\n");
  write_string (out, "mode", curseforge ? "metadata:curseforge" : "url");
  if (!curseforge)
    write_string (out, "url", origin->download_url);
  if (origin->sha1 && *origin->sha1)
    {
      g_autofree gchar *lower = g_ascii_strdown (origin->sha1, -1);
      write_string (out, "hash-format", "sha1");
      write_string (out, "hash", lower);
    }
  else if (origin->hash_format && *origin->hash_format && origin->hash && *origin->hash)
    {
      g_autofree gchar *lower = g_ascii_strdown (origin->hash_format, -1);
      write_string (out, "hash-format", lower);
      write_string (out, "hash", origin->hash);
    }
  if (curse_ids)
    g_string_append_printf (out, "\n[update.curseforge]\nproject-id = %" G_GINT64_FORMAT "\nfile-id = %" G_GINT64_FORMAT "\n",
                            project_num, version_num);
  if (modrinth_ids)
    {
      g_string_append (out, "\n[update.modrinth]\n");
      write_string (out, "mod-id", origin->project_id);
      write_string (out, "version", origin->version_id);
    }
  return g_string_free_to_bytes (g_steal_pointer (&out));
}

static gchar *
read_string (toml_table_t *root, const gchar *key)
{
  toml_datum_t datum = toml_string_in (root, key);
  if (!datum.ok)
    return NULL;
  gchar *text = g_strdup (datum.u.s);
  free (datum.u.s);
  return text;
}

static gchar *
read_id (toml_table_t *root, const gchar *key)
{
  gchar *text = read_string (root, key);
  if (text)
    return text;
  toml_datum_t integer = toml_int_in (root, key);
  return integer.ok ? g_strdup_printf ("%" G_GINT64_FORMAT, integer.u.i) : NULL;
}

MeshModOrigin *
mesh_packwiz_parse (GBytes *bytes, const gchar *slug_hint, GError **error)
{
  gsize size;
  const gchar *raw = g_bytes_get_data (bytes, &size);
  g_autofree gchar *text = size ? g_strndup (raw, size) : g_strdup ("");
  char why[256] = { 0 };
  g_autoptr (toml_table_t) root = toml_parse (text, why, sizeof why);
  if (!root)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid packwiz sidecar: %s", why);
      return NULL;
    }
  g_autoptr (MeshModOrigin) origin = g_new0 (MeshModOrigin, 1);
  origin->filename = read_string (root, "filename");
  if (!mesh_meta_valid_segment (origin->filename))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "The packwiz sidecar has no valid filename");
      return NULL;
    }
  origin->name = read_string (root, "name");
  origin->side = read_string (root, "side");
  origin->slug = read_string (root, "x-meshmc-slug");
  if (!origin->slug)
    origin->slug = g_strdup (slug_hint);
  origin->version_number = read_string (root, "x-meshmc-version-number");
  toml_table_t *download = toml_table_in (root, "download");
  if (download)
    {
      origin->download_url = read_string (download, "url");
      origin->hash_format = read_string (download, "hash-format");
      origin->hash = read_string (download, "hash");
      if (origin->hash_format && g_ascii_strcasecmp (origin->hash_format, "sha1") == 0 && origin->hash)
        origin->sha1 = g_ascii_strdown (origin->hash, -1);
    }
  if (!origin->download_url)
    origin->download_url = read_string (root, "x-meshmc-download-url");
  toml_table_t *update = toml_table_in (root, "update");
  toml_table_t *curseforge = update ? toml_table_in (update, "curseforge") : NULL;
  toml_table_t *modrinth = update ? toml_table_in (update, "modrinth") : NULL;
  if (curseforge || modrinth)
    {
      origin->platform = g_strdup (curseforge ? "curseforge" : "modrinth");
      origin->project_id = read_id (curseforge ? curseforge : modrinth, curseforge ? "project-id" : "mod-id");
      origin->version_id = read_id (curseforge ? curseforge : modrinth, curseforge ? "file-id" : "version");
    }
  else
    {
      origin->platform = read_string (root, "x-meshmc-platform");
      origin->project_id = read_string (root, "x-meshmc-project-id");
      origin->version_id = read_string (root, "x-meshmc-version-id");
    }
  toml_datum_t dep = toml_bool_in (root, "x-meshmc-dependency");
  toml_datum_t length = toml_int_in (root, "x-meshmc-file-size");
  origin->dependency = dep.ok && dep.u.b;
  origin->file_size = length.ok ? length.u.i : 0;
  g_autofree gchar *stamp = read_string (root, "x-meshmc-installed-at");
  origin->installed_at = stamp ? g_date_time_new_from_iso8601 (stamp, NULL) : NULL;
  return g_steal_pointer (&origin);
}
