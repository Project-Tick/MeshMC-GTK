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

#include "mesh-version.h"
#include "mesh-onesix-version-format.h"
#include "mesh-strings.h"

struct _MeshMetaVersion
{
  MeshBaseVersion parent;
  MeshMetaEntity *entity;
  MeshVersionFile *file;
  gchar *uid;
  gchar *version;
  gchar *type;
  gint64 released;
  GPtrArray *requires;
  GPtrArray *conflicts;
  gboolean recommended;
  gboolean volatile_version;
};
G_DEFINE_TYPE (MeshMetaVersion, mesh_meta_version, MESH_TYPE_BASE_VERSION)

static guint changed;
static void
finalize (GObject *object)
{
  MeshMetaVersion *version = MESH_META_VERSION (object);
  g_clear_object (&version->entity);
  g_clear_pointer (&version->file, mesh_version_file_unref);
  g_clear_pointer (&version->requires, g_ptr_array_unref);
  g_clear_pointer (&version->conflicts, g_ptr_array_unref);
  g_free (version->uid);
  g_free (version->version);
  g_free (version->type);
  G_OBJECT_CLASS (mesh_meta_version_parent_class)->finalize (object);
}
static const gchar *
descriptor (MeshBaseVersion *version)
{
  return MESH_META_VERSION (version)->version;
}
static const gchar *
name (MeshBaseVersion *base)
{
  MeshMetaVersion *version = MESH_META_VERSION (base);
  return version->file ? mesh_version_file_string (version->file, "name") : version->uid;
}
static const gchar *
type_name (MeshBaseVersion *base)
{
  const gchar *type = MESH_META_VERSION (base)->type;
  return type ? type : "";
}
static gint
compare (MeshBaseVersion *left, MeshBaseVersion *right)
{
  return mesh_strings_natural_compare (mesh_base_version_descriptor (left), mesh_base_version_descriptor (right), TRUE);
}
static void
mesh_meta_version_class_init (MeshMetaVersionClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MeshBaseVersionClass *version = MESH_BASE_VERSION_CLASS (klass);
  version->name = name;
  version->descriptor = descriptor;
  version->type_name = type_name;
  version->compare = compare;
  changed = g_signal_new ("metadata-changed", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST,
                          0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}
static void
mesh_meta_version_init (MeshMetaVersion *version)
{
  (void) version;
}

static void
apply_info (MeshMetaVersion *version, const MeshMetaVersionInfo *info, gboolean listed)
{
  version->released = info->released;
  version->volatile_version = info->volatile_version;
  mesh_strings_set (&version->type, info->type);
  if (listed)
    {
      version->recommended = info->recommended;
      mesh_meta_entity_set_sha256 (version->entity, info->sha256);
    }
  g_clear_pointer (&version->requires, g_ptr_array_unref);
  g_clear_pointer (&version->conflicts, g_ptr_array_unref);
  version->requires = g_ptr_array_ref (info->requires);
  version->conflicts = g_ptr_array_ref (info->conflicts);
}

void
mesh_meta_version_apply_listing (MeshMetaVersion *version, const MeshMetaVersionInfo *info)
{
  apply_info (version, info, TRUE);
  g_signal_emit (version, changed, 0);
}

static gboolean
parse (GObject *owner, JsonObject *root, gboolean apply, GError **error)
{
  MeshMetaVersion *version = MESH_META_VERSION (owner);
  if (!mesh_meta_json_format_valid (root, TRUE, error))
    return FALSE;
  const gchar *uid = mesh_json_require_string (json_object_get_member (root, "uid"), "uid", error);
  if (!uid)
    return FALSE;
  g_autoptr (MeshMetaVersionInfo) info = mesh_meta_json_version (root, FALSE, error);
  if (!info)
    return FALSE;
  if (!g_str_equal (uid, version->uid) || !g_str_equal (info->version, version->version))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Metadata document %s/%s does not match %s/%s",
                   uid, info->version, version->uid, version->version);
      return FALSE;
    }
  g_autoptr (MeshVersionFile) patch = mesh_onesix_version_read (root, json_object_has_member (root, "order"), error);
  if (!patch)
    return FALSE;
  if (!apply)
    return TRUE;
  g_clear_pointer (&info->requires, g_ptr_array_unref);
  info->requires = g_ptr_array_ref (mesh_version_file_requires (patch));
  apply_info (version, info, FALSE);
  g_clear_pointer (&version->file, mesh_version_file_unref);
  version->file = g_steal_pointer (&patch);
  g_signal_emit (version, changed, 0);
  return TRUE;
}

MeshMetaVersion *
mesh_meta_version_new (MeshMetaSource *source, MeshMetaEntity *parent, const gchar *uid, const gchar *id)
{
  if (!mesh_meta_valid_segment (uid) || !mesh_meta_valid_segment (id) || g_ascii_strcasecmp (id, "index") == 0)
    return NULL;
  MeshMetaVersion *version = g_object_new (MESH_TYPE_META_VERSION, NULL);
  version->uid = g_strdup (uid);
  version->version = g_strdup (id);
  g_autofree gchar *filename = g_strconcat (uid, "/", id, ".json", NULL);
  version->entity = mesh_meta_entity_new (source, parent, filename, G_OBJECT (version), parse);
  return version;
}
MeshMetaEntity *
mesh_meta_version_entity (MeshMetaVersion *version)
{
  return version->entity;
}
const gchar *
mesh_meta_version_uid (MeshMetaVersion *version)
{
  return version->uid;
}
gint64
mesh_meta_version_released (MeshMetaVersion *version)
{
  return version->released;
}
gboolean
mesh_meta_version_recommended (MeshMetaVersion *version)
{
  return version->recommended;
}
gboolean
mesh_meta_version_volatile (MeshMetaVersion *version)
{
  return version->volatile_version;
}
GPtrArray *
mesh_meta_version_requires (MeshMetaVersion *version)
{
  return version->requires;
}
GPtrArray *
mesh_meta_version_conflicts (MeshMetaVersion *version)
{
  return version->conflicts;
}
MeshVersionFile *
mesh_meta_version_file (MeshMetaVersion *version)
{
  return version->file;
}
