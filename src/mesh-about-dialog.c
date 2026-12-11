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

#include "mesh-about-assets.h"
#include "mesh-config.h"
#include "mesh-dialogs.h"

static void
ensure_resources (GtkWidget *parent)
{
  static gsize initialized;
  if (g_once_init_enter (&initialized))
    {
      mesh_about_assets_register_resource ();
      g_once_init_leave (&initialized, 1);
    }
  GdkDisplay *display = parent ? gtk_widget_get_display (parent) : gdk_display_get_default ();
  if (display)
    {
      GtkIconTheme *icons = gtk_icon_theme_get_for_display (display);
      if (!g_object_get_data (G_OBJECT (icons), "mesh-about-icon-installed"))
        {
          gtk_icon_theme_add_resource_path (icons, "/org/gnome/gitlab/msduman/MeshMC/icons");
          g_object_set_data (G_OBJECT (icons), "mesh-about-icon-installed", GINT_TO_POINTER (1));
        }
    }
}

void
mesh_about_dialog_show (GtkWidget *parent)
{
  ensure_resources (parent);
  const char *developers[] = {
    "Mehmet Samet Duman <yongdohyun@projecttick.org>",
    NULL
  };

  AdwDialog *dialog = adw_about_dialog_new ();
  g_object_set (
      dialog,
      "application-name", "MeshMC",
      "application-icon", "org.gnome.gitlab.msduman.MeshMC",
      "developer-name", _ ("The Project Tick and MeshMC Contributors"),
      "developers", developers,
      "translator-credits", _ ("translator-credits"),
      "version", mesh_build_config.version,
      "copyright", "© 2025-2027 The Project Tick and MeshMC Contributors",
      "license-type", GTK_LICENSE_GPL_2_0,
      "website", "https://projecttick.org",
      "issue-url", "https://gitlab.gnome.org/msduman/MeshMC/-/work_items",
      NULL);
  adw_dialog_present (dialog, parent);
}
