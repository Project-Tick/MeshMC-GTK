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

#include "mesh-desktop-services.h"
#include "mesh-dialogs.h"
#include "mesh-modrinth-content-model.h"
#include "mesh-ui.h"

typedef struct
{
  gchar *name;
  GPtrArray *items;
  GtkDropDown *format;
  GtkTextBuffer *pattern;
  GtkTextBuffer *raw;
  GtkWidget *rendered;
  GtkWidget *choices[4];
  GtkWidget *placeholders[4];
  gboolean updating;
  gboolean template_edited;
  gboolean choosing;
} ListExport;

static const MeshListFields fields[] = { MESH_LIST_VERSION, MESH_LIST_AUTHORS, MESH_LIST_URL, MESH_LIST_FILENAME };
static const gchar *const placeholders[] = { "{version}", "{authors}", "{url}", "{filename}" };

static void
free_item (gpointer data)
{
  MeshContentListItem *item = data;
  g_free ((gchar *) item->name);
  g_free ((gchar *) item->version);
  g_free ((gchar *) item->url);
  g_free ((gchar *) item->filename);
  g_free ((gchar *) item->mod_id);
  g_strfreev ((GStrv) item->authors);
  g_free (item);
}

static void
free_export (gpointer data)
{
  ListExport *view = data;
  g_ptr_array_unref (view->items);
  g_free (view->name);
  g_free (view);
}

static ListExport *
export_widgets (GtkWindow *window)
{
  return g_object_get_data (G_OBJECT (window), "mesh-list-export");
}

static gchar *
buffer_text (GtkTextBuffer *buffer)
{
  GtkTextIter start, end;
  gtk_text_buffer_get_bounds (buffer, &start, &end);
  return gtk_text_buffer_get_text (buffer, &start, &end, TRUE);
}

static void
regenerate (ListExport *view)
{
  MeshListFormat format = (MeshListFormat) gtk_drop_down_get_selected (view->format);
  MeshListFields selected = 0;
  g_autofree gchar *text = NULL;
  if (format == MESH_LIST_CUSTOM)
    {
      g_autofree gchar *pattern = buffer_text (view->pattern);
      text = mesh_content_list_render_template (view->items, pattern);
    }
  else
    {
      for (guint i = 0; i < G_N_ELEMENTS (fields); ++i)
        if (gtk_check_button_get_active (GTK_CHECK_BUTTON (view->choices[i])))
          selected |= fields[i];
      text = mesh_content_list_render (view->items, format, selected);
      if (!view->template_edited)
        {
          view->updating = TRUE;
          gtk_text_buffer_set_text (view->pattern, mesh_content_list_example (format), -1);
          view->updating = FALSE;
        }
    }
  gtk_text_buffer_set_text (view->raw, text, -1);
  if (format == MESH_LIST_HTML)
    mesh_project_description_page_set_html (view->rendered, text, NULL);
  else if (format == MESH_LIST_MARKDOWN)
    {
      g_autofree gchar *html = mesh_modrinth_render_description (text);
      mesh_project_description_page_set_html (view->rendered, html, NULL);
    }
}

static void
format_changed (GtkDropDown *drop, GParamSpec *property, GtkWindow *window)
{
  (void) property;
  ListExport *view = export_widgets (window);
  MeshListFormat format = (MeshListFormat) gtk_drop_down_get_selected (drop);
  gboolean custom = format == MESH_LIST_CUSTOM;
  view->template_edited |= custom;
  for (guint i = 0; i < G_N_ELEMENTS (fields); ++i)
    {
      gtk_widget_set_visible (view->choices[i], !custom);
      gtk_widget_set_visible (view->placeholders[i], custom);
    }
  gtk_widget_set_visible (view->rendered, format == MESH_LIST_HTML || format == MESH_LIST_MARKDOWN);
  regenerate (view);
}

static void
pattern_changed (GtkTextBuffer *buffer, GtkWindow *window)
{
  (void) buffer;
  ListExport *view = export_widgets (window);
  if (view->updating)
    return;
  if (gtk_drop_down_get_selected (view->format) != MESH_LIST_CUSTOM)
    gtk_drop_down_set_selected (view->format, MESH_LIST_CUSTOM);
  else
    regenerate (view);
}

static void
field_changed (GtkCheckButton *button, GtkWindow *window)
{
  (void) button;
  regenerate (export_widgets (window));
}

static void
insert_placeholder (GtkButton *button, GtkWindow *window)
{
  GtkTextBuffer *pattern = export_widgets (window)->pattern;
  const gchar *text = g_object_get_data (G_OBJECT (button), "mesh-placeholder");
  gtk_text_buffer_delete_selection (pattern, TRUE, TRUE);
  gtk_text_buffer_insert_at_cursor (pattern, text, -1);
}

static void
copy_clicked (GtkButton *button, GtkWindow *window)
{
  g_autofree gchar *text = buffer_text (export_widgets (window)->raw);
  gdk_clipboard_set_text (gtk_widget_get_clipboard (GTK_WIDGET (button)), text);
}

static void
open_preview_link (GtkWidget *widget, const gchar *uri, gpointer data)
{
  (void) widget;
  (void) data;
  mesh_desktop_open_uri (uri, NULL);
}

static void
file_chosen (GObject *source, GAsyncResult *result, gpointer data)
{
  GWeakRef *weak = data;
  g_autoptr (GtkWindow) window = g_weak_ref_get (weak);
  g_weak_ref_clear (weak);
  g_free (weak);
  g_autoptr (GFile) file = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (source), result, NULL);
  if (!window)
    return;
  ListExport *view = export_widgets (window);
  view->choosing = FALSE;
  if (!file)
    return;
  g_autofree gchar *text = buffer_text (view->raw);
  g_autoptr (GError) error = NULL;
  if (!g_file_replace_contents (file, text, strlen (text), NULL, FALSE, G_FILE_CREATE_NONE, NULL, NULL, &error))
    mesh_custom_message_box_show (GTK_WIDGET (window), C_ ("ExportListDialog|", "Could not save the exported list"), error->message);
  else
    gtk_window_close (window);
}

static void
save_clicked (GtkButton *button, GtkWindow *window)
{
  (void) button;
  ListExport *view = export_widgets (window);
  if (view->choosing)
    return;
  view->choosing = TRUE;
  g_autoptr (GtkFileDialog) chooser = gtk_file_dialog_new ();
  const gchar *args[] = { view->name, NULL };
  g_autofree gchar *title = mesh_format (C_ ("ExportListDialog|", "Export %1"), args);
  gtk_file_dialog_set_title (chooser, title);
  g_autofree gchar *name = mesh_fs_clean_filename (view->name, '_');
  g_autofree gchar *filename = g_strconcat (name, mesh_content_list_extension (gtk_drop_down_get_selected (view->format)), NULL);
  gtk_file_dialog_set_initial_name (chooser, filename);
  g_autoptr (GFile) home = g_file_new_for_path (g_get_home_dir ());
  gtk_file_dialog_set_initial_folder (chooser, home);

  g_autoptr (GListStore) filters = g_list_store_new (GTK_TYPE_FILE_FILTER);
  g_autoptr (GtkFileFilter) filter = gtk_file_filter_new ();
  gtk_file_filter_set_name (filter, C_ ("ExportListDialog|", "File"));
  const gchar *const patterns[] = { "*.txt", "*.html", "*.md", "*.json", "*.csv" };
  for (guint i = 0; i < G_N_ELEMENTS (patterns); ++i)
    gtk_file_filter_add_pattern (filter, patterns[i]);
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (chooser, G_LIST_MODEL (filters));

  GWeakRef *weak = g_new0 (GWeakRef, 1);
  g_weak_ref_init (weak, window);
  gtk_file_dialog_save (chooser, window, NULL, file_chosen, weak);
}

static GtkWidget *
text_area (GtkTextBuffer **buffer, gboolean editing)
{
  GtkWidget *view = gtk_text_view_new ();
  gtk_text_view_set_editable (GTK_TEXT_VIEW (view), editing);
  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (view), GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_monospace (GTK_TEXT_VIEW (view), TRUE);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (view), 6);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (view), 6);
  GtkWidget *scroll = gtk_scrolled_window_new ();
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scroll), view);
  gtk_widget_set_hexpand (scroll, TRUE);
  *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (view));
  return scroll;
}

GtkWindow *
mesh_export_list_dialog_new (GtkWindow *parent, const gchar *name, const GPtrArray *items)
{
  GtkWindow *window = GTK_WINDOW (adw_window_new ());
  gtk_window_set_transient_for (window, parent);
  gtk_window_set_destroy_with_parent (window, TRUE);
  gtk_window_set_modal (window, TRUE);
  gtk_window_set_title (window, C_ ("ExportListDialog|", "Export Pack to ModList"));
  gtk_window_set_default_size (window, 650, 522);

  ListExport *view = g_new0 (ListExport, 1);
  view->name = g_strdup (name ? name : "");
  view->items = g_ptr_array_new_with_free_func (free_item);
  for (guint i = 0; items && i < items->len; ++i)
    {
      const MeshContentListItem *source = items->pdata[i];
      MeshContentListItem *item = g_new (MeshContentListItem, 1);
      *item = (MeshContentListItem){ g_strdup (source->name), g_strdup (source->version), g_strdup (source->url),
                                     g_strdup (source->filename), g_strdup (source->mod_id),
                                     (const gchar *const *) g_strdupv ((GStrv) source->authors) };
      g_ptr_array_add (view->items, item);
    }
  g_object_set_data_full (G_OBJECT (window), "mesh-list-export", view, free_export);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkBox *box = GTK_BOX (gtk_box_new (GTK_ORIENTATION_VERTICAL, 8));
  gtk_widget_set_margin_start (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_end (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_top (GTK_WIDGET (box), 12);
  gtk_widget_set_margin_bottom (GTK_WIDGET (box), 12);
  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), GTK_WIDGET (box));
  adw_window_set_content (ADW_WINDOW (window), toolbar);

  GtkWidget *format_row = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 8);
  GtkWidget *format_label = gtk_label_new (C_ ("ExportListDialog|", "Format"));
  gtk_box_append (GTK_BOX (format_row), format_label);
  const gchar *formats[] = { C_ ("ExportListDialog|", "HTML"), C_ ("ExportListDialog|", "Markdown"), C_ ("ExportListDialog|", "Plaintext"), C_ ("ExportListDialog|", "JSON"), C_ ("ExportListDialog|", "CSV"), C_ ("ExportListDialog|", "Custom"), NULL };
  view->format = GTK_DROP_DOWN (gtk_drop_down_new_from_strings (formats));
  gtk_accessible_update_relation (GTK_ACCESSIBLE (view->format), GTK_ACCESSIBLE_RELATION_LABELLED_BY, format_label, NULL, -1);
  gtk_box_append (GTK_BOX (format_row), GTK_WIDGET (view->format));
  gtk_box_append (box, format_row);

  GtkWidget *settings = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 12);
  GtkWidget *pattern = text_area (&view->pattern, TRUE);
  gtk_widget_set_tooltip_text (pattern, C_ ("ExportListDialog|", "This text supports the following placeholders:\n"
                                                                 "{name}     - Mod name\n{mod_id}   - Mod ID\n{url}      - Mod URL\n{version}  - Mod version\n{authors}  - Mod authors"));
  GtkWidget *frame = gtk_frame_new (C_ ("ExportListDialog|", "Template"));
  gtk_frame_set_child (GTK_FRAME (frame), pattern);
  gtk_widget_set_hexpand (frame, TRUE);
  gtk_box_append (GTK_BOX (settings), frame);

  GtkWidget *options = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  const gchar *field_names[] = { C_ ("ExportListDialog|", "Version"), C_ ("ExportListDialog|", "Authors"), C_ ("ExportListDialog|", "URL"), C_ ("ExportListDialog|", "Filename") };
  for (guint i = 0; i < G_N_ELEMENTS (fields); ++i)
    {
      view->choices[i] = gtk_check_button_new_with_label (field_names[i]);
      view->placeholders[i] = gtk_button_new_with_label (field_names[i]);
      g_object_set_data (G_OBJECT (view->placeholders[i]), "mesh-placeholder", (gpointer) placeholders[i]);
      g_signal_connect_object (view->choices[i], "toggled", G_CALLBACK (field_changed), window, 0);
      g_signal_connect_object (view->placeholders[i], "clicked", G_CALLBACK (insert_placeholder), window, 0);
      gtk_box_append (GTK_BOX (options), view->choices[i]);
      gtk_box_append (GTK_BOX (options), view->placeholders[i]);
    }
  GtkWidget *optional = gtk_frame_new (C_ ("ExportListDialog|", "Optional Info"));
  gtk_frame_set_child (GTK_FRAME (optional), options);
  gtk_box_append (GTK_BOX (settings), optional);
  gtk_box_append (box, settings);

  GtkPaned *results = GTK_PANED (gtk_paned_new (GTK_ORIENTATION_HORIZONTAL));
  gtk_paned_set_resize_start_child (results, TRUE);
  gtk_paned_set_resize_end_child (results, TRUE);
  GtkWidget *raw = text_area (&view->raw, FALSE);
  gtk_paned_set_start_child (results, raw);
  view->rendered = mesh_project_description_page_new (NULL, NULL);
  mesh_project_description_page_set_link_handler (view->rendered, open_preview_link, NULL);
  gtk_widget_set_hexpand (view->rendered, TRUE);
  gtk_paned_set_end_child (results, view->rendered);
  GtkWidget *result_frame = gtk_frame_new (C_ ("ExportListDialog|", "Result"));
  gtk_frame_set_child (GTK_FRAME (result_frame), mesh_gui_adaptive_panes (results));
  gtk_widget_set_vexpand (result_frame, TRUE);
  gtk_box_append (box, result_frame);

  GtkWidget *warning = gtk_label_new (C_ ("ExportListDialog|", "This depends on the mods' metadata. To ensure it is available, run an update on the instance. Installing the updates isn't necessary."));
  gtk_label_set_wrap (GTK_LABEL (warning), TRUE);
  gtk_label_set_xalign (GTK_LABEL (warning), 0.0f);
  gtk_box_append (box, warning);

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *copy = gtk_button_new_with_label (C_ ("ExportListDialog|", "Copy"));
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  GtkWidget *cancel = gtk_button_new_with_label (C_ ("ExportListDialog|", "Cancel"));
  GtkWidget *save = gtk_button_new_with_label (C_ ("ExportListDialog|", "Save"));
  gtk_widget_add_css_class (save, "suggested-action");
  gtk_box_append (GTK_BOX (buttons), copy);
  gtk_box_append (GTK_BOX (buttons), spacer);
  gtk_box_append (GTK_BOX (buttons), cancel);
  gtk_box_append (GTK_BOX (buttons), save);
  gtk_box_append (box, buttons);
  g_signal_connect_object (copy, "clicked", G_CALLBACK (copy_clicked), window, 0);
  g_signal_connect_object (cancel, "clicked", G_CALLBACK (gtk_window_close), window, G_CONNECT_SWAPPED);
  g_signal_connect_object (save, "clicked", G_CALLBACK (save_clicked), window, 0);
  g_signal_connect_object (view->format, "notify::selected", G_CALLBACK (format_changed), window, 0);
  g_signal_connect_object (view->pattern, "changed", G_CALLBACK (pattern_changed), window, 0);
  format_changed (view->format, NULL, window);
  return window;
}
