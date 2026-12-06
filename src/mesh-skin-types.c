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

#include "mesh-skin-types.h"
#include "mesh-skin-utils.h"
#include "mesh-texture-mappings.h"

typedef struct
{
  GBytes *bytes;
  GdkPixbuf *pixels;
  gchar *id;
  GdkTexture *preview[2];
} Skin;

struct _MeshSkinEntry
{
  GObject parent;
  gchar *name;
  gchar *path;
  Skin variants[2];
};

G_DEFINE_TYPE (MeshSkinEntry, mesh_skin_entry, G_TYPE_OBJECT)

static void
finalize (GObject *object)
{
  MeshSkinEntry *entry = MESH_SKIN_ENTRY (object);
  for (guint i = 0; i < G_N_ELEMENTS (entry->variants); ++i)
    {
      Skin *data = &entry->variants[i];
      g_clear_pointer (&data->bytes, g_bytes_unref);
      g_clear_object (&data->pixels);
      g_free (data->id);
      for (guint j = 0; j < G_N_ELEMENTS (data->preview); ++j)
        g_clear_object (&data->preview[j]);
    }
  g_free (entry->name);
  g_free (entry->path);
  G_OBJECT_CLASS (mesh_skin_entry_parent_class)->finalize (object);
}
static void
mesh_skin_entry_class_init (MeshSkinEntryClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}
static void
mesh_skin_entry_init (MeshSkinEntry *entry)
{
  (void) entry;
}

static gboolean
initialize (Skin *skin, GBytes *bytes, GError **error)
{
  skin->pixels = mesh_skin_decode (bytes, error);
  if (!skin->pixels)
    return FALSE;
  skin->bytes = g_bytes_ref (bytes);
  skin->id = mesh_skin_hash (skin->pixels);
  return TRUE;
}

MeshSkinEntry *
mesh_skin_entry_from_bytes (const gchar *name, const gchar *path, GBytes *bytes, GError **error)
{
  g_autoptr (MeshSkinEntry) entry = g_object_new (MESH_TYPE_SKIN_ENTRY, NULL);
  if (!initialize (&entry->variants[MESH_SKIN_CLASSIC], bytes, error))
    return NULL;
  entry->name = g_strdup (name);
  entry->path = g_strdup (path);
  return g_steal_pointer (&entry);
}

MeshSkinEntry *
mesh_skin_entry_builtin (const gchar *name, GError **error)
{
  g_autoptr (MeshSkinEntry) entry = g_object_new (MESH_TYPE_SKIN_ENTRY, NULL);
  for (guint i = 0; i < G_N_ELEMENTS (entry->variants); ++i)
    {
      g_autofree gchar *filename = g_strconcat (name, i == MESH_SKIN_SLIM ? "_Slim.png" : "_Classic.png", NULL);
      g_autoptr (GBytes) bytes = mesh_skin_resource ("textures", filename, error);
      if (!bytes || !initialize (&entry->variants[i], bytes, error))
        return NULL;
    }
  entry->name = g_strdup (name);
  return g_steal_pointer (&entry);
}

const gchar *
mesh_skin_entry_name (MeshSkinEntry *entry)
{
  return entry->name;
}
const gchar *
mesh_skin_entry_path (MeshSkinEntry *entry)
{
  return entry->path;
}
gboolean
mesh_skin_entry_is_builtin (MeshSkinEntry *entry)
{
  return !entry->path;
}
static Skin *
variant (MeshSkinEntry *entry, MeshSkinModel model)
{
  return &entry->variants[model == MESH_SKIN_SLIM && entry->variants[MESH_SKIN_SLIM].pixels ? MESH_SKIN_SLIM : MESH_SKIN_CLASSIC];
}
GdkPixbuf *
mesh_skin_entry_texture (MeshSkinEntry *entry, MeshSkinModel model)
{
  return variant (entry, model)->pixels;
}
GBytes *
mesh_skin_entry_data (MeshSkinEntry *entry, MeshSkinModel model)
{
  return variant (entry, model)->bytes;
}
const gchar *
mesh_skin_entry_id (MeshSkinEntry *entry, MeshSkinModel model)
{
  return variant (entry, model)->id;
}

static void
paint (GdkPixbuf *dest, GdkPixbuf *source, const MeshSkinMapping *part, gint x, gint y, gboolean back)
{
  const MeshSkinRectangle *rect = back ? &part->back : &part->front;
  g_autoptr (GdkPixbuf) piece = gdk_pixbuf_new_subpixbuf (source, rect->x, rect->y, rect->width, rect->height);
  if (rect->flip_x)
    {
      GdkPixbuf *flipped = gdk_pixbuf_flip (piece, TRUE);
      g_object_unref (piece);
      piece = flipped;
    }
  if (rect->flip_y)
    {
      GdkPixbuf *flipped = gdk_pixbuf_flip (piece, FALSE);
      g_object_unref (piece);
      piece = flipped;
    }
  if (!part->transparent)
    {
      g_autoptr (GdkPixbuf) background = gdk_pixbuf_new_subpixbuf (dest, x, y, rect->width, rect->height);
      gdk_pixbuf_fill (background, 0x000000ff);
    }
  gdk_pixbuf_composite (piece, dest, x, y, rect->width, rect->height, x, y, 1, 1, GDK_INTERP_NEAREST, 255);
}

static GdkTexture *
preview (GdkPixbuf *image, gboolean slim)
{
  const gboolean modern = gdk_pixbuf_get_height (image) == 64;
  const MeshSkinMapping *left_arm = modern ? (slim ? &mesh_skin_left_arm_slim : &mesh_skin_left_arm_classic) : (slim ? &mesh_skin_left_arm_old_slim : &mesh_skin_left_arm_old_classic);
  const MeshSkinMapping *right_arm = modern ? (slim ? &mesh_skin_right_arm_slim : &mesh_skin_right_arm_classic) : (slim ? &mesh_skin_right_arm_old_slim : &mesh_skin_right_arm_old_classic);
  g_autoptr (GdkPixbuf) canvas = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 36, 36);
  gdk_pixbuf_fill (canvas, 0);
  for (guint back = 0; back < 2; ++back)
    {
      const gint x = back ? 24 : 4;
      const gint left = back ? (slim ? 21 : 20) : 12;
      const gint right = back ? 32 : (slim ? 1 : 0);
      paint (canvas, image, &mesh_skin_head, x, 2, back);
      paint (canvas, image, &mesh_skin_head_cover, x, 2, back);
      paint (canvas, image, &mesh_skin_torso, x, 10, back);
      paint (canvas, image, left_arm, left, 10, back);
      paint (canvas, image, right_arm, right, 10, back);
      paint (canvas, image, modern ? &mesh_skin_left_leg : &mesh_skin_left_leg_old, back ? x : x + 4, 22, back);
      paint (canvas, image, &mesh_skin_right_leg, back ? x + 4 : x, 22, back);
      if (modern)
        {
          paint (canvas, image, &mesh_skin_torso_cover, x, 10, back);
          paint (canvas, image, slim ? &mesh_skin_left_arm_cover_slim : &mesh_skin_left_arm_cover_classic, left, 10, back);
          paint (canvas, image, slim ? &mesh_skin_right_arm_cover_slim : &mesh_skin_right_arm_cover_classic, right, 10, back);
          paint (canvas, image, &mesh_skin_left_leg_cover, back ? x : x + 4, 22, back);
          paint (canvas, image, &mesh_skin_right_leg_cover, back ? x + 4 : x, 22, back);
        }
    }
  g_autoptr (GdkPixbuf) scaled = gdk_pixbuf_scale_simple (canvas, 72, 72, GDK_INTERP_NEAREST);
  return gdk_texture_new_for_pixbuf (scaled);
}

GdkTexture *
mesh_skin_entry_preview (MeshSkinEntry *entry, MeshSkinModel model)
{
  Skin *skin = variant (entry, model);
  const gboolean slim = model == MESH_SKIN_SLIM;
  if (!skin->preview[slim])
    skin->preview[slim] = preview (skin->pixels, slim);
  return skin->preview[slim];
}
