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

#include "mesh-component-update-task.h"

#include "mesh-pack-profile.h"

struct _MeshComponentUpdateTask
{
  MeshTask parent_instance;
  MeshPackProfile *profile;
  MeshNetMode mode;
  gboolean resolve;
  GPtrArray *components;
  guint64 revision;
  guint cursor;
  guint passes;
  MeshMetaVersionList *current_list;
  MeshMetaVersion *current_version;
};

G_DEFINE_FINAL_TYPE (MeshComponentUpdateTask, mesh_component_update_task, MESH_TYPE_TASK)

static void advance (MeshComponentUpdateTask *self);

static void
finalize (GObject *object)
{
  MeshComponentUpdateTask *self = MESH_COMPONENT_UPDATE_TASK (object);
  g_clear_object (&self->profile);
  g_clear_object (&self->current_version);
  g_clear_object (&self->current_list);
  g_clear_pointer (&self->components, g_ptr_array_unref);
  G_OBJECT_CLASS (mesh_component_update_task_parent_class)->finalize (object);
}

static MeshComponent *
find_component (MeshComponentUpdateTask *self, const gchar *uid)
{
  for (guint i = 0; i < self->components->len; ++i)
    if (g_str_equal (mesh_component_uid (self->components->pdata[i]), uid))
      return self->components->pdata[i];
  return NULL;
}

static gboolean
has_version (const gchar *version)
{
  return version && *version;
}

static gboolean
missing_required (MeshComponentUpdateTask *self, const MeshComponentRequirement *requirement, MeshComponent *existing, GError **error)
{
  const gchar *wanted = requirement->equals;
  if (!self->resolve ||
      (existing && (!mesh_component_enabled (existing) || mesh_component_custom (existing) || !mesh_component_dependency_only (existing))))
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Required component %s%s%s is not available",
                   requirement->uid, has_version (wanted) ? " at version " : "", has_version (wanted) ? wanted : "");
      return FALSE;
    }
  if (existing)
    {
      mesh_component_set_requested_version (existing, wanted);
      return TRUE;
    }

  if (!has_version (wanted))
    wanted = requirement->suggests;
  if (!has_version (wanted))
    {
      if (g_str_equal (requirement->uid, "org.lwjgl"))
        wanted = "2.9.1";
      else if (g_str_equal (requirement->uid, "org.lwjgl3"))
        wanted = "3.1.2";
      else if (g_str_equal (requirement->uid, "net.fabricmc.intermediary") || g_str_equal (requirement->uid, "org.quiltmc.hashed"))
        {
          MeshComponent *minecraft = find_component (self, "net.minecraft");
          if (minecraft)
            wanted = mesh_component_version (minecraft);
        }
    }
  g_autoptr (MeshComponent) dependency = mesh_component_new (requirement->uid, wanted, FALSE, TRUE);
  if (!mesh_pack_profile_attach_local_patch (self->profile, dependency, error))
    return FALSE;
  g_ptr_array_insert (self->components, requirement->position, g_steal_pointer (&dependency));
  return TRUE;
}

static GPtrArray *
collect_requirements (MeshComponentUpdateTask *self, GHashTable *by_uid, GError **error)
{
  g_autoptr (GPtrArray) requirements = g_ptr_array_new_with_free_func (g_free);
  for (guint i = 0; i < self->components->len; ++i)
    {
      MeshComponent *component = self->components->pdata[i];
      if (!mesh_component_enabled (component))
        continue;
      const GPtrArray *requires = mesh_component_requires (component);
      for (guint j = 0; j < requires->len; ++j)
        {
          const MeshMetaRequirement *item = requires->pdata[j];
          MeshComponentRequirement *combined = g_hash_table_lookup (by_uid, item->uid);
          if (!combined)
            {
              combined = g_new (MeshComponentRequirement, 1);
              *combined = (MeshComponentRequirement){ item->uid, item->equals, item->suggests, i };
              g_ptr_array_add (requirements, combined);
              g_hash_table_insert (by_uid, (gpointer) item->uid, combined);
            }
          else
            {
              if (has_version (combined->equals) && has_version (item->equals) && !g_str_equal (combined->equals, item->equals))
                {
                  g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Component %s requires incompatible exact versions", item->uid);
                  return NULL;
                }
              if (!has_version (combined->equals))
                combined->equals = item->equals;
              if (!has_version (combined->suggests))
                combined->suggests = item->suggests;
            }
        }
    }
  return g_steal_pointer (&requirements);
}

static gboolean
check_conflicts (MeshComponentUpdateTask *self, GError **error)
{
  if (!mesh_pack_profile_check_loaders (self->components, error))
    return FALSE;
  for (guint i = 0; i < self->components->len; ++i)
    {
      MeshComponent *component = self->components->pdata[i];
      if (!mesh_component_enabled (component))
        continue;
      const GPtrArray *conflicts = mesh_component_conflicts (component);
      for (guint j = 0; j < conflicts->len; ++j)
        {
          const MeshMetaRequirement *rule = conflicts->pdata[j];
          MeshComponent *other = find_component (self, rule->uid);
          if (other && mesh_component_enabled (other) &&
              (!has_version (rule->equals) || g_str_equal (rule->equals, mesh_component_version (other))))
            {
              g_set_error (error, G_IO_ERROR, G_IO_ERROR_FAILED, "Components %s and %s conflict",
                           mesh_component_uid (component), rule->uid);
              return FALSE;
            }
        }
    }
  return TRUE;
}

static gboolean
resolve_pass (MeshComponentUpdateTask *self, gboolean *changed, GError **error)
{
  g_autoptr (GHashTable) by_uid = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GPtrArray) requirements = collect_requirements (self, by_uid, error);
  if (!requirements)
    return FALSE;
  if (self->resolve)
    for (guint i = 0; i < self->components->len; ++i)
      {
        MeshComponent *component = self->components->pdata[i];
        if (!mesh_component_important (component) && !mesh_component_custom (component) &&
            mesh_component_dependency_only (component) && mesh_component_volatile (component) &&
            !g_hash_table_contains (by_uid, mesh_component_uid (component)))
          {
            g_ptr_array_remove_index (self->components, i);
            *changed = TRUE;
            return TRUE;
          }
      }
  for (guint i = 0; i < requirements->len; ++i)
    {
      const MeshComponentRequirement *requirement = requirements->pdata[i];
      MeshComponent *existing = find_component (self, requirement->uid);
      if (!existing || !mesh_component_enabled (existing) ||
          (has_version (requirement->equals) && !g_str_equal (requirement->equals, mesh_component_version (existing))))
        {
          *changed = TRUE;
          return missing_required (self, requirement, existing, error);
        }
    }
  return check_conflicts (self, error);
}

static void
finish_error (MeshComponentUpdateTask *self, const GError *error)
{
  if (g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_task_aborted (MESH_TASK (self));
  else
    mesh_task_fail (MESH_TASK (self), error);
}

static void
version_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshComponentUpdateTask) self = data;
  g_autoptr (GError) error = NULL;
  MeshComponent *component = self->components->pdata[self->cursor];
  const gboolean loaded = mesh_meta_entity_load_finish (MESH_META_ENTITY (source), result, &error);
  MeshVersionFile *patch = loaded ? mesh_meta_version_file (self->current_version) : NULL;
  if (!patch)
    {
      if (!error)
        g_set_error_literal (&error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "Missing version data");
      g_prefix_error (&error, "%s %s: ", mesh_component_uid (component), mesh_component_requested_version (component));
      finish_error (self, error);
      return;
    }
  mesh_component_set_patch (component, patch, FALSE);
  g_clear_object (&self->current_version);
  ++self->cursor;
  advance (self);
}

static void
load_version (MeshComponentUpdateTask *self, MeshComponent *component)
{
  MeshMetaIndex *metadata = mesh_pack_profile_metadata (self->profile);
  const gchar *version = mesh_component_requested_version (component);
  if (!mesh_meta_valid_segment (version))
    {
      g_autofree gchar *message = g_strdup_printf ("Invalid version for component %s", mesh_component_uid (component));
      mesh_task_fail_message (MESH_TASK (self), message);
      return;
    }
  self->current_version = mesh_meta_index_get_version (metadata, mesh_component_uid (component), version);
  if (!self->current_version)
    {
      mesh_task_fail_message (MESH_TASK (self), "Cannot find component version");
      return;
    }
  mesh_meta_entity_load_async (mesh_meta_version_entity (self->current_version), self->mode,
                               mesh_task_cancellable (MESH_TASK (self)), version_loaded, g_object_ref (self));
}

static void
list_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshComponentUpdateTask) self = data;
  g_autoptr (GError) error = NULL;
  if (!mesh_meta_entity_load_finish (MESH_META_ENTITY (source), result, &error))
    {
      finish_error (self, error);
      return;
    }
  MeshVersionList *list = MESH_VERSION_LIST (self->current_list);
  g_autoptr (MeshBaseVersion) version = mesh_version_list_get_recommended (list);
  if (!version)
    version = g_list_model_get_item (mesh_version_list_model (list), 0);
  MeshComponent *component = self->components->pdata[self->cursor];
  if (!version)
    {
      g_autofree gchar *message = g_strdup_printf ("No available versions for %s", mesh_component_uid (component));
      mesh_task_fail_message (MESH_TASK (self), message);
      return;
    }
  mesh_component_set_requested_version (component, mesh_base_version_descriptor (version));
  g_clear_object (&self->current_list);
  load_version (self, component);
}

static void
advance (MeshComponentUpdateTask *self)
{
  MeshTask *task = MESH_TASK (self);
  GCancellable *cancellable = mesh_task_cancellable (task);
  MeshMetaIndex *index = mesh_pack_profile_metadata (self->profile);
  while (!g_cancellable_is_cancelled (cancellable))
    {
      while (self->cursor < self->components->len)
        {
          MeshComponent *component = self->components->pdata[self->cursor];
          if (!mesh_component_enabled (component) || mesh_component_patch (component))
            {
              ++self->cursor;
              continue;
            }
          mesh_task_set_progress (task, self->cursor, self->components->len);
          mesh_task_set_details (task, mesh_component_uid (component));
          if (!index)
            {
              g_autofree gchar *message = g_strdup_printf ("Cannot load metadata for %s", mesh_component_uid (component));
              mesh_task_fail_message (task, message);
              return;
            }
          if (has_version (mesh_component_requested_version (component)))
            load_version (self, component);
          else
            {
              self->current_list = mesh_meta_index_get (index, mesh_component_uid (component));
              mesh_meta_entity_load_async (mesh_meta_version_list_entity (self->current_list), self->mode,
                                           cancellable, list_loaded, g_object_ref (self));
            }
          return;
        }

      g_autoptr (GError) error = NULL;
      gboolean changed = FALSE;
      if (!resolve_pass (self, &changed, &error))
        {
          finish_error (self, error);
          return;
        }
      if (!changed)
        {
          if (!mesh_pack_profile_commit (self->profile, self->components, self->revision,
                                         self->components->len != 0, &error))
            finish_error (self, error);
          else
            {
              mesh_task_set_progress (task, self->components->len, self->components->len);
              mesh_task_succeed (task);
            }
          return;
        }
      if (++self->passes > 512)
        {
          mesh_task_fail_message (task, "Component dependency resolution did not converge");
          return;
        }
      self->cursor = 0;
    }
  mesh_task_aborted (task);
}

static void
execute (MeshTask *task)
{
  MeshComponentUpdateTask *self = MESH_COMPONENT_UPDATE_TASK (task);
  g_clear_pointer (&self->components, g_ptr_array_unref);
  self->components = mesh_pack_profile_snapshot (self->profile, &self->revision);
  g_autoptr (GError) error = NULL;
  if (!mesh_pack_profile_check_loaders (self->components, &error))
    {
      finish_error (self, error);
      return;
    }
  self->cursor = 0;
  self->passes = 0;
  mesh_task_set_status (task, "Loading Minecraft components");
  advance (self);
}

static gboolean
abort_task (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_component_update_task_class_init (MeshComponentUpdateTaskClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_task;
}

static void
mesh_component_update_task_init (MeshComponentUpdateTask *self)
{
  (void) self;
}

MeshTask *
mesh_component_update_task_new (MeshPackProfile *profile, MeshNetMode mode, gboolean resolve)
{
  MeshComponentUpdateTask *self = g_object_new (MESH_TYPE_COMPONENT_UPDATE_TASK, NULL);
  self->profile = g_object_ref (profile);
  self->mode = mode;
  self->resolve = resolve && mode == MESH_NET_ONLINE;
  return MESH_TASK (self);
}
