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

#pragma once

#include <gio/gio.h>

#include "mesh-instance-task.h"
#include "mesh-json.h"
#include "mesh-task.h"
#include "mesh-validator.h"
#include "mesh-zip.h"

G_BEGIN_DECLS

gchar *mesh_pack_contents_path (const gchar *root);
gchar *mesh_pack_contents_normalize (const gchar *path);
GPtrArray *mesh_pack_contents_read (const gchar *root, GError **error);
gboolean mesh_pack_contents_write (const gchar *root, GPtrArray *paths, GError **error);
GPtrArray *mesh_pack_contents_stale (GPtrArray *previous, GPtrArray *incoming);
gchar *mesh_pack_contents_canonical (const gchar *path);

/* The callback runs on the existing instance staging worker. */
typedef gboolean (*MeshPackInstaller) (MeshInstanceTask *task, gpointer data, GCancellable *cancel, GError **error);
MeshInstanceTask *mesh_pack_install_task_new (MeshPackInstaller install, gpointer data, GDestroyNotify destroy);
typedef struct
{
  const gchar *filename, *project_id, *file_id;
} MeshBlockedMod;
typedef struct
{
  const gchar *const *untrusted;
  const MeshBlockedMod *blocked;
  gsize blocked_count;
  const gchar *downloads;
} MeshPackPrompt;
typedef void (*MeshPackPromptFunc) (const MeshPackPrompt *prompt, GTask *reply, gpointer data);
void mesh_pack_set_prompt (MeshInstanceTask *task, MeshPackPromptFunc callback, gpointer data, GDestroyNotify destroy);
void mesh_pack_inherit_prompt (MeshInstanceTask *child, MeshInstanceTask *parent);
gboolean mesh_pack_has_prompt (MeshInstanceTask *task);
gboolean mesh_pack_prompt (MeshInstanceTask *task, const MeshPackPrompt *prompt, GCancellable *cancel, GError **error);
void mesh_pack_set_progress_task (MeshInstanceTask *task, MeshTask *owner);
void mesh_pack_report_progress (MeshInstanceTask *task, const gchar *status, const gchar *details, gint64 current, gint64 total);
void mesh_pack_report_files (MeshInstanceTask *task, const gchar *status, guint completed, guint total);
gboolean mesh_pack_write_profile (MeshInstanceTask *task, GHashTable *components, GError **error);
gboolean mesh_pack_record_source (MeshInstanceTask *task, const gchar *provider, const gchar *id, const gchar *name, const gchar *version, const gchar *version_label, const gchar *uri, GError **error);
gboolean mesh_pack_record_contents (MeshInstanceTask *task, GError **error);
gboolean mesh_pack_collect_shipped_mods (const gchar *game, GPtrArray *untrusted, GError **error);
gboolean mesh_pack_download_file (const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, GCancellable *cancel, GError **error);
gboolean mesh_pack_download_tracked (MeshInstanceTask *task, const gchar *name, const gchar *uri, const gchar *const *mirrors, const gchar *destination, const MeshNetValidation *check, GCancellable *cancel, GError **error);
gboolean mesh_pack_download_archive (MeshInstanceTask *task, const gchar *uri, const gchar *destination, GCancellable *cancel, GError **error);
GBytes *mesh_pack_fetch_bytes (const gchar *uri, gboolean curseforge, GCancellable *cancel, GError **error);

typedef struct
{
  const gchar *instance_root;
  const gchar *game_root;
  const gchar *output;
  const gchar *name;
  const gchar *version;
  const gchar *description;
  const gchar *author;
  gboolean disabled_optional;
  gboolean offline; /* Use recorded origins without querying the provider. */
  guint recommended_memory;
  MeshPathFilter exclude;
  gpointer filter_data;
  GDestroyNotify filter_destroy;
} MeshPackExportOptions;

typedef gboolean (*MeshPackExporter) (const MeshPackExportOptions *options, GCancellable *cancel, GError **error);
gchar *mesh_pack_export_filename (const gchar *path, gboolean modrinth);
MeshTask *mesh_pack_export_task_new (const MeshPackExportOptions *options, MeshPackExporter exporter);
GHashTable *mesh_pack_export_components (const gchar *root, GError **error);
gboolean mesh_pack_hash_file (const gchar *path, GCancellable *cancel, gchar **sha1, gchar **sha512, guint64 *size, GError **error);
gboolean mesh_pack_write_export (const MeshPackExportOptions *options, GPtrArray *paths, GHashTable *downloaded, const gchar *manifest_name, GBytes *manifest, GBytes *modlist, GCancellable *cancel, GError **error);
GBytes *mesh_pack_post_json (const gchar *uri, gboolean curseforge, GBytes *body, GCancellable *cancel, GError **error);
G_END_DECLS
