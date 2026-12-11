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

#include "mesh-atl-pack-install-task.h"
#include "mesh-atl-pack-manifest.h"
#include "mesh-commandline.h"
#include "mesh-config.h"
#include "mesh-json-format.h"
#include "mesh-pack-contents.h"
#include "mesh-pack-profile.h"
#include "mesh-zip.h"

typedef struct
{
  gchar *pack;
  gchar *version;
  gchar *loader;
  gchar **optional;
  JsonObject *manifest;
} Options;

static void
options_free (gpointer data)
{
  Options *options = data;
  g_free (options->pack);
  g_free (options->version);
  g_free (options->loader);
  g_strfreev (options->optional);
  g_clear_pointer (&options->manifest, json_object_unref);
  g_free (options);
}

static const gchar *
field (JsonObject *obj, const gchar *name)
{
  return obj ? json_object_get_string_member_with_default (obj, name, "") : "";
}

static gchar *
download_uri (JsonObject *entry, GError **error)
{
  const gchar *type = field (entry, "download");
  const gchar *url = field (entry, "url");
  if (g_str_equal (type, "server") && *url)
    return g_strconcat (mesh_build_config.atl_download_server_url, url, NULL);
  if (g_str_equal (type, "direct") && *url)
    return g_strdup (url);
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "ATLauncher file %s uses download method %s", field (entry, "file"), type);
  return NULL;
}

static gboolean
libraries_and_arguments (MeshPackProfile *profile, JsonObject *root, GHashTable *selected, GError **error)
{
  g_autoptr (JsonObject) patch = json_object_new ();
  JsonArray *libs = mesh_json_require_array (json_object_get_member (root, "libraries"), "libraries", NULL);
  JsonArray *records = json_array_new ();
  json_object_set_array_member (patch, "libraries", records);
  for (guint i = 0; libs && i < json_array_get_length (libs); ++i)
    {
      JsonObject *lib = json_array_get_object_element (libs, i);
      g_autofree gchar *uri = download_uri (lib, error);
      if (!uri)
        return FALSE;
      const gchar *server = field (lib, "server");
      g_auto (GStrv) segments = g_strsplit (server, "/", -1);
      guint length = g_strv_length (segments);
      g_autofree gchar *coordinate = NULL;
      if (length >= 4)
        {
          g_autofree gchar *version = g_strdup (segments[length - 2]);
          g_autofree gchar *artifact = g_strdup (segments[length - 3]);
          g_autoptr (GString) group = g_string_new (segments[0]);
          for (guint part = 1; part + 3 < length; ++part)
            g_string_append_printf (group, ".%s", segments[part]);
          coordinate = g_strdup_printf ("%s:%s:%s", group->str, artifact, version);
        }
      else
        {
          g_autofree gchar *digest = g_compute_checksum_for_string (G_CHECKSUM_SHA1, uri, -1);
          coordinate = g_strdup_printf ("org.gnome.gitlab.msduman.meshmc.atlauncher:%s:1", digest);
        }
      JsonObject *record = json_object_new ();
      json_object_set_string_member (record, "name", coordinate);
      json_object_set_string_member (record, "MMC-absoluteUrl", uri);
      json_array_add_object_element (records, record);
    }
  JsonObject *main = mesh_json_require_object (json_object_get_member (root, "mainClass"), "mainClass", NULL);
  JsonObject *args = mesh_json_require_object (json_object_get_member (root, "extraArguments"), "arguments", NULL);
  const gchar *main_class = field (main, "mainClass");
  const gchar *arguments = field (args, "arguments");
  if (*main_class && (!*field (main, "depends") || g_hash_table_contains (selected, field (main, "depends"))))
    json_object_set_string_member (patch, "mainClass", main_class);
  if (*arguments && (!*field (args, "depends") || g_hash_table_contains (selected, field (args, "depends"))))
    {
      g_auto (GStrv) tokens = mesh_command_split (arguments);
      JsonArray *tweaks = json_array_new ();
      for (guint i = 0; tokens && tokens[i]; ++i)
        {
          if (g_str_has_prefix (tokens[i], "--tweakClass="))
            json_array_add_string_element (tweaks, tokens[i] + strlen ("--tweakClass="));
          else if (g_str_equal (tokens[i], "--tweakClass") && tokens[i + 1])
            json_array_add_string_element (tweaks, tokens[++i]);
        }
      json_object_set_array_member (patch, "+tweakers", tweaks);
    }
  if (!json_array_get_length (records) && json_object_get_size (patch) == 1)
    return TRUE;
  const gchar *uid = "org.gnome.gitlab.msduman.MeshMC.atlauncher.pack";
  if (!mesh_pack_profile_install_empty (profile, uid, "ATLauncher Pack", error))
    return FALSE;
  json_object_set_string_member (patch, "uid", uid);
  json_object_set_string_member (patch, "name", "ATLauncher Pack");
  json_object_set_string_member (patch, "version", "1");
  g_autofree gchar *path = mesh_pack_profile_patch_path (profile, uid);
  g_autoptr (JsonNode) root_node = json_node_new (JSON_NODE_OBJECT);
  json_node_take_object (root_node, g_steal_pointer (&patch));
  return mesh_json_write (root_node, path, error);
}

static gchar *
loader_choice (JsonObject *loader, const gchar *uid, const gchar *minecraft, GCancellable *cancel, GError **error)
{
  const gboolean recommended = json_object_get_boolean_member_with_default (loader, "recommended", FALSE);
  g_autofree gchar *uri = g_strconcat (mesh_build_config.meta_url, uid, "/index.json", NULL);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (uri, FALSE, cancel, error);
  g_autoptr (JsonNode) root = bytes ? mesh_json_parse (bytes, TRUE, error) : NULL;
  JsonObject *object = root ? mesh_json_require_object (root, "loader versions", error) : NULL;
  JsonArray *versions = object ? mesh_json_require_array (json_object_get_member (object, "versions"), "loader versions", error) : NULL;
  if (!versions)
    return NULL;
  for (guint i = 0; i < json_array_get_length (versions); ++i)
    {
      JsonObject *entry = mesh_json_require_object (json_array_get_element (versions, i), "loader version", NULL);
      if (!entry || (recommended && !json_object_get_boolean_member_with_default (entry, "recommended", FALSE)))
        continue;
      JsonArray *requires = mesh_json_require_array (json_object_get_member (entry, "requires"), "requires", NULL);
      gboolean usable = TRUE;
      for (guint j = 0; requires && j < json_array_get_length (requires); ++j)
        {
          JsonObject *dep = mesh_json_require_object (json_array_get_element (requires, j), "requirement", NULL);
          if (g_str_equal (field (dep, "uid"), "net.minecraft") && *field (dep, "equals") && !g_str_equal (field (dep, "equals"), minecraft))
            usable = FALSE;
        }
      if (usable && *field (entry, "version"))
        return g_strdup (field (entry, "version"));
    }
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "No compatible ATLauncher loader for %s", minecraft);
  return NULL;
}

static gboolean
add_mod (JsonObject *mod, const gchar *minecraft, const gchar *stage, const gchar *game, GPtrArray *jars, GCancellable *cancel, GError **error)
{
  const gchar *type = field (mod, "type");
  const gchar *filename = field (mod, "file");
  if (g_str_equal (type, "millenaire") || g_str_equal (type, "mcpc"))
    return TRUE;
  if (!mesh_meta_valid_segment (filename))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid ATLauncher mod filename");
      return FALSE;
    }
  g_autofree gchar *uri = download_uri (mod, error);
  if (!uri)
    return FALSE;
  const gchar *md5 = field (mod, "md5");
  const MeshNetValidation check = { .algorithm = G_CHECKSUM_MD5, .expected_digest = *md5 ? md5 : NULL };
  const gboolean extract = g_str_equal (type, "extract") || g_str_has_suffix (type, "packextract");
  const gboolean decomp = g_str_equal (type, "decomp");
  const gchar *target_type = g_str_equal (type, "extract") ? field (mod, "extractTo") : decomp ? field (mod, "decompType")
                                                                                               : type;
  g_autofree gchar *variable = NULL;
  const gchar *relative = *target_type ? mesh_atl_mod_directory (target_type, minecraft, &variable) : "";
  if (!relative)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Unsupported ATLauncher file type: %s", target_type);
      return FALSE;
    }
  g_autofree gchar *directory = mesh_fs_path_inside (game, relative);
  if (!directory)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid ATLauncher extraction directory");
      return FALSE;
    }
  if (extract || decomp)
    {
      g_autofree gchar *temp = g_build_filename (stage, ".atl-mod.zip", NULL);
      if (!mesh_pack_download_file (uri, NULL, temp, &check, cancel, error))
        return FALSE;
      if (decomp)
        {
          const gchar *entry = field (mod, "decompFile");
          g_autofree gchar *path = mesh_fs_path_inside (directory, entry);
          if (!path || !*entry)
            {
              g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid ATLauncher decomp path");
              return FALSE;
            }
          if (!mesh_zip_extract_file (temp, entry, path, error))
            return FALSE;
        }
      else
        {
          const gchar *folder = field (mod, "extractFolder");
          g_autoptr (GString) slashed = g_string_new (folder);
          g_string_replace (slashed, "%s%", "/", 0);
          const gchar *prefix = slashed->str;
          while (*prefix == '/')
            ++prefix;
          g_autofree gchar *path = *prefix ? mesh_pack_contents_normalize (prefix) : NULL;
          if (*prefix && !path)
            {
              g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_FILENAME, "Invalid ATLauncher archive prefix");
              return FALSE;
            }
          g_autofree gchar *match = path ? g_strconcat (path, "/", NULL) : NULL;
          g_autoptr (GPtrArray) files = mesh_zip_extract (temp, match, directory, G_GINT64_CONSTANT (16) << 30, cancel, NULL, NULL, error);
          if (!files)
            return FALSE;
        }
      return mesh_fs_remove (temp, error);
    }

  gboolean jarmod = g_str_equal (relative, "jarmods");
  g_autofree gchar *destination = jarmod ? g_build_filename (stage, ".atl-jars", filename, NULL) : g_build_filename (directory, filename, NULL);
  if (!mesh_pack_download_file (uri, NULL, destination, &check, cancel, error))
    return FALSE;
  if (jarmod)
    g_ptr_array_add (jars, g_steal_pointer (&destination));
  return TRUE;
}

gchar *
mesh_atl_manifest_uri (const gchar *pack, const gchar *version)
{
  g_autofree gchar *encoded_pack = g_uri_escape_string (pack, NULL, FALSE);
  g_autofree gchar *encoded_version = g_uri_escape_string (version, NULL, FALSE);
  return g_strdup_printf ("%spacks/%s/versions/%s/Configs.json", mesh_build_config.atl_download_server_url,
                          encoded_pack, encoded_version);
}

static gboolean
install (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error)
{
  const Options *opt = data;
  const gchar *stage = mesh_instance_task_options (task)->staging_path;
  g_autofree gchar *uri = mesh_atl_manifest_uri (opt->pack, opt->version);
  g_autoptr (GBytes) manifest = opt->manifest ? NULL : mesh_pack_fetch_bytes (uri, FALSE, cancel, error);
  g_autoptr (JsonObject) root = opt->manifest ? json_object_ref (opt->manifest) : manifest ? mesh_atl_manifest_parse (manifest, error)
                                                                                           : NULL;
  if (!root)
    return FALSE;
  const gchar *minecraft = field (root, "minecraft");
  g_autofree gchar *game = g_build_filename (stage, ".minecraft", NULL);
  if (!json_object_get_boolean_member_with_default (root, "noConfigs", FALSE))
    {
      g_autofree gchar *base = g_strndup (uri, strlen (uri) - 4);
      g_autofree gchar *url = g_strconcat (base, "zip", NULL);
      g_autofree gchar *config = g_build_filename (stage, ".atl-configs.zip", NULL);
      JsonObject *checks = mesh_json_require_object (json_object_get_member (root, "configs"), "configs", NULL);
      const gint64 size = checks ? json_object_get_int_member_with_default (checks, "filesize", 0) : 0;
      const MeshNetValidation check = { .algorithm = G_CHECKSUM_SHA1, .expected_digest = *field (checks, "sha1") ? field (checks, "sha1") : NULL, .require_exact_size = size > 0, .maximum_size = size > 0 ? (guint64) size : 0 };
      if (!mesh_pack_download_file (url, NULL, config, &check, cancel, error))
        return FALSE;
      g_autoptr (GPtrArray) files = mesh_zip_extract (config, NULL, game, G_GINT64_CONSTANT (16) << 30, cancel, NULL, NULL, error);
      if (!files || !mesh_fs_remove (config, error))
        return FALSE;
    }

  g_autoptr (GHashTable) components = g_hash_table_new_full (g_str_hash, g_str_equal, NULL, g_free);
  g_hash_table_insert (components, "net.minecraft", g_strdup (minecraft));
  JsonObject *loader = mesh_json_require_object (json_object_get_member (root, "loader"), "ATLauncher loader", NULL);
  if (loader && *field (loader, "type"))
    {
      const gchar *type = field (loader, "type");
      const gchar *uid = g_str_equal (type, "forge") ? "net.minecraftforge" : g_str_equal (type, "neoforge") ? "net.neoforged"
                                                                          : g_str_equal (type, "fabric")     ? "net.fabricmc.fabric-loader"
                                                                                                             : NULL;
      if (!uid)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Unknown ATLauncher loader: %s", type);
          return FALSE;
        }
      JsonObject *meta = mesh_json_require_object (json_object_get_member (loader, "metadata"), "loader metadata", NULL);
      const gchar *pinned = field (meta, g_str_equal (type, "fabric") ? "loader" : "version");
      gchar *choice = opt->loader && *opt->loader ? g_strdup (opt->loader) : *pinned ? g_strdup (pinned)
                                                                                     : loader_choice (meta ? meta : loader, uid, minecraft, cancel, error);
      if (!choice)
        return FALSE;
      g_hash_table_insert (components, (gpointer) uid, choice);
    }

  g_autoptr (GPtrArray) jars = g_ptr_array_new_with_free_func (g_free);
  g_autoptr (GHashTable) selected = g_hash_table_new (g_str_hash, g_str_equal);
  JsonArray *mods = mesh_json_require_array (json_object_get_member (root, "mods"), "mods", NULL);
  for (guint i = 0; mods && i < json_array_get_length (mods); ++i)
    {
      JsonObject *mod = json_array_get_object_element (mods, i);
      if (!json_object_get_boolean_member_with_default (mod, "client", FALSE))
        continue;
      if (json_object_get_boolean_member_with_default (mod, "optional", FALSE) &&
          (!opt->optional || !g_strv_contains ((const gchar *const *) opt->optional, field (mod, "name"))))
        continue;
      g_hash_table_add (selected, (gpointer) field (mod, "name"));
      if (!add_mod (mod, minecraft, stage, game, jars, cancel, error))
        return FALSE;
    }
  if (!mesh_pack_write_profile (task, components, error))
    return FALSE;
  g_autoptr (MeshPackProfile) profile = mesh_pack_profile_new (stage, NULL, NULL);
  if (!mesh_pack_profile_reload (profile, error) || !libraries_and_arguments (profile, root, selected, error))
    return FALSE;
  g_autofree gchar *jarmods = g_build_filename (stage, "jarmods", NULL);
  for (guint i = 0; i < jars->len; ++i)
    if (!mesh_pack_profile_install_jar (profile, jars->pdata[i], jarmods, FALSE, error))
      return FALSE;
  if (jars->len)
    {
      g_autofree gchar *temporary = g_build_filename (stage, ".atl-jars", NULL);
      if (!mesh_fs_remove (temporary, error))
        return FALSE;
    }
  return mesh_pack_record_source (task, "atlauncher", opt->pack, opt->pack, opt->version, opt->version, uri, error) &&
         mesh_pack_record_contents (task, error);
}

MeshInstanceTask *
mesh_atl_install_new (const MeshAtlInstallOptions *input)
{
  g_return_val_if_fail (input && input->pack && input->version, NULL);
  Options *options = g_new0 (Options, 1);
  options->pack = g_strdup (input->pack);
  options->version = g_strdup (input->version);
  options->loader = g_strdup (input->loader_version);
  options->optional = g_strdupv ((gchar **) input->optional_mods);
  options->manifest = input->manifest ? json_object_ref (input->manifest) : NULL;
  return mesh_pack_install_task_new (install, options, options_free);
}
