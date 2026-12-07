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

#include "mesh-direct-java-launch.h"
#include "mesh-settings-page.h"

static const gchar *const bool_keys[] = {
  "LaunchMaximized",
  "UseNativeGLFW",
  "UseNativeOpenAL",
  "ShowGameTime",
  "ShowGlobalGameTime",
  "RecordGameTime",
  "ShowGameTimeHours",
};
static const gchar *const int_keys[] = { "MinecraftWinWidth", "MinecraftWinHeight" };
static const gchar *const bool_labels[] = {
  NC_ ("MinecraftPage|", "Start Minecraft maximized?"),
  NC_ ("MinecraftPage|", "Use system installation of GLFW"),
  NC_ ("MinecraftPage|", "Use system installation of OpenAL"),
  NC_ ("MinecraftPage|", "Show time spent playing instances"),
  NC_ ("MinecraftPage|", "Show time spent playing across all instances"),
  NC_ ("MinecraftPage|", "Record time spent playing instances"),
  NC_ ("MinecraftPage|", "Show time spent playing in hours only"),
};

static const gchar *const launch_policy_labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT] = {
  [MESH_MINECRAFT_LAUNCH_AUTO] = NC_ ("MinecraftLaunchMethod|", "Automatic"),
  [MESH_MINECRAFT_LAUNCH_LAUNCHER_PART] = NC_ ("MinecraftLaunchMethod|", "Launcher part"),
  [MESH_MINECRAFT_LAUNCH_DIRECT] = NC_ ("MinecraftLaunchMethod|", "Direct Java"),
};

typedef struct
{
  GtkWidget *switches[G_N_ELEMENTS (bool_keys)];
  GtkWidget *sizes[G_N_ELEMENTS (int_keys)];
  GtkWidget *launch_method;
} MinecraftPage;

static gboolean
apply (GtkWidget *page, GError **error)
{
  MinecraftPage *view = g_object_get_data (G_OBJECT (page), "mesh-minecraft-page");
  MeshSettings *settings = page_settings (page);
  for (guint i = 0; i < G_N_ELEMENTS (bool_keys); ++i)
    if (!write_setting (settings, bool_keys[i],
                        g_variant_new_boolean (adw_switch_row_get_active (ADW_SWITCH_ROW (view->switches[i]))), error))
      return FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (int_keys); ++i)
    if (!write_setting (settings, int_keys[i],
                        g_variant_new_int32 ((gint) adw_spin_row_get_value (ADW_SPIN_ROW (view->sizes[i]))), error))
      return FALSE;
  return write_setting (settings, "MCLaunchMethod",
                        g_variant_new_string (mesh_minecraft_launch_policy_value (
                            (MeshMinecraftLaunchPolicy) adw_combo_row_get_selected (ADW_COMBO_ROW (view->launch_method)))),
                        error);
}

MeshPageSpec
mesh_minecraft_page_new (MeshSettings *settings)
{
  GtkWidget *page = adw_preferences_page_new ();
  page_set_settings (page, settings);
  MinecraftPage *view = g_new0 (MinecraftPage, 1);
  g_object_set_data_full (G_OBJECT (page), "mesh-minecraft-page", view, g_free);
  AdwPreferencesGroup *window = page_group (page, C_ ("MinecraftPage|", "Window Size"));
  AdwPreferencesGroup *native = page_group (page, C_ ("MinecraftPage|", "Native library workarounds"));
  AdwPreferencesGroup *time = page_group (page, C_ ("MinecraftPage|", "Game time"));
  AdwPreferencesGroup *launch = page_group (page, C_ ("MinecraftPage|", "Game launch"));
  adw_preferences_group_set_description (launch, C_ ("MinecraftPage|", "Automatic picks Direct Java for current instances and the launcher part for applet-era instances and profiler launches."));
  const gchar *labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT + 1];
  for (guint policy = 0; policy < MESH_MINECRAFT_LAUNCH_POLICY_COUNT; ++policy)
    labels[policy] = g_dpgettext2 (GETTEXT_PACKAGE, "MinecraftLaunchMethod|", launch_policy_labels[policy]);
  labels[MESH_MINECRAFT_LAUNCH_POLICY_COUNT] = NULL;
  g_autofree gchar *configured = setting_string (settings, "MCLaunchMethod");
  view->launch_method = page_combo (launch, C_ ("MinecraftPage|", "Launch method"), labels,
                                    mesh_minecraft_launch_policy_parse (configured, MESH_MINECRAFT_LAUNCH_AUTO));
  for (guint i = 0; i < G_N_ELEMENTS (bool_keys); ++i)
    view->switches[i] = page_switch (i == 0 ? window : i < 3 ? native
                                                             : time,
                                     g_dpgettext2 (GETTEXT_PACKAGE, "MinecraftPage|", bool_labels[i]), setting_boolean (settings, bool_keys[i]));
  const gchar *size_labels[] = { C_ ("MinecraftPage|", "Window width"), C_ ("MinecraftPage|", "Window height") };
  for (guint i = 0; i < G_N_ELEMENTS (view->sizes); ++i)
    {
      gint size = mesh_minecraft_window_dimension (setting_integer (settings, int_keys[i]), i == 0);
      view->sizes[i] = page_spin (window, size_labels[i], MESH_GAME_WINDOW_MIN_SIZE, MESH_GAME_WINDOW_MAX_SIZE, size);
    }
  for (guint i = 0; i < G_N_ELEMENTS (view->sizes); ++i)
    g_object_bind_property (view->switches[0], "active", view->sizes[i], "sensitive",
                            G_BINDING_SYNC_CREATE | G_BINDING_INVERT_BOOLEAN);
  return (MeshPageSpec){
    .id = "minecraft-settings",
    .title = C_ ("MinecraftPage|", "Minecraft"),
    .help = "Minecraft-settings",
    .content = page,
    .apply = apply,
  };
}
