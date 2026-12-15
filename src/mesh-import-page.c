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
#include "mesh-instance-import-task.h"
#include "mesh-pages.h"

typedef struct
{
  GtkWindow *dialog;
  GtkEditable *source;
  gboolean active;
} ImportPage;

static ImportPage *
view_for (GtkWidget *page)
{
  return g_object_get_data (G_OBJECT (page), "mesh-import-page");
}

static void
free_view (gpointer data)
{
  ImportPage *view = data;
  if (view->dialog)
    g_object_remove_weak_pointer (G_OBJECT (view->dialog), (gpointer *) &view->dialog);
  g_free (view);
}

static gchar *
source_name (const gchar *path)
{
  g_autofree gchar *base = g_path_get_basename (path && *path ? path : "");
  gchar *dot = strrchr (base, '.');
  if (dot && dot != base)
    *dot = '\0';
  return g_steal_pointer (&base);
}

static void
suggest (ImportPage *view)
{
  if (!view->active || !view->dialog)
    return;
  g_autofree gchar *source = g_strstrip (g_strdup (gtk_editable_get_text (view->source)));
  const gchar *scheme = g_uri_peek_scheme (source);
  g_autoptr (GFile) file = NULL;
  g_autofree gchar *local = NULL;
  g_autofree gchar *name = NULL;
  const gchar *input = NULL;
  if (!scheme || g_ascii_strcasecmp (scheme, "file") == 0 || g_path_is_absolute (source))
    {
      file = !g_path_is_absolute (source) && scheme ? g_file_new_for_uri (source) : g_file_new_for_path (source);
      local = g_file_get_path (file);
      const gchar *extension = local ? strrchr (local, '.') : NULL;
      if (extension && (g_ascii_strcasecmp (extension, ".zip") == 0 || g_ascii_strcasecmp (extension, ".mrpack") == 0) &&
          g_file_test (local, G_FILE_TEST_IS_REGULAR))
        {
          name = source_name (local);
          input = local;
        }
    }
  else if (g_ascii_strcasecmp (scheme, "http") == 0 || g_ascii_strcasecmp (scheme, "https") == 0)
    {
      if (g_str_has_suffix (source, "?client=y"))
        {
          source[strlen (source) - strlen ("?client=y")] = '\0';
          gchar *converted = g_strconcat (source, "/file", NULL);
          g_free (source);
          source = converted;
        }
      g_autoptr (GUri) uri = g_uri_parse (source, G_URI_FLAGS_PARSE_RELAXED, NULL);
      if (uri && g_uri_get_host (uri) && *g_uri_get_host (uri))
        {
          name = source_name (g_uri_get_path (uri));
          input = source;
        }
    }
  const MeshInstanceImportOptions options = { .source = input };
  g_autoptr (MeshInstanceTask) task = input ? mesh_instance_import_task_new (&options) : NULL;
  mesh_new_instance_dialog_suggest (view->dialog, name, task);
  mesh_new_instance_dialog_suggest_icon (view->dialog, "default");
}

static void
opened (GtkWidget *page)
{
  ImportPage *view = view_for (page);
  view->active = TRUE;
  suggest (view);
}

static void
closed (GtkWidget *page)
{
  view_for (page)->active = FALSE;
}

static void
changed (GtkEditable *editable, ImportPage *view)
{
  (void) editable;
  suggest (view);
}

static void
picked (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWidget) page = data;
  g_autoptr (GFile) file = gtk_file_dialog_open_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (!file)
    return;
  g_autofree gchar *path = g_file_get_path (file);
  if (!path)
    path = g_file_get_uri (file);
  mesh_import_page_set_url (page, path);
}

static void
browse (GtkButton *button, GtkWidget *page)
{
  (void) button;
  ImportPage *view = view_for (page);
  g_autoptr (GtkFileDialog) picker = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (picker, C_ ("ImportPage|", "Choose a Modpack"));
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, C_ ("ImportPage|", "Modpack Archives"));
  gtk_file_filter_add_suffix (filter, "zip");
  gtk_file_filter_add_suffix (filter, "mrpack");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (picker, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (picker, filter);
  const gchar *current = gtk_editable_get_text (view->source);
  if (*current)
    {
      g_autoptr (GFile) file = g_file_new_for_commandline_arg (current);
      if (g_file_is_native (file))
        gtk_file_dialog_set_initial_file (picker, file);
    }
  gtk_file_dialog_open (picker, view->dialog, NULL, picked, g_object_ref (page));
}

MeshPageSpec
mesh_import_page_new (GtkWindow *dialog)
{
  GtkWidget *page = gtk_box_new (GTK_ORIENTATION_VERTICAL, 6);
  GtkWidget *label = gtk_label_new_with_mnemonic (C_ ("ImportPage|", "_Local file or direct download link"));
  gtk_label_set_xalign (GTK_LABEL (label), 0);
  gtk_box_append (GTK_BOX (page), label);
  GtkWidget *row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *field = gtk_entry_new ();
  gtk_entry_set_placeholder_text (GTK_ENTRY (field), "https://");
  gtk_entry_set_activates_default (GTK_ENTRY (field), TRUE);
  gtk_widget_set_hexpand (field, TRUE);
  gtk_label_set_mnemonic_widget (GTK_LABEL (label), field);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (field), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
  gtk_box_append (GTK_BOX (row), field);
  GtkWidget *button = gtk_button_new_with_mnemonic (C_ ("ImportPage|", "_Browse…"));
  gtk_box_append (GTK_BOX (row), button);
  gtk_box_append (GTK_BOX (page), row);
  ImportPage *view = g_new0 (ImportPage, 1);
  view->dialog = dialog;
  view->source = GTK_EDITABLE (field);
  g_object_add_weak_pointer (G_OBJECT (dialog), (gpointer *) &view->dialog);
  g_object_set_data_full (G_OBJECT (page), "mesh-import-page", view, free_view);
  g_signal_connect (field, "changed", G_CALLBACK (changed), view);
  g_signal_connect_object (button, "clicked", G_CALLBACK (browse), page, 0);
  return (MeshPageSpec){ .id = "import", .title = C_ ("ImportPage|", "Import from Archive"), .help = "Zip-import", .content = page, .opened = opened, .closed = closed };
}

void
mesh_import_page_set_url (GtkWidget *page, const gchar *url)
{
  gtk_editable_set_text (view_for (page)->source, url ? url : "");
}
