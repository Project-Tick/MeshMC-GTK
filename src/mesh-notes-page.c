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

#include "mesh-pages.h"

static gboolean
apply (GtkWidget *page, GError **error)
{
  MeshInstance *instance = g_object_get_data (G_OBJECT (page), "mesh-notes-instance");
  GtkTextView *view = GTK_TEXT_VIEW (gtk_scrolled_window_get_child (GTK_SCROLLED_WINDOW (page)));
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (view);
  if (!gtk_text_buffer_get_modified (buffer))
    return TRUE;
  GtkTextIter start, end;
  gtk_text_buffer_get_bounds (buffer, &start, &end);
  g_autofree gchar *text = gtk_text_buffer_get_text (buffer, &start, &end, TRUE);
  g_autoptr (GVariant) value = g_variant_ref_sink (g_variant_new_string (text));
  if (!mesh_instance_set_setting (instance, "notes", value, error))
    return FALSE;
  gtk_text_buffer_set_modified (buffer, FALSE);
  return TRUE;
}

MeshPageSpec
mesh_notes_page_new (MeshInstance *instance)
{
  GtkWidget *page = gtk_scrolled_window_new ();
  GtkWidget *editor = gtk_text_view_new ();
  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (editor), GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (editor), 12);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (editor), 12);
  gtk_text_view_set_top_margin (GTK_TEXT_VIEW (editor), 12);
  gtk_text_view_set_bottom_margin (GTK_TEXT_VIEW (editor), 12);
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (editor));
  g_autofree gchar *notes = mesh_instance_setting_string (instance, "notes", "");
  gtk_text_buffer_set_text (buffer, notes, -1);
  gtk_text_buffer_set_modified (buffer, FALSE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (page), editor);
  g_object_set_data_full (G_OBJECT (page), "mesh-notes-instance", g_object_ref (instance), g_object_unref);
  return (MeshPageSpec){
    .id = "notes",
    .title = C_ ("NotesPage|", "Notes"),
    .help = "Notes",
    .apply = apply,
    .content = page,
  };
}
