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

#include "mesh-dependency-resolver.h"

#include "mesh-flame-api.h"
#include "mesh-flame-content-model.h"
#include "mesh-modrinth-api.h"
#include "mesh-modrinth-content-model.h"
#include "mesh-pack-contents.h"
#include "mesh-version-picker.h"

struct _MeshDependencyResolver
{
  MeshTask parent_instance;
  MeshModMetadataIndex *installed;
  GPtrArray *selected;
  GPtrArray *results;
  gchar *game;
  gchar *loader;
};
G_DEFINE_FINAL_TYPE (MeshDependencyResolver, mesh_dependency_resolver, MESH_TYPE_TASK)

typedef struct
{
  GHashTable *seen;
  GHashTable *names;
  GQueue pending;
  GPtrArray *rows;
} Resolution;

static void
note_parent (MeshResolvedDependency *entry, const gchar *parent)
{
  if (parent && !g_ptr_array_find_with_equal_func (entry->required_by, parent, g_str_equal, NULL))
    g_ptr_array_add (entry->required_by, g_strdup (parent));
}

static void
dependency_free (gpointer data)
{
  MeshResolvedDependency *dependency = data;
  if (dependency->download)
    mesh_download_item_free (dependency->download);
  g_free (dependency->project_id);
  g_free (dependency->name);
  g_ptr_array_unref (dependency->required_by);
  g_free (dependency);
}

static gchar *
numeric (JsonNode *node)
{
  gint64 value;
  return mesh_json_require_integer (node, "id", 1, G_MAXINT64, &value, NULL)
             ? g_strdup_printf ("%" G_GINT64_FORMAT, value)
             : NULL;
}

static const gchar *
string (JsonObject *object, const gchar *name)
{
  return mesh_json_require_string (json_object_get_member (object, name), name, NULL);
}

static gchar *
key_for (MeshContentProvider provider, const gchar *project, const gchar *version)
{
  return g_strdup_printf ("%s:%s", mesh_content_provider_id (provider), project && *project ? project : version);
}

static void
track (Resolution *state, MeshContentProvider provider, const gchar *project, const gchar *version, gboolean required, const gchar *parent)
{
  if ((!project || !*project) && (!version || !*version))
    return;
  g_autofree gchar *key = key_for (provider, project, version);
  MeshResolvedDependency *existing = g_hash_table_lookup (state->seen, key);
  if (existing)
    {
      existing->required |= required;
      note_parent (existing, parent);
      return;
    }
  if (g_hash_table_contains (state->seen, key))
    return;
  MeshResolvedDependency *entry = g_new0 (MeshResolvedDependency, 1);
  entry->provider = provider;
  entry->project_id = g_strdup (project);
  entry->name = g_strdup (project && *project ? project : version);
  entry->required = required;
  entry->required_by = g_ptr_array_new_with_free_func (g_free);
  note_parent (entry, parent);
  MeshModOrigin hint = { .version_id = (gchar *) version, .project_id = (gchar *) project };
  MeshDownloadItem item = { .origin = &hint };
  entry->download = mesh_download_item_copy (&item);
  g_hash_table_insert (state->seen, g_steal_pointer (&key), entry);
  g_queue_push_tail (&state->pending, entry);
  g_ptr_array_add (state->rows, entry);
}

static JsonObject *
fetch_object (const gchar *url, MeshContentProvider provider, GCancellable *cancel)
{
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (url, provider == MESH_CONTENT_CURSEFORGE, cancel, NULL);
  g_autoptr (JsonNode) doc = bytes ? mesh_json_parse (bytes, TRUE, NULL) : NULL;
  JsonObject *obj = doc ? mesh_json_require_object (doc, "provider object", NULL) : NULL;
  if (obj && provider == MESH_CONTENT_CURSEFORGE)
    obj = mesh_json_require_object (json_object_get_member (obj, "data"), "CurseForge data", NULL);
  return obj ? json_object_ref (obj) : NULL;
}

static JsonObject *
compatible_version (MeshDependencyResolver *resolver, MeshContentProvider provider, const gchar *id, GCancellable *cancel)
{
  if (!id || !*id)
    return NULL;
  const gboolean flame = provider == MESH_CONTENT_CURSEFORGE;
  const gchar *games[] = { resolver->game && *resolver->game ? resolver->game : NULL, NULL };
  const gchar *loaders[] = { resolver->loader && *resolver->loader ? resolver->loader : NULL, NULL };
  const MeshContentVersions query = { MESH_CONTENT_MOD, id, games, loaders };
  g_autofree gchar *uri = flame ? mesh_curseforge_versions_uri (&query) : mesh_modrinth_versions_uri (&query);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (uri, flame, cancel, NULL);
  g_autoptr (JsonNode) root = bytes ? mesh_json_parse (bytes, TRUE, NULL) : NULL;
  if (!root)
    return NULL;
  JsonObject *wrapper = flame ? mesh_json_require_object (root, "CurseForge catalogue", NULL) : NULL;
  JsonArray *entries = mesh_json_require_array (wrapper ? json_object_get_member (wrapper, "data") : root, "versions", NULL);
  JsonObject *selected = flame ? mesh_newest_curseforge_file (entries, resolver->loader) : mesh_newest_modrinth_version (entries, resolver->loader);
  return selected ? json_object_ref (selected) : NULL;
}

static JsonObject *
find_version (MeshDependencyResolver *resolver, MeshContentProvider provider, const MeshModOrigin *hint, GCancellable *cancel)
{
  if (hint->version_id && *hint->version_id)
    {
      g_autofree gchar *uri = provider == MESH_CONTENT_CURSEFORGE && hint->project_id ? mesh_curseforge_file_uri (hint->project_id, hint->version_id)
                                                                                      : mesh_modrinth_version_uri (hint->version_id);
      return fetch_object (uri, provider, cancel);
    }
  return compatible_version (resolver, provider, hint->project_id, cancel);
}

static void
enqueue_dependencies (Resolution *state, MeshContentProvider provider, JsonObject *version, const gchar *parent)
{
  JsonArray *deps = mesh_json_require_array (json_object_get_member (version, "dependencies"), "dependencies", NULL);
  const gboolean flame = provider == MESH_CONTENT_CURSEFORGE;
  for (guint i = 0; deps && i < json_array_get_length (deps); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (deps, i), "dependency", NULL);
      if (!object)
        continue;
      if (flame)
        {
          const gint64 relation = json_object_get_int_member_with_default (object, "relationType", 0);
          g_autofree gchar *project = numeric (json_object_get_member (object, "modId"));
          if (relation == 2 || relation == 3)
            track (state, provider, project, NULL, relation == 3, parent);
        }
      else
        {
          const gchar *kind = string (object, "dependency_type");
          const gboolean hard = g_strcmp0 (kind, "required") == 0;
          if (hard || g_strcmp0 (kind, "optional") == 0)
            track (state, provider, string (object, "project_id"), string (object, "version_id"), hard, parent);
        }
    }
}

static MeshContentProject *
project_info (MeshContentProvider provider, const gchar *project, GCancellable *cancel)
{
  if (!project || !*project)
    return NULL;
  g_autofree gchar *uri = provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_project_uri (project) : mesh_modrinth_project_uri (project);
  g_autoptr (JsonObject) obj = fetch_object (uri, provider, cancel);
  return !obj ? NULL : provider == MESH_CONTENT_CURSEFORGE ? mesh_curseforge_parse_project (obj)
                                                           : mesh_modrinth_parse_project (obj);
}

static MeshContentProject *
alternate_project (MeshContentProvider provider, const MeshContentProjectInfo *source, GCancellable *cancel)
{
  if (!source)
    return NULL;
  const gboolean flame = provider == MESH_CONTENT_CURSEFORGE;
  g_autofree gchar *uri = flame ? mesh_curseforge_name_search_uri (source->name, 5) : mesh_modrinth_name_search_uri (source->name, 5);
  g_autoptr (GBytes) bytes = mesh_pack_fetch_bytes (uri, flame, cancel, NULL);
  g_autoptr (JsonNode) root = bytes ? mesh_json_parse (bytes, TRUE, NULL) : NULL;
  JsonObject *wrapper = root ? mesh_json_require_object (root, "search results", NULL) : NULL;
  JsonArray *entries = wrapper ? mesh_json_require_array (json_object_get_member (wrapper, flame ? "data" : "hits"), "search entries", NULL) : NULL;
  g_autofree gchar *target = mesh_mod_normalize_name (source->name);
  for (guint i = 0; entries && i < json_array_get_length (entries); ++i)
    {
      JsonObject *object = mesh_json_require_object (json_array_get_element (entries, i), "project", NULL);
      g_autoptr (MeshContentProject) project = !object ? NULL : flame ? mesh_curseforge_parse_project (object)
                                                                      : mesh_modrinth_parse_project (object);
      if (!project)
        continue;
      const MeshContentProjectInfo *candidate = mesh_content_project_info (project);
      if (source->slug && *source->slug && g_strcmp0 (source->slug, candidate->slug) == 0)
        return g_steal_pointer (&project);
      g_autofree gchar *name = mesh_mod_normalize_name (candidate->name);
      if (*target && g_str_equal (name, target))
        return g_steal_pointer (&project);
    }
  return NULL;
}

static void
resolve (MeshDependencyResolver *resolver, Resolution *state, MeshResolvedDependency *entry, GCancellable *cancel)
{
  g_autoptr (MeshDownloadItem) placeholder = g_steal_pointer (&entry->download);
  MeshModOrigin *hint = placeholder->origin;
  g_autoptr (MeshModOrigin) local = resolver->installed && hint->project_id
                                        ? mesh_mod_metadata_index_find_project (resolver->installed, mesh_content_provider_id (entry->provider), hint->project_id)
                                        : NULL;
  if (local && hint->version_id && g_strcmp0 (local->version_id, hint->version_id) == 0)
    {
      entry->maybe_installed = TRUE;
      return;
    }
  entry->maybe_installed = local != NULL;
  g_autoptr (JsonObject) version = find_version (resolver, entry->provider, hint, cancel);
  const gchar *project_id = hint->project_id;
  if ((!project_id || !*project_id) && version && entry->provider == MESH_CONTENT_MODRINTH)
    project_id = string (version, "project_id");
  g_autoptr (MeshContentProject) project = project_info (entry->provider, project_id, cancel);
  const MeshContentProjectInfo *info = project ? mesh_content_project_info (project) : NULL;
  MeshContentProjectInfo fallback = { .id = project_id };
  if (version)
    entry->download = mesh_content_version_download (entry->provider, version, info ? info : &fallback);
  if (!entry->download && entry->required && !g_cancellable_is_cancelled (cancel))
    {
      const MeshContentProvider alternate = entry->provider == MESH_CONTENT_CURSEFORGE ? MESH_CONTENT_MODRINTH : MESH_CONTENT_CURSEFORGE;
      g_autoptr (MeshContentProject) other = alternate_project (alternate, info, cancel);
      if (other)
        {
          const MeshContentProjectInfo *match = mesh_content_project_info (other);
          g_autoptr (JsonObject) selected = compatible_version (resolver, alternate, match->id, cancel);
          if (selected)
            {
              entry->download = mesh_content_version_download (alternate, selected, match);
              if (entry->download)
                {
                  entry->provider = alternate;
                  g_set_str (&entry->project_id, match->id);
                  g_clear_pointer (&version, json_object_unref);
                  version = g_steal_pointer (&selected);
                }
            }
        }
    }
  if (info)
    g_set_str (&entry->name, info->name);
  if (!entry->download)
    return;
  MeshModOrigin *origin = entry->download->origin;
  origin->dependency = TRUE;
  if (origin->name)
    g_set_str (&entry->name, origin->name);
  g_autofree gchar *name = origin->name ? mesh_mod_normalize_name (origin->name) : NULL;
  if (!local && name && *name && resolver->installed)
    local = mesh_mod_metadata_index_find_name (resolver->installed, name);
  entry->maybe_installed = local != NULL;
  if (local && origin->version_id && g_strcmp0 (origin->platform, local->platform) == 0 &&
      g_strcmp0 (origin->project_id, local->project_id) == 0 && g_strcmp0 (origin->version_id, local->version_id) == 0)
    {
      g_clear_pointer (&entry->download, mesh_download_item_free);
      return;
    }
  if (name && *name)
    {
      MeshResolvedDependency *previous = g_hash_table_lookup (state->names, name);
      if (previous)
        {
          previous->required |= entry->required;
          for (guint i = 0; i < entry->required_by->len; ++i)
            note_parent (previous, entry->required_by->pdata[i]);
          g_clear_pointer (&entry->download, mesh_download_item_free);
          entry->maybe_installed = TRUE;
          return;
        }
      if (g_hash_table_contains (state->names, name))
        {
          g_clear_pointer (&entry->download, mesh_download_item_free);
          entry->maybe_installed = TRUE;
          return;
        }
      g_hash_table_insert (state->names, g_steal_pointer (&name), entry);
    }
  for (guint i = 0; version && i < entry->required_by->len; ++i)
    enqueue_dependencies (state, entry->provider, version, entry->required_by->pdata[i]);
}

static void
resolve_worker (GTask *task, gpointer source, gpointer unused, GCancellable *cancel)
{
  (void) unused;
  MeshDependencyResolver *resolver = MESH_DEPENDENCY_RESOLVER (source);
  g_autoptr (GHashTable) seen = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GHashTable) names = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_autoptr (GPtrArray) rows = g_ptr_array_new_with_free_func (dependency_free);
  Resolution state = { .seen = seen, .names = names, .pending = G_QUEUE_INIT, .rows = rows };
  for (guint i = 0; i < resolver->selected->len; ++i)
    {
      MeshDownloadItem *item = resolver->selected->pdata[i];
      MeshModOrigin *origin = item->origin;
      const MeshContentProvider provider = g_strcmp0 (origin->platform, "curseforge") == 0 ? MESH_CONTENT_CURSEFORGE : MESH_CONTENT_MODRINTH;
      if (origin->project_id || origin->version_id)
        g_hash_table_insert (seen, key_for (provider, origin->project_id, origin->version_id), NULL);
      if (origin->name && *origin->name)
        {
          g_autofree gchar *name = mesh_mod_normalize_name (origin->name);
          if (*name)
            g_hash_table_insert (names, g_steal_pointer (&name), NULL);
        }
    }
  for (guint i = 0; i < resolver->selected->len && !g_cancellable_is_cancelled (cancel); ++i)
    {
      MeshDownloadItem *item = resolver->selected->pdata[i];
      MeshModOrigin *origin = item->origin;
      const gboolean flame = g_strcmp0 (origin->platform, "curseforge") == 0;
      if (!flame && g_strcmp0 (origin->platform, "modrinth") != 0)
        continue;
      g_autoptr (JsonObject) selected = find_version (resolver, flame ? MESH_CONTENT_CURSEFORGE : MESH_CONTENT_MODRINTH, origin, cancel);
      if (selected)
        enqueue_dependencies (&state, flame ? MESH_CONTENT_CURSEFORGE : MESH_CONTENT_MODRINTH, selected, origin->name);
    }
  while (!g_queue_is_empty (&state.pending) && !g_cancellable_is_cancelled (cancel))
    resolve (resolver, &state, g_queue_pop_head (&state.pending), cancel);
  g_queue_clear (&state.pending);
  for (guint i = rows->len; i > 0; --i)
    {
      MeshResolvedDependency *entry = rows->pdata[i - 1];
      if (entry->download && !entry->download->origin->filename)
        g_clear_pointer (&entry->download, mesh_download_item_free);
      if (!entry->download && entry->maybe_installed)
        g_ptr_array_remove_index (rows, i - 1);
    }
  g_task_return_pointer (task, g_steal_pointer (&rows), (GDestroyNotify) g_ptr_array_unref);
}

static void
resolved (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) data;
  MeshDependencyResolver *resolver = MESH_DEPENDENCY_RESOLVER (source);
  MeshTask *task = MESH_TASK (resolver);
  g_clear_pointer (&resolver->results, g_ptr_array_unref);
  resolver->results = g_task_propagate_pointer (G_TASK (result), NULL);
  if (g_cancellable_is_cancelled (mesh_task_cancellable (task)))
    mesh_task_aborted (task);
  else
    mesh_task_succeed (task);
}

static void
execute (MeshTask *task)
{
  g_autoptr (GTask) work = g_task_new (task, mesh_task_cancellable (task), resolved, NULL);
  g_task_set_check_cancellable (work, FALSE);
  g_task_run_in_thread (work, resolve_worker);
}

static gboolean
abort_resolving (MeshTask *task)
{
  g_cancellable_cancel (mesh_task_cancellable (task));
  return TRUE;
}

static void
mesh_dependency_resolver_finalize (GObject *object)
{
  MeshDependencyResolver *resolver = MESH_DEPENDENCY_RESOLVER (object);
  g_clear_object (&resolver->installed);
  g_clear_pointer (&resolver->results, g_ptr_array_unref);
  g_ptr_array_unref (resolver->selected);
  g_free (resolver->game);
  g_free (resolver->loader);
  G_OBJECT_CLASS (mesh_dependency_resolver_parent_class)->finalize (object);
}

static void
mesh_dependency_resolver_class_init (MeshDependencyResolverClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_dependency_resolver_finalize;
  MESH_TASK_CLASS (klass)->execute = execute;
  MESH_TASK_CLASS (klass)->abort = abort_resolving;
}

static void
mesh_dependency_resolver_init (MeshDependencyResolver *resolver)
{
  resolver->selected = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_download_item_free);
}

MeshDependencyResolver *
mesh_dependency_resolver_new (GPtrArray *selected, MeshModMetadataIndex *installed, const gchar *game_version, const gchar *loader)
{
  MeshDependencyResolver *resolver = g_object_new (MESH_TYPE_DEPENDENCY_RESOLVER, NULL);
  resolver->installed = installed ? g_object_ref (installed) : NULL;
  resolver->game = g_strdup (game_version);
  resolver->loader = g_strdup (loader);
  for (guint i = 0; i < selected->len; ++i)
    g_ptr_array_add (resolver->selected, mesh_download_item_copy (selected->pdata[i]));
  return resolver;
}

const GPtrArray *
mesh_dependency_resolver_results (MeshDependencyResolver *resolver)
{
  return resolver->results;
}
