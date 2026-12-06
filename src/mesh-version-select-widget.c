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
  MeshVersionList *source;
  GtkWidget *list;
  GtkProgressBar *progress;
  GCancellable *load;
  gulong progress_handler;
  gchar *current;
  gchar *empty_text;
  gchar *error_text;
  gboolean preselected;
} VersionSelectWidgets;

typedef struct
{
  GWeakRef widget;
  GCancellable *cancellable;
} VersionLoad;

static VersionSelectWidgets *
selector_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-version-selector");
}

static void
selector_widgets_free (gpointer data)
{
  VersionSelectWidgets *view = data;
  if (view->load)
    g_cancellable_cancel (view->load);
  g_clear_object (&view->load);
  if (view->progress_handler)
    g_signal_handler_disconnect (view->source, view->progress_handler);
  g_clear_object (&view->source);
  g_object_unref (view->proxy);
  g_free (view->current);
  g_free (view->empty_text);
  g_free (view->error_text);
  g_free (view);
}

static void
preselect (VersionSelectWidgets *view)
{
  if (view->preselected)
    return;
  gint row = view->current && *view->current ? mesh_version_proxy_find (view->proxy, view->current) : -1;
  if (row < 0)
    row = mesh_version_proxy_recommended (view->proxy);
  if (row >= 0)
    {
      view->preselected = TRUE;
      mesh_version_list_view_select (view->list, (guint) row);
    }
}

static void
versions_loaded (GObject *source, GAsyncResult *result, gpointer data)
{
  VersionLoad *load = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (&load->widget);
  g_autoptr (GCancellable) cancellable = load->cancellable;
  g_weak_ref_clear (&load->widget);
  g_free (load);
  g_autoptr (GError) error = NULL;
  gboolean ok = mesh_version_list_load_finish (MESH_VERSION_LIST (source), result, &error);
  if (!widget)
    return;
  VersionSelectWidgets *view = selector_widgets (widget);
  if (view->load != cancellable)
    return;
  g_clear_object (&view->load);
  mesh_task_progress_bar_update (view->progress, 0, 0, FALSE);
  gtk_widget_set_visible (GTK_WIDGET (view->progress), FALSE);
  mesh_version_list_view_set_empty_text (view->list, !ok && view->error_text ? view->error_text : view->empty_text);

  if (!ok && error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED) && gtk_widget_get_root (widget))
    {
      const gchar *args[] = { error->message, NULL };
      g_autofree gchar *message = mesh_format (C_ ("VersionSelectWidget|", "List update failed:\n%1"), args);
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("VersionSelectWidget|", "Error"), message));
      adw_alert_dialog_add_response (dialog, "ok", _ ("OK"));
      adw_dialog_present (ADW_DIALOG (dialog), widget);
    }
  preselect (view);
}

GtkWidget *
mesh_version_select_widget_new (MeshVersionProxy *proxy)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  VersionSelectWidgets *view = g_new0 (VersionSelectWidgets, 1);
  view->proxy = g_object_ref (proxy);
  view->empty_text = g_strdup (C_ ("VersionListView|", "No versions are currently available."));
  view->list = mesh_version_list_view_new (proxy);
  view->progress = GTK_PROGRESS_BAR (gtk_progress_bar_new ());
  gtk_widget_set_visible (GTK_WIDGET (view->progress), FALSE);
  gtk_widget_set_vexpand (view->list, TRUE);
  gtk_box_append (GTK_BOX (box), view->list);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (view->progress));
  g_object_set_data_full (G_OBJECT (box), "mesh-version-selector", view, selector_widgets_free);
  return box;
}

static void
load_progress (MeshVersionList *source, guint current, guint total, GtkWidget *widget)
{
  (void) source;
  VersionSelectWidgets *view = selector_widgets (widget);
  if (view->load)
    {
      gtk_progress_bar_set_show_text (view->progress, total > 0);
      mesh_task_progress_bar_update (view->progress, current, total, total == 0);
    }
}

void
mesh_version_select_widget_reload (GtkWidget *widget)
{
  VersionSelectWidgets *view = selector_widgets (widget);
  MeshVersionList *source = view->source;
  if (!source || view->load)
    return;
  if (!view->progress_handler && g_signal_lookup ("progress", G_OBJECT_TYPE (source)))
    view->progress_handler = g_signal_connect (source, "progress", G_CALLBACK (load_progress), widget);
  gtk_progress_bar_set_show_text (view->progress, FALSE);
  gtk_widget_set_visible (GTK_WIDGET (view->progress), TRUE);
  mesh_task_progress_bar_update (view->progress, 0, 0, TRUE);
  view->load = g_cancellable_new ();
  VersionLoad *load = g_new0 (VersionLoad, 1);
  g_weak_ref_init (&load->widget, widget);
  load->cancellable = g_object_ref (view->load);
  mesh_version_list_load_async (source, view->load, versions_loaded, load);
}

void
mesh_version_select_widget_initialize (GtkWidget *widget, MeshVersionList *source)
{
  VersionSelectWidgets *view = selector_widgets (widget);
  if (source == view->source)
    return;
  if (view->load)
    g_cancellable_cancel (view->load);
  g_clear_object (&view->load);
  if (view->progress_handler)
    {
      g_signal_handler_disconnect (view->source, view->progress_handler);
      view->progress_handler = 0;
    }
  g_set_object (&view->source, source);
  view->preselected = FALSE;
  gtk_single_selection_set_selected (mesh_version_list_view_selection (view->list), GTK_INVALID_LIST_POSITION);
  mesh_version_proxy_set_source (view->proxy, source ? mesh_version_list_model (source) : NULL);
  gboolean loading = source && !mesh_version_list_is_loaded (source);
  gtk_widget_set_visible (GTK_WIDGET (view->progress), loading);
  mesh_task_progress_bar_update (view->progress, 0, 0, loading);
  mesh_version_list_view_set_empty_text (view->list, loading ? "" : view->empty_text);
  if (!loading)
    {
      preselect (view);
      return;
    }
  mesh_version_select_widget_reload (widget);
}

void
mesh_version_select_widget_set_current (GtkWidget *widget, const gchar *version)
{
  VersionSelectWidgets *view = selector_widgets (widget);
  g_set_str (&view->current, version);
  mesh_version_proxy_set_current (view->proxy, version);
}

void
mesh_version_select_widget_set_empty_text (GtkWidget *widget, const gchar *empty, const gchar *error)
{
  VersionSelectWidgets *view = selector_widgets (widget);
  g_set_str (&view->empty_text, empty);
  g_set_str (&view->error_text, error);
  if (!view->load)
    mesh_version_list_view_set_empty_text (view->list, view->empty_text);
}

GtkSingleSelection *
mesh_version_select_widget_selection (GtkWidget *widget)
{
  return mesh_version_list_view_selection (selector_widgets (widget)->list);
}

MeshBaseVersion *
mesh_version_select_widget_selected (GtkWidget *widget)
{
  return gtk_single_selection_get_selected_item (mesh_version_select_widget_selection (widget));
}

void
mesh_version_select_widget_expand_column (GtkWidget *widget, guint index)
{
  mesh_version_list_view_expand_column (selector_widgets (widget)->list, index);
}

gboolean
mesh_version_select_widget_has_versions (GtkWidget *widget)
{
  return g_list_model_get_n_items (mesh_version_proxy_model (selector_widgets (widget)->proxy)) != 0;
}
