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

#include "mesh-component.h"

struct _MeshComponent
{
  GObject parent_instance;
  JsonObject *record;
  MeshVersionFile *patch;
  GPtrArray *requires;
  GPtrArray *conflicts;
  gboolean custom;
};

G_DEFINE_FINAL_TYPE (MeshComponent, mesh_component, G_TYPE_OBJECT)

static const gchar *
get_string (MeshComponent *component, const gchar *key)
{
  const gchar *value = mesh_json_require_string (json_object_get_member (component->record, key), key, NULL);
  return value ? value : "";
}

static gboolean
get_boolean (MeshComponent *component, const gchar *key)
{
  gboolean value = FALSE;
  mesh_json_require_boolean (json_object_get_member (component->record, key), key, &value, NULL);
  return value;
}

static void
set_boolean (MeshComponent *component, const gchar *key, gboolean value)
{
  if (value)
    json_object_set_boolean_member (component->record, key, TRUE);
  else
    json_object_remove_member (component->record, key);
}

static void
finalize (GObject *object)
{
  MeshComponent *component = MESH_COMPONENT (object);
  g_clear_pointer (&component->record, json_object_unref);
  g_clear_pointer (&component->patch, mesh_version_file_unref);
  g_clear_pointer (&component->requires, g_ptr_array_unref);
  g_clear_pointer (&component->conflicts, g_ptr_array_unref);
  G_OBJECT_CLASS (mesh_component_parent_class)->finalize (object);
}

static void
mesh_component_class_init (MeshComponentClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_component_init (MeshComponent *component)
{
  (void) component;
}

MeshComponent *
mesh_component_new (const gchar *uid, const gchar *version, gboolean important, gboolean dependency_only)
{
  MeshComponent *component = g_object_new (MESH_TYPE_COMPONENT, NULL);
  component->record = json_object_new ();
  json_object_set_string_member (component->record, "uid", uid);
  mesh_json_write_string (component->record, "version", version);
  set_boolean (component, "important", important);
  set_boolean (component, "dependencyOnly", dependency_only);
  component->requires = mesh_meta_json_requirements (component->record, "cachedRequires", NULL);
  component->conflicts = mesh_meta_json_requirements (component->record, "cachedConflicts", NULL);
  return component;
}

static JsonObject *
copy_record (JsonObject *record)
{
  JsonObject *copy = json_object_new ();
  JsonObjectIter iter;
  const gchar *key;
  JsonNode *node;
  json_object_iter_init (&iter, record);
  while (json_object_iter_next (&iter, &key, &node))
    json_object_set_member (copy, key, json_node_copy (node));
  return copy;
}

MeshComponent *
mesh_component_read (JsonObject *object, GError **error)
{
  const gchar *uid = mesh_json_require_string (json_object_get_member (object, "uid"), "Component UID", error);
  if (!uid)
    return NULL;
  if (!mesh_meta_valid_segment (uid))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid component UID: %s", uid);
      return NULL;
    }
  const gchar *fields[] = { "version", "cachedVersion", "cachedName", NULL };
  for (guint i = 0; fields[i]; ++i)
    {
      JsonNode *node = json_object_get_member (object, fields[i]);
      if (node && !mesh_json_require_string (node, fields[i], error))
        return NULL;
    }
  g_autoptr (MeshComponent) component = g_object_new (MESH_TYPE_COMPONENT, NULL);
  component->record = copy_record (object);
  component->requires = mesh_meta_json_requirements (object, "cachedRequires", error);
  if (!component->requires)
    return NULL;
  component->conflicts = mesh_meta_json_requirements (object, "cachedConflicts", error);
  return component->conflicts ? g_steal_pointer (&component) : NULL;
}

MeshComponent *
mesh_component_copy (MeshComponent *component)
{
  MeshComponent *copy = g_object_new (MESH_TYPE_COMPONENT, NULL);
  copy->record = copy_record (component->record);
  copy->patch = component->patch ? mesh_version_file_ref (component->patch) : NULL;
  copy->requires = g_ptr_array_ref (component->requires);
  copy->conflicts = g_ptr_array_ref (component->conflicts);
  copy->custom = component->custom;
  return copy;
}

JsonObject *
mesh_component_write (MeshComponent *component)
{
  return copy_record (component->record);
}

const gchar *
mesh_component_uid (MeshComponent *component)
{
  return get_string (component, "uid");
}

const gchar *
mesh_component_requested_version (MeshComponent *component)
{
  return get_string (component, "version");
}

const gchar *
mesh_component_version (MeshComponent *component)
{
  const gchar *resolved = get_string (component, "cachedVersion");
  return *resolved ? resolved : mesh_component_requested_version (component);
}

const gchar *
mesh_component_name (MeshComponent *component)
{
  const gchar *name = get_string (component, "cachedName");
  return *name ? name : mesh_component_uid (component);
}

gboolean
mesh_component_enabled (MeshComponent *component)
{
  return !get_boolean (component, "disabled");
}

gboolean
mesh_component_important (MeshComponent *component)
{
  return get_boolean (component, "important");
}

gboolean
mesh_component_dependency_only (MeshComponent *component)
{
  return get_boolean (component, "dependencyOnly");
}

gboolean
mesh_component_volatile (MeshComponent *component)
{
  return get_boolean (component, "cachedVolatile") ||
         (!json_object_has_member (component->record, "cachedVolatile") && get_boolean (component, "volatile"));
}

gboolean
mesh_component_custom (MeshComponent *component)
{
  return component->custom;
}

GPtrArray *
mesh_component_requires (MeshComponent *component)
{
  return component->requires;
}

GPtrArray *
mesh_component_conflicts (MeshComponent *component)
{
  return component->conflicts;
}

MeshVersionFile *
mesh_component_patch (MeshComponent *component)
{
  return component->patch;
}

void
mesh_component_set_requested_version (MeshComponent *component, const gchar *version)
{
  if (g_strcmp0 (version, mesh_component_requested_version (component)) == 0)
    return;
  json_object_remove_member (component->record, "version");
  mesh_json_write_string (component->record, "version", version);
  json_object_remove_member (component->record, "cachedVersion");
  mesh_component_set_patch (component, NULL, FALSE);
}

void
mesh_component_set_enabled (MeshComponent *component, gboolean enabled)
{
  set_boolean (component, "disabled", !enabled);
}

void
mesh_component_set_important (MeshComponent *component, gboolean important)
{
  set_boolean (component, "important", important);
}

void
mesh_component_set_dependency_only (MeshComponent *component, gboolean dependency_only)
{
  set_boolean (component, "dependencyOnly", dependency_only);
}

void
mesh_component_set_patch (MeshComponent *component, MeshVersionFile *patch, gboolean custom)
{
  if (patch)
    mesh_version_file_ref (patch);
  g_clear_pointer (&component->patch, mesh_version_file_unref);
  component->patch = patch;
  component->custom = custom;
  if (!patch)
    return;
  json_object_remove_member (component->record, "cachedName");
  json_object_remove_member (component->record, "cachedVersion");
  mesh_json_write_string (component->record, "cachedName", mesh_version_file_string (patch, "name"));
  mesh_json_write_string (component->record, "cachedVersion", mesh_version_file_string (patch, "version"));
  g_ptr_array_unref (component->requires);
  component->requires = g_ptr_array_ref (mesh_version_file_requires (patch));
  g_ptr_array_unref (component->conflicts);
  component->conflicts = g_ptr_array_ref (mesh_version_file_conflicts (patch));
  json_object_remove_member (component->record, "cachedRequires");
  json_object_remove_member (component->record, "cachedConflicts");
  mesh_meta_json_write_requirements (component->record, "cachedRequires", component->requires);
  mesh_meta_json_write_requirements (component->record, "cachedConflicts", component->conflicts);
  gboolean is_volatile = FALSE;
  mesh_json_require_boolean (json_object_get_member (mesh_version_file_document (patch), "volatile"), "volatile", &is_volatile, NULL);
  json_object_remove_member (component->record, "volatile");
  set_boolean (component, "cachedVolatile", is_volatile);
}
