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
#include <adwaita.h>

typedef struct
{
  GtkFlowBox *grid;
  GtkFlowBoxChild *row;
  GtkWidget *card;
  gchar *name;
  gchar *group;
  gint64 last_launch;
} InstanceRow;

typedef struct
{
  MeshInstanceList *instances;
  MeshIconList *icons;
  MeshThemeManager *themes;
  GtkScrolledWindow *scroll;
  GtkBox *groups;
  GHashTable *rows;
  GHashTable *group_widgets;
  gchar *selected, *query;
  gint icon_size;
  gboolean last_launch;
  gboolean rebuilding;
  guint refresh_source;
  MeshInstanceViewCallbacks callbacks;
} InstanceView;

static InstanceView *
instance_view (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-instance-view");
}

static void
row_free (gpointer data)
{
  InstanceRow *row = data;
  g_free (row->group);
  g_free (row->name);
  g_free (row);
}

static void
instance_view_free (gpointer data)
{
  InstanceView *view = data;
  if (view->refresh_source)
    g_source_remove (view->refresh_source);
  g_clear_object (&view->icons);
  g_clear_object (&view->themes);
  g_object_unref (view->instances);
  g_hash_table_unref (view->rows);
  g_hash_table_unref (view->group_widgets);
  g_free (view->selected);
  g_free (view->query);
  g_free (view);
}

static void
selection_changed (GtkFlowBox *grid, GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  if (view->rebuilding)
    return;
  g_autoptr (GList) selected = gtk_flow_box_get_selected_children (grid);
  GtkFlowBoxChild *row = selected ? selected->data : NULL;
  GtkWidget *card = row ? gtk_flow_box_child_get_child (row) : NULL;
  MeshInstance *instance = card ? mesh_instance_delegate_instance (card) : NULL;
  if (!instance && view->selected)
    {
      InstanceRow *previous = g_hash_table_lookup (view->rows, view->selected);
      if (previous && previous->grid != grid)
        return;
    }
  if (!g_set_str (&view->selected, instance ? mesh_instance_id (instance) : NULL))
    return;
  view->rebuilding = TRUE;
  GHashTableIter iter;
  gpointer data;
  g_hash_table_iter_init (&iter, view->group_widgets);
  while (g_hash_table_iter_next (&iter, NULL, &data))
    {
      GtkFlowBox *other = mesh_visual_group_grid (data);
      if (other != grid)
        gtk_flow_box_unselect_all (other);
    }
  view->rebuilding = FALSE;
  if (view->callbacks.selected)
    view->callbacks.selected (widget, instance, view->callbacks.data);
}

static void
row_activated (GtkFlowBox *grid, GtkFlowBoxChild *row, GtkWidget *widget)
{
  (void) grid;
  InstanceView *view = instance_view (widget);
  if (view->callbacks.activated)
    view->callbacks.activated (widget, mesh_instance_delegate_instance (gtk_flow_box_child_get_child (row)), view->callbacks.data);
}

static GdkContentProvider *
drag_prepared (GtkDragSource *source, gdouble x, gdouble y, GtkWidget *card)
{
  (void) source;
  (void) x;
  (void) y;
  return gdk_content_provider_new_typed (MESH_TYPE_INSTANCE, mesh_instance_delegate_instance (card));
}

static GtkWidget *
add_group (GtkWidget *widget, const gchar *name)
{
  InstanceView *view = instance_view (widget);
  GtkWidget *group = mesh_visual_group_new (view->instances, name);
  gtk_box_append (view->groups, group);
  g_hash_table_insert (view->group_widgets, g_strdup (name), group);
  GtkFlowBox *grid = mesh_visual_group_grid (group);
  g_signal_connect_object (grid, "selected-children-changed", G_CALLBACK (selection_changed), widget, 0);
  g_signal_connect_object (grid, "child-activated", G_CALLBACK (row_activated), widget, 0);
  return group;
}

static void
add_instance (GtkWidget *widget, GtkWidget *group, MeshInstance *instance)
{
  InstanceView *view = instance_view (widget);
  GtkFlowBox *grid = mesh_visual_group_grid (group);
  GtkWidget *card = mesh_instance_delegate_new (instance, view->icons, view->themes, view->icon_size);
  GtkWidget *item = gtk_flow_box_child_new ();
  gtk_widget_set_halign (item, GTK_ALIGN_START);
  gtk_flow_box_child_set_child (GTK_FLOW_BOX_CHILD (item), card);
  gtk_flow_box_append (grid, item);
  GtkDragSource *source = gtk_drag_source_new ();
  gtk_drag_source_set_actions (source, GDK_ACTION_MOVE);
  g_signal_connect_object (source, "prepare", G_CALLBACK (drag_prepared), card, 0);
  gtk_widget_add_controller (item, GTK_EVENT_CONTROLLER (source));
  InstanceRow *row = g_new0 (InstanceRow, 1);
  row->grid = grid;
  row->row = GTK_FLOW_BOX_CHILD (item);
  row->card = card;
  row->name = mesh_instance_name (instance);
  row->group = g_strdup (mesh_visual_group_name (group));
  row->last_launch = mesh_instance_last_launch (instance);
  g_object_set_data (G_OBJECT (item), "mesh-instance-row", row);
  g_hash_table_insert (view->rows, g_strdup (mesh_instance_id (instance)), row);
}

static void
restore_scroll (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  InstanceRow *row = view->selected ? g_hash_table_lookup (view->rows, view->selected) : NULL;
  if (!row || !gtk_widget_get_mapped (GTK_WIDGET (row->row)))
    return;
  graphene_rect_t bounds;
  if (gtk_widget_compute_bounds (GTK_WIDGET (row->row), GTK_WIDGET (view->groups), &bounds))
    gtk_adjustment_clamp_page (gtk_scrolled_window_get_vadjustment (view->scroll),
                               bounds.origin.y, bounds.origin.y + bounds.size.height);
}

static gint
compare_groups (gconstpointer a, gconstpointer b)
{
  const gchar *left = *(const gchar *const *) a;
  const gchar *right = *(const gchar *const *) b;
  gint result = g_utf8_collate (left, right);
  return result ? result : g_strcmp0 (left, right);
}

static void
apply_filter (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  gboolean searching = view->query && *view->query;
  GHashTableIter groups;
  gpointer key, value;
  g_hash_table_iter_init (&groups, view->group_widgets);
  while (g_hash_table_iter_next (&groups, &key, &value))
    gtk_widget_set_visible (value, !searching);

  gboolean matched = FALSE;
  GHashTableIter rows;
  g_hash_table_iter_init (&rows, view->rows);
  while (g_hash_table_iter_next (&rows, NULL, &value))
    {
      InstanceRow *row = value;
      g_autofree gchar *name = searching ? g_utf8_casefold (row->name, -1) : NULL;
      gboolean visible = !searching || (name && g_strstr_len (name, -1, view->query));
      gtk_widget_set_visible (GTK_WIDGET (row->row), visible);
      if (visible)
        {
          gtk_widget_set_visible (g_hash_table_lookup (view->group_widgets, row->group), TRUE);
          matched = TRUE;
        }
    }
  g_hash_table_iter_init (&groups, view->group_widgets);
  while (g_hash_table_iter_next (&groups, &key, &value))
    mesh_visual_group_set_collapsed (value, !searching && mesh_instance_list_is_group_collapsed (view->instances, key));

  InstanceRow *selected = view->selected ? g_hash_table_lookup (view->rows, view->selected) : NULL;
  if (selected && !gtk_widget_get_visible (GTK_WIDGET (selected->row)))
    gtk_flow_box_unselect_all (selected->grid);
  gtk_widget_set_visible (g_object_get_data (G_OBJECT (widget), "search-placeholder"), searching && !matched);
}

static void
rebuild (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  g_autofree gchar *selection = g_strdup (view->selected);
  MeshInstance *prior = mesh_instance_view_selected (widget);
  g_autoptr (MeshInstance) previous = prior ? g_object_ref (prior) : NULL;
  g_autoptr (GPtrArray) ordered = mesh_instance_proxy_model_sorted (view->instances, view->last_launch);
  g_auto (GStrv) registered = mesh_instance_list_groups (view->instances);
  g_autoptr (GHashTable) found = g_hash_table_new (g_str_hash, g_str_equal);
  g_autoptr (GPtrArray) groups = g_ptr_array_new ();
  for (guint i = 0; registered[i]; ++i)
    if (g_hash_table_add (found, registered[i]))
      g_ptr_array_add (groups, registered[i]);
  for (guint i = 0; i < ordered->len; ++i)
    {
      MeshInstance *instance = ordered->pdata[i];
      const gchar *name = mesh_instance_list_group (view->instances, mesh_instance_id (instance));
      name = name ? name : "";
      if (g_hash_table_add (found, (gpointer) name))
        g_ptr_array_add (groups, (gpointer) name);
    }
  g_ptr_array_sort (groups, compare_groups);

  view->rebuilding = TRUE;
  GHashTableIter old_rows;
  gpointer old_row;
  g_hash_table_iter_init (&old_rows, view->rows);
  while (g_hash_table_iter_next (&old_rows, NULL, &old_row))
    g_object_set_data (G_OBJECT (((InstanceRow *) old_row)->row), "mesh-instance-row", NULL);
  GtkWidget *old;
  while ((old = gtk_widget_get_first_child (GTK_WIDGET (view->groups))))
    gtk_box_remove (view->groups, old);
  g_hash_table_remove_all (view->rows);
  g_hash_table_remove_all (view->group_widgets);
  for (guint i = 0; i < groups->len; ++i)
    add_group (widget, groups->pdata[i]);
  for (guint i = 0; i < ordered->len; ++i)
    {
      MeshInstance *instance = ordered->pdata[i];
      const gchar *name = mesh_instance_list_group (view->instances, mesh_instance_id (instance));
      GtkWidget *group = g_hash_table_lookup (view->group_widgets, name ? name : "");
      add_instance (widget, group, instance);
    }
  InstanceRow *row = selection ? g_hash_table_lookup (view->rows, selection) : NULL;
  g_set_str (&view->selected, row ? selection : NULL);
  if (row)
    gtk_flow_box_select_child (row->grid, row->row);
  view->rebuilding = FALSE;
  MeshInstance *current = row ? mesh_instance_delegate_instance (row->card) : NULL;
  if (current != previous && view->callbacks.selected)
    view->callbacks.selected (widget, current, view->callbacks.data);
  apply_filter (widget);
}

static gboolean
refresh_idle (gpointer data)
{
  GtkWidget *widget = data;
  g_autoptr (GtkWidget) hold = g_object_ref (widget);
  instance_view (widget)->refresh_source = 0;
  rebuild (widget);
  return G_SOURCE_REMOVE;
}

static void
schedule_refresh (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  if (!view->refresh_source)
    view->refresh_source = g_idle_add (refresh_idle, widget);
}

static void
instances_changed (MeshInstanceList *list, GtkWidget *widget)
{
  (void) list;
  schedule_refresh (widget);
}

static void
groups_changed (MeshInstanceList *list, GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  g_auto (GStrv) groups = mesh_instance_list_groups (list);
  guint existing = g_hash_table_size (view->group_widgets);
  if (g_hash_table_contains (view->group_widgets, ""))
    --existing;
  if (existing != g_strv_length (groups))
    {
      schedule_refresh (widget);
      return;
    }
  for (guint i = 0; groups[i]; ++i)
    {
      GtkWidget *group = g_hash_table_lookup (view->group_widgets, groups[i]);
      if (!group)
        {
          schedule_refresh (widget);
          return;
        }
      if (!view->query || !*view->query)
        mesh_visual_group_set_collapsed (group, mesh_instance_list_is_group_collapsed (list, groups[i]));
    }
}

static void
instance_changed (MeshInstanceList *list, MeshInstance *instance, GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  InstanceRow *row = g_hash_table_lookup (view->rows, mesh_instance_id (instance));
  g_autofree gchar *name = mesh_instance_name (instance);
  const gchar *group = mesh_instance_list_group (list, mesh_instance_id (instance));
  if (!row || g_strcmp0 (row->name, name) != 0 || g_strcmp0 (row->group, group ? group : "") != 0 ||
      (view->last_launch && row->last_launch != mesh_instance_last_launch (instance)))
    schedule_refresh (widget);
}

static gboolean
files_dropped (GtkDropTarget *target, const GValue *value, gdouble x, gdouble y, GtkWidget *widget)
{
  (void) target;
  (void) x;
  (void) y;
  InstanceView *view = instance_view (widget);
  GdkFileList *files = g_value_get_boxed (value);
  if (!files || !view->callbacks.files_dropped)
    return FALSE;
  g_autoptr (GSList) paths = gdk_file_list_get_files (files);
  view->callbacks.files_dropped (widget, paths, view->callbacks.data);
  return TRUE;
}

static gboolean
wheel (GtkEventControllerScroll *controller, gdouble dx, gdouble dy, GtkWidget *widget)
{
  (void) dx;
  InstanceView *view = instance_view (widget);
  GdkModifierType modifiers = gtk_event_controller_get_current_event_state (GTK_EVENT_CONTROLLER (controller));
  if (!(modifiers & GDK_CONTROL_MASK) || dy == 0 || !view->callbacks.zoom)
    return FALSE;
  view->callbacks.zoom (widget, dy < 0 ? 1 : -1, view->callbacks.data);
  return TRUE;
}

static void
show_context_menu (GtkWidget *widget, GtkWidget *hit, const GdkRectangle *point)
{
  InstanceView *view = instance_view (widget);
  MeshInstance *instance = NULL;
  const gchar *group = NULL;
  for (GtkWidget *current = hit; current && current != widget; current = gtk_widget_get_parent (current))
    {
      InstanceRow *row = g_object_get_data (G_OBJECT (current), "mesh-instance-row");
      if (row)
        {
          instance = mesh_instance_delegate_instance (row->card);
          gtk_flow_box_select_child (row->grid, row->row);
          group = row->group;
          break;
        }
      if (g_object_get_data (G_OBJECT (current), "mesh-visual-group"))
        {
          group = mesh_visual_group_name (current);
          break;
        }
    }
  view->callbacks.menu (widget, instance, group, widget, point, view->callbacks.data);
}

static void
context_requested (GtkGestureClick *gesture, gint count, gdouble x, gdouble y, GtkWidget *widget)
{
  if (count != 1 || !instance_view (widget)->callbacks.menu)
    return;
  const GdkRectangle point = { (gint) x, (gint) y, 1, 1 };
  show_context_menu (widget, gtk_widget_pick (widget, x, y, GTK_PICK_DEFAULT), &point);
  gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);
}

static gboolean
context_key_pressed (GtkEventControllerKey *controller, guint key, guint hardware, GdkModifierType modifiers, GtkWidget *widget)
{
  (void) controller;
  (void) hardware;
  modifiers &= gtk_accelerator_get_default_mod_mask ();
  if (!((key == GDK_KEY_Menu && !modifiers) || (key == GDK_KEY_F10 && modifiers == GDK_SHIFT_MASK)) ||
      !instance_view (widget)->callbacks.menu)
    return FALSE;

  GtkRoot *root = gtk_widget_get_root (widget);
  GtkWidget *focus = root ? gtk_root_get_focus (root) : NULL;
  graphene_rect_t bounds;
  if (!focus || (focus != widget && !gtk_widget_is_ancestor (focus, widget)) ||
      !gtk_widget_compute_bounds (focus, widget, &bounds))
    return FALSE;

  const GdkRectangle point = {
    (gint) bounds.origin.x,
    (gint) bounds.origin.y,
    MAX (1, (gint) bounds.size.width),
    MAX (1, (gint) bounds.size.height),
  };
  show_context_menu (widget, focus, &point);
  return TRUE;
}

GtkWidget *
mesh_instance_view_new (MeshInstanceList *instances, MeshIconList *icons, MeshThemeManager *themes)
{
  GtkWidget *widget = gtk_overlay_new ();
  gtk_widget_set_name (widget, "instanceView");
  InstanceView *view = g_new0 (InstanceView, 1);
  view->instances = g_object_ref (instances);
  view->icons = icons ? g_object_ref (icons) : NULL;
  view->themes = themes ? g_object_ref (themes) : NULL;
  view->rows = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, row_free);
  view->group_widgets = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  view->icon_size = 48;
  g_object_set_data_full (G_OBJECT (widget), "mesh-instance-view", view, instance_view_free);

  view->scroll = GTK_SCROLLED_WINDOW (gtk_scrolled_window_new ());
  gtk_scrolled_window_set_policy (view->scroll, GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  view->groups = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_start (GTK_WIDGET (view->groups), 6);
  gtk_widget_set_margin_end (GTK_WIDGET (view->groups), 6);
  gtk_widget_set_margin_top (GTK_WIDGET (view->groups), 6);
  gtk_widget_set_margin_bottom (GTK_WIDGET (view->groups), 6);
  gtk_scrolled_window_set_child (view->scroll, GTK_WIDGET (view->groups));
  gtk_overlay_set_child (GTK_OVERLAY (widget), GTK_WIDGET (view->scroll));

  GtkWidget *no_results = adw_status_page_new ();
  gtk_widget_set_name (no_results, "no-search-results");
  adw_status_page_set_icon_name (ADW_STATUS_PAGE (no_results), "system-search-symbolic");
  adw_status_page_set_title (ADW_STATUS_PAGE (no_results), _ ("No Results"));
  adw_status_page_set_description (ADW_STATUS_PAGE (no_results), _ ("Try a different search."));
  GtkWidget *clear = gtk_button_new_with_label (_ ("Clear Search"));
  gtk_widget_set_halign (clear, GTK_ALIGN_CENTER);
  gtk_widget_add_css_class (clear, "pill");
  gtk_actionable_set_action_name (GTK_ACTIONABLE (clear), "win.clear-search");
  adw_status_page_set_child (ADW_STATUS_PAGE (no_results), clear);
  gtk_overlay_add_overlay (GTK_OVERLAY (widget), no_results);
  g_object_set_data (G_OBJECT (widget), "search-placeholder", no_results);

  GtkGesture *menu = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (menu), GDK_BUTTON_SECONDARY);
  g_signal_connect (menu, "pressed", G_CALLBACK (context_requested), widget);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (menu));
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (context_key_pressed), widget);
  gtk_widget_add_controller (widget, keys);
  GtkEventController *scroll = gtk_event_controller_scroll_new (GTK_EVENT_CONTROLLER_SCROLL_VERTICAL |
                                                                GTK_EVENT_CONTROLLER_SCROLL_DISCRETE);
  gtk_event_controller_set_propagation_phase (scroll, GTK_PHASE_CAPTURE);
  g_signal_connect (scroll, "scroll", G_CALLBACK (wheel), widget);
  gtk_widget_add_controller (widget, scroll);
  GtkDropTarget *drop = gtk_drop_target_new (GDK_TYPE_FILE_LIST, GDK_ACTION_COPY);
  g_signal_connect (drop, "drop", G_CALLBACK (files_dropped), widget);
  gtk_widget_add_controller (widget, GTK_EVENT_CONTROLLER (drop));

  g_signal_connect_object (instances, "instances-changed", G_CALLBACK (instances_changed), widget, 0);
  g_signal_connect_object (instances, "groups-changed", G_CALLBACK (groups_changed), widget, 0);
  g_signal_connect_object (instances, "instance-changed", G_CALLBACK (instance_changed), widget, 0);
  rebuild (widget);
  return widget;
}

void
mesh_instance_view_set_callbacks (GtkWidget *widget, const MeshInstanceViewCallbacks *callbacks)
{
  instance_view (widget)->callbacks = callbacks ? *callbacks : (MeshInstanceViewCallbacks){ 0 };
}

gboolean
mesh_instance_view_select (GtkWidget *widget, const gchar *id)
{
  InstanceView *view = instance_view (widget);
  if (view->refresh_source)
    {
      g_source_remove (view->refresh_source);
      view->refresh_source = 0;
      rebuild (widget);
    }
  InstanceRow *row = id ? g_hash_table_lookup (view->rows, id) : NULL;
  if (!row || !gtk_widget_get_visible (GTK_WIDGET (row->row)))
    {
      InstanceRow *previous = view->selected ? g_hash_table_lookup (view->rows, view->selected) : NULL;
      if (previous)
        gtk_flow_box_unselect_all (previous->grid);
      return FALSE;
    }
  gtk_flow_box_select_child (row->grid, row->row);
  restore_scroll (widget);
  return TRUE;
}

MeshInstance *
mesh_instance_view_selected (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  InstanceRow *row = view->selected ? g_hash_table_lookup (view->rows, view->selected) : NULL;
  return row ? mesh_instance_delegate_instance (row->card) : NULL;
}

void
mesh_instance_view_rename_selected (GtkWidget *widget)
{
  InstanceView *view = instance_view (widget);
  InstanceRow *row = view->selected ? g_hash_table_lookup (view->rows, view->selected) : NULL;
  if (row)
    mesh_instance_delegate_rename (row->card);
}

void
mesh_instance_view_set_icon_size (GtkWidget *widget, gint size)
{
  InstanceView *view = instance_view (widget);
  size = CLAMP (size, 16, 256);
  if (view->icon_size != size)
    {
      view->icon_size = size;
      GHashTableIter rows;
      gpointer value;
      g_hash_table_iter_init (&rows, view->rows);
      while (g_hash_table_iter_next (&rows, NULL, &value))
        mesh_instance_delegate_set_size (((InstanceRow *) value)->card, size);
    }
}

void
mesh_instance_view_set_search (GtkWidget *widget, const gchar *text)
{
  InstanceView *view = instance_view (widget);
  g_autofree gchar *query = g_utf8_casefold (text, -1);
  if (g_set_str (&view->query, query))
    apply_filter (widget);
}

void
mesh_instance_view_set_sort (GtkWidget *widget, gboolean last_launch)
{
  InstanceView *view = instance_view (widget);
  if (view->last_launch != last_launch)
    {
      view->last_launch = last_launch;
      schedule_refresh (widget);
    }
}

void
mesh_instance_view_set_progress (GtkWidget *widget, const gchar *id, gint64 current, gint64 total)
{
  InstanceRow *row = g_hash_table_lookup (instance_view (widget)->rows, id);
  if (row)
    mesh_instance_delegate_set_progress (row->card, current, total);
}
