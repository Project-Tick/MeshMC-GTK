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

#include "mesh-i18n.h"
#include "mesh-instance-view-api.h"

typedef struct
{
  MeshInstanceList *instances;
  gchar *name;
  GtkExpander *expander;
  GtkFlowBox *grid;
  gboolean updating;
} VisualGroup;

static VisualGroup *
group_widgets (GtkWidget *group)
{
  return g_object_get_data (G_OBJECT (group), "mesh-visual-group");
}

static void
free_group (gpointer data)
{
  VisualGroup *group = data;
  g_object_unref (group->instances);
  g_free (group->name);
  g_free (group);
}

static void
expanded (GtkExpander *expander, GParamSpec *property, GtkWidget *widget)
{
  (void) property;
  VisualGroup *group = group_widgets (widget);
  if (group->updating)
    return;
  gboolean collapsed = !gtk_expander_get_expanded (expander);
  g_autoptr (GError) error = NULL;
  if (!mesh_instance_list_set_group_collapsed (group->instances, group->name, collapsed, &error))
    {
      mesh_visual_group_set_collapsed (widget, !collapsed);
      g_warning ("Could not save group state: %s", error->message);
    }
}

static gboolean
instance_dropped (GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, GtkWidget *widget)
{
  (void) target;
  (void) x;
  (void) y;
  VisualGroup *group = group_widgets (widget);
  MeshInstance *instance = g_value_get_object (value);
  if (!instance)
    return FALSE;
  const gchar *id = mesh_instance_id (instance);
  const gchar *current = mesh_instance_list_group (group->instances, id);
  if (g_strcmp0 (current ? current : "", group->name) == 0)
    return TRUE;
  g_autoptr (GError) error = NULL;
  if (mesh_instance_list_set_group (group->instances, id, group->name, &error))
    return TRUE;
  g_warning ("Could not move instance: %s", error->message);
  return FALSE;
}

GtkWidget *
mesh_visual_group_new (MeshInstanceList *instances, const gchar *name)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  VisualGroup *group = g_new0 (VisualGroup, 1);
  group->instances = g_object_ref (instances);
  group->name = g_strdup (name ? name : "");
  group->grid = GTK_FLOW_BOX (gtk_flow_box_new ());
  gtk_flow_box_set_selection_mode (group->grid, GTK_SELECTION_SINGLE);
  gtk_flow_box_set_activate_on_single_click (group->grid, FALSE);
  gtk_flow_box_set_homogeneous (group->grid, TRUE);
  gtk_flow_box_set_min_children_per_line (group->grid, 1);
  gtk_flow_box_set_max_children_per_line (group->grid, 256);
  gtk_flow_box_set_column_spacing (group->grid, 5);
  gtk_flow_box_set_row_spacing (group->grid, 5);
  gtk_widget_set_halign (GTK_WIDGET (group->grid), GTK_ALIGN_FILL);
  if (*group->name)
    {
      group->expander = GTK_EXPANDER (gtk_expander_new (group->name));
      gtk_expander_set_child (group->expander, GTK_WIDGET (group->grid));
      gtk_box_append (GTK_BOX (box), GTK_WIDGET (group->expander));
      g_signal_connect_object (group->expander, "notify::expanded", G_CALLBACK (expanded), box, 0);
    }
  else
    gtk_box_append (GTK_BOX (box), GTK_WIDGET (group->grid));
  gtk_accessible_update_property (GTK_ACCESSIBLE (group->grid), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  *group->name ? group->name : _ ("Instances"), -1);
  g_object_set_data_full (G_OBJECT (box), "mesh-visual-group", group, free_group);
  mesh_visual_group_set_collapsed (box, mesh_instance_list_is_group_collapsed (instances, group->name));

  GtkDropTarget *drop = gtk_drop_target_new (MESH_TYPE_INSTANCE, GDK_ACTION_MOVE);
  g_signal_connect_object (drop, "drop", G_CALLBACK (instance_dropped), box, 0);
  gtk_widget_add_controller (box, GTK_EVENT_CONTROLLER (drop));
  return box;
}

GtkFlowBox *
mesh_visual_group_grid (GtkWidget *group)
{
  return group_widgets (group)->grid;
}

const gchar *
mesh_visual_group_name (GtkWidget *group)
{
  return group_widgets (group)->name;
}

void
mesh_visual_group_set_collapsed (GtkWidget *widget, gboolean collapsed)
{
  VisualGroup *group = group_widgets (widget);
  if (group->expander)
    {
      group->updating = TRUE;
      gtk_expander_set_expanded (group->expander, !collapsed);
      group->updating = FALSE;
    }
}
