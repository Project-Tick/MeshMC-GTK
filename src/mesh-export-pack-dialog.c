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
#include "mesh-flame-pack-export-task.h"
#include "mesh-modrinth-pack-export-task.h"

typedef struct
{
  MeshMinecraftInstance *instance;
  MeshFileIgnore *files;
  GtkEntry *name;
  GtkEntry *version;
  GtkEntry *author;
  GtkTextBuffer *summary;
  GtkCheckButton *optional;
  GtkCheckButton *memory_check;
  GtkSpinButton *memory;
  GtkWidget *ok;
  gchar *ignore_path;
  gboolean modrinth;
  gboolean working;
} PackDialog;

static PackDialog *
pack_dialog (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-export-pack");
}

static void
free_pack (gpointer data)
{
  PackDialog *view = data;
  g_object_unref (view->files);
  g_object_unref (view->instance);
  g_free (view->ignore_path);
  g_free (view);
}

static const gchar *
entry_text (GtkEntry *entry)
{
  return gtk_editable_get_text (GTK_EDITABLE (entry));
}

static gchar *
summary_text (PackDialog *view)
{
  if (!view->summary)
    return NULL;
  GtkTextIter begin, end;
  gtk_text_buffer_get_bounds (view->summary, &begin, &end);
  return gtk_text_buffer_get_text (view->summary, &begin, &end, TRUE);
}

static void
save_fields (PackDialog *view)
{
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  mesh_instance_set_setting (instance, "ExportName", g_variant_new_string (entry_text (view->name)), NULL);
  mesh_instance_set_setting (instance, "ExportVersion", g_variant_new_string (entry_text (view->version)), NULL);
  mesh_instance_set_setting (instance, "ExportOptionalFiles", g_variant_new_boolean (gtk_check_button_get_active (view->optional)), NULL);
  if (view->modrinth)
    {
      g_autofree gchar *summary = summary_text (view);
      mesh_instance_set_setting (instance, "ExportSummary", g_variant_new_string (summary), NULL);
    }
  else
    {
      mesh_instance_set_setting (instance, "ExportAuthor", g_variant_new_string (entry_text (view->author)), NULL);
      mesh_instance_set_setting (instance, "ExportRecommendedRAM", gtk_check_button_get_active (view->memory_check) ? g_variant_new_int64 (gtk_spin_button_get_value_as_int (view->memory)) : NULL, NULL);
    }
  mesh_file_ignore_save (view->files, view->ignore_path, NULL);
}

static void
validate (GtkEditable *entry, GtkWindow *window)
{
  (void) entry;
  PackDialog *view = pack_dialog (window);
  g_autofree gchar *version = g_strstrip (g_strdup (entry_text (view->version)));
  gtk_widget_set_sensitive (view->ok, !view->working && *version);
}

static gboolean
close_requested (GtkWindow *window, gpointer data)
{
  (void) data;
  PackDialog *view = pack_dialog (window);
  if (view->working)
    return TRUE;
  save_fields (view);
  return FALSE;
}

static gboolean
file_filtered (const gchar *name, gpointer data)
{
  return mesh_file_ignore_path (name, data);
}

static void
export_done (GObject *source, GAsyncResult *result, gpointer data)
{
  (void) source;
  g_autoptr (GtkWindow) window = data;
  PackDialog *view = pack_dialog (window);
  view->working = FALSE;
  validate (NULL, window);
  g_autoptr (GError) error = NULL;
  if (mesh_progress_dialog_run_finish (result, &error))
    gtk_window_close (window);
  else if (error && !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
    mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("ExportPackDialog|", "Error"), error->message);
}

static gchar *
pack_name (PackDialog *view)
{
  const gchar *name = entry_text (view->name);
  return *name ? g_strdup (name) : mesh_instance_name (MESH_INSTANCE (view->instance));
}

static void
start_export (GtkWindow *window, const gchar *output)
{
  PackDialog *view = pack_dialog (window);
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  g_autofree gchar *name = pack_name (view);
  g_autofree gchar *description = summary_text (view);
  const MeshPackExportOptions options = {
    .instance_root = mesh_instance_root (instance),
    .game_root = mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT),
    .output = output,
    .name = name,
    .version = entry_text (view->version),
    .description = description,
    .author = view->author ? entry_text (view->author) : NULL,
    .disabled_optional = gtk_check_button_get_active (view->optional),
    .recommended_memory = view->memory_check && gtk_check_button_get_active (view->memory_check)
                              ? (guint) gtk_spin_button_get_value_as_int (view->memory)
                              : 0,
    .exclude = file_filtered,
    .filter_data = g_object_ref (view->files),
    .filter_destroy = g_object_unref,
  };
  g_autoptr (MeshTask) task = view->modrinth ? mesh_modrinth_pack_export_new (&options) : mesh_flame_pack_export_new (&options);
  mesh_progress_dialog_run_async (GTK_WIDGET (window), task, C_ ("ExportPackDialog|", "Abort"), NULL, export_done, g_object_ref (window));
}

typedef struct
{
  GtkWindow *window;
  gchar *path;
} ReplaceOutput;

static void
overwrite_answered (GObject *source, GAsyncResult *result, gpointer data)
{
  ReplaceOutput *replace = data;
  const gchar *response = adw_alert_dialog_choose_finish (ADW_ALERT_DIALOG (source), result);
  if (g_strcmp0 (response, "yes") == 0)
    start_export (replace->window, replace->path);
  else
    {
      pack_dialog (replace->window)->working = FALSE;
      validate (NULL, replace->window);
    }
  g_object_unref (replace->window);
  g_free (replace->path);
  g_free (replace);
}

static void
output_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  PackDialog *view = pack_dialog (window);
  g_autoptr (GFile) file = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, NULL);
  g_autofree gchar *path = file ? g_file_get_path (file) : NULL;
  if (!path)
    {
      view->working = FALSE;
      validate (NULL, window);
      return;
    }
  g_autofree gchar *output = mesh_pack_export_filename (path, view->modrinth);
  if (g_str_equal (path, output) || !g_file_test (output, G_FILE_TEST_EXISTS))
    {
      start_export (window, output);
      return;
    }

  AdwAlertDialog *dialog = ADW_ALERT_DIALOG (adw_alert_dialog_new (_ ("Overwrite?"),
                                                                   _ ("This file already exists. Do you want to overwrite it?")));
  adw_alert_dialog_add_responses (dialog, "no", _ ("No"), "yes", _ ("Yes"), NULL);
  adw_alert_dialog_set_close_response (dialog, "no");
  adw_alert_dialog_set_default_response (dialog, "no");
  ReplaceOutput *replace = g_new0 (ReplaceOutput, 1);
  replace->window = g_object_ref (window);
  replace->path = g_steal_pointer (&output);
  adw_alert_dialog_choose (dialog, GTK_WIDGET (window), NULL, overwrite_answered, replace);
}

static void
export_clicked (GtkButton *button, GtkWindow *window)
{
  (void) button;
  PackDialog *view = pack_dialog (window);
  if (view->working)
    return;
  view->working = TRUE;
  validate (NULL, window);
  save_fields (view);

  g_autofree gchar *name = pack_name (view);
  g_autofree gchar *title = mesh_format (C_ ("ExportPackDialog|", "Export %1"), (const gchar *const[]){ name, NULL });
  g_autofree gchar *stem = mesh_fs_clean_filename (name, '_');
  g_autofree gchar *suggestion = g_strconcat (stem, view->modrinth ? ".mrpack" : ".zip", NULL);
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (chooser, title);
  gtk_file_dialog_set_initial_name (chooser, suggestion);
  g_autoptr (GFile) home = g_file_new_for_path (g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (chooser, home);
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, (view->modrinth ? C_ ("ExportPackDialog|", "Modrinth pack") : C_ ("ExportPackDialog|", "CurseForge pack")));
  gtk_file_filter_add_pattern (filter, "*.zip");
  if (view->modrinth)
    gtk_file_filter_add_pattern (filter, "*.mrpack");
  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (chooser, G_LIST_MODEL (filters));
  gtk_file_dialog_save (chooser, window, NULL, output_chosen, g_object_ref (window));
}

static GtkEntry *
add_entry (GtkGrid *grid, guint row, const gchar *label, MeshInstance *instance, const gchar *key)
{
  GtkWidget *title = gtk_label_new (label);
  gtk_label_set_xalign (GTK_LABEL (title), 0.0f);
  GtkEntry *entry = GTK_ENTRY (gtk_entry_new ());
  g_autofree gchar *initial = mesh_instance_setting_string (instance, key, "");
  gtk_editable_set_text (GTK_EDITABLE (entry), initial);
  gtk_widget_set_hexpand (GTK_WIDGET (entry), TRUE);
  gtk_accessible_update_relation (GTK_ACCESSIBLE (entry), GTK_ACCESSIBLE_RELATION_LABELLED_BY, title, NULL, -1);
  gtk_grid_attach (grid, title, 0, row, 1, 1);
  gtk_grid_attach (grid, GTK_WIDGET (entry), 1, row, 1, 1);
  return entry;
}

static gchar *
configure_file_filter (PackDialog *view)
{
  MeshInstance *instance = MESH_INSTANCE (view->instance);
  g_autoptr (GFile) root = g_file_new_for_path (mesh_instance_root (instance));
  g_autoptr (GFile) game = g_file_new_for_path (mesh_instance_path (instance, MESH_INSTANCE_GAME_ROOT));
  gchar *prefix = g_file_equal (root, game) ? g_strdup ("") : g_file_get_relative_path (root, game);
  g_autoptr (GPtrArray) paths = g_ptr_array_new_with_free_func (g_free);
  const gchar *const debris[] = { "logs", "crash-reports", ".cache", ".fabric", ".quilt", NULL };
  for (guint i = 0; debris[i]; ++i)
    g_ptr_array_add (paths, prefix && *prefix ? g_strconcat (prefix, "/", debris[i], NULL) : g_strdup (debris[i]));
  const MeshMinecraftPath folders[] = { MESH_MINECRAFT_MODS, MESH_MINECRAFT_CORE_MODS, MESH_MINECRAFT_RESOURCE_PACKS,
                                        MESH_MINECRAFT_TEXTURE_PACKS, MESH_MINECRAFT_SHADER_PACKS };
  for (guint i = 0; i < G_N_ELEMENTS (folders); ++i)
    {
      const gchar *directory = mesh_minecraft_instance_path (view->instance, folders[i]);
      if (!directory)
        continue;
      g_autoptr (GFile) parent = g_file_new_for_path (directory);
      g_autoptr (GFile) index = g_file_get_child (parent, ".index");
      gchar *path = g_file_get_relative_path (root, index);
      if (path)
        g_ptr_array_add (paths, path);
    }
  g_ptr_array_add (paths, NULL);
  mesh_file_ignore_set_ignored (view->files, (const gchar *const[]){ ".DS_Store", "thumbs.db", "Thumbs.db", NULL },
                                (const gchar *const[]){ ".pw.toml", NULL }, (const gchar *const *) paths->pdata);
  return prefix;
}

GtkWindow *
mesh_export_pack_dialog_new (GtkWindow *parent, MeshMinecraftInstance *instance, gboolean modrinth)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_title (window, (modrinth ? C_ ("ExportPackDialog|", "Export Modrinth Pack") : C_ ("ExportPackDialog|", "Export CurseForge Pack")));
  gtk_window_set_default_size (window, 670, 560);
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_modal (window, TRUE);

  PackDialog *view = g_new0 (PackDialog, 1);
  view->instance = g_object_ref (instance);
  view->modrinth = modrinth;
  MeshInstance *base = MESH_INSTANCE (instance);
  const gchar *root = mesh_instance_root (base);
  view->files = mesh_file_ignore_new (root);
  view->ignore_path = g_build_filename (root, ".packignore", NULL);
  g_autofree gchar *relative = configure_file_filter (view);
  mesh_file_ignore_load (view->files, view->ignore_path, NULL);
  g_object_set_data_full (G_OBJECT (window), "mesh-export-pack", view, free_pack);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *content = gtk_box_new (GTK_ORIENTATION_VERTICAL, 8);
  gtk_widget_set_margin_start (content, 12);
  gtk_widget_set_margin_end (content, 12);
  gtk_widget_set_margin_top (content, 12);
  gtk_widget_set_margin_bottom (content, 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), content);
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkGrid *fields = GTK_GRID (gtk_grid_new ());
  gtk_grid_set_column_spacing (fields, 8);
  gtk_grid_set_row_spacing (fields, 6);
  view->name = add_entry (fields, 0, _ ("Name"), base, "ExportName");
  g_autofree gchar *name = mesh_instance_name (base);
  gtk_entry_set_placeholder_text (view->name, name);
  view->version = add_entry (fields, 1, _ ("Version"), base, "ExportVersion");
  gtk_entry_set_placeholder_text (view->version, "1.0.0");
  if (modrinth)
    {
      GtkWidget *text = gtk_text_view_new ();
      gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (text), GTK_WRAP_WORD_CHAR);
      GtkWidget *label = gtk_label_new (_ ("Summary"));
      gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
      gtk_accessible_update_relation (GTK_ACCESSIBLE (text), GTK_ACCESSIBLE_RELATION_LABELLED_BY, label, NULL, -1);
      view->summary = gtk_text_view_get_buffer (GTK_TEXT_VIEW (text));
      g_autofree gchar *summary = mesh_instance_setting_string (base, "ExportSummary", "");
      gtk_text_buffer_set_text (view->summary, summary, -1);
      GtkWidget *scroll = gtk_scrolled_window_new ();
      gtk_widget_set_size_request (scroll, -1, 80);
      gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), text);
      gtk_grid_attach (fields, label, 0, 2, 1, 1);
      gtk_grid_attach (fields, scroll, 1, 2, 1, 1);
    }
  else
    view->author = add_entry (fields, 2, _ ("Author"), base, "ExportAuthor");
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (fields));

  if (!modrinth)
    {
      GtkWidget *memory = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
      view->memory_check = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (_ ("Recommended Memory:")));
      view->memory = GTK_SPIN_BUTTON (gtk_spin_button_new_with_range (128, 32768, 128));
      gint64 recommended = mesh_instance_setting_integer (base, "ExportRecommendedRAM");
      gtk_check_button_set_active (view->memory_check, recommended > 0);
      gtk_spin_button_set_value (view->memory, recommended > 0 ? recommended : MIN (12288, mesh_instance_setting_integer (base, "MaxMemAlloc")));
      g_object_bind_property (view->memory_check, "active", view->memory, "sensitive", G_BINDING_SYNC_CREATE);
      gtk_box_append (GTK_BOX (memory), GTK_WIDGET (view->memory_check));
      gtk_box_append (GTK_BOX (memory), GTK_WIDGET (view->memory));
      gtk_box_append (GTK_BOX (memory), gtk_label_new ("MiB"));
      gtk_box_append (GTK_BOX (content), memory);
    }

  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_widget_set_vexpand (scroll, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), GTK_WIDGET (mesh_export_file_tree_new (view->files, relative)));
  gtk_box_append (GTK_BOX (content), scroll);
  view->optional = GTK_CHECK_BUTTON (gtk_check_button_new_with_label (_ ("Mark disabled files as optional")));
  gtk_check_button_set_active (view->optional, mesh_instance_setting_boolean (base, "ExportOptionalFiles"));
  gtk_box_append (GTK_BOX (content), GTK_WIDGET (view->optional));

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  gtk_widget_set_halign (buttons, GTK_ALIGN_END);
  GtkWidget *cancel = gtk_button_new_with_label (C_ ("ExportPackDialog|", "Cancel"));
  view->ok = gtk_button_new_with_label (C_ ("ExportPackDialog|", "OK"));
  gtk_widget_add_css_class (view->ok, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), view->ok);
  gtk_box_append (GTK_BOX (content), buttons);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), NULL);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (view->ok, "clicked", G_CALLBACK (export_clicked), window, 0);
  g_signal_connect_object (view->version, "changed", G_CALLBACK (validate), window, 0);
  validate (NULL, window);
  return window;
}
