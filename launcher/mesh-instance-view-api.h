#pragma once

#include <gtk/gtk.h>

#include "mesh-instance-list.h"
#include "mesh-icon-list.h"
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
void mesh_instance_view_set_sort (GtkWidget *widget, gboolean last_launch);
void mesh_instance_view_set_background (GtkWidget *widget, GdkPaintable *picture, GtkAlign horizontal, GtkAlign vertical, gint margin);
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
