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

#include "mesh-settings-page.h"

typedef struct
{
  GtkCheckButton *custom;
  GtkEditable *key;
} PastePage;

static gboolean
apply (GtkWidget *page, GError **error)
{
  PastePage *view = g_object_get_data (G_OBJECT (page), "mesh-paste-page");
  const gchar *key = gtk_check_button_get_active (view->custom) ? gtk_editable_get_text (view->key) : "meshmc";
  return write_setting (page_settings (page), "PasteEEAPIKey", g_variant_new_string (key), error);
}

static void
key_changed (GtkEditable *editable, GtkCheckButton *custom)
{
  (void) editable;
  gtk_check_button_set_active (custom, TRUE);
}

MeshPageSpec
mesh_paste_ee_page_new (MeshSettings *settings)
{
  GtkWidget *page = adw_preferences_page_new ();
  page_set_settings (page, settings);
  PastePage *view = g_new0 (PastePage, 1);
  g_object_set_data_full (G_OBJECT (page), "mesh-paste-page", view, g_free);
  AdwPreferencesGroup *group = page_group (page, C_ ("PasteEEPage|", "paste.ee API key"));
  GtkWidget *standard = gtk_check_button_new_with_mnemonic (C_ ("PasteEEPage|", "MeshMC key - 12MB _upload limit"));
  view->custom = GTK_CHECK_BUTTON (gtk_check_button_new_with_mnemonic (C_ ("PasteEEPage|", "_Your own key - 12MB upload limit:")));
  gtk_check_button_set_group (view->custom, GTK_CHECK_BUTTON (standard));
  adw_preferences_group_add (group, standard);
  adw_preferences_group_add (group, GTK_WIDGET (view->custom));
  g_autofree gchar *key = setting_string (settings, "PasteEEAPIKey");
  const gboolean built_in = g_str_equal (key, "meshmc");
  GtkWidget *entry = gtk_password_entry_new ();
  gtk_password_entry_set_show_peek_icon (GTK_PASSWORD_ENTRY (entry), TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_RELATION_LABELLED_BY, view->custom, NULL, -1);
  gtk_editable_set_text (GTK_EDITABLE (entry), built_in ? "" : key);
  view->key = GTK_EDITABLE (entry);
  adw_preferences_group_add (group, entry);
  gtk_check_button_set_active (built_in ? GTK_CHECK_BUTTON (standard) : view->custom, TRUE);
  g_signal_connect_object (entry, "changed", G_CALLBACK (key_changed), view->custom, 0);
  page_note (page_group (page, NULL), C_ ("PasteEEPage|", "<a href=\"https://paste.ee\">paste.ee</a> is used by MeshMC for log uploads. If you have a "
                                                                       "<a href=\"https://paste.ee\">paste.ee</a> account, you can add your API key here and have your uploaded logs paired with your account."),
             TRUE);
  return (MeshPageSpec){ .id = "log-upload", .title = C_ ("PasteEEPage|", "Log Upload"), .help = "Log-Upload", .content = page, .apply = apply };
}
