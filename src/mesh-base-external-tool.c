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

#include "mesh-base-external-tool.h"

#include "mesh-i18n.h"
#include "mesh-jprofiler.h"
#include "mesh-jvisualvm.h"
#include "mesh-mcedit-tool.h"

void
mesh_external_tools_register_settings (MeshSettings *settings)
{
  mesh_jprofiler_register_settings (settings);
  mesh_jvisualvm_register_settings (settings);
  mesh_mcedit_register_settings (settings);
}

gchar *
mesh_external_tool_path (MeshSettings *settings, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : g_strdup ("");
}

gboolean
mesh_external_tool_check_directory (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, C_ ("ExternalTool", "Path is empty"));
      return FALSE;
    }
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY, C_ ("ExternalTool", "Path does not exist"));
  return FALSE;
}
