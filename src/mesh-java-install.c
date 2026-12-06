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

#include "mesh-java-install.h"
#include "mesh-strings.h"

struct _MeshJavaInstall
{
  MeshBaseVersion parent;
  MeshJavaVersion version;
  gchar *architecture;
  gchar *path;
  gchar *vendor;
  gboolean recommended;
};

G_DEFINE_TYPE (MeshJavaInstall, mesh_java_install, MESH_TYPE_BASE_VERSION)

static gint
architecture_rank (const gchar *architecture)
{
  const gchar *const architectures[] = { "", "x86", "amd64", "aarch64" };
  for (guint i = 0; i < G_N_ELEMENTS (architectures); ++i)
    if (g_strcmp0 (architecture, architectures[i]) == 0)
      return i;
  return G_N_ELEMENTS (architectures);
}

static const gchar *
version_name (MeshBaseVersion *version)
{
  return MESH_JAVA_INSTALL (version)->version.text;
}

static const gchar *
version_type (MeshBaseVersion *version)
{
  return MESH_JAVA_INSTALL (version)->architecture;
}

gint
mesh_java_install_compare (MeshBaseVersion *left, MeshBaseVersion *right, gpointer data)
{
  (void) data;
  MeshJavaInstall *a = MESH_JAVA_INSTALL (left), *b = MESH_JAVA_INSTALL (right);
  gint result = architecture_rank (a->architecture) - architecture_rank (b->architecture);
  if (!result)
    result = mesh_java_version_compare (&a->version, &b->version);
  if (!result)
    result = mesh_strings_natural_compare (a->path, b->path, TRUE);
  return result;
}

static gint
compare (MeshBaseVersion *left, MeshBaseVersion *right)
{
  return mesh_java_install_compare (left, right, NULL);
}

static void
mesh_java_install_finalize (GObject *object)
{
  MeshJavaInstall *install = MESH_JAVA_INSTALL (object);
  mesh_java_version_clear (&install->version);
  g_free (install->architecture);
  g_free (install->path);
  g_free (install->vendor);
  G_OBJECT_CLASS (mesh_java_install_parent_class)->finalize (object);
}

static void
mesh_java_install_class_init (MeshJavaInstallClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_java_install_finalize;
  MeshBaseVersionClass *version = MESH_BASE_VERSION_CLASS (klass);
  version->descriptor = version_name;
  version->name = version_name;
  version->type_name = version_type;
  version->compare = compare;
}

static void
mesh_java_install_init (MeshJavaInstall *install)
{
  (void) install;
}

MeshJavaInstall *
mesh_java_install_new (const gchar *path, const gchar *version, const gchar *architecture, const gchar *vendor)
{
  MeshJavaInstall *install = g_object_new (MESH_TYPE_JAVA_INSTALL, NULL);
  install->version = mesh_java_version_parse (version ? version : "unknown");
  install->architecture = g_strdup (architecture ? architecture : "");
  install->path = g_strdup (path ? path : "");
  install->vendor = g_strdup (vendor ? vendor : "");
  return install;
}

const gchar *
mesh_java_install_path (MeshJavaInstall *install)
{
  return install->path;
}
const gchar *
mesh_java_install_vendor (MeshJavaInstall *install)
{
  return install->vendor;
}
const MeshJavaVersion *
mesh_java_install_version (MeshJavaInstall *install)
{
  return &install->version;
}

void
mesh_java_install_set_recommended (MeshJavaInstall *install, gboolean recommended)
{
  install->recommended = recommended;
}

GVariant *
mesh_java_install_read_field (MeshBaseVersion *version, MeshVersionField field, gpointer data)
{
  (void) data;
  MeshJavaInstall *install = MESH_JAVA_INSTALL (version);
  switch (field)
    {
    case MESH_VERSION_PATH:
      return g_variant_new_string (install->path);
    case MESH_VERSION_ARCHITECTURE:
      return g_variant_new_string (install->architecture);
    case MESH_VERSION_RECOMMENDED:
      return g_variant_new_boolean (install->recommended);
    default:
      return NULL;
    }
}
