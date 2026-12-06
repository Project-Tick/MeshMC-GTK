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

#include "mesh-colors.h"
#include "mesh-settings-page.h"
#include "mesh-widgets.h"

typedef struct
{
  GtkTextView *text;
  MeshLogModel *model;
  GArray *lengths;
} LogWidgets;

static void update_colors (AdwStyleManager *manager, GParamSpec *property, GtkWidget *widget);

static LogWidgets *
log_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-log-view");
}

static GtkTextBuffer *
log_buffer (LogWidgets *view)
{
  return gtk_text_view_get_buffer (view->text);
}

static void
disconnect_model (LogWidgets *view, GtkWidget *widget)
{
  if (view->model)
    {
      g_signal_handlers_disconnect_by_data (mesh_log_model_items (view->model), widget);
      g_clear_object (&view->model);
    }
}

static void
free_log_view (gpointer data)
{
  LogWidgets *view = data;
  g_clear_object (&view->model);
  g_array_unref (view->lengths);
  g_free (view);
}

static GtkTextTag *
level_tag (GtkTextBuffer *buffer, MeshLogLevel level)
{
  static const gchar *const names[] = {
    [MESH_LOG_LAUNCHER] = "Launcher",
    [MESH_LOG_DEBUG] = "Debug",
    [MESH_LOG_WARNING] = "Warning",
    [MESH_LOG_ERROR] = "Error",
    [MESH_LOG_FATAL] = "Fatal",
    [MESH_LOG_MESSAGE] = "Message",
  };
  const gchar *name = level >= 0 && level < G_N_ELEMENTS (names) ? names[level] : NULL;
  return gtk_text_tag_table_lookup (gtk_text_buffer_get_tag_table (buffer), name ? name : "Message");
}

static void
update_colors (AdwStyleManager *manager, GParamSpec *property, GtkWidget *widget)
{
  (void) property;
  LogWidgets *view = log_widgets (widget);
  GtkTextBuffer *buffer = log_buffer (view);
  const gboolean dark = adw_style_manager_get_dark (manager);
  const gboolean high_contrast = adw_style_manager_get_high_contrast (manager);
  const MeshColor background = dark ? (MeshColor){ 0.12, 0.12, 0.12, 1 } : (MeshColor){ 1, 1, 1, 1 };
  static const struct
  {
    MeshLogLevel level;
    const gchar *color;
  } styles[] = {
    { MESH_LOG_LAUNCHER, "purple" },
    { MESH_LOG_DEBUG, "green" },
    { MESH_LOG_WARNING, "orange" },
    { MESH_LOG_ERROR, "red" },
    { MESH_LOG_FATAL, "red" },
  };

  for (guint i = 0; i < G_N_ELEMENTS (styles); ++i)
    {
      const MeshLogLevel level = styles[i].level;
      GtkTextTag *tag = level_tag (buffer, level);
      if (high_contrast)
        g_object_set (tag, "foreground-set", FALSE, NULL);
      else
        {
          GdkRGBA color;
          gdk_rgba_parse (&color, styles[i].color);
          const MeshColor readable = mesh_color_readable ((MeshColor){ color.red, color.green, color.blue, color.alpha },
                                                          background, 4.5);
          color = (GdkRGBA){ readable.red, readable.green, readable.blue, readable.alpha };
          g_object_set (tag, "foreground-rgba", &color, NULL);
        }
      g_object_set (tag, "weight", PANGO_WEIGHT_BOLD, "weight-set",
                    level == MESH_LOG_FATAL || (high_contrast && (level == MESH_LOG_WARNING || level == MESH_LOG_ERROR)), NULL);
    }
}

void
mesh_log_view_scroll_to_bottom (GtkWidget *widget)
{
  LogWidgets *view = log_widgets (widget);
  GtkTextBuffer *buffer = log_buffer (view);
  GtkTextIter end;
  gtk_text_buffer_get_end_iter (buffer, &end);
  GtkTextMark *mark = gtk_text_buffer_get_mark (buffer, "mesh-log-end");
  gtk_text_buffer_move_mark (buffer, mark, &end);
  gtk_text_view_scroll_to_mark (view->text, mark, 0.0, TRUE, 0.0, 1.0);
}

static void
items_changed (GListModel *items, guint position, guint removed, guint added, GtkWidget *widget)
{
  LogWidgets *view = log_widgets (widget);
  GtkTextBuffer *buffer = log_buffer (view);
  GtkAdjustment *vertical = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (widget));
  const gboolean follow = gtk_adjustment_get_upper (vertical) - gtk_adjustment_get_page_size (vertical) - gtk_adjustment_get_value (vertical) <= 1.0;

  GtkTextIter at;
  if (position == view->lengths->len)
    gtk_text_buffer_get_end_iter (buffer, &at);
  else
    {
      gint offset = 0;
      for (guint i = 0; i < position; ++i)
        offset += g_array_index (view->lengths, gint, i);
      gtk_text_buffer_get_iter_at_offset (buffer, &at, offset);
    }
  if (removed)
    {
      GtkTextIter end = at;
      gint count = 0;
      for (guint i = 0; i < removed; ++i)
        count += g_array_index (view->lengths, gint, position + i);
      gtk_text_iter_forward_chars (&end, count);
      gtk_text_buffer_delete (buffer, &at, &end);
      g_array_remove_range (view->lengths, position, removed);
    }
  for (guint i = 0; i < added; ++i)
    {
      g_autoptr (MeshLogLine) line = g_list_model_get_item (items, position + i);
      g_autofree gchar *valid = g_utf8_make_valid (mesh_log_line_text (line), -1);
      GtkTextTag *tag = level_tag (buffer, mesh_log_line_level (line));
      const gint start = gtk_text_iter_get_offset (&at);
      gtk_text_buffer_insert_with_tags (buffer, &at, valid, -1, tag, NULL);
      gtk_text_buffer_insert (buffer, &at, "\n", 1);
      gint length = gtk_text_iter_get_offset (&at) - start;
      g_array_insert_val (view->lengths, position + i, length);
    }
  if (added && follow)
    mesh_log_view_scroll_to_bottom (widget);
}

GtkWidget *
mesh_log_view_new (void)
{
  GtkWidget *widget = gtk_scrolled_window_new ();
  LogWidgets *view = g_new0 (LogWidgets, 1);
  view->lengths = g_array_new (FALSE, FALSE, sizeof (gint));
  view->text = GTK_TEXT_VIEW (gtk_text_view_new ());
  gtk_text_view_set_editable (view->text, FALSE);
  gtk_text_view_set_monospace (view->text, TRUE);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (widget), GTK_WIDGET (view->text));
  g_object_set_data_full (G_OBJECT (widget), "mesh-log-view", view, free_log_view);
  GtkTextBuffer *buffer = log_buffer (view);
  gtk_text_buffer_set_enable_undo (buffer, FALSE);
  const gchar *names[] = { "Launcher", "Debug", "Warning", "Error", "Fatal", "Message" };
  for (guint i = 0; i < G_N_ELEMENTS (names); ++i)
    gtk_text_buffer_create_tag (buffer, names[i], NULL);
  GtkTextIter start;
  gtk_text_buffer_get_start_iter (buffer, &start);
  gtk_text_buffer_create_mark (buffer, "mesh-log-end", &start, FALSE);
  AdwStyleManager *manager = adw_style_manager_get_default ();
  g_signal_connect_object (manager, "notify::dark", G_CALLBACK (update_colors), widget, 0);
  g_signal_connect_object (manager, "notify::high-contrast", G_CALLBACK (update_colors), widget, 0);
  update_colors (manager, NULL, widget);
  mesh_log_view_set_wrap (widget, TRUE);
  return widget;
}

void
mesh_log_view_set_model (GtkWidget *widget, MeshLogModel *model)
{
  LogWidgets *view = log_widgets (widget);
  if (model == view->model)
    return;
  disconnect_model (view, widget);
  gtk_text_buffer_set_text (log_buffer (view), "", 0);
  g_array_set_size (view->lengths, 0);
  if (model)
    {
      view->model = g_object_ref (model);
      GListModel *items = mesh_log_model_items (model);
      g_signal_connect_object (items, "items-changed", G_CALLBACK (items_changed), widget, 0);
      mesh_log_view_set_wrap (widget, mesh_log_model_wrap (model));
      items_changed (items, 0, 0, g_list_model_get_n_items (items), widget);
    }
}

MeshLogModel *
mesh_log_view_model (GtkWidget *widget)
{
  return log_widgets (widget)->model;
}

void
mesh_log_view_set_wrap (GtkWidget *widget, gboolean wrap)
{
  LogWidgets *view = log_widgets (widget);
  gtk_text_view_set_wrap_mode (view->text, wrap ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (widget), wrap ? GTK_POLICY_NEVER : GTK_POLICY_AUTOMATIC,
                                  GTK_POLICY_AUTOMATIC);
}

gboolean
mesh_log_view_find (GtkWidget *widget, const gchar *query, gboolean reverse)
{
  LogWidgets *view = log_widgets (widget);
  GtkTextBuffer *buffer = log_buffer (view);
  GtkTextIter from, to, match_start, match_end;
  if (!query || !*query)
    return FALSE;
  gtk_text_buffer_get_selection_bounds (buffer, &from, &to);
  const GtkTextSearchFlags flags = GTK_TEXT_SEARCH_CASE_INSENSITIVE | GTK_TEXT_SEARCH_TEXT_ONLY;
  gboolean found = reverse
                       ? gtk_text_iter_backward_search (&from, query, flags, &match_start, &match_end, NULL)
                       : gtk_text_iter_forward_search (&to, query, flags, &match_start, &match_end, NULL);
  if (found)
    {
      gtk_text_buffer_select_range (buffer, &match_start, &match_end);
      gtk_text_view_scroll_to_mark (view->text, gtk_text_buffer_get_insert (buffer), 0.0, FALSE, 0.0, 0.0);
    }
  return found;
}

static void
update_font (GtkWidget *widget, MeshSettings *settings)
{
  g_autofree gchar *font = setting_string (settings, "ConsoleFont");
  const gint size = setting_integer (settings, "ConsoleFontSize");
  GtkTextBuffer *buffer = log_buffer (log_widgets (widget));
  const MeshLogLevel levels[] = {
    MESH_LOG_LAUNCHER,
    MESH_LOG_DEBUG,
    MESH_LOG_WARNING,
    MESH_LOG_ERROR,
    MESH_LOG_FATAL,
    MESH_LOG_MESSAGE,
  };
  for (guint i = 0; i < G_N_ELEMENTS (levels); ++i)
    g_object_set (level_tag (buffer, levels[i]), "family", *font ? font : NULL, "family-set", *font != '\0',
                  "size-points", (gdouble) (size > 0 ? size : 11), NULL);
}

static void
font_setting_reset (MeshSettings *settings, MeshSetting *setting, GtkWidget *widget)
{
  const gchar *key = mesh_setting_id (setting);
  if (g_str_equal (key, "ConsoleFont") || g_str_equal (key, "ConsoleFontSize"))
    update_font (widget, settings);
}

static void
font_setting_changed (MeshSettings *settings, MeshSetting *setting, GVariant *value, GtkWidget *widget)
{
  (void) value;
  font_setting_reset (settings, setting, widget);
}

void
mesh_log_view_bind_font (GtkWidget *widget, MeshSettings *settings)
{
  g_signal_connect_object (settings, "setting-changed", G_CALLBACK (font_setting_changed), widget, 0);
  g_signal_connect_object (settings, "setting-reset", G_CALLBACK (font_setting_reset), widget, 0);
  update_font (widget, settings);
}
