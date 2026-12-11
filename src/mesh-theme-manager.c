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

#include "mesh-desktop-integration.h"
#include "mesh-icon-utils.h"
#include "mesh-theme.h"

struct _MeshThemeManager
{
  GObject parent_instance;
  GtkIconTheme *desktop;
};

G_DEFINE_FINAL_TYPE (MeshThemeManager, mesh_theme_manager, G_TYPE_OBJECT)

static guint applied_signal;

static void
mesh_theme_manager_finalize (GObject *object)
{
  MeshThemeManager *self = MESH_THEME_MANAGER (object);
  g_clear_object (&self->desktop);
  G_OBJECT_CLASS (mesh_theme_manager_parent_class)->finalize (object);
}

static void
mesh_theme_manager_class_init (MeshThemeManagerClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_theme_manager_finalize;
  applied_signal = g_signal_new ("applied", G_TYPE_FROM_CLASS (klass), G_SIGNAL_RUN_LAST, 0,
                                 NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
mesh_theme_manager_init (MeshThemeManager *self)
{
  (void) self;
}

static void
icons_changed (GtkIconTheme *theme, MeshThemeManager *self)
{
  (void) theme;
  g_signal_emit (self, applied_signal, 0);
}

MeshThemeManager *
mesh_theme_manager_new (GdkDisplay *display)
{
  return mesh_theme_manager_new_for_icon_theme (display ? gtk_icon_theme_get_for_display (display) : NULL);
}

MeshThemeManager *
mesh_theme_manager_new_for_icon_theme (GtkIconTheme *theme)
{
  MeshThemeManager *self = g_object_new (MESH_TYPE_THEME_MANAGER, NULL);
  if (theme)
    {
      self->desktop = g_object_ref (theme);
      g_signal_connect_object (self->desktop, "changed", G_CALLBACK (icons_changed), self, 0);
    }
  return self;
}

static const gchar *
desktop_icon_name (const gchar *name)
{
  static const struct
  {
    const gchar *legacy, *symbolic;
  } icons[] = {
    { "about", "help-about-symbolic" },
    { "accounts", "system-users-symbolic" },
    { "bug", "dialog-warning-symbolic" },
    { "checkupdate", "software-update-available-symbolic" },
    { "copy", "edit-copy-symbolic" },
    { "coremods", "application-x-addon-symbolic" },
    { "custom-commands", "utilities-terminal-symbolic" },
    { "datapacks", "folder-documents-symbolic" },
    { "externaltools", "applications-utilities-symbolic" },
    { "help", "help-browser-symbolic" },
    { "instance-settings", "preferences-system-symbolic" },
    { "language", "preferences-desktop-locale-symbolic" },
    { "launcher", "preferences-system-symbolic" },
    { "loadermods", "application-x-addon-symbolic" },
    { "log", "text-x-generic-symbolic" },
    { "new", "list-add-symbolic" },
    { "notes", "document-edit-symbolic" },
    { "noaccount", "avatar-default-symbolic" },
    { "proxy", "network-server-symbolic" },
    { "refresh", "view-refresh-symbolic" },
    { "resourcepacks", "image-x-generic-symbolic" },
    { "screenshots", "camera-photo-symbolic" },
    { "settings", "preferences-system-symbolic" },
    { "shaderpacks", "applications-graphics-symbolic" },
    { "status-bad", "dialog-error-symbolic" },
    { "status-running", "media-playback-start-symbolic" },
    { "unknown_server", "network-server-symbolic" },
    { "viewfolder", "folder-open-symbolic" },
    { "worlds", "applications-games-symbolic" },
  };
  if (g_str_equal (name, "logo"))
    return mesh_desktop_application_id ();
  for (guint i = 0; i < G_N_ELEMENTS (icons); ++i)
    if (g_str_equal (name, icons[i].legacy))
      return icons[i].symbolic;
  return name;
}

static GFile *
application_icon (const gchar *name)
{
  mesh_icon_resources_ensure ();
  const gchar *const extensions[] = { ".svg", ".png" };
  for (guint i = 0; i < G_N_ELEMENTS (extensions); ++i)
    {
      g_autofree gchar *path = g_strconcat ("/org/gnome/gitlab/msduman/MeshMC/ui-icons/", name, extensions[i], NULL);
      if (g_resources_get_info (path, G_RESOURCE_LOOKUP_FLAGS_NONE, NULL, NULL, NULL))
        {
          g_autofree gchar *uri = g_strconcat ("resource://", path, NULL);
          return g_file_new_for_uri (uri);
        }
    }
  return NULL;
}

GdkPaintable *
mesh_theme_manager_lookup_icon (MeshThemeManager *self, const gchar *name, gint size, gint scale)
{
  if (!name)
    return NULL;
  g_autoptr (GFile) file = application_icon (name);
  if (file)
    return GDK_PAINTABLE (gtk_icon_paintable_new_for_file (file, size, scale));
  const gchar *desktop_name = desktop_icon_name (name);
  if (self && self->desktop && gtk_icon_theme_has_icon (self->desktop, desktop_name))
    return GDK_PAINTABLE (gtk_icon_theme_lookup_icon (self->desktop, desktop_name, NULL, size, scale, GTK_TEXT_DIR_NONE, 0));
  return NULL;
}

GIcon *
mesh_theme_manager_icon (MeshThemeManager *self, const gchar *name)
{
  g_autoptr (GFile) file = application_icon (name);
  if (file)
    return g_file_icon_new (file);
  const gchar *desktop_name = desktop_icon_name (name);
  if (self && self->desktop && gtk_icon_theme_has_icon (self->desktop, desktop_name))
    return g_themed_icon_new (desktop_name);
  return NULL;
}
