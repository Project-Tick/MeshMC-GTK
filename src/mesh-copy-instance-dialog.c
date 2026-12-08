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
  GtkEntry *name;
  GtkEntry *group;
  GtkButton *icon;
  MeshIconList *icons;
  MeshSettings *settings;
  gchar *icon_key;
  void (*before_icon_picker) (GtkWidget *, gpointer);
  gpointer before_icon_data;
} IdentityForm;

typedef struct
{
  GtkWidget *form;
  GtkCheckButton *saves;
  GtkCheckButton *playtime;
} CopyOptions;

static IdentityForm *
form_data (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-instance-identity");
}

static void
form_free (gpointer data)
{
  IdentityForm *form = data;
  g_object_unref (form->icons);
  g_clear_object (&form->settings);
  g_free (form->icon_key);
  g_free (form);
}

void
mesh_instance_identity_set_icon (GtkWidget *widget, const gchar *key)
{
  IdentityForm *form = form_data (widget);
  g_set_str (&form->icon_key, key ? key : "default");
  g_autoptr (GdkPaintable) icon = mesh_icon_list_lookup (form->icons, form->icon_key, 80, gtk_widget_get_scale_factor (widget));
  mesh_instance_identity_set_icon_preview (widget, icon);
}

void
mesh_instance_identity_set_icon_preview (GtkWidget *widget, GdkPaintable *icon)
{
  IdentityForm *form = form_data (widget);
  g_autoptr (GdkPaintable) fitted = mesh_icon_fitted (icon, gtk_widget_get_scale_factor (widget), 80, 80);
  GtkWidget *image = gtk_picture_new_for_paintable (fitted);
  gtk_picture_set_content_fit (GTK_PICTURE (image), GTK_CONTENT_FIT_SCALE_DOWN);
  gtk_widget_set_size_request (image, 80, 80);
  gtk_button_set_child (form->icon, image);
}

static void
icon_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  GWeakRef *weak = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autofree gchar *key = mesh_icon_picker_dialog_finish (result, NULL);
  if (widget && key)
    mesh_instance_identity_set_icon (widget, key);
}

static void
pick_icon (GtkButton *button, GtkWidget *widget)
{
  IdentityForm *form = form_data (widget);
  if (form->before_icon_picker)
    form->before_icon_picker (widget, form->before_icon_data);
  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, widget);
  mesh_icon_picker_dialog_choose (GTK_WIDGET (button), form->icons, form->settings, form->icon_key, NULL, icon_chosen, weak);
}

void
mesh_instance_identity_before_icon_picker (GtkWidget *widget, void (*callback) (GtkWidget *, gpointer), gpointer data)
{
  IdentityForm *form = form_data (widget);
  form->before_icon_picker = callback;
  form->before_icon_data = data;
}

static GtkEntry *
field (GtkGrid *grid, gint row, const gchar *label_text)
{
  GtkWidget *label = gtk_label_new (label_text);
  GtkWidget *entry = gtk_entry_new ();
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), entry);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_widget_set_hexpand (entry, TRUE);
  gtk_entry_set_activates_default (GTK_ENTRY (entry), TRUE);
  gtk_grid_attach (grid, label, 1, row, 1, 1);
  gtk_grid_attach (grid, entry, 2, row, 1, 1);
  return GTK_ENTRY (entry);
}

static void
group_activated (GtkListBox *list, GtkListBoxRow *row, GtkEntry *entry)
{
  GtkWidget *label = gtk_list_box_row_get_child (row);
  const gchar *group = g_object_get_data (G_OBJECT (label), "mesh-group-name");
  gtk_editable_set_text (GTK_EDITABLE (entry), group ? group : "");
  GtkWidget *popover = gtk_widget_get_ancestor (GTK_WIDGET (list), GTK_TYPE_POPOVER);
  if (popover)
    gtk_popover_popdown (GTK_POPOVER (popover));
}

static gint
group_order (gconstpointer a, gconstpointer b, gpointer data)
{
  (void) data;
  const gchar *left = *(const gchar *const *) a;
  const gchar *right = *(const gchar *const *) b;
  g_autofree gchar *fold_left = g_utf8_casefold (left, -1);
  g_autofree gchar *fold_right = g_utf8_casefold (right, -1);
  return g_utf8_collate (fold_left, fold_right);
}

static void
append_group (GtkListBox *list, const gchar *name)
{
  GtkWidget *label = gtk_label_new (*name ? name : C_ ("CopyInstanceDialog|", "No group"));
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  g_object_set_data_full (G_OBJECT (label), "mesh-group-name", g_strdup (name), g_free);
  gtk_list_box_append (list, label);
}

GtkWidget *
mesh_instance_identity_form_new (MeshInstanceList *instances, MeshIconList *icons, MeshSettings *settings, const gchar *name, const gchar *group, const gchar *key)
{
  GtkWidget *widget = gtk_grid_new ();
  GtkGrid *grid = GTK_GRID (widget);
  gtk_grid_set_column_spacing (grid, 8);
  gtk_grid_set_row_spacing (grid, 6);
  IdentityForm *form = g_new0 (IdentityForm, 1);
  form->icons = g_object_ref (icons);
  form->settings = settings ? g_object_ref (settings) : NULL;
  g_object_set_data_full (G_OBJECT (widget), "mesh-instance-identity", form, form_free);

  form->icon = GTK_BUTTON (gtk_button_new ());
  const gchar *icon_label = _ ("Choose Icon");
  gtk_widget_set_tooltip_text (GTK_WIDGET (form->icon), icon_label);
  gtk_accessible_update_property (GTK_ACCESSIBLE (form->icon), GTK_ACCESSIBLE_PROPERTY_LABEL, icon_label, -1);
  gtk_widget_set_valign (GTK_WIDGET (form->icon), GTK_ALIGN_CENTER);
  gtk_accessible_update_property (GTK_ACCESSIBLE (form->icon), GTK_ACCESSIBLE_PROPERTY_LABEL,
                                  C_ ("IconPickerDialog|", "Pick icon"), -1);
  gtk_grid_attach (grid, GTK_WIDGET (form->icon), 0, 0, 1, 2);
  mesh_instance_identity_set_icon (widget, key);
  g_signal_connect_object (form->icon, "clicked", G_CALLBACK (pick_icon), widget, 0);

  form->name = field (grid, 0, C_ ("CopyInstanceDialog|", "Name"));
  form->group = field (grid, 1, _ ("Group"));
  gtk_entry_set_placeholder_text (form->group, C_ ("CopyInstanceDialog|", "No group"));
  gtk_editable_set_text (GTK_EDITABLE (form->name), name ? name : "");
  gtk_editable_set_text (GTK_EDITABLE (form->group), group ? group : "");

  GtkWidget *chooser = gtk_menu_button_new ();
  gtk_accessible_update_property (GTK_ACCESSIBLE (chooser), GTK_ACCESSIBLE_PROPERTY_LABEL, _ ("Group"), -1);
  GtkWidget *popup = gtk_popover_new ();
  GtkWidget *scroller = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroller), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_propagate_natural_height (GTK_SCROLLED_WINDOW (scroller), TRUE);
  gtk_scrolled_window_set_max_content_height (GTK_SCROLLED_WINDOW (scroller), 220);
  GtkListBox *list = GTK_LIST_BOX (gtk_list_box_new ());
  gtk_list_box_set_selection_mode (list, GTK_SELECTION_NONE);
  append_group (list, "");
  g_auto (GStrv) groups = mesh_instance_list_groups (instances);
  g_sort_array (groups, g_strv_length (groups), sizeof (gchar *), group_order, NULL);
  for (guint i = 0; groups[i]; ++i)
    if (*groups[i])
      append_group (list, groups[i]);
  g_signal_connect_object (list, "row-activated", G_CALLBACK (group_activated), form->group, 0);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroller), GTK_WIDGET (list));
  gtk_popover_set_child (GTK_POPOVER (popup), scroller);
  gtk_menu_button_set_popover (GTK_MENU_BUTTON (chooser), popup);
  gtk_grid_attach (grid, chooser, 3, 1, 1, 1);
  return widget;
}

GtkEditable *
mesh_instance_identity_name_entry (GtkWidget *widget)
{
  return GTK_EDITABLE (form_data (widget)->name);
}

MeshInstanceIdentity *
mesh_instance_identity_read (GtkWidget *widget)
{
  IdentityForm *form = form_data (widget);
  MeshInstanceIdentity *identity = g_new0 (MeshInstanceIdentity, 1);
  identity->name = g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (form->name))));
  identity->group = g_strdup (gtk_editable_get_text (GTK_EDITABLE (form->group)));
  identity->icon_key = g_strdup (form->icon_key);
  return identity;
}

void
mesh_instance_identity_free (MeshInstanceIdentity *identity)
{
  if (identity)
    {
      g_free (identity->name);
      g_free (identity->group);
      g_free (identity->icon_key);
      g_free (identity);
    }
}

static void
copy_name_changed (GtkEditable *entry, AdwAlertDialog *dialog)
{
  g_autofree gchar *name = g_strstrip (g_strdup (gtk_editable_get_text (entry)));
  adw_alert_dialog_set_response_enabled (dialog, "ok", *name != '\0');
}

static void
copy_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_task_return_error_if_cancelled (task))
    return;
  CopyOptions *options = g_object_get_data (source, "mesh-copy-options");
  MeshInstanceIdentity *identity = NULL;
  if (g_strcmp0 (response, "ok") == 0)
    {
      identity = mesh_instance_identity_read (options->form);
      identity->copy_saves = gtk_check_button_get_active (options->saves);
      identity->keep_playtime = gtk_check_button_get_active (options->playtime);
    }
  g_task_return_pointer (task, identity, (GDestroyNotify) mesh_instance_identity_free);
}

void
mesh_copy_instance_dialog_choose (GtkWidget *parent, MeshInstanceList *instances, MeshInstance *original, MeshIconList *icons, MeshSettings *settings, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (C_ ("CopyInstanceDialog|", "Copy Instance"), NULL));
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  CopyOptions *options = g_new0 (CopyOptions, 1);
  g_autofree gchar *name = mesh_instance_name (original);
  g_autofree gchar *key = mesh_instance_icon (original);
  const gchar *group = mesh_instance_list_group (instances, mesh_instance_id (original));
  options->form = mesh_instance_identity_form_new (instances, icons, settings, name, group, key);
  options->saves = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CopyInstanceDialog|", "Copy saves")));
  options->playtime = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (C_ ("CopyInstanceDialog|", "Keep play time")));
  gtk_check_button_set_active (options->saves, TRUE);
  gtk_check_button_set_active (options->playtime, TRUE);
  gtk_box_append (GTK_BOX (box), options->form);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (options->saves));
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (options->playtime));
  adw_alert_dialog_set_extra_child (dialog, box);

  g_object_set_data_full (G_OBJECT (dialog), "mesh-copy-options", options, g_free);
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("Copy"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  GtkEditable *entry = mesh_instance_identity_name_entry (options->form);
  copy_name_changed (entry, dialog);
  g_signal_connect_object (entry, "changed", G_CALLBACK (copy_name_changed), dialog, 0);
  adw_dialog_set_focus (ADW_DIALOG (dialog), GTK_WIDGET (entry));
  adw_alert_dialog_choose (dialog, parent, cancel, copy_answered, g_steal_pointer (&task));
}

MeshInstanceIdentity *
mesh_copy_instance_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
