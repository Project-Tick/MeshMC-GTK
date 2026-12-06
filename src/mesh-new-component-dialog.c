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

typedef struct
{
  GtkEntry *name;
  GtkEntry *uid;
  gchar *suggested;
  GStrv blacklist;
} ComponentFields;

static void
fields_free (gpointer data)
{
  ComponentFields *fields = data;
  g_free (fields->suggested);
  g_strfreev (fields->blacklist);
  g_free (fields);
}

static gchar *
entry_text (GtkEntry *entry)
{
  return g_strstrip (g_strdup (gtk_editable_get_text (GTK_EDITABLE (entry))));
}

static gchar *
selected_uid (ComponentFields *fields)
{
  const gchar *raw = gtk_editable_get_text (GTK_EDITABLE (fields->uid));
  return *raw ? entry_text (fields->uid) : g_strdup (fields->suggested);
}

static void
changed (GtkEditable *editable, AdwAlertDialog *dialog)
{
  (void) editable;
  ComponentFields *fields = g_object_get_data (G_OBJECT (dialog), "mesh-component-fields");
  g_autofree gchar *name = entry_text (fields->name);
  g_autoptr (GString) suffix = g_string_new (NULL);
  for (const gchar *p = name; *p; ++p)
    if (g_ascii_isalpha (*p))
      g_string_append_c (suffix, g_ascii_tolower (*p));
  g_free (fields->suggested);
  fields->suggested = suffix->len ? g_strconcat ("org.multimc.custom.", suffix->str, NULL) : g_strdup ("");
  gtk_entry_set_placeholder_text (fields->uid, *fields->suggested ? fields->suggested : C_ ("NewComponentDialog|", "uid"));

  g_autofree gchar *uid = selected_uid (fields);
  gboolean allowed = *uid && *name && (!fields->blacklist || !g_strv_contains ((const gchar *const *) fields->blacklist, uid));
  adw_alert_dialog_set_response_enabled (dialog, "ok", allowed);
}

void
mesh_component_identity_free (MeshComponentIdentity *identity)
{
  if (!identity)
    return;
  g_free (identity->name);
  g_free (identity->uid);
  g_free (identity);
}

static void
accepted (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GTask) task = data;
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (source);
  const gchar *response = adw_alert_dialog_choose_finish (dialog, result);
  if (g_task_return_error_if_cancelled (task))
    return;
  MeshComponentIdentity *identity = NULL;
  if (g_strcmp0 (response, "ok") == 0)
    {
      ComponentFields *fields = g_object_get_data (source, "mesh-component-fields");
      identity = g_new0 (MeshComponentIdentity, 1);
      identity->name = entry_text (fields->name);
      identity->uid = selected_uid (fields);
    }
  g_task_return_pointer (task, identity, (GDestroyNotify) mesh_component_identity_free);
}

static GtkEntry *
field_new (GtkBox *box, const gchar *placeholder, const gchar *value)
{
  GtkEntry *entry = GTK_ENTRY (gtk_entry_new ());
  gtk_entry_set_placeholder_text (entry, placeholder);
  gtk_entry_set_activates_default (entry, TRUE);
  gtk_editable_set_text (GTK_EDITABLE (entry), value ? value : "");
  gtk_accessible_update_property (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_PROPERTY_LABEL, placeholder, -1);
  gtk_box_append (box, GTK_WIDGET (entry));
  return entry;
}

void
mesh_new_component_dialog_choose (GtkWidget *parent, const gchar *name, const gchar *uid, const gchar *const *blacklist, GCancellable *cancel, GAsyncReadyCallback callback, gpointer data)
{
  g_autoptr (GTask) task = g_task_new (NULL, cancel, callback, data);
  if (g_task_return_error_if_cancelled (task))
    return;
  const gchar *context = "NewComponentDialog|";
  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (g_dpgettext2 (GETTEXT_PACKAGE, context, "Add Empty Component"), NULL));
  ComponentFields *fields = g_new0 (ComponentFields, 1);
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 6));
  fields->name = field_new (box, g_dpgettext2 (GETTEXT_PACKAGE, context, "Name"), name);
  fields->uid = field_new (box, g_dpgettext2 (GETTEXT_PACKAGE, context, "uid"), uid);
  fields->blacklist = g_strdupv ((GStrv) blacklist);
  g_object_set_data_full (G_OBJECT (dialog), "mesh-component-fields", fields, fields_free);
  adw_alert_dialog_set_extra_child (dialog, GTK_WIDGET (box));
  adw_alert_dialog_add_responses (dialog, "cancel", _ ("Cancel"), "ok", _ ("OK"), NULL);
  adw_alert_dialog_set_default_response (dialog, "ok");
  adw_alert_dialog_set_close_response (dialog, "cancel");
  adw_alert_dialog_set_response_appearance (dialog, "ok", ADW_RESPONSE_SUGGESTED);
  g_signal_connect_object (fields->name, "changed", G_CALLBACK (changed), dialog, 0);
  g_signal_connect_object (fields->uid, "changed", G_CALLBACK (changed), dialog, 0);
  changed (NULL, dialog);
  adw_dialog_set_focus (ADW_DIALOG (dialog), GTK_WIDGET (fields->name));
  adw_alert_dialog_choose (dialog, parent, cancel, accepted, g_steal_pointer (&task));
}

MeshComponentIdentity *
mesh_new_component_dialog_finish (GAsyncResult *result, GError **error)
{
  return g_task_propagate_pointer (G_TASK (result), error);
}
