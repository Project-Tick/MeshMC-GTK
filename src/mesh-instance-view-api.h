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

#include <gtk/gtk.h>

#include "mesh-icon-list.h"
#include "mesh-instance-list.h"
#include "mesh-theme.h"

G_BEGIN_DECLS

typedef struct
{
  void (*selected) (GtkWidget *, MeshInstance *, gpointer);
  void (*activated) (GtkWidget *, MeshInstance *, gpointer);
  void (*menu) (GtkWidget *, MeshInstance *, const gchar *, GtkWidget *, const GdkRectangle *, gpointer);
  void (*files_dropped) (GtkWidget *, GSList *, gpointer);
  void (*zoom) (GtkWidget *, gint, gpointer);
  gpointer data;
} MeshInstanceViewCallbacks;

GtkWidget *mesh_instance_view_new (MeshInstanceList *instances, MeshIconList *icons, MeshThemeManager *themes);
void mesh_instance_view_set_callbacks (GtkWidget *widget, const MeshInstanceViewCallbacks *callbacks);
gboolean mesh_instance_view_select (GtkWidget *widget, const gchar *id);
MeshInstance *mesh_instance_view_selected (GtkWidget *widget);
void mesh_instance_view_rename_selected (GtkWidget *widget);
void mesh_instance_view_set_icon_size (GtkWidget *widget, gint size);
void mesh_instance_view_set_search (GtkWidget *widget, const gchar *text);
void mesh_instance_view_set_sort (GtkWidget *widget, gboolean last_launch);
void mesh_instance_view_set_progress (GtkWidget *widget, const gchar *id, gint64 current, gint64 total);

/* Owned list of instances in display order. */
GPtrArray *mesh_instance_proxy_model_sorted (MeshInstanceList *list, gboolean last_launch);

GtkWidget *mesh_instance_delegate_new (MeshInstance *instance, MeshIconList *icons, MeshThemeManager *themes, gint size);
void mesh_instance_delegate_set_size (GtkWidget *widget, gint size);
MeshInstance *mesh_instance_delegate_instance (GtkWidget *card);
void mesh_instance_delegate_rename (GtkWidget *card);
void mesh_instance_delegate_set_progress (GtkWidget *card, gint64 current, gint64 total);

GtkWidget *mesh_visual_group_new (MeshInstanceList *instances, const gchar *name);
GtkFlowBox *mesh_visual_group_grid (GtkWidget *group);
const gchar *mesh_visual_group_name (GtkWidget *group);
void mesh_visual_group_set_collapsed (GtkWidget *group, gboolean collapsed);

G_END_DECLS
