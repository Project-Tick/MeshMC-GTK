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

#include "mesh-base-installer.h"
#include "mesh-file-system.h"

G_DEFINE_ABSTRACT_TYPE (MeshInstaller, mesh_installer, G_TYPE_OBJECT)

gchar *
mesh_installer_patches_directory (const gchar *root)
{
  return g_build_filename (root, "patches", NULL);
}

gchar *
mesh_installer_path (MeshInstaller *installer, const gchar *root)
{
  const gchar *id = MESH_INSTALLER_GET_CLASS (installer)->id (installer);
  g_autofree gchar *name = g_strconcat (id, ".json", NULL);
  g_autofree gchar *patches = mesh_installer_patches_directory (root);
  return g_build_filename (patches, name, NULL);
}

gboolean
mesh_installer_is_applied (MeshInstaller *installer, const gchar *root)
{
  g_autofree gchar *path = mesh_installer_path (installer, root);
  return g_file_test (path, G_FILE_TEST_EXISTS);
}

static gboolean
default_add (MeshInstaller *installer, const gchar *root, GError **error)
{
  g_autofree gchar *patches = mesh_installer_patches_directory (root);
  return mesh_fs_ensure_directory (patches, error) &&
         (!mesh_installer_is_applied (installer, root) || mesh_installer_remove (installer, root, error));
}

static gboolean
default_remove (MeshInstaller *installer, const gchar *root, GError **error)
{
  g_autofree gchar *path = mesh_installer_path (installer, root);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  return g_file_delete (file, NULL, error);
}

static void
mesh_installer_class_init (MeshInstallerClass *klass)
{
  klass->add = default_add;
  klass->remove = default_remove;
}

static void
mesh_installer_init (MeshInstaller *installer)
{
  (void) installer;
}

gboolean
mesh_installer_add (MeshInstaller *installer, const gchar *root, GError **error)
{
  return MESH_INSTALLER_GET_CLASS (installer)->add (installer, root, error);
}

gboolean
mesh_installer_remove (MeshInstaller *installer, const gchar *root, GError **error)
{
  return MESH_INSTALLER_GET_CLASS (installer)->remove (installer, root, error);
}

void
mesh_installer_install_async (MeshInstaller *installer, const gchar *root, MeshBaseVersion *version, GCancellable *cancellable, GAsyncReadyCallback callback, gpointer data)
{
  MESH_INSTALLER_GET_CLASS (installer)->install_async (installer, root, version, cancellable, callback, data);
}

gboolean
mesh_installer_install_finish (MeshInstaller *installer, GAsyncResult *result, GError **error)
{
  return MESH_INSTALLER_GET_CLASS (installer)->install_finish (installer, result, error);
}
