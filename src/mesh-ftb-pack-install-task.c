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

#include "mesh-ftb-pack-install-task.h"
#include "mesh-config.h"
#include "mesh-pack-contents.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const gchar *const *pack = data;
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *archive = g_build_filename (stage, ".ftb.zip", NULL);
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  g_autofree gchar *jars = g_build_filename (stage, ".ftb-jar-mods", NULL);
  if (!mesh_pack_download_file (pack[0], NULL, archive, NULL, cancel, error))
    return FALSE;
  const gint64 limit = G_GINT64_CONSTANT (16) << 30;
  g_autoptr (GPtrArray) files = mesh_zip_extract (archive, "minecraft/", game, limit, cancel, NULL, NULL, error);
  if (!files)
    return FALSE;
  g_autoptr (GPtrArray) mods = mesh_zip_extract (archive, "instMods/", jars, limit, cancel, NULL, NULL, error);
  if (!mods || !mesh_fs_remove (archive, error))
    return FALSE;
  g_autoptr (GHashTable) components = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  g_hash_table_insert (components, "net.minecraft", g_strdup (pack[1]));
  g_autofree gchar *manifest = g_build_filename (game, "pack.json", NULL);
  if (g_file_test (manifest, G_FILE_TEST_IS_REGULAR))
    {
      g_autoptr (JsonNode) doc = mesh_json_read (manifest, TRUE, error);
      JsonObject *object = doc ? mesh_json_require_object (doc, "FTB pack", error) : NULL;
      if (!object)
        return FALSE;
      JsonArray *libraries = mesh_json_require_array (json_object_get_member (object, "libraries"), "FTB libraries", NULL);
      for (guint i = 0; libraries && i < json_array_get_length (libraries); ++i)
        {
          JsonObject *entry = mesh_json_require_object (json_array_get_element (libraries, i), "FTB library", NULL);
          const gchar *name = entry ? json_object_get_string_member_with_default (entry, "name", NULL) : NULL;
          if (!name || !g_str_has_prefix (name, "net.minecraftforge:"))
            continue;
          g_auto (GStrv) coordinate = g_strsplit (name, ":", 4);
          if (g_strv_length (coordinate) < 3)
            continue;
          g_autofree gchar *prefix = g_strconcat (pack[1], "-", NULL);
          const gchar *version = coordinate[2];
          if (g_str_has_prefix (version, prefix))
            version += strlen (prefix);
          g_hash_table_insert (components, "net.minecraftforge", g_strndup (version, strcspn (version, "-")));
          if (!mesh_fs_remove (manifest, error))
            return FALSE;
          break;
        }
    }
  if (!mesh_pack_write_profile (task, components, error))
    return FALSE;
  if (mods->len)
    {
      g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (stage, NULL, NULL);
      g_autofree gchar *destination = g_build_filename (stage, "jarmods", NULL);
      if (!mesh_pack_profile_reload (profile, error))
        return FALSE;
      for (guint i = 0; i < mods->len; ++i)
        if (!mesh_pack_profile_install_jar (profile, mods->pdata[i], destination, FALSE, error))
          return FALSE;
      if (!mesh_fs_remove (jars, error))
        return FALSE;
    }
  return mesh_pack_record_source (task, "legacy-ftb", pack[2], pack[3], pack[4], pack[4], pack[0], error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_ftb_install_new (const MeshFtbPack *pack, const gchar *version)
{
  g_return_val_if_fail (pack && pack->directory && pack->file && version, NULL);
  g_autofree gchar *directory = g_uri_escape_string (pack->directory, NULL, FALSE);
  g_autofree gchar *release = g_uri_escape_string (version, NULL, FALSE);
  g_autofree gchar *file = g_uri_escape_string (pack->file, NULL, FALSE);
  g_strdelimit (release, ".", '_');
  gchar **options = g_new0 (gchar *, 6);
  options[0] = g_strdup_printf ("%s%s/%s/%s/%s", mesh_build_config.legacy_ftb_cdn_base_url,
                                pack->type == MESH_FTB_PRIVATE ? "privatepacks" : "modpacks", directory, release, file);
  options[1] = g_strdup (pack->minecraft ? pack->minecraft : "");
  options[2] = g_strdup (pack->directory);
  options[3] = g_strdup (pack->name ? pack->name : "");
  options[4] = g_strdup (version);
  return mesh_pack_install_task_new (install, options, (GDestroyNotify) g_strfreev);
}
