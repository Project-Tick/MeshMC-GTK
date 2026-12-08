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

#include <adwaita.h>

#include "mesh-widgets.h"

typedef struct
{
  MeshVersionProxy *proxy;
  GtkColumnView *table;
  GtkSingleSelection *selection;
  GtkStack *stack;
  GtkWidget *scroller;
  AdwStatusPage *empty;
} VersionListWidgets;

typedef struct
{
  MeshVersionProxy *proxy;
  MeshVersionField field;
} VersionCell;

static VersionListWidgets *
list_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-version-list-view");
}

static void
list_widgets_free (gpointer data)
{
  VersionListWidgets *view = data;
  g_object_unref (view->proxy);
  g_free (view);
}

static void
cell_free (gpointer data)
{
  VersionCell *cell = data;
  g_object_unref (cell->proxy);
  g_free (cell);
}

static void
refresh_cell (MeshVersionProxy *proxy, GtkListItem *item)
{
  VersionCell *cell = g_object_get_data (G_OBJECT (item), "mesh-version-cell");
  MeshBaseVersion *version = gtk_list_item_get_item (item);
  if (!version)
    return;
  GtkWidget *box = gtk_list_item_get_child (item);
  GtkImage *icon = GTK_IMAGE (gtk_widget_get_first_child (box));
  GtkLabel *label = GTK_LABEL (gtk_widget_get_last_child (box));
  const guint position = gtk_list_item_get_position (item);
  g_autofree gchar *text = mesh_version_proxy_text (proxy, version, cell->field);
  gtk_label_set_text (label, text ? text : "");
  if (cell->field == MESH_VERSION_NAME)
    {
      const gchar *indicator = mesh_version_proxy_indicator (proxy, version, position);
      const gchar *name = !indicator ? NULL : g_str_equal (indicator, "star") ? "starred-symbolic"
                                                                              : "dialog-warning-symbolic";
      gtk_image_set_from_icon_name (icon, name);
      gtk_widget_set_visible (GTK_WIDGET (icon), name != NULL);
    }
  g_autofree gchar *tooltip = mesh_version_proxy_tooltip (proxy, version, position);
  gtk_widget_set_tooltip_text (box, tooltip);
}

static void
setup_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  VersionCell *column = data;
  VersionCell *cell = g_new (VersionCell, 1);
  *cell = (VersionCell){ g_object_ref (column->proxy), column->field };
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *icon = gtk_image_new ();
  gtk_widget_set_visible (icon, FALSE);
  GtkWidget *label = gtk_label_new (NULL);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (label), PANGO_WRAP_WORD_CHAR);
  gtk_box_append (GTK_BOX (box), icon);
  gtk_box_append (GTK_BOX (box), label);
  gtk_list_item_set_child (item, box);
  g_object_set_data_full (G_OBJECT (item), "mesh-version-cell", cell, cell_free);
  g_signal_connect_object (cell->proxy, "presentation-changed", G_CALLBACK (refresh_cell), item, 0);
}

static void
bind_cell (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  VersionCell *cell = data;
  refresh_cell (cell->proxy, item);
}

static void
rows_changed (GListModel *model, guint position, guint removed, guint added, GtkWidget *widget)
{
  (void) position;
  (void) removed;
  (void) added;
  VersionListWidgets *view = list_widgets (widget);
  gtk_stack_set_visible_child (view->stack, g_list_model_get_n_items (model) ? view->scroller : GTK_WIDGET (view->empty));
}

GtkWidget *
mesh_version_list_view_new (MeshVersionProxy *proxy)
{
  GtkWidget *widget = gtk_stack_new ();
  VersionListWidgets *view = g_new0 (VersionListWidgets, 1);
  view->proxy = g_object_ref (proxy);
  view->stack = GTK_STACK (widget);
  GListModel *model = mesh_version_proxy_model (proxy);
  view->selection = gtk_single_selection_new (NULL);
  gtk_single_selection_set_autoselect (view->selection, FALSE);
  gtk_single_selection_set_can_unselect (view->selection, TRUE);
  gtk_single_selection_set_model (view->selection, model);
  view->table = GTK_COLUMN_VIEW (gtk_column_view_new (GTK_SELECTION_MODEL (view->selection)));
  gtk_widget_add_css_class (GTK_WIDGET (view->table), "data-table");

  guint length;
  const MeshVersionField *columns = mesh_version_proxy_columns (proxy, &length);
  for (guint i = 0; i < length; ++i)
    {
      GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
      VersionCell *cell = g_new (VersionCell, 1);
      *cell = (VersionCell){ g_object_ref (proxy), columns[i] };
      g_object_set_data_full (G_OBJECT (factory), "mesh-version-cell", cell, cell_free);
      g_signal_connect (factory, "setup", G_CALLBACK (setup_cell), cell);
      g_signal_connect (factory, "bind", G_CALLBACK (bind_cell), cell);
      g_autoptr (GtkColumnViewColumn) column = gtk_column_view_column_new (mesh_version_proxy_title (columns[i]), factory);
      gtk_column_view_column_set_expand (column, i == 0);
      gtk_column_view_column_set_resizable (column, TRUE);
      gtk_column_view_append_column (view->table, column);
    }

  view->scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (view->scroller), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (view->scroller), GTK_WIDGET (view->table));
  view->empty = ADW_STATUS_PAGE (adw_status_page_new ());
  gtk_stack_add_child (view->stack, view->scroller);
  gtk_stack_add_child (view->stack, GTK_WIDGET (view->empty));
  g_object_set_data_full (G_OBJECT (widget), "mesh-version-list-view", view, list_widgets_free);
  g_signal_connect_object (model, "items-changed", G_CALLBACK (rows_changed), widget, 0);
  rows_changed (model, 0, 0, 0, widget);
  return widget;
}

void
mesh_version_list_view_set_empty_text (GtkWidget *widget, const gchar *text)
{
  adw_status_page_set_title (list_widgets (widget)->empty, text ? text : "");
}

GtkSingleSelection *
mesh_version_list_view_selection (GtkWidget *widget)
{
  return list_widgets (widget)->selection;
}

void
mesh_version_list_view_select (GtkWidget *widget, guint position)
{
  VersionListWidgets *view = list_widgets (widget);
  gtk_single_selection_set_selected (view->selection, position);
  if (gtk_single_selection_get_selected (view->selection) == position && position != GTK_INVALID_LIST_POSITION)
    gtk_column_view_scroll_to (view->table, position, NULL, GTK_LIST_SCROLL_NONE, NULL);
}

void
mesh_version_list_view_expand_column (GtkWidget *widget, guint index)
{
  GListModel *columns = gtk_column_view_get_columns (list_widgets (widget)->table);
  const guint length = g_list_model_get_n_items (columns);
  if (index >= length)
    return;
  for (guint i = 0; i < length; ++i)
    {
      g_autoptr (GtkColumnViewColumn) column = g_list_model_get_item (columns, i);
      gtk_column_view_column_set_expand (column, i == index);
    }
}
