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

#include "mesh-base-version.h"

G_BEGIN_DECLS

#define MESH_TYPE_INSTALLER (mesh_installer_get_type ())
G_DECLARE_DERIVABLE_TYPE (MeshInstaller, mesh_installer, MESH, INSTALLER, GObject)

struct _MeshInstallerClass
{
  GObjectClass parent_class;
  const gchar *(*id) (MeshInstaller *installer);
  gboolean (*add) (MeshInstaller *installer, const gchar *root, GError **error);
  gboolean (*remove) (MeshInstaller *installer, const gchar *root, GError **error);
  void (*install_async) (MeshInstaller *installer, const gchar *root, MeshBaseVersion *version, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
  gboolean (*install_finish) (MeshInstaller *installer, GAsyncResult *result, GError **error);
};

gchar *mesh_installer_patches_directory (const gchar *root);
gchar *mesh_installer_path (MeshInstaller *installer, const gchar *root);
gboolean mesh_installer_is_applied (MeshInstaller *installer, const gchar *root);
gboolean mesh_installer_add (MeshInstaller *installer, const gchar *root, GError **error);
gboolean mesh_installer_remove (MeshInstaller *installer, const gchar *root, GError **error);
void mesh_installer_install_async (MeshInstaller *installer, const gchar *root, MeshBaseVersion *version, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data);
gboolean mesh_installer_install_finish (MeshInstaller *installer, GAsyncResult *result, GError **error);

G_END_DECLS
