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

#include "mesh-gradle-specifier.h"
#include "mesh-json-format.h"

struct _MeshGradleSpecifier
{
  gchar *value;
  gchar **group;
  gchar **parts;
  gchar **extension;
  gboolean valid;
};

MeshGradleSpecifier *
mesh_gradle_specifier_new (const gchar *value)
{
  MeshGradleSpecifier *spec = g_new0 (MeshGradleSpecifier, 1);
  spec->value = g_strdup (value ? value : "");
  spec->extension = g_strsplit (spec->value, "@", 2);
  if (!spec->extension[0] || (spec->extension[1] && !mesh_meta_valid_segment (spec->extension[1])))
    return spec;
  spec->parts = g_strsplit (spec->extension[0], ":", -1);
  guint length = g_strv_length (spec->parts);
  if (length < 3 || length > 4)
    return spec;
  for (guint i = 0; i < length; ++i)
    if (!mesh_meta_valid_segment (spec->parts[i]))
      return spec;
  spec->group = g_strsplit (spec->parts[0], ".", -1);
  for (guint i = 0; spec->group[i]; ++i)
    if (!mesh_meta_valid_segment (spec->group[i]))
      return spec;
  if (spec->extension[1] && strchr (spec->extension[1], '@'))
    return spec;
  spec->valid = TRUE;
  return spec;
}

void
mesh_gradle_specifier_free (MeshGradleSpecifier *spec)
{
  g_strfreev (spec->extension);
  g_strfreev (spec->parts);
  g_strfreev (spec->group);
  g_free (spec->value);
  g_free (spec);
}

gboolean
mesh_gradle_specifier_valid (const MeshGradleSpecifier *spec)
{
  return spec->valid;
}

const gchar *
mesh_gradle_specifier_artifact (const MeshGradleSpecifier *spec)
{
  return spec->valid ? spec->parts[1] : NULL;
}

const gchar *
mesh_gradle_specifier_version (const MeshGradleSpecifier *spec)
{
  return spec->valid ? spec->parts[2] : NULL;
}

const gchar *
mesh_gradle_specifier_classifier (const MeshGradleSpecifier *spec)
{
  return spec->valid ? spec->parts[3] : NULL;
}

gchar *
mesh_gradle_specifier_prefix (const MeshGradleSpecifier *spec)
{
  return spec->valid ? g_strjoin (":", spec->parts[0], spec->parts[1], NULL) : NULL;
}

gchar *
mesh_gradle_specifier_serialize (const MeshGradleSpecifier *spec)
{
  return g_strdup (spec->value);
}

gchar *
mesh_gradle_specifier_path (const MeshGradleSpecifier *spec, const gchar *classifier_override, const gchar *filename_override)
{
  if (!spec->valid || (filename_override && *filename_override && !mesh_meta_valid_segment (filename_override)) ||
      (classifier_override && *classifier_override && !mesh_meta_valid_segment (classifier_override)))
    return NULL;
  const gchar *classifier = classifier_override ? classifier_override : spec->parts[3];
  const gchar *extension = spec->extension[1] ? spec->extension[1] : "jar";
  g_autofree gchar *group_path = g_strjoinv ("/", spec->group);
  g_autofree gchar *filename = NULL;
  if (!filename_override || !*filename_override)
    {
      filename = g_strdup_printf ("%s-%s%s%s.%s", spec->parts[1], spec->parts[2],
                                  classifier && *classifier ? "-" : "", classifier ? classifier : "", extension);
      filename_override = filename;
    }
  return mesh_meta_valid_segment (filename_override) ? g_strjoin ("/", group_path, spec->parts[1], spec->parts[2], filename_override, NULL) : NULL;
}

gboolean
mesh_gradle_specifier_match_name (const MeshGradleSpecifier *left, const MeshGradleSpecifier *right)
{
  return left->valid && right->valid && g_str_equal (left->parts[0], right->parts[0]) &&
         g_str_equal (left->parts[1], right->parts[1]) && g_strcmp0 (left->parts[3], right->parts[3]) == 0;
}
