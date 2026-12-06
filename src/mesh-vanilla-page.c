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

#include "mesh-dialogs.h"
#include "mesh-index.h"
#include "mesh-instance-creation-task.h"
#include "mesh-pages.h"

typedef struct
{
  GtkWindow *dialog;
  GtkWidget *selector;
  MeshMetaVersionList *versions;
  MeshVersionProxy *proxy;
  GtkCheckButton *filters[6];
  gboolean active, initialized;
} VanillaPage;

static const gchar *const type_ids[] = { "release", "snapshot", "old_snapshot", "old_beta", "old_alpha", "experiment" };
static const gchar *const type_labels[] = { NC_ ("VanillaPage|", "Releases"), NC_ ("VanillaPage|", "Snapshots"), NC_ ("VanillaPage|", "Old Snapshots"), NC_ ("VanillaPage|", "Betas"), NC_ ("VanillaPage|", "Alphas"), NC_ ("VanillaPage|", "Experiments") };

static VanillaPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-vanilla-page");
}

static void
free_view (gpointer data)
{
  VanillaPage *view = data;
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  g_object_unref (view->versions);
  g_object_unref (view->proxy);
  g_free (view);
}

static void
suggest (VanillaPage *view)
{
  if (!view->active || !view->dialog)
    return;
  MeshBaseVersion *version = mesh_version_select_widget_selected (view->selector);
  g_autoptr (MeshInstanceTask) task = version ? mesh_instance_creation_task_new (version) : NULL;
  mesh_new_instance_dialog_suggest (view->dialog, version ? mesh_base_version_descriptor (version) : NULL, task);
  mesh_new_instance_dialog_suggest_icon (view->dialog, "default");
}

static void
selection_changed (GtkSingleSelection *selection, GParamSpec *property, VanillaPage *view)
{
  (void) selection;
  (void) property;
  suggest (view);
}

static void
filter_changed (GtkCheckButton *button, VanillaPage *view)
{
  (void) button;
  g_autoptr (GString) pattern = g_string_new ("^(?:");
  gboolean found = FALSE;
  for (guint i = 0; i < G_N_ELEMENTS (type_ids); ++i)
    if (gtk_check_button_get_active (view->filters[i]))
      {
        if (found)
          g_string_append_c (pattern, '|');
        g_string_append (pattern, type_ids[i]);
        found = TRUE;
      }
  g_string_append (pattern, ")$");
  mesh_version_proxy_set_filter (view->proxy, MESH_VERSION_TYPE, mesh_filter_new_regex (found ? pattern->str : "(?!)", FALSE, NULL));
  suggest (view);
}

static void
refresh (GtkButton *button, VanillaPage *view)
{
  (void) button;
  mesh_version_select_widget_reload (view->selector);
}

static void
opened (GtkWidget *page)
{
  VanillaPage *view = view_for (page);
  view->active = TRUE;
  if (!view->initialized)
    {
      view->initialized = TRUE;
      mesh_version_select_widget_initialize (view->selector, MESH_VERSION_LIST (view->versions));
    }
  suggest (view);
}

static void
closed (GtkWidget *page)
{
  view_for (page)->active = FALSE;
}

MeshPageSpec
mesh_vanilla_page_new (GtkWindow *dialog, MeshMetaIndex *metadata)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 10);
  VanillaPage *view = g_new0 (VanillaPage, 1);
  view->dialog = dialog;
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  view->versions = mesh_meta_index_get (metadata, "net.minecraft");
  view->proxy = mesh_meta_version_list_proxy (view->versions);
  g_object_set_data_full (G_OBJECT (page), "mesh-vanilla-page", view, free_view);
  GtkWidget *filters = gtk_flow_box_new ();
  gtk_flow_box_set_selection_mode (GTK_FLOW_BOX (filters), GTK_SELECTION_NONE);
  gtk_flow_box_set_max_children_per_line (GTK_FLOW_BOX (filters), G_N_ELEMENTS (type_ids));
  gtk_flow_box_set_column_spacing (GTK_FLOW_BOX (filters), 8);
  GtkWidget *label = gtk_label_new (C_ ("VanillaPage|", "Filter"));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_box_append (GTK_BOX (page), label);
  gtk_box_append (GTK_BOX (page), filters);
  for (guint i = 0; i < G_N_ELEMENTS (type_ids); ++i)
    {
      view->filters[i] = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (g_dpgettext2 (GETTEXT_PACKAGE, "VanillaPage|", type_labels[i])));
      gtk_check_button_set_active (view->filters[i], i == 0);
      gtk_flow_box_append (GTK_FLOW_BOX (filters), GTK_WIDGET (view->filters[i]));
      g_signal_connect (view->filters[i], "toggled", G_CALLBACK (filter_changed), view);
    }
  view->selector = mesh_version_select_widget_new (view->proxy);
  gtk_widget_set_vexpand (view->selector, TRUE);
  gtk_box_append (GTK_BOX (page), view->selector);
  g_signal_connect (mesh_version_select_widget_selection (view->selector), "notify::selected-item", G_CALLBACK (selection_changed), view);
  GtkWidget *button = gtk_button_new_with_label (C_ ("VanillaPage|", "Refresh"));
  gtk_widget_set_halign (button, GTK_ALIGN_START);
  gtk_box_append (GTK_BOX (page), button);
  g_signal_connect (button, "clicked", G_CALLBACK (refresh), view);
  filter_changed (NULL, view);
  return (MeshPageSpec){ .id = "vanilla", .title = C_ ("VanillaPage|", "Vanilla"), .help = "Vanilla-platform", .content = page, .opened = opened, .closed = closed };
}
