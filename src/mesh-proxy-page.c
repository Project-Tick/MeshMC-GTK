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
  AdwComboRow *type;
  GtkWidget *address_group, *auth_group;
  GtkWidget *address, *port, *user, *password;
  void (*update) (MeshSettings *, gpointer);
  gpointer data;
} ProxyPage;

static const gchar *const keys[] = { "Default", "None", "SOCKS5", "HTTP" };

static void
type_changed (AdwComboRow *row, GParamSpec *property, ProxyPage *view)
{
  (void) property;
  guint type = adw_combo_row_get_selected (row);
  gboolean custom = type == 2 || type == 3;
  gtk_widget_set_sensitive (view->address_group, custom);
  gtk_widget_set_sensitive (view->auth_group, custom);
}

static gboolean
apply (GtkWidget *page, GError **error)
{
  ProxyPage *view = g_object_get_data (G_OBJECT (page), "mesh-proxy-page");
  MeshSettings *settings = page_settings (page);
  guint selected = adw_combo_row_get_selected (view->type);
  const gchar *type = selected < G_N_ELEMENTS (keys) ? keys[selected] : "Default";
  gboolean ok = write_setting (settings, "ProxyType", g_variant_new_string (type), error) && write_setting (settings, "ProxyAddr", g_variant_new_string (gtk_editable_get_text (GTK_EDITABLE (view->address))), error) && write_setting (settings, "ProxyPort", g_variant_new_int32 ((gint) adw_spin_row_get_value (ADW_SPIN_ROW (view->port))), error) && write_setting (settings, "ProxyUser", g_variant_new_string (gtk_editable_get_text (GTK_EDITABLE (view->user))), error) && write_setting (settings, "ProxyPass", g_variant_new_string (gtk_editable_get_text (GTK_EDITABLE (view->password))), error);
  if (ok && view->update)
    view->update (settings, view->data);
  return ok;
}

MeshPageSpec
mesh_proxy_page_new (MeshSettings *settings, void (*update) (MeshSettings *, gpointer), gpointer data)
{
  GtkWidget *page = adw_preferences_page_new ();
  page_set_settings (page, settings);
  ProxyPage *view = g_new0 (ProxyPage, 1);
  view->update = update;
  view->data = data;
  g_object_set_data_full (G_OBJECT (page), "mesh-proxy-page", view, g_free);
  AdwPreferencesGroup *type_group = page_group (page, NULL);
  adw_preferences_group_set_description (type_group, C_ ("ProxyPage|", "This only applies to the launcher."));
  view->type = ADW_COMBO_ROW (adw_combo_row_new ());
  adw_preferences_row_set_title (ADW_PREFERENCES_ROW (view->type), C_ ("ProxyPage|", "Type"));
  g_autoptr (GtkStringList) types = gtk_string_list_new ((const gchar *[]){ C_ ("ProxyPage|", "Default"), C_ ("ProxyPage|", "None"), "SOCKS5", "HTTP", NULL });
  adw_combo_row_set_model (view->type, G_LIST_MODEL (types));
  adw_preferences_group_add (type_group, GTK_WIDGET (view->type));
  g_autofree gchar *type = setting_string (settings, "ProxyType");
  for (guint i = 0; i < G_N_ELEMENTS (keys); ++i)
    if (g_str_equal (type, keys[i]))
      adw_combo_row_set_selected (view->type, i);

  AdwPreferencesGroup *address = page_group (page, C_ ("ProxyPage|", "Address and Port"));
  view->address_group = GTK_WIDGET (address);
  g_autofree gchar *host = setting_string (settings, "ProxyAddr");
  view->address = page_entry (address, C_ ("ProxyPage|", "Address"), host, FALSE);
  view->port = page_spin (address, C_ ("ProxyPage|", "Port"), 0, 65535, setting_integer (settings, "ProxyPort"));

  AdwPreferencesGroup *auth = page_group (page, C_ ("ProxyPage|", "Authentication"));
  view->auth_group = GTK_WIDGET (auth);
  g_autofree gchar *user = setting_string (settings, "ProxyUser");
  g_autofree gchar *password = setting_string (settings, "ProxyPass");
  view->user = page_entry (auth, C_ ("ProxyPage|", "Username:"), user, FALSE);
  view->password = page_entry (auth, C_ ("ProxyPage|", "Password:"), password, TRUE);
  page_note (auth, C_ ("ProxyPage|", "Note: Proxy username and password are stored in plain text inside the launcher's configuration file!"), FALSE);
  g_signal_connect (view->type, "notify::selected", G_CALLBACK (type_changed), view);
  type_changed (view->type, NULL, view);
  return (MeshPageSpec){ .id = "proxy-settings", .title = C_ ("ProxyPage|", "Proxy"), .help = "Proxy-settings", .content = page, .apply = apply };
}
