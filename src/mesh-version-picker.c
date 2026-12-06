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

#include "mesh-version-picker.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-download.h"
#include "mesh-flame-api.h"
#include "mesh-modrinth-api.h"
#endif

static gboolean
known_loader (const gchar *name)
{
  static const gchar *const names[] = {
    "neoforge", "forge", "fabric", "quilt", "liteloader", "babric",
    "bta-fabric", "legacy-fabric", "ornithe", "rift", NULL
  };
  g_autofree gchar *lower = g_ascii_strdown (name, -1);
  return g_strv_contains (names, lower);
}

static gboolean
matches_loader (JsonObject *record, const gchar *loader, gboolean curseforge)
{
  if (!loader || !*loader)
    return TRUE;
  const gchar *field = curseforge ? "gameVersions" : "loaders";
  JsonArray *tags = mesh_json_require_array (json_object_get_member (record, field), field, NULL);
  if (!tags)
    return TRUE;
  gboolean has_loader = FALSE;
  for (guint i = 0; i < json_array_get_length (tags); ++i)
    {
      const gchar *tag = mesh_json_require_string (json_array_get_element (tags, i), field, NULL);
      if (!tag || (curseforge && !known_loader (tag)))
        continue;
      has_loader = TRUE;
      if (g_ascii_strcasecmp (tag, loader) == 0)
        return TRUE;
    }
  return !has_loader;
}

static JsonObject *
newest (JsonArray *entries, const gchar *loader, gboolean curseforge)
{
  JsonObject *best = NULL;
  g_autoptr (GDateTime) best_date = NULL;
  const gchar *field = curseforge ? "fileDate" : "date_published";
  g_autoptr (GTimeZone) utc = g_time_zone_new_utc ();
  for (guint i = 0; entries && i < json_array_get_length (entries); ++i)
    {
      JsonObject *entry = mesh_json_require_object (json_array_get_element (entries, i), "Version", NULL);
      if (!entry || !json_object_get_size (entry) || !matches_loader (entry, loader, curseforge))
        continue;
      const gchar *date_text = mesh_json_require_string (json_object_get_member (entry, field), field, NULL);
      g_autoptr (GDateTime) date = date_text ? g_date_time_new_from_iso8601 (date_text, utc) : NULL;
      if (!best || (date && (!best_date || g_date_time_compare (date, best_date) > 0)))
        {
          best = entry;
          g_clear_pointer (&best_date, g_date_time_unref);
          best_date = g_steal_pointer (&date);
        }
    }
  return best;
}

JsonObject *
mesh_newest_curseforge_file (JsonArray *files, const gchar *loader)
{
  return newest (files, loader, TRUE);
}

JsonObject *
mesh_newest_modrinth_version (JsonArray *versions, const gchar *loader)
{
  return newest (versions, loader, FALSE);
}

const gchar *
mesh_instance_mod_loader (MeshPackProfile *profile)
{
  static const struct
  {
    const gchar *uid;
    const gchar *loader;
  } loaders[] = {
    { "net.neoforged", "neoforge" },
    { "net.minecraftforge", "forge" },
    { "net.fabricmc.fabric-loader", "fabric" },
    { "org.quiltmc.quilt-loader", "quilt" },
  };
  for (guint i = 0; i < G_N_ELEMENTS (loaders); ++i)
    {
      g_autoptr (MeshComponent) component = mesh_pack_profile_lookup (profile, loaders[i].uid);
      if (component && mesh_component_enabled (component))
        return loaders[i].loader;
    }
  return "";
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  MeshContentProvider provider;
  gchar *loader;
} Latest;

static void
latest_free (gpointer data)
{
  Latest *latest = data;
  g_free (latest->loader);
  g_free (latest);
}

static void
latest_downloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  if (g_task_return_error_if_cancelled (task))
    return;
  const Latest *latest = g_task_get_task_data (task);
  g_autoptr (GError) error = NULL;
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, &error);
  g_autoptr (JsonNode) root = response ? mesh_json_parse (response->body, TRUE, &error) : NULL;
  JsonNode *files = root;
  if (root && latest->provider == MESH_CONTENT_CURSEFORGE)
    {
      JsonObject *reply = mesh_json_require_object (root, "CurseForge versions", &error);
      files = reply ? json_object_get_member (reply, "data") : NULL;
    }
  JsonArray *versions = !error ? mesh_json_require_array (files, "Provider versions", &error) : NULL;
  if (!versions)
    {
      g_task_return_error (task, g_steal_pointer (&error));
      return;
    }
  JsonObject *selected = latest->provider == MESH_CONTENT_CURSEFORGE
                             ? mesh_newest_curseforge_file (versions, latest->loader)
                             : mesh_newest_modrinth_version (versions, latest->loader);
  g_task_return_pointer (task, selected ? json_object_ref (selected) : NULL, (GDestroyNotify) json_object_unref);
}

void
mesh_content_latest_async (SoupSession *session, MeshContentProvider provider, const MeshContentVersions *query, const gchar *loader, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (session, cancellable, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  if (!query || !query->project_id || !*query->project_id ||
      (provider != MESH_CONTENT_CURSEFORGE && provider != MESH_CONTENT_MODRINTH))
    {
      g_task_return_new_error (task, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "Missing content provider or project");
      return;
    }
  Latest *latest = g_new0 (Latest, 1);
  latest->provider = provider;
  if (mesh_content_type_uses_loader (query->type))
    latest->loader = g_strdup (loader);
  g_task_set_task_data (task, latest, latest_free);
  g_autoptr (MeshNetAction) action = NULL;
  if (provider == MESH_CONTENT_CURSEFORGE)
    {
      g_autofree gchar *uri = mesh_curseforge_versions_uri (query);
      action = mesh_curseforge_get (session, uri);
    }
  else
    {
      g_autofree gchar *uri = mesh_modrinth_versions_uri (query);
      const MeshDownloadOptions options = {
        .uri = uri,
        .flags = MESH_DOWNLOAD_NO_MIRRORS,
        .validation = { .has_maximum_size = TRUE, .maximum_size = 32 * 1024 * 1024 },
      };
      action = mesh_download_new (session, &options);
    }
  mesh_net_action_run_async (action, cancellable, NULL, NULL, latest_downloaded, g_object_ref (task));
}

JsonObject *
mesh_content_latest_finish (SoupSession *session, GAsyncResult *result, GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, session), NULL);
  return g_task_propagate_pointer (G_TASK (result), error);
}
#endif
