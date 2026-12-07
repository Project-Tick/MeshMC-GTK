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

#include "mesh-mod-install-conflict-analyzer.h"

#include "mesh-i18n.h"

MeshDownloadItem *
mesh_download_item_copy (const MeshDownloadItem *item)
{
  MeshDownloadItem *copy = g_new (MeshDownloadItem, 1);
  *copy = *item;
  copy->origin = mesh_mod_origin_copy (item->origin);
  copy->replaces_filename = g_strdup (item->replaces_filename);
  copy->version_type = g_strdup (item->version_type);
  return copy;
}

void
mesh_download_item_free (MeshDownloadItem *item)
{
  if (!item)
    return;
  mesh_mod_origin_free (item->origin);
  g_free (item->replaces_filename);
  g_free (item->version_type);
  g_free (item);
}

static void
decision_free (gpointer data)
{
  MeshInstallDecision *decision = data;
  mesh_download_item_free (decision->item);
  g_free (decision->reason);
  g_free (decision);
}

const gchar *
mesh_mod_install_status_label (MeshInstallStatus status)
{
  switch (status)
    {
    case MESH_INSTALL_FRESH:
      return _ ("Fresh");
    case MESH_INSTALL_ALREADY_INSTALLED:
      return _ ("Already installed");
    case MESH_INSTALL_UPDATE:
      return _ ("Update available");
    case MESH_INSTALL_NAME_CONFLICT:
      return _ ("Name conflict");
    case MESH_INSTALL_FILENAME_CLASH:
      return _ ("File name clash");
    }
  return "?";
}

static gboolean
nonempty (const gchar *value)
{
  return value && *value;
}

static gboolean
same_project (const MeshModOrigin *a, const MeshModOrigin *b)
{
  return g_strcmp0 (a->platform, b->platform) == 0 && g_strcmp0 (a->project_id, b->project_id) == 0;
}

static void
replace (MeshInstallDecision *decision, MeshInstallStatus status, const gchar *filename)
{
  decision->status = status;
  decision->item->replace_existing = TRUE;
  g_set_str (&decision->item->replaces_filename, filename);
}

static void
classify (MeshInstallDecision *decision, MeshModMetadataIndex *index)
{
  const MeshModOrigin *requested = decision->item->origin;
  g_autoptr (MeshModOrigin) project = nonempty (requested->platform) && nonempty (requested->project_id)
                                          ? mesh_mod_metadata_index_find_project (index, requested->platform, requested->project_id)
                                          : NULL;
  if (project)
    {
      if (nonempty (requested->version_id) && g_strcmp0 (project->version_id, requested->version_id) == 0)
        {
          decision->status = MESH_INSTALL_ALREADY_INSTALLED;
          decision->reason = mesh_format (_ ("Same version already installed (%1)"), (const gchar *const[]){ project->filename, NULL });
        }
      else
        {
          replace (decision, MESH_INSTALL_UPDATE, project->filename);
          decision->reason = mesh_format (_ ("Will replace %1 (version %2 → %3)"), (const gchar *const[]){ project->filename, project->version_id ? project->version_id : "",
                                                                                                           requested->version_id ? requested->version_id : "", NULL });
        }
      return;
    }

  g_autofree gchar *normalized = nonempty (requested->name) ? mesh_mod_normalize_name (requested->name) : NULL;
  g_autoptr (MeshModOrigin) name = nonempty (normalized) ? mesh_mod_metadata_index_find_name (index, normalized) : NULL;
  if (name && !same_project (name, requested))
    {
      replace (decision, MESH_INSTALL_NAME_CONFLICT, name->filename);
      decision->reason = mesh_format (_ ("%1 already provides this mod (%2)"), (const gchar *const[]){ nonempty (name->platform) ? name->platform : _ ("Local copy"),
                                                                                                       name->filename, NULL });
      return;
    }

  g_autoptr (MeshModOrigin) filename = nonempty (requested->filename) ? mesh_mod_metadata_index_get (index, requested->filename) : NULL;
  if (filename)
    {
      replace (decision, MESH_INSTALL_FILENAME_CLASH, filename->filename);
      decision->reason = mesh_format (_ ("A different file named %1 is already installed and will be replaced"), (const gchar *const[]){ requested->filename, NULL });
    }
}

GPtrArray *
mesh_mod_install_analyze (GPtrArray *items, MeshModMetadataIndex *index)
{
  GPtrArray *decisions = g_ptr_array_new_full (items->len, decision_free);
  for (guint i = 0; i < items->len; ++i)
    {
      MeshInstallDecision *decision = g_new0 (MeshInstallDecision, 1);
      decision->item = mesh_download_item_copy (items->pdata[i]);
      if (index)
        classify (decision, index);
      g_ptr_array_add (decisions, decision);
    }
  return decisions;
}

GPtrArray *
mesh_mod_install_plan (GPtrArray *decisions)
{
  GPtrArray *plan = g_ptr_array_new_full (decisions->len, (GDestroyNotify) mesh_download_item_free);
  for (guint i = 0; i < decisions->len; ++i)
    {
      const MeshInstallDecision *decision = decisions->pdata[i];
      if (decision->status != MESH_INSTALL_ALREADY_INSTALLED)
        g_ptr_array_add (plan, mesh_download_item_copy (decision->item));
    }
  return plan;
}
