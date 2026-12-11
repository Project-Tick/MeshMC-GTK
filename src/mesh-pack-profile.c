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

#include "mesh-pack-profile.h"
#include "mesh-component-update-task.h"
#include "mesh-onesix-version-format.h"

struct _MeshPackProfile
{
  GObject parent_instance;
  gchar *root;
  gchar *path;
  MeshMetaIndex *metadata;
  MeshSettings *legacy_settings;
  GListStore *store;
  guint64 revision;
};

G_DEFINE_FINAL_TYPE (MeshPackProfile, mesh_pack_profile, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshPackProfile *profile = MESH_PACK_PROFILE (object);
  g_free (profile->root);
  g_free (profile->path);
  g_clear_object (&profile->metadata);
  g_clear_object (&profile->legacy_settings);
  g_clear_object (&profile->store);
  G_OBJECT_CLASS (mesh_pack_profile_parent_class)->finalize (object);
}

static void
mesh_pack_profile_class_init (MeshPackProfileClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_pack_profile_init (MeshPackProfile *profile)
{
  profile->store = g_list_store_new (MESH_TYPE_COMPONENT);
}

MeshPackProfile *
mesh_pack_profile_new (const gchar *root, MeshMetaIndex *metadata, MeshSettings *legacy_settings)
{
  MeshPackProfile *profile = g_object_new (MESH_TYPE_PACK_PROFILE, NULL);
  profile->root = mesh_fs_absolute (root);
  profile->path = g_build_filename (profile->root, "mmc-pack.json", NULL);
  profile->metadata = metadata ? g_object_ref (metadata) : NULL;
  profile->legacy_settings = legacy_settings ? g_object_ref (legacy_settings) : NULL;
  return profile;
}

MeshMetaIndex *
mesh_pack_profile_metadata (MeshPackProfile *profile)
{
  return profile->metadata;
}

GListModel *
mesh_pack_profile_model (MeshPackProfile *profile)
{
  return G_LIST_MODEL (profile->store);
}

static gint
index_of (GPtrArray *components, const gchar *uid)
{
  for (guint i = 0; i < components->len; ++i)
    if (g_str_equal (mesh_component_uid (components->pdata[i]), uid))
      return i;
  return -1;
}

static gboolean
exclusive_loader (const gchar *uid)
{
  return g_str_equal (uid, "net.minecraftforge") || g_str_equal (uid, "net.neoforged") ||
         g_str_equal (uid, "net.fabricmc.fabric-loader") || g_str_equal (uid, "org.quiltmc.quilt-loader");
}

gboolean
mesh_pack_profile_check_loaders (GPtrArray *components, GError **error)
{
  const gchar *previous = NULL;
  for (guint i = 0; i < components->len; ++i)
    {
      MeshComponent *component = components->pdata[i];
      const gchar *uid = mesh_component_uid (component);
      if (!mesh_component_enabled (component) || !exclusive_loader (uid))
        continue;
      if (previous)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Mod loaders %s and %s cannot be used together", previous, uid);
          return FALSE;
        }
      previous = uid;
    }
  return TRUE;
}

gboolean
mesh_pack_profile_can_install_loader (MeshPackProfile *profile, const gchar *uid)
{
  if (!exclusive_loader (uid))
    return TRUE;
  GListModel *model = mesh_pack_profile_model (profile);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      const gchar *installed = mesh_component_uid (component);
      if (mesh_component_enabled (component) && exclusive_loader (installed) && !g_str_equal (installed, uid))
        return FALSE;
    }
  return TRUE;
}

MeshComponent *
mesh_pack_profile_lookup (MeshPackProfile *profile, const gchar *uid)
{
  GListModel *model = mesh_pack_profile_model (profile);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      if (g_str_equal (mesh_component_uid (component), uid))
        return g_steal_pointer (&component);
    }
  return NULL;
}

gchar *
mesh_pack_profile_patch_path (MeshPackProfile *profile, const gchar *uid)
{
  if (!mesh_meta_valid_segment (uid))
    return NULL;
  g_autofree gchar *name = g_strconcat (uid, ".json", NULL);
  return g_build_filename (profile->root, "patches", name, NULL);
}

GPtrArray *
mesh_pack_profile_snapshot (MeshPackProfile *profile, guint64 *revision)
{
  if (revision)
    *revision = profile->revision;
  GListModel *model = mesh_pack_profile_model (profile);
  GPtrArray *components = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      g_ptr_array_add (components, mesh_component_copy (component));
    }
  return components;
}

static gboolean
save_components (MeshPackProfile *profile, GPtrArray *components, GError **error)
{
  JsonObject *object = json_object_new ();
  g_autoptr (JsonNode) document = json_node_init_object (json_node_alloc (), object);
  json_object_unref (object);
  json_object_set_int_member (object, "formatVersion", 1);
  JsonArray *array = json_array_new ();
  for (guint i = 0; i < components->len; ++i)
    json_array_add_object_element (array, mesh_component_write (components->pdata[i]));
  json_object_set_array_member (object, "components", array);
  return mesh_json_write (document, profile->path, error);
}

gboolean
mesh_pack_profile_commit (MeshPackProfile *profile, GPtrArray *components, guint64 revision, gboolean persist, GError **error)
{
  if (profile->revision != revision)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_BUSY, "The pack profile changed while its components were loading");
      return FALSE;
    }
  if (persist && !save_components (profile, components, error))
    return FALSE;
  ++profile->revision;
  g_list_store_splice (profile->store, 0, g_list_model_get_n_items (mesh_pack_profile_model (profile)), components->pdata, components->len);
  return TRUE;
}

gboolean
mesh_pack_profile_save (MeshPackProfile *profile, GError **error)
{
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, NULL);
  return save_components (profile, components, error);
}

gboolean
mesh_pack_profile_attach_local_patch (MeshPackProfile *profile, MeshComponent *component, GError **error)
{
  const gchar *uid = mesh_component_uid (component);
  g_autofree gchar *path = mesh_pack_profile_patch_path (profile, uid);
  g_autoptr (GError) read_error = NULL;
  g_autoptr (MeshVersionFile) patch = mesh_profile_read_patch (path, FALSE, FALSE, &read_error);
  if (!patch && g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT))
    return TRUE;
  if (!patch)
    {
      if (!mesh_component_enabled (component))
        return TRUE;
      g_propagate_prefixed_error (error, g_steal_pointer (&read_error), "%s: ", uid);
      return FALSE;
    }
  const gchar *patch_uid = mesh_version_file_string (patch, "uid");
  if (*patch_uid && !g_str_equal (patch_uid, uid))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Local patch %s declares UID %s", uid, patch_uid);
      return FALSE;
    }
  if (!*patch_uid)
    {
      g_autoptr (JsonNode) document = mesh_onesix_version_write (patch);
      JsonObject *record = json_node_get_object (document);
      json_object_set_string_member (record, "uid", uid);
      g_clear_pointer (&patch, mesh_version_file_unref);
      patch = mesh_onesix_version_read (record, FALSE, error);
      if (!patch)
        return FALSE;
    }
  mesh_component_set_patch (component, patch, TRUE);
  return TRUE;
}

static gboolean
read_components (MeshPackProfile *profile, JsonNode *document, GPtrArray *components, GError **error)
{
  JsonObject *root = mesh_json_require_object (document, "Pack profile", error);
  gint64 version;
  if (!root || !mesh_json_require_integer (json_object_get_member (root, "formatVersion"), "formatVersion", 1, 1, &version, error))
    return FALSE;
  JsonArray *array = mesh_json_require_array (json_object_get_member (root, "components"), "components", error);
  if (!array)
    return FALSE;
  g_autoptr (GHashTable) seen = g_hash_table_new (g_str_hash, g_str_equal);
  for (guint i = 0; i < json_array_get_length (array); ++i)
    {
      JsonObject *item = mesh_json_require_object (json_array_get_element (array, i), "Component entry", error);
      g_autoptr (MeshComponent) component = item ? mesh_component_read (item, error) : NULL;
      if (!component)
        return FALSE;
      const gchar *uid = mesh_component_uid (component);
      if (!g_hash_table_add (seen, (gpointer) uid))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Duplicate component %s", uid);
          return FALSE;
        }
      if (!mesh_pack_profile_attach_local_patch (profile, component, error))
        return FALSE;
      g_ptr_array_add (components, g_steal_pointer (&component));
    }
  return TRUE;
}

static gint64
patch_order (MeshComponent *component)
{
  MeshVersionFile *patch = mesh_component_patch (component);
  gint64 order = 0;
  if (patch)
    mesh_json_require_integer (json_object_get_member (mesh_version_file_document (patch), "order"), "order", G_MININT, G_MAXINT, &order, NULL);
  if (!patch && g_str_equal (mesh_component_uid (component), "net.minecraftforge"))
    order = 5;
  if (!patch && g_str_equal (mesh_component_uid (component), "com.mumfrey.liteloader"))
    order = 10;
  return order;
}

static gint
compare_legacy (gconstpointer first, gconstpointer second)
{
  MeshComponent *a = *(MeshComponent *const *) first;
  MeshComponent *b = *(MeshComponent *const *) second;
  gint64 left = patch_order (a);
  gint64 right = patch_order (b);
  return left == right ? g_strcmp0 (mesh_component_uid (a), mesh_component_uid (b)) : left < right ? -1
                                                                                                   : 1;
}

static gboolean
migrate_vanilla_patch (MeshPackProfile *profile, GError **error)
{
  g_autofree gchar *target = mesh_pack_profile_patch_path (profile, "net.minecraft");
  if (g_file_test (target, G_FILE_TEST_EXISTS))
    return TRUE;
  g_autofree gchar *selected = g_build_filename (profile->root, "custom.json", NULL);
  if (!g_file_test (selected, G_FILE_TEST_IS_REGULAR))
    {
      g_free (selected);
      selected = g_build_filename (profile->root, "version.json", NULL);
      if (!g_file_test (selected, G_FILE_TEST_IS_REGULAR))
        return TRUE;
    }
  g_autoptr (MeshVersionFile) original = mesh_profile_read_patch (selected, FALSE, FALSE, error);
  g_autoptr (MeshVersionFile) without_lwjgl = original ? mesh_profile_without_lwjgl (original, error) : NULL;
  if (!without_lwjgl)
    return FALSE;

  g_autoptr (JsonNode) document = mesh_onesix_version_write (without_lwjgl);
  JsonObject *record = json_node_get_object (document);
  json_object_set_string_member (record, "uid", "net.minecraft");
  json_object_set_string_member (record, "name", "Minecraft");
  const gchar *version = mesh_version_file_string (without_lwjgl, "id");
  if (*version)
    json_object_set_string_member (record, "version", version);

  g_autoptr (GPtrArray) requires = mesh_meta_json_requirements (record, "requires", error);
  if (!requires)
    return FALSE;
  gboolean found = FALSE;
  for (guint i = 0; i < requires->len; ++i)
    if (g_str_equal (((MeshMetaRequirement *) requires->pdata[i])->uid, "org.lwjgl"))
      found = TRUE;
  if (!found)
    {
      MeshMetaRequirement lwjgl = { .uid = "org.lwjgl", .suggests = "2.9.1" };
      g_autoptr (GPtrArray) combined = g_ptr_array_new ();
      g_ptr_array_extend (combined, requires, NULL, NULL);
      g_ptr_array_add (combined, &lwjgl);
      mesh_meta_json_write_requirements (record, "requires", combined);
    }
  return mesh_json_write (document, target, error);
}

static gboolean
migrate_components (MeshPackProfile *profile, GPtrArray *components, GError **error)
{
  if (!migrate_vanilla_patch (profile, error))
    return FALSE;
  static const gchar *const builtin[][2] = {
    { "org.lwjgl", "LWJGLVersion" },
    { "net.minecraft", "IntendedVersion" },
    { "net.minecraftforge", "ForgeVersion" },
    { "com.mumfrey.liteloader", "LiteloaderVersion" },
  };
  g_autoptr (GPtrArray) extra = g_ptr_array_new_with_free_func (g_object_unref);
  for (guint i = 0; i < G_N_ELEMENTS (builtin); ++i)
    {
      g_autoptr (GVariant) stored = profile->legacy_settings ? mesh_settings_get (profile->legacy_settings, builtin[i][1]) : NULL;
      const gchar *version = stored && g_variant_is_of_type (stored, G_VARIANT_TYPE_STRING) ? g_variant_get_string (stored, NULL) : "";
      g_autofree gchar *path = mesh_pack_profile_patch_path (profile, builtin[i][0]);
      gboolean local = g_file_test (path, G_FILE_TEST_IS_REGULAR);
      if (!local && !*version)
        continue;
      g_autoptr (MeshComponent) component = mesh_component_new (builtin[i][0], *version ? version : (i == 0 ? "2.9.1" : ""), i == 1, i == 0);
      if (local && !mesh_pack_profile_attach_local_patch (profile, component, error))
        return FALSE;
      g_ptr_array_add (i < 2 ? components : extra, g_steal_pointer (&component));
    }

  g_autofree gchar *patchdir = g_build_filename (profile->root, "patches", NULL);
  g_autoptr (GDir) directory = g_dir_open (patchdir, 0, NULL);
  const gchar *name;
  while (directory && (name = g_dir_read_name (directory)))
    {
      if (!g_str_has_suffix (name, ".json"))
        continue;
      g_autofree gchar *uid = g_strndup (name, strlen (name) - 5);
      if (!mesh_meta_valid_segment (uid) || index_of (components, uid) >= 0 || index_of (extra, uid) >= 0)
        continue;
      g_autoptr (MeshComponent) component = mesh_component_new (uid, "", FALSE, FALSE);
      if (!mesh_pack_profile_attach_local_patch (profile, component, error))
        return FALSE;
      g_ptr_array_add (extra, g_steal_pointer (&component));
    }
  g_autofree gchar *order_path = g_build_filename (profile->root, "order.json", NULL);
  g_auto (GStrv) order = mesh_profile_read_order (order_path, NULL);
  for (guint i = 0; order && order[i]; ++i)
    {
      gint index = index_of (extra, order[i]);
      if (index >= 0)
        g_ptr_array_add (components, g_ptr_array_steal_index (extra, index));
    }
  g_ptr_array_sort (extra, compare_legacy);
  while (extra->len)
    g_ptr_array_add (components, g_ptr_array_steal_index (extra, 0));
  return TRUE;
}

gboolean
mesh_pack_profile_reload (MeshPackProfile *profile, GError **error)
{
  g_autoptr (GError) read_error = NULL;
  g_autoptr (JsonNode) document = mesh_json_read (profile->path, TRUE, &read_error);
  const gboolean missing = !document && g_error_matches (read_error, G_FILE_ERROR, G_FILE_ERROR_NOENT);
  if (!missing && !document)
    {
      g_propagate_error (error, g_steal_pointer (&read_error));
      return FALSE;
    }
  g_autoptr (GPtrArray) components = g_ptr_array_new_with_free_func (g_object_unref);
  const gboolean ok = missing ? migrate_components (profile, components, error) : read_components (profile, document, components, error);
  return ok && mesh_pack_profile_commit (profile, components, profile->revision, missing && components->len != 0, error);
}

MeshTask *
mesh_pack_profile_create_update (MeshPackProfile *profile, MeshNetMode mode, gboolean resolve)
{
  return mesh_component_update_task_new (profile, mode, resolve);
}

MeshLaunchProfile *
mesh_pack_profile_build_launch (MeshPackProfile *profile, MeshOpSys system, GError **error)
{
  g_autoptr (MeshLaunchProfile) launch = mesh_launch_profile_new (system);
  GListModel *model = mesh_pack_profile_model (profile);
  for (guint i = 0; i < g_list_model_get_n_items (model); ++i)
    {
      g_autoptr (MeshComponent) component = g_list_model_get_item (model, i);
      if (!mesh_component_enabled (component))
        continue;
      MeshVersionFile *patch = mesh_component_patch (component);
      if (!patch)
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Component %s has no loaded version", mesh_component_uid (component));
          return NULL;
        }
      mesh_launch_profile_apply (launch, patch);
    }
  return g_steal_pointer (&launch);
}

static gboolean
valid_component (const gchar *uid, const gchar *version, GError **error)
{
  if (mesh_meta_valid_segment (uid) && (!version || !*version || mesh_meta_valid_segment (version)))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid component identifier or version");
  return FALSE;
}

gboolean
mesh_pack_profile_set_version (MeshPackProfile *profile, const gchar *uid, const gchar *version, gboolean important, GError **error)
{
  if (!valid_component (uid, version, error))
    return FALSE;
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  const gint index = index_of (components, uid);
  if (index < 0)
    g_ptr_array_add (components, mesh_component_new (uid, version, important, FALSE));
  else
    {
      MeshComponent *component = components->pdata[index];
      if (mesh_component_custom (component))
        {
          g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Revert the customized component %s before changing its version", uid);
          return FALSE;
        }
      mesh_component_set_requested_version (component, version);
      mesh_component_set_dependency_only (component, FALSE);
      if (important)
        mesh_component_set_important (component, TRUE);
    }
  if (exclusive_loader (uid) && !mesh_pack_profile_check_loaders (components, error))
    return FALSE;
  return mesh_pack_profile_commit (profile, components, revision, TRUE, error);
}

gboolean
mesh_pack_profile_set_enabled (MeshPackProfile *profile, const gchar *uid, gboolean enabled, GError **error)
{
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  const gint index = index_of (components, uid);
  if (index < 0 || (!enabled && mesh_component_important (components->pdata[index])))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Cannot change whether component %s is enabled", uid);
      return FALSE;
    }
  mesh_component_set_enabled (components->pdata[index], enabled);
  if (enabled && exclusive_loader (uid) && !mesh_pack_profile_check_loaders (components, error))
    return FALSE;
  return mesh_pack_profile_commit (profile, components, revision, TRUE, error);
}

gboolean
mesh_pack_profile_move (MeshPackProfile *profile, guint from, guint to, GError **error)
{
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  if (from >= components->len || to >= components->len)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Invalid component move");
      return FALSE;
    }
  if (from == to)
    return TRUE;
  gpointer component = components->pdata[from];
  components->pdata[from] = components->pdata[to];
  components->pdata[to] = component;
  return mesh_pack_profile_commit (profile, components, revision, TRUE, error);
}

static gboolean
remove_patch (MeshPackProfile *profile, const gchar *uid, gboolean remove_component, GError **error)
{
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  const gint index = index_of (components, uid);
  MeshComponent *component = index >= 0 ? components->pdata[index] : NULL;
  if (!component || (remove_component && mesh_component_important (component)) ||
      (!remove_component && (!mesh_component_custom (component) || !*mesh_component_requested_version (component))))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_PERMISSION_DENIED, "Cannot remove or revert component %s", uid);
      return FALSE;
    }

  g_autofree gchar *path = mesh_pack_profile_patch_path (profile, uid);
  g_autoptr (GBytes) original = NULL;
  if (g_file_test (path, G_FILE_TEST_EXISTS))
    {
      original = mesh_fs_read (path, error);
      if (!original || !mesh_fs_remove (path, error))
        return FALSE;
    }
  if (remove_component)
    g_ptr_array_remove_index (components, index);
  else
    mesh_component_set_patch (component, NULL, FALSE);

  if (mesh_pack_profile_commit (profile, components, revision, TRUE, error))
    return TRUE;
  if (original)
    mesh_fs_write (path, original, NULL);
  return FALSE;
}

gboolean
mesh_pack_profile_remove (MeshPackProfile *profile, const gchar *uid, GError **error)
{
  return remove_patch (profile, uid, TRUE, error);
}

gboolean
mesh_pack_profile_revert (MeshPackProfile *profile, const gchar *uid, GError **error)
{
  return remove_patch (profile, uid, FALSE, error);
}

gboolean
mesh_pack_profile_customize (MeshPackProfile *profile, const gchar *uid, GError **error)
{
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  const gint index = index_of (components, uid);
  MeshComponent *component = index >= 0 ? components->pdata[index] : NULL;
  if (!component || mesh_component_custom (component) || !mesh_component_patch (component))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Cannot customize component %s", uid);
      return FALSE;
    }
  g_autofree gchar *path = mesh_pack_profile_patch_path (profile, uid);
  if (!mesh_profile_write_patch (path, mesh_component_patch (component), error))
    return FALSE;
  mesh_component_set_patch (component, mesh_component_patch (component), TRUE);
  return mesh_pack_profile_commit (profile, components, revision, FALSE, error);
}

static gboolean
install_patch (MeshPackProfile *profile, const gchar *uid, JsonObject *object, GError **error)
{
  guint64 revision;
  g_autoptr (GPtrArray) components = mesh_pack_profile_snapshot (profile, &revision);
  const gint index = index_of (components, uid);
  g_autoptr (MeshComponent) component = index < 0 ? mesh_component_new (uid, "", FALSE, FALSE) : mesh_component_copy (components->pdata[index]);
  g_autoptr (MeshVersionFile) patch = mesh_onesix_version_read (object, FALSE, error);
  g_autofree gchar *path = mesh_pack_profile_patch_path (profile, uid);
  if (!patch)
    return FALSE;
  mesh_component_set_patch (component, patch, TRUE);
  if (index >= 0)
    g_ptr_array_remove_index (components, index);
  g_ptr_array_add (components, g_steal_pointer (&component));
  if (exclusive_loader (uid) && !mesh_pack_profile_check_loaders (components, error))
    return FALSE;
  g_autoptr (GBytes) original = NULL;
  if (g_file_test (path, G_FILE_TEST_EXISTS))
    {
      original = mesh_fs_read (path, error);
      if (!original)
        return FALSE;
    }
  if (!mesh_profile_write_patch (path, patch, error))
    return FALSE;
  if (mesh_pack_profile_commit (profile, components, revision, TRUE, error))
    return TRUE;
  if (original)
    mesh_fs_write (path, original, NULL);
  else
    mesh_fs_remove (path, NULL);
  return FALSE;
}

gboolean
mesh_pack_profile_install_empty (MeshPackProfile *profile, const gchar *uid, const gchar *name, GError **error)
{
  if (!valid_component (uid, NULL, error))
    return FALSE;
  g_autoptr (MeshComponent) current = mesh_pack_profile_lookup (profile, uid);
  if (current)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "Component %s already exists", uid);
      return FALSE;
    }
  g_autoptr (JsonObject) object = json_object_new ();
  json_object_set_string_member (object, "uid", uid);
  json_object_set_string_member (object, "name", name);
  json_object_set_string_member (object, "version", "1");
  return install_patch (profile, uid, object, error);
}

gboolean
mesh_pack_profile_install_jar (MeshPackProfile *profile, const gchar *source, const gchar *local_directory, gboolean replace_main_jar, GError **error)
{
  g_autofree gchar *uuid = g_uuid_string_random ();
  g_autofree gchar *filename = replace_main_jar ? g_strdup ("customjar-1.jar") : g_strconcat (uuid, ".jar", NULL);
  g_autofree gchar *uid = replace_main_jar ? g_strdup ("customjar") : g_strconcat ("org.gnome.gitlab.msduman.meshmc.jarmod.", uuid, NULL);
  g_autofree gchar *coordinate = replace_main_jar ? g_strdup ("org.gnome.gitlab.msduman.meshmc:customjar:1") : g_strconcat ("org.gnome.gitlab.msduman.meshmc.jarmods:", uuid, ":1", NULL);
  g_autofree gchar *source_name = g_path_get_basename (source);
  gchar *extension = strrchr (source_name, '.');
  if (extension && extension != source_name)
    *extension = '\0';
  g_autofree gchar *target = g_build_filename (local_directory, filename, NULL);
  g_autoptr (GBytes) payload = mesh_fs_read (source, error);
  if (!payload)
    return FALSE;
  g_autoptr (GBytes) original = NULL;
  if (g_file_test (target, G_FILE_TEST_EXISTS))
    {
      original = mesh_fs_read (target, error);
      if (!original)
        return FALSE;
    }
  if (!mesh_fs_write (target, payload, error))
    return FALSE;

  g_autoptr (JsonObject) object = json_object_new ();
  JsonObject *jar = json_object_new ();
  json_object_set_string_member (jar, "name", coordinate);
  json_object_set_string_member (jar, "MMC-filename", filename);
  json_object_set_string_member (jar, "MMC-displayname", source_name);
  json_object_set_string_member (jar, "MMC-hint", "local");
  g_autofree gchar *name = g_strconcat (source_name, replace_main_jar ? " (custom jar)" : " (jar mod)", NULL);
  json_object_set_string_member (object, "uid", uid);
  json_object_set_string_member (object, "name", name);
  if (replace_main_jar)
    json_object_set_object_member (object, "mainJar", jar);
  else
    {
      JsonArray *mods = json_array_new ();
      json_array_add_object_element (mods, jar);
      json_object_set_array_member (object, "jarMods", mods);
    }
  if (install_patch (profile, uid, object, error))
    return TRUE;
  if (original)
    mesh_fs_write (target, original, NULL);
  else
    mesh_fs_remove (target, NULL);
  return FALSE;
}
