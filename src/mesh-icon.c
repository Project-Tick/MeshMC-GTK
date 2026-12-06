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

#include "mesh-icon.h"

struct _MeshIcon
{
  GObject parent;
  gchar *key;
  gchar *name;
  gchar *path;
  gchar *fingerprint;
  gchar *theme_key;
  GdkPaintable *builtin;
  GdkPaintable *custom;
};

G_DEFINE_TYPE (MeshIcon, mesh_icon, G_TYPE_OBJECT)

static void
mesh_icon_finalize (GObject *object)
{
  MeshIcon *icon = MESH_ICON (object);
  g_free (icon->key);
  g_free (icon->name);
  g_free (icon->path);
  g_free (icon->fingerprint);
  g_free (icon->theme_key);
  g_clear_object (&icon->builtin);
  g_clear_object (&icon->custom);
  G_OBJECT_CLASS (mesh_icon_parent_class)->finalize (object);
}

static void
mesh_icon_class_init (MeshIconClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = mesh_icon_finalize;
}

static void
mesh_icon_init (MeshIcon *icon)
{
  (void) icon;
}

MeshIcon *
mesh_icon_new (const gchar *key, const gchar *name, GdkPaintable *builtin, const gchar *theme_key, GdkPaintable *custom, const gchar *path, const gchar *fingerprint)
{
  MeshIcon *icon = g_object_new (MESH_TYPE_ICON, NULL);
  icon->key = g_strdup (key);
  icon->name = g_strdup (name && *name ? name : key);
  icon->path = g_strdup (path);
  icon->fingerprint = g_strdup (fingerprint);
  icon->theme_key = g_strdup (theme_key);
  icon->builtin = builtin ? g_object_ref (builtin) : NULL;
  icon->custom = custom ? g_object_ref (custom) : NULL;
  return icon;
}

const gchar *
mesh_icon_key (MeshIcon *icon)
{
  return icon->key;
}
const gchar *
mesh_icon_name (MeshIcon *icon)
{
  return icon->name;
}
const gchar *
mesh_icon_path (MeshIcon *icon)
{
  return icon->path;
}
const gchar *
mesh_icon_fingerprint (MeshIcon *icon)
{
  return icon->fingerprint;
}
gboolean
mesh_icon_is_builtin (MeshIcon *icon)
{
  return icon->custom == NULL;
}

GdkPaintable *
mesh_icon_paintable (MeshIcon *icon, GtkIconTheme *theme, gint size, gint scale)
{
  if (icon->custom)
    return g_object_ref (icon->custom);
  if (icon->builtin)
    return g_object_ref (icon->builtin);
  if (theme && icon->theme_key && gtk_icon_theme_has_icon (theme, icon->theme_key))
    return GDK_PAINTABLE (gtk_icon_theme_lookup_icon (theme, icon->theme_key, NULL, MAX (1, size), MAX (1, scale),
                                                      GTK_TEXT_DIR_NONE, GTK_ICON_LOOKUP_NONE));
  return NULL;
}
