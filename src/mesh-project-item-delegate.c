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

#include "mesh-icon-engine.h"
#include "mesh-theme.h"
#include "mesh-ui.h"
#include "mesh-widgets.h"

typedef struct
{
  MeshContentProviderModel *model;
  SoupSession *session;
  gchar *fallback_icon;
  void (*toggle) (MeshContentProject *, gboolean, gpointer);
  gpointer user_data;
} ProjectFactory;

typedef struct
{
  GtkCheckButton *check;
  GtkPicture *icon;
  GtkLabel *title;
  GtkLabel *description;
  GtkWidget *content;
  MeshContentProject *project;
  gulong icon_handler;
  gboolean updating;
} ProjectRow;

static void
factory_free (gpointer data)
{
  ProjectFactory *factory = data;
  g_clear_object (&factory->model);
  g_clear_object (&factory->session);
  g_free (factory->fallback_icon);
  g_free (factory);
}

static void
clear_project (ProjectRow *row)
{
  if (row->project)
    {
      if (g_signal_handler_is_connected (row->project, row->icon_handler))
        g_signal_handler_disconnect (row->project, row->icon_handler);
      g_clear_object (&row->project);
    }
}

static void
row_free (gpointer data)
{
  ProjectRow *row = data;
  clear_project (row);
  g_free (row);
}

static void
update_icon (MeshContentProject *project, GtkListItem *item)
{
  ProjectFactory *factory = g_object_get_data (G_OBJECT (item), "mesh-project-factory");
  ProjectRow *row = g_object_get_data (G_OBJECT (item), "mesh-project-row");
  GtkWidget *picture = GTK_WIDGET (row->icon);
  gint scale = gtk_widget_get_scale_factor (picture);
  GtkRoot *root = gtk_widget_get_root (picture);
  MeshThemeManager *themes = GTK_IS_WINDOW (root) ? mesh_gui_window_theme (GTK_WINDOW (root)) : NULL;
  GdkPaintable *image = GDK_PAINTABLE (mesh_content_project_icon (project));
  g_autoptr (GdkPaintable) fallback = !image ? mesh_theme_manager_lookup_icon (themes, factory->fallback_icon, 48, scale) : NULL;
  g_autoptr (GdkPaintable) fitted = mesh_icon_fitted (image ? image : fallback, scale, 48, 48);
  gtk_picture_set_paintable (row->icon, fitted);
}

static void
update_row (GtkListItem *item)
{
  ProjectRow *row = g_object_get_data (G_OBJECT (item), "mesh-project-row");
  MeshContentProject *project = gtk_list_item_get_item (item);
  if (!project)
    return;

  const MeshContentProjectInfo *info = mesh_content_project_info (project);
  gboolean installed = mesh_content_project_installed (project);
  gboolean checked = mesh_content_project_selected (project);
  g_autofree gchar *title = installed
                                ? mesh_format (C_ ("ProjectItemDelegate|", "%1 [installed]"), (const gchar *const[]){ info->name, NULL })
                                : NULL;
  gtk_label_set_text (row->title, title ? title : info->name);
  if (checked)
    gtk_widget_add_css_class (GTK_WIDGET (row->title), "heading");
  else
    gtk_widget_remove_css_class (GTK_WIDGET (row->title), "heading");
  gtk_widget_set_opacity (row->content, installed && !checked && !gtk_list_item_get_selected (item) ? 0.55 : 1.0);

  g_auto (GStrv) words = g_strsplit_set (info->description ? info->description : "", " \n\t\r", -1);
  GString *description = g_string_new (NULL);
  for (guint i = 0; words[i]; ++i)
    if (*words[i])
      {
        if (description->len)
          g_string_append_c (description, ' ');
        g_string_append (description, words[i]);
      }
  gtk_label_set_text (row->description, description->str);
  g_string_free (description, TRUE);

  if (row->check)
    {
      row->updating = TRUE;
      gtk_check_button_set_active (row->check, checked);
      row->updating = FALSE;
    }
}

static void
model_changed (MeshContentProviderModel *model, GtkListItem *item)
{
  (void) model;
  update_row (item);
}

static void
selection_changed (GtkListItem *item, GParamSpec *property, gpointer data)
{
  (void) property;
  (void) data;
  update_row (item);
}

static void
check_changed (GtkCheckButton *button, GtkListItem *item)
{
  ProjectFactory *factory = g_object_get_data (G_OBJECT (item), "mesh-project-factory");
  ProjectRow *row = g_object_get_data (G_OBJECT (item), "mesh-project-row");
  MeshContentProject *project = gtk_list_item_get_item (item);
  if (project && !row->updating)
    factory->toggle (project, gtk_check_button_get_active (button), factory->user_data);
}

static void
setup_row (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  ProjectFactory *config = data;
  ProjectRow *row = g_new0 (ProjectRow, 1);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  g_object_set_data_full (G_OBJECT (item), "mesh-project-row", row, row_free);
  g_object_set_data_full (G_OBJECT (item), "mesh-project-factory-owner", g_object_ref (factory), g_object_unref);
  g_object_set_data (G_OBJECT (item), "mesh-project-factory", config);

  if (config->toggle)
    {
      GtkWidget *check = gtk_check_button_new ();
      row->check = GTK_CHECK_BUTTON (check);
      gtk_widget_set_valign (check, GTK_ALIGN_CENTER);
      gtk_box_append (GTK_BOX (box), check);
      g_signal_connect_object (check, "toggled", G_CALLBACK (check_changed), item, 0);
    }
  row->content = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  gtk_widget_set_hexpand (row->content, TRUE);
  gtk_box_append (GTK_BOX (box), row->content);

  GtkWidget *picture = gtk_picture_new ();
  row->icon = GTK_PICTURE (picture);
  gtk_picture_set_content_fit (row->icon, GTK_CONTENT_FIT_SCALE_DOWN);
  gtk_widget_set_size_request (picture, 48, 48);
  gtk_widget_set_valign (picture, GTK_ALIGN_CENTER);
  gtk_box_append (GTK_BOX (row->content), picture);

  GtkWidget *text = gtk_box_new (GTK_ORIENTATION_VERTICAL, 3);
  gtk_widget_set_hexpand (text, TRUE);
  gtk_widget_set_valign (text, GTK_ALIGN_CENTER);
  row->title = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (row->title, 0.0f);
  gtk_label_set_ellipsize (row->title, PANGO_ELLIPSIZE_END);
  gtk_box_append (GTK_BOX (text), GTK_WIDGET (row->title));
  row->description = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_xalign (row->description, 0.0f);
  gtk_label_set_wrap (row->description, TRUE);
  gtk_label_set_wrap_mode (row->description, PANGO_WRAP_WORD_CHAR);
  gtk_label_set_ellipsize (row->description, PANGO_ELLIPSIZE_END);
  gtk_label_set_lines (row->description, 2);
  gtk_box_append (GTK_BOX (text), GTK_WIDGET (row->description));
  gtk_box_append (GTK_BOX (row->content), text);
  gtk_widget_set_margin_top (box, 6);
  gtk_widget_set_margin_bottom (box, 6);
  gtk_list_item_set_child (item, box);
  if (row->check)
    gtk_accessible_update_relation (GTK_ACCESSIBLE (row->check), GTK_ACCESSIBLE_RELATION_LABELLED_BY, row->title, NULL, -1);
  if (config->model)
    g_signal_connect_object (config->model, "changed", G_CALLBACK (model_changed), item, 0);
  g_signal_connect (item, "notify::selected", G_CALLBACK (selection_changed), NULL);
}

static void
bind_row (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  ProjectFactory *config = g_object_get_data (G_OBJECT (item), "mesh-project-factory");
  ProjectRow *row = g_object_get_data (G_OBJECT (item), "mesh-project-row");
  MeshContentProject *project = gtk_list_item_get_item (item);
  if (!project)
    return;
  row->project = g_object_ref (project);
  row->icon_handler = g_signal_connect_object (project, "icon-changed", G_CALLBACK (update_icon), item, 0);
  update_icon (project, item);
  if (config->model)
    mesh_content_provider_model_load_icon (config->model, project);
  else
    mesh_content_project_load_icon (project, config->session, NULL);
  update_row (item);
}

static void
unbind_row (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  (void) data;
  ProjectRow *row = g_object_get_data (G_OBJECT (item), "mesh-project-row");
  clear_project (row);
  gtk_picture_set_paintable (row->icon, NULL);
}

GtkListItemFactory *
mesh_project_item_delegate_new (MeshContentProviderModel *model, SoupSession *session, const gchar *fallback_icon, void (*toggle) (MeshContentProject *, gboolean, gpointer), gpointer data)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  ProjectFactory *config = g_new (ProjectFactory, 1);
  *config = (ProjectFactory){ model ? g_object_ref (model) : NULL, session ? g_object_ref (session) : NULL,
                              g_strdup (fallback_icon), toggle, data };
  g_object_set_data_full (G_OBJECT (factory), "mesh-project-factory", config, factory_free);
  g_signal_connect (factory, "setup", G_CALLBACK (setup_row), config);
  g_signal_connect (factory, "bind", G_CALLBACK (bind_row), NULL);
  g_signal_connect (factory, "unbind", G_CALLBACK (unbind_row), NULL);
  return factory;
}
