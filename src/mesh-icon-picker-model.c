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
#include "mesh-icon-engine.h"

typedef struct
{
  MeshIconList *icons;
  GHashTable *bound;
} IconPickerModel;

typedef struct
{
  GtkPicture *picture;
  GtkWidget *badge;
  GtkEditableLabel *label;
  gchar *key;
  gboolean editing;
} IconCell;

static void
model_free (gpointer data)
{
  IconPickerModel *model = data;
  g_hash_table_unref (model->bound);
  g_object_unref (model->icons);
  g_free (model);
}

static void
cell_free (gpointer data)
{
  IconCell *cell = data;
  g_free (cell->key);
  g_free (cell);
}

static IconCell *
cell_for (GtkListItem *item)
{
  return g_object_get_data (G_OBJECT (item), "mesh-icon-cell");
}

static void
update (MeshIconList *icons, const gchar *key, GtkListItem *item)
{
  (void) key;
  MeshIcon *icon = gtk_list_item_get_item (item);
  if (!icon)
    return;
  IconCell *cell = cell_for (item);
  const gchar *name = mesh_icon_key (icon);
  const gchar *default_key = mesh_icon_list_default_key (icons);
  gint scale = gtk_widget_get_scale_factor (GTK_WIDGET (cell->picture));
  g_autoptr (GdkPaintable) image = mesh_icon_list_lookup (icons, name, 48, scale);
  g_autoptr (GdkPaintable) fitted = mesh_icon_fitted (image, scale, 48, 48);
  gtk_picture_set_paintable (cell->picture, fitted);
  gtk_widget_set_visible (cell->badge, g_strcmp0 (name, default_key ? default_key : "logo") == 0);
  if (!gtk_editable_label_get_editing (cell->label))
    gtk_editable_set_text (GTK_EDITABLE (cell->label), mesh_icon_name (icon));
}

static void
editing_changed (GtkEditableLabel *label, GParamSpec *spec, GtkListItem *item)
{
  (void) spec;
  IconCell *cell = cell_for (item);
  const gboolean editing = gtk_editable_label_get_editing (label);
  gboolean was_editing = cell->editing;
  cell->editing = editing;
  gtk_widget_set_can_target (GTK_WIDGET (label), editing);
  if (!was_editing || editing)
    return;

  MeshIcon *icon = gtk_list_item_get_item (item);
  if (!icon)
    return;
  IconPickerModel *model = g_object_get_data (G_OBJECT (item), "mesh-icon-picker-model");
  g_autofree gchar *new_key = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (label))));
  if (g_strcmp0 (new_key, mesh_icon_name (icon)) == 0)
    return;
  g_autofree gchar *old_key = g_strdup (mesh_icon_key (icon));
  g_autoptr (GError) error = NULL;
  if (!mesh_icon_list_rename (model->icons, old_key, new_key, &error))
    {
      gtk_editable_set_text (GTK_EDITABLE (label), mesh_icon_name (icon));
      mesh_custom_message_box_show (GTK_WIDGET (label), C_ ("IconPickerDialog|", "Can't rename the icon"), error->message);
    }
}

static void
setup (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  IconPickerModel *model = data;
  IconCell *cell = g_new0 (IconCell, 1);
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_size_request (box, 94, -1);
  GtkWidget *over = gtk_overlay_new ();
  gtk_widget_set_size_request (over, 48, 48);
  gtk_widget_set_halign (over, GTK_ALIGN_CENTER);
  cell->picture = GTK_PICTURE (gtk_picture_new ());
  gtk_picture_set_content_fit (cell->picture, GTK_CONTENT_FIT_SCALE_DOWN);
  gtk_overlay_set_child (GTK_OVERLAY (over), GTK_WIDGET (cell->picture));
  cell->badge = gtk_image_new_from_icon_name ("object-select-symbolic");
  gtk_widget_set_halign (cell->badge, GTK_ALIGN_START);
  gtk_widget_set_valign (cell->badge, GTK_ALIGN_END);
  gtk_overlay_add_overlay (GTK_OVERLAY (over), cell->badge);
  gtk_box_append (GTK_BOX (box), over);
  cell->label = GTK_EDITABLE_LABEL (gtk_editable_label_new (""));
  gtk_editable_set_width_chars (GTK_EDITABLE (cell->label), 8);
  gtk_widget_set_halign (GTK_WIDGET (cell->label), GTK_ALIGN_CENTER);
  gtk_widget_set_can_target (GTK_WIDGET (cell->label), FALSE);
  gtk_widget_set_focusable (GTK_WIDGET (cell->label), FALSE);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (cell->label));
  gtk_list_item_set_child (item, box);
  g_object_set_data_full (G_OBJECT (item), "mesh-icon-cell", cell, cell_free);
  g_object_set_data (G_OBJECT (item), "mesh-icon-picker-model", model);
  g_signal_connect_object (model->icons, "icon-updated", G_CALLBACK (update), item, 0);
  g_signal_connect_object (cell->label, "notify::editing", G_CALLBACK (editing_changed), item, 0);
}

static void
bind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  IconPickerModel *model = data;
  IconCell *cell = cell_for (item);
  MeshIcon *icon = gtk_list_item_get_item (item);
  g_set_str (&cell->key, mesh_icon_key (icon));
  g_hash_table_replace (model->bound, g_strdup (cell->key), cell);
  update (model->icons, NULL, item);
}

static void
unbind (GtkSignalListItemFactory *factory, GtkListItem *item, gpointer data)
{
  (void) factory;
  IconPickerModel *model = data;
  IconCell *cell = cell_for (item);
  if (gtk_editable_label_get_editing (cell->label))
    {
      cell->editing = FALSE;
      gtk_editable_label_stop_editing (cell->label, FALSE);
    }
  if (cell->key && g_hash_table_lookup (model->bound, cell->key) == cell)
    g_hash_table_remove (model->bound, cell->key);
  g_clear_pointer (&cell->key, g_free);
}

GtkListItemFactory *
mesh_icon_picker_model_factory (MeshIconList *icons)
{
  GtkListItemFactory *factory = gtk_signal_list_item_factory_new ();
  IconPickerModel *model = g_new0 (IconPickerModel, 1);
  model->icons = g_object_ref (icons);
  model->bound = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
  g_object_set_data_full (G_OBJECT (factory), "mesh-icon-picker-model", model, model_free);
  g_signal_connect (factory, "setup", G_CALLBACK (setup), model);
  g_signal_connect (factory, "bind", G_CALLBACK (bind), model);
  g_signal_connect (factory, "unbind", G_CALLBACK (unbind), model);
  return factory;
}

void
mesh_icon_picker_model_edit (GtkListItemFactory *factory, const gchar *key)
{
  IconPickerModel *model = g_object_get_data (G_OBJECT (factory), "mesh-icon-picker-model");
  IconCell *cell = g_hash_table_lookup (model->bound, key);
  if (cell)
    gtk_editable_label_start_editing (cell->label);
}
