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

#include "mesh-i18n.h"
#include "mesh-widgets.h"

typedef struct
{
  GtkLabel *title;
  GtkLabel *description;
  gchar *full_text;
  GWeakRef dialog;
} ErrorWidgets;

static void
free_error_widgets (gpointer data)
{
  ErrorWidgets *view = data;
  g_weak_ref_clear (&view->dialog);
  g_free (view->full_text);
  g_free (view);
}

static gboolean
show_full_description (GtkLabel *label, const gchar *uri, GtkWidget *widget)
{
  (void) label;
  if (g_strcmp0 (uri, "#mod_desc") != 0)
    return FALSE;
  ErrorWidgets *view = g_object_get_data (G_OBJECT (widget), "mesh-error-frame");
  g_autoptr (AdwAlertDialog) open = g_weak_ref_get (&view->dialog);
  if (open)
    adw_alert_dialog_set_body (open, view->full_text);
  else if (gtk_widget_get_root (widget))
    {
      AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (NULL, view->full_text));
      adw_alert_dialog_add_response (dialog, "close", _ ("Close"));
      adw_alert_dialog_set_close_response (dialog, "close");
      g_weak_ref_set (&view->dialog, dialog);
      adw_dialog_present (ADW_DIALOG (dialog), widget);
    }
  return TRUE;
}

static GtkLabel *
new_label (GtkWidget *box)
{
  GtkLabel *label = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_wrap (label, TRUE);
  gtk_label_set_selectable (label, TRUE);
  gtk_label_set_xalign (label, 0.0f);
  gtk_box_append (GTK_BOX (box), GTK_WIDGET (label));
  return label;
}

GtkWidget *
mesh_error_frame_new (void)
{
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  ErrorWidgets *view = g_new0 (ErrorWidgets, 1);
  g_weak_ref_init (&view->dialog, NULL);
  view->title = new_label (box);
  view->description = new_label (box);
  g_object_set_data_full (G_OBJECT (box), "mesh-error-frame", view, free_error_widgets);
  g_signal_connect_object (view->description, "activate-link", G_CALLBACK (show_full_description), box, 0);
  gtk_widget_set_visible (box, FALSE);
  return box;
}

static void
set_error (GtkWidget *widget, const gchar *title, const gchar *description, gboolean markup_title)
{
  ErrorWidgets *view = g_object_get_data (G_OBJECT (widget), "mesh-error-frame");
  const gboolean has_title = title && *title;
  const gboolean has_description = description && *description;
  gtk_widget_set_visible (GTK_WIDGET (view->title), has_title);
  gtk_widget_set_visible (GTK_WIDGET (view->description), has_description);
  gtk_widget_set_visible (widget, has_title || has_description);
  if (markup_title)
    gtk_label_set_markup (view->title, has_title ? title : "");
  else
    gtk_label_set_text (view->title, has_title ? title : "");
  g_set_str (&view->full_text, has_description ? description : "");
  g_autofree gchar *trimmed = g_strstrip (g_strdup (view->full_text));
  gchar *output = trimmed;
  for (const gchar *cursor = trimmed; *cursor; ++cursor)
    if (*cursor != '\n' || output == trimmed || output[-1] != '\n')
      *output++ = *cursor;
  *output = '\0';
  if (g_utf8_strlen (trimmed, -1) > 290)
    {
      const gchar *end = g_utf8_offset_to_pointer (trimmed, 287);
      g_autofree gchar *prefix = g_markup_escape_text (trimmed, end - trimmed);
      g_autofree gchar *markup = g_strconcat (prefix, "<a href=\"#mod_desc\">...</a>", NULL);
      gtk_label_set_markup (view->description, markup);
    }
  else
    gtk_label_set_text (view->description, trimmed);

  g_autoptr (AdwAlertDialog) dialog = g_weak_ref_get (&view->dialog);
  if (dialog)
    adw_alert_dialog_set_body (dialog, view->full_text);
}

void
mesh_error_frame_set (GtkWidget *widget, const gchar *title, const gchar *description)
{
  set_error (widget, title, description, FALSE);
}

void
mesh_error_frame_set_title_markup (GtkWidget *widget, const gchar *title, const gchar *description)
{
  set_error (widget, title, description, TRUE);
}
