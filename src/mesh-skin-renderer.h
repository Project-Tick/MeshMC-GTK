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
#include "mesh-skin-types.h"

typedef struct _MeshSkinRenderer MeshSkinRenderer;
MeshSkinRenderer *mesh_skin_renderer_new (GError **error);
void mesh_skin_renderer_free (MeshSkinRenderer *renderer);
void mesh_skin_renderer_set_textures (MeshSkinRenderer *renderer, GdkPixbuf *skin, GdkPixbuf *cape, MeshSkinModel model);
void mesh_skin_renderer_draw (MeshSkinRenderer *renderer, gint width, gint height, gint scale, gfloat spin, gfloat lift, gfloat distance, const GdkRGBA *background);
