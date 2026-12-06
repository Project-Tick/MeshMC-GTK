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

#include "mesh-dialogs.h"
#include "mesh-pages.h"

typedef struct
{
  GtkWidget *view;
  GtkSearchEntry *search;
} MeshLogSearch;

static inline void
find_log (MeshLogSearch *search, gboolean reverse)
{
  mesh_log_view_find (search->view, gtk_editable_get_text (GTK_EDITABLE (search->search)), reverse);
}

static inline void
log_search_activated (GtkWidget *widget, MeshLogSearch *search)
{
  (void) widget;
  find_log (search, FALSE);
}

static inline gboolean
log_search_key (GtkEventControllerKey *controller, guint key, guint code, GdkModifierType modifiers, MeshLogSearch *search)
{
  (void) controller;
  (void) code;
  if ((modifiers & (GDK_CONTROL_MASK | GDK_META_MASK)) && gdk_keyval_to_lower (key) == GDK_KEY_f)
    {
      gtk_widget_grab_focus (GTK_WIDGET (search->search));
      gtk_editable_select_region (GTK_EDITABLE (search->search), 0, -1);
      return TRUE;
    }
  if (key == GDK_KEY_F3 ||
      ((modifiers & (GDK_CONTROL_MASK | GDK_META_MASK)) && gdk_keyval_to_lower (key) == GDK_KEY_g))
    {
      find_log (search, (modifiers & GDK_SHIFT_MASK) != 0);
      return TRUE;
    }
  return FALSE;
}

static inline void
log_search_init (MeshLogSearch *search, GtkWidget *page, GtkBox *row, const gchar *search_label, const gchar *find_label)
{
  GtkWidget *label = gtk_label_new (search_label);
  search->search = GTK_SEARCH_ENTRY (gtk_search_entry_new ());
  gtk_widget_set_hexpand (GTK_WIDGET (search->search), TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (search->search), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (row, label);
  gtk_box_append (row, GTK_WIDGET (search->search));
  GtkWidget *find = gtk_button_new_with_label (find_label);
  gtk_box_append (row, find);
  g_signal_connect (find, "clicked", G_CALLBACK (log_search_activated), search);
  g_signal_connect (search->search, "activate", G_CALLBACK (log_search_activated), search);
  GtkEventController *keys = gtk_event_controller_key_new ();
  gtk_event_controller_set_propagation_phase (keys, GTK_PHASE_CAPTURE);
  g_signal_connect (keys, "key-pressed", G_CALLBACK (log_search_key), search);
  gtk_widget_add_controller (page, keys);
}

static inline GtkWidget *
log_button (GtkBox *row, const gchar *label, GCallback callback, GtkWidget *page)
{
  GtkWidget *button = gtk_button_new_with_label (label);
  g_signal_connect_object (button, "clicked", callback, page, 0);
  gtk_box_append (row, button);
  return button;
}

static inline AdwAlertDialog *
log_upload_confirmation (const gchar *title, const gchar *text)
{
  AdwAlertDialog *question = ADW_ALERT_DIALOG (adw_alert_dialog_new (title, text));
  adw_alert_dialog_add_responses (question, "cancel", _ ("No"), "upload", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (question, "cancel");
  adw_alert_dialog_set_default_response (question, "cancel");
  return question;
}
