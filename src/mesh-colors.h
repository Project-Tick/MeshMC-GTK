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

#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  gdouble red, green, blue, alpha;
} MeshColor;

typedef struct
{
  MeshColor light3, light2, light1, color, dark1, dark2, dark3;
} MeshAccent;

gdouble mesh_color_luminance (MeshColor color);
gdouble mesh_color_contrast_ratio (MeshColor a, MeshColor b);
gboolean mesh_color_is_dark (MeshColor color);
MeshColor mesh_color_mix (MeshColor a, MeshColor b, gdouble amount);
MeshColor mesh_color_in_hue_of (MeshColor background, gdouble lightness);
MeshColor mesh_color_disabled (MeshColor color, MeshColor background, gdouble amount);
MeshColor mesh_color_readable (MeshColor color, MeshColor background, gdouble min_contrast);
MeshAccent mesh_accent_from_color (MeshColor color);

G_END_DECLS
