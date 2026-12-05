#include <adwaita.h>

#include "mesh-colors.h"
#include "mesh-widgets.h"

typedef struct
{
  GtkTextView *text;
  MeshLogModel *model;
  GArray *lengths;
  GHashTable *colors;
  GdkRGBA background;
  gboolean has_background;
  gchar *family;
  gint size;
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
  g_clear_pointer (&view->colors, g_hash_table_unref);
  g_array_unref (view->lengths);
  g_free (view->family);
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
  MeshColor back = dark ? (MeshColor){ 0.12, 0.12, 0.12, 1 } : (MeshColor){ 1, 1, 1, 1 };
  if (view->has_background)
    back = (MeshColor){ view->background.red, view->background.green, view->background.blue, view->background.alpha };
  GdkRGBA fatal_back;
  const GdkRGBA *override = view->colors ? g_hash_table_lookup (view->colors, "FatalHighlight") : NULL;
  if (override)
    fatal_back = *override;
  else
    gdk_rgba_parse (&fatal_back, "black");
  static const struct
  {
    MeshLogLevel level;
    const gchar *name;
    const gchar *fallback;
  } styles[] = {
    { MESH_LOG_LAUNCHER, "Launcher", "purple" },
    { MESH_LOG_DEBUG, "Debug", "green" },
    { MESH_LOG_WARNING, "Warning", "orange" },
    { MESH_LOG_ERROR, "Error", "red" },
    { MESH_LOG_FATAL, "Fatal", "red" },
    { MESH_LOG_MESSAGE, "Message", NULL },
  };

  for (guint i = 0; i < G_N_ELEMENTS (styles); ++i)
    {
      GtkTextTag *tag = level_tag (buffer, styles[i].level);
      const gboolean fatal = styles[i].level == MESH_LOG_FATAL;
      GdkRGBA color;
      override = view->colors ? g_hash_table_lookup (view->colors, styles[i].name) : NULL;
      if (override || styles[i].fallback)
        {
          if (override)
            color = *override;
          else
            gdk_rgba_parse (&color, styles[i].fallback);
          MeshColor bg = fatal ? (MeshColor){ fatal_back.red, fatal_back.green, fatal_back.blue, fatal_back.alpha } : back;
          MeshColor readable = mesh_color_readable ((MeshColor){ color.red, color.green, color.blue, color.alpha }, bg, 4.5);
          color = (GdkRGBA){ readable.red, readable.green, readable.blue, readable.alpha };
          g_object_set (tag, "foreground-rgba", &color, NULL);
        }
      else
        g_object_set (tag, "foreground-set", FALSE, NULL);
      if (fatal)
        g_object_set (tag, "background-rgba", &fatal_back, NULL);
      g_object_set (tag, "family", view->family, "size-points", (gdouble) MAX (1, view->size),
                    "family-set", view->family != NULL, "size-set", view->size > 0, NULL);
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

void
mesh_log_view_add_provider (GtkWidget *widget, GtkStyleProvider *provider)
{
  gtk_style_context_add_provider (gtk_widget_get_style_context (GTK_WIDGET (log_widgets (widget)->text)),
                                  provider, GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
}

void
mesh_log_view_set_palette (GtkWidget *widget, const GdkRGBA *background)
{
  LogWidgets *view = log_widgets (widget);
  view->has_background = background != NULL;
  if (background)
    view->background = *background;
  update_colors (adw_style_manager_get_default (), NULL, widget);
}

void
mesh_log_view_set_style (GtkWidget *widget, const gchar *family, gint size, GHashTable *colors)
{
  LogWidgets *view = log_widgets (widget);
  g_free (view->family);
  view->family = g_strdup (family);
  view->size = size;
  g_clear_pointer (&view->colors, g_hash_table_unref);
  if (colors)
    {
      GHashTableIter iter;
      gpointer name, color;
      view->colors = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, (GDestroyNotify) gdk_rgba_free);
      g_hash_table_iter_init (&iter, colors);
      while (g_hash_table_iter_next (&iter, &name, &color))
        g_hash_table_insert (view->colors, g_strdup (name), gdk_rgba_copy (color));
    }
  update_colors (adw_style_manager_get_default (), NULL, widget);
}
