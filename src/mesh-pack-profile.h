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

#include "mesh-component.h"
#include "mesh-profile-utils.h"
#include "mesh-settings-object.h"
#include "mesh-task.h"

gboolean mesh_pack_profile_check_loaders (GPtrArray *components, GError **error);

G_BEGIN_DECLS

#define MESH_TYPE_PACK_PROFILE (mesh_pack_profile_get_type ())
G_DECLARE_FINAL_TYPE (MeshPackProfile, mesh_pack_profile, MESH, PACK_PROFILE, GObject)

MeshPackProfile *mesh_pack_profile_new (const gchar *root, MeshMetaIndex *metadata, MeshSettings *legacy_settings);
GListModel *mesh_pack_profile_model (MeshPackProfile *profile);
/* Returns an owned component. */
MeshComponent *mesh_pack_profile_lookup (MeshPackProfile *profile, const gchar *uid);
gboolean mesh_pack_profile_can_install_loader (MeshPackProfile *profile, const gchar *uid);
gchar *mesh_pack_profile_patch_path (MeshPackProfile *profile, const gchar *uid);
gboolean mesh_pack_profile_reload (MeshPackProfile *profile, GError **error);
gboolean mesh_pack_profile_save (MeshPackProfile *profile, GError **error);
MeshTask *mesh_pack_profile_create_update (MeshPackProfile *profile, MeshNetMode mode, gboolean resolve);
MeshLaunchProfile *mesh_pack_profile_build_launch (MeshPackProfile *profile, MeshOpSys system, GError **error);

gboolean mesh_pack_profile_set_version (MeshPackProfile *profile, const gchar *uid, const gchar *version, gboolean important, GError **error);
gboolean mesh_pack_profile_set_enabled (MeshPackProfile *profile, const gchar *uid, gboolean enabled, GError **error);
gboolean mesh_pack_profile_move (MeshPackProfile *profile, guint from, guint to, GError **error);
gboolean mesh_pack_profile_remove (MeshPackProfile *profile, const gchar *uid, GError **error);
gboolean mesh_pack_profile_customize (MeshPackProfile *profile, const gchar *uid, GError **error);
gboolean mesh_pack_profile_revert (MeshPackProfile *profile, const gchar *uid, GError **error);
gboolean mesh_pack_profile_install_empty (MeshPackProfile *profile, const gchar *uid, const gchar *name, GError **error);
gboolean mesh_pack_profile_install_jar (MeshPackProfile *profile, const gchar *source, const gchar *local_directory, gboolean replace_main_jar, GError **error);
gboolean mesh_pack_profile_attach_local_patch (MeshPackProfile *profile, MeshComponent *component, GError **error);
MeshMetaIndex *mesh_pack_profile_metadata (MeshPackProfile *profile);
GPtrArray *mesh_pack_profile_snapshot (MeshPackProfile *profile, guint64 *revision);
gboolean mesh_pack_profile_commit (MeshPackProfile *profile, GPtrArray *components, guint64 revision, gboolean persist, GError **error);

G_END_DECLS
