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

#define MESH_TYPE_SKIN_WIDGET (mesh_skin_widget_get_type ())
G_DECLARE_FINAL_TYPE (MeshSkinWidget, mesh_skin_widget, MESH, SKIN_WIDGET, GtkGLArea)

GtkWidget *mesh_skin_widget_new (void);
void mesh_skin_widget_set_all (MeshSkinWidget *widget, MeshSkinModel model, GdkPixbuf *skin, GdkPixbuf *cape);
void mesh_skin_widget_set_skin (MeshSkinWidget *widget, GdkPixbuf *skin);
void mesh_skin_widget_set_cape (MeshSkinWidget *widget, GdkPixbuf *cape);
void mesh_skin_widget_set_model (MeshSkinWidget *widget, MeshSkinModel model);
void mesh_skin_widget_set_background (MeshSkinWidget *widget, const GdkRGBA *background);
