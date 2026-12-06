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

#include "mesh-settings-page.h"

static gboolean
apply (GtkWidget *widget, GError **error)
{
  MeshSettings *settings = page_settings (widget);
  return write_setting (settings, "PreLaunchCommand", g_variant_new_string (mesh_custom_commands_prelaunch (widget)), error) && write_setting (settings, "WrapperCommand", g_variant_new_string (mesh_custom_commands_wrapper (widget)), error) && write_setting (settings, "PostExitCommand", g_variant_new_string (mesh_custom_commands_postexit (widget)), error);
}

MeshPageSpec
mesh_custom_commands_page_new (MeshSettings *settings)
{
  g_autofree gchar *pre = setting_string (settings, "PreLaunchCommand");
  g_autofree gchar *wrapper = setting_string (settings, "WrapperCommand");
  g_autofree gchar *post = setting_string (settings, "PostExitCommand");
  GtkWidget *widget = mesh_custom_commands_new (FALSE, TRUE, pre, wrapper, post);
  page_set_settings (widget, settings);
  return (MeshPageSpec){
    .id = "custom-commands",
    .title = C_ ("CustomCommandsPage|", "Custom Commands"),
    .help = "Custom-commands",
    .content = widget,
    .apply = apply,
  };
}
