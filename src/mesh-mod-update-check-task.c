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

#include "mesh-mod-update-check-task.h"

#include "mesh-version-picker.h"

struct _MeshModUpdateCheck
{
  MeshTask parent_instance;
  SoupSession *session;
  MeshModMetadataIndex *index;
  MeshContentType type;
  gchar *game;
  gchar *loader;
  GPtrArray *entries;
  GPtrArray *updates;
  guint next;
};

G_DEFINE_FINAL_TYPE (MeshModUpdateCheck, mesh_mod_update_check, MESH_TYPE_TASK)

static void
mesh_mod_update_check_finalize (GObject *object)
{
  MeshModUpdateCheck *check = MESH_MOD_UPDATE_CHECK (object);
  g_clear_object (&check->session);
  g_clear_object (&check->index);
  g_clear_pointer (&check->entries, g_ptr_array_unref);
  g_ptr_array_unref (check->updates);
  g_free (check->game);
  g_free (check->loader);
  G_OBJECT_CLASS (mesh_mod_update_check_parent_class)->finalize (object);
}

#ifdef MESH_MODPLATFORM_HTTP
static void check_next (MeshModUpdateCheck *check);

static void
checked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (MeshModUpdateCheck) check = data;
  MeshTask *task = MESH_TASK (check);
  g_autoptr (GError) error = NULL;
  g_autoptr (JsonObject) version = mesh_content_latest_finish ((SoupSession *) source, result, &error);
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    {
      mesh_task_aborted (task);
      return;
    }
  MeshModOrigin *origin = check->entries->pdata[check->next - 1];
  const MeshContentProvider provider = g_strcmp0 (origin->platform, "modrinth") == 0 ? MESH_CONTENT_MODRINTH : MESH_CONTENT_CURSEFORGE;
  const MeshContentProjectInfo project = { .id = origin->project_id, .name = origin->name, .slug = origin->slug };
  g_autoptr (MeshDownloadItem) item = version ? mesh_content_version_download (provider, version, &project) : NULL;
  if (item && g_strcmp0 (item->origin->version_id, origin->version_id) != 0 &&
      !(origin->sha1 && *origin->sha1 && item->origin->sha1 && g_ascii_strcasecmp (item->origin->sha1, origin->sha1) == 0))
    {
      item->replace_existing = TRUE;
      item->replaces_filename = g_strdup (origin->filename);
      item->origin->dependency = origin->dependency;
      g_ptr_array_add (check->updates, g_steal_pointer (&item));
    }
  if (error)
    mesh_task_add_warning (task, error->message);
  mesh_task_set_progress (task, check->next, check->entries->len);
  check_next (check);
}

static void
check_next (MeshModUpdateCheck *check)
{
  MeshTask *task = MESH_TASK (check);
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    {
      mesh_task_aborted (task);
      return;
    }
  while (check->next < check->entries->len)
    {
      const MeshModOrigin *origin = check->entries->pdata[check->next++];
      const gboolean modrinth = g_strcmp0 (origin->platform, "modrinth") == 0;
      if ((!modrinth && g_strcmp0 (origin->platform, "curseforge") != 0) || !origin->project_id || !*origin->project_id)
        continue;
      const gchar *versions[] = { check->game && *check->game ? check->game : NULL, NULL };
      const gchar *loaders[] = { check->loader && *check->loader ? check->loader : NULL, NULL };
      const MeshContentVersions query = { check->type, origin->project_id, versions, loaders };
      mesh_task_set_details (task, origin->name);
      mesh_content_latest_async (check->session, modrinth ? MESH_CONTENT_MODRINTH : MESH_CONTENT_CURSEFORGE,
                                 &query, check->loader, mesh_task_cancellable (task), checked, g_object_ref (check));
      return;
    }
  mesh_task_set_progress (task, check->next, check->entries->len);
  mesh_task_succeed (task);
}
#endif

static void
execute (MeshTask *task)
{
#ifdef MESH_MODPLATFORM_HTTP
  MeshModUpdateCheck *check = MESH_MOD_UPDATE_CHECK (task);
  g_autoptr (GError) error = NULL;
  if (!check->session)
    {
      mesh_task_fail_message (task, "Mod update checks require a network session");
      return;
    }
  if (!mesh_mod_metadata_index_load (check->index, &error))
    {
      mesh_task_fail (task, error);
      return;
    }
  g_clear_pointer (&check->entries, g_ptr_array_unref);
  check->entries = mesh_mod_metadata_index_all (check->index);
  check->next = 0;
  g_ptr_array_set_size (check->updates, 0);
  check_next (check);
#else
  mesh_task_fail_message (task, "Mod update checks require HTTP support");
#endif
}

static gboolean
abort_check (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_mod_update_check_class_init (MeshModUpdateCheckClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_mod_update_check_finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_check;
}

static void
mesh_mod_update_check_init (MeshModUpdateCheck *check)
{
  check->updates = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
}

MeshModUpdateCheck *
mesh_mod_update_check_new (SoupSession *session, MeshModMetadataIndex *index, MeshContentType type, const gchar *game_version, const gchar *loader)
{
  MeshModUpdateCheck *check = g_object_new (MESH_TYPE_MOD_UPDATE_CHECK, NULL);
  check->session = session ? g_object_ref (session) : NULL;
  check->index = g_object_ref (index);
  check->type = type;
  check->game = g_strdup (game_version);
  check->loader = mesh_content_type_uses_loader (type) ? g_strdup (loader) : NULL;
  return check;
}

const GPtrArray *
mesh_mod_update_check_results (MeshModUpdateCheck *check)
{
  return check->updates;
}
