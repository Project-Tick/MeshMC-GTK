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

#include <adwaita.h>

#include "mesh-pages.h"

static inline void
page_set_settings (GtkWidget *widget, MeshSettings *settings)
{
  g_object_set_data_full (G_OBJECT (widget), "mesh-page-settings", g_object_ref (settings), g_object_unref);
}

static inline MeshSettings *
page_settings (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-page-settings");
}

static inline gchar *
setting_string (MeshSettings *settings, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : g_strdup ("");
}

static inline gboolean
setting_boolean (MeshSettings *settings, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_BOOLEAN) && g_variant_get_boolean (value);
}

static inline gint
setting_integer (MeshSettings *settings, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, key);
  if (!value)
    return 0;
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_INT32))
    return g_variant_get_int32 (value);
  if (g_variant_is_of_type (value, G_VARIANT_TYPE_INT64))
    return (gint) CLAMP (g_variant_get_int64 (value), G_MININT, G_MAXINT);
  return 0;
}

static inline gboolean
write_setting (MeshSettings *settings, const gchar *key, GVariant *value, GError **error)
{
  g_autoptr (GVariant) owned = g_variant_ref_sink (value);
  return mesh_settings_set (settings, key, owned, error);
}

static inline AdwPreferencesGroup *
page_group (GtkWidget *page, const gchar *title)
{
  GtkWidget *group = adw_preferences_group_new ();
  if (title)
    adw_preferences_group_set_title (ADW_PREFERENCES_GROUP (group), title);
  adw_preferences_page_add (ADW_PREFERENCES_PAGE (page), ADW_PREFERENCES_GROUP (group));
  return ADW_PREFERENCES_GROUP (group);
}

static inline GtkWidget *
page_actions (AdwPreferencesGroup *group)
{
  GtkWidget *box = adw_wrap_box_new ();
  adw_wrap_box_set_child_spacing (ADW_WRAP_BOX (box), 12);
  adw_wrap_box_set_line_spacing (ADW_WRAP_BOX (box), 8);
  gtk_widget_set_margin_top (box, 12);
  adw_preferences_group_add (group, box);
  return box;
}

static inline GtkWidget *
page_switch (AdwPreferencesGroup *group, const gchar *title, gboolean active)
{
  GtkWidget *row = adw_switch_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  adw_switch_row_set_active (ADW_SWITCH_ROW (row), active);
  adw_preferences_group_add (group, row);
  return row;
}

static inline GtkWidget *
page_spin (AdwPreferencesGroup *group, const gchar *title, gint min, gint max, gint value)
{
  GtkWidget *row = adw_spin_row_new_with_range (min, max, 1);
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  adw_spin_row_set_value (ADW_SPIN_ROW (row), value);
  adw_preferences_group_add (group, row);
  return row;
}

static inline GtkWidget *
page_memory (AdwPreferencesGroup *group, const gchar *title, const gchar *tooltip, gint min, gint max, gint step, gint value)
{
  GtkWidget *row = adw_spin_row_new_with_range (min, max, step);
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  adw_spin_row_set_value (ADW_SPIN_ROW (row), value);
  gtk_widget_set_tooltip_text (row, tooltip);
  adw_action_row_add_suffix (ADW_ACTION_ROW (row), gtk_label_new ("MiB"));
  adw_preferences_group_add (group, row);
  return row;
}

static inline GtkWidget *
page_entry (AdwPreferencesGroup *group, const gchar *title, const gchar *value, gboolean password)
{
  GtkWidget *row = password ? adw_password_entry_row_new () : adw_entry_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  gtk_editable_set_text (GTK_EDITABLE (row), value);
  adw_preferences_group_add (group, row);
  return row;
}

static inline GtkWidget *
page_combo (AdwPreferencesGroup *group, const gchar *title, const gchar *const *labels, guint selected)
{
  GtkWidget *row = adw_combo_row_new ();
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (row), title);
  g_autoptr (GtkStringList) values = gtk_string_list_new (NULL);
  for (const gchar *const *label = labels; *label; ++label)
    gtk_string_list_append (values, *label);
  adw_combo_row_set_model (ADW_COMBO_ROW (row), G_LIST_MODEL (values));
  adw_combo_row_set_selected (ADW_COMBO_ROW (row), selected);
  adw_preferences_group_add (group, row);
  return row;
}

static inline void
page_note (AdwPreferencesGroup *group, const gchar *text, gboolean markup)
{
  GtkWidget *label = gtk_label_new (NULL);
  if (markup)
    gtk_label_set_markup (GTK_LABEL (label), text);
  else
    gtk_label_set_text (GTK_LABEL (label), text);
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  adw_preferences_group_add (group, label);
}
