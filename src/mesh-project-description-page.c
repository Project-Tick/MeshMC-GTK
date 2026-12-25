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

#include <libxml/HTMLparser.h>

#include "mesh-widgets.h"

#ifdef MESH_MODPLATFORM_HTTP
#include "mesh-download.h"
#endif

typedef struct
{
  GtkTextView *text;
  GtkTextBuffer *buffer;
  SoupSession *session;
  MeshHttpCache *cache;
  gchar *bucket;
  gchar *base_uri;
  GHashTable *images;
  GPtrArray *pictures;
  GCancellable *requests;
  MeshDescriptionLinkActivated link;
  gpointer link_data;
} DescriptionWidgets;

typedef struct
{
  GtkPicture *widget;
  gchar *uri;
  gint width;
} DescriptionPicture;

static DescriptionWidgets *
description_widgets (GtkWidget *widget)
{
  return g_object_get_data (G_OBJECT (widget), "mesh-project-description");
}

static void
picture_free (gpointer data)
{
  DescriptionPicture *picture = data;
  g_object_unref (picture->widget);
  g_free (picture->uri);
  g_free (picture);
}

static void
description_free (gpointer data)
{
  DescriptionWidgets *view = data;
  g_cancellable_cancel (view->requests);
  g_object_unref (view->requests);
  g_hash_table_unref (view->images);
  g_ptr_array_unref (view->pictures);
  g_clear_object (&view->session);
  g_clear_object (&view->cache);
  g_free (view->bucket);
  g_free (view->base_uri);
  g_object_unref (view->buffer);
  g_free (view);
}

static gchar *
resolve_uri (DescriptionWidgets *view, const gchar *value)
{
  if (!value || !*value)
    return NULL;
  if (view->base_uri)
    return g_uri_resolve_relative (view->base_uri, value, G_URI_FLAGS_PARSE_RELAXED, NULL);
  return g_uri_peek_scheme (value) ? g_strdup (value) : NULL;
}

static gboolean
is_web_uri (const gchar *uri)
{
  const gchar *scheme = uri ? g_uri_peek_scheme (uri) : NULL;
  return scheme && (g_ascii_strcasecmp (scheme, "https") == 0 || g_ascii_strcasecmp (scheme, "http") == 0);
}

static void
update_pictures (GtkWidget *widget)
{
  DescriptionWidgets *view = description_widgets (widget);
  GtkAdjustment *horizontal = gtk_scrolled_window_get_hadjustment (GTK_SCROLLED_WINDOW (widget));
  gint available = MAX (1, (gint) gtk_adjustment_get_page_size (horizontal) - gtk_text_view_get_left_margin (view->text) - gtk_text_view_get_right_margin (view->text));
  if (available == 1)
    available = MAX (1, gtk_widget_get_width (widget));
  for (guint i = 0; i < view->pictures->len; ++i)
    {
      DescriptionPicture *picture = g_ptr_array_index (view->pictures, i);
      GdkPixbuf *original = g_hash_table_lookup (view->images, picture->uri);
      if (!original)
        continue;
      gint width = MIN (available, gdk_pixbuf_get_width (original));
      if (width == picture->width)
        continue;
      picture->width = width;
      gint height = MAX (1, gdk_pixbuf_get_height (original) * width / gdk_pixbuf_get_width (original));
      g_autoptr (GdkPixbuf) scaled = width == gdk_pixbuf_get_width (original)
                                         ? g_object_ref (original)
                                         : gdk_pixbuf_scale_simple (original, width, height, GDK_INTERP_BILINEAR);
      g_autoptr (GBytes) pixels = gdk_pixbuf_read_pixel_bytes (scaled);
      GdkMemoryFormat format = gdk_pixbuf_get_has_alpha (scaled) ? GDK_MEMORY_R8G8B8A8 : GDK_MEMORY_R8G8B8;
      g_autoptr (GdkTexture) texture = gdk_memory_texture_new (width, height, format, pixels,
                                                               (gsize) gdk_pixbuf_get_rowstride (scaled));
      gtk_picture_set_paintable (picture->widget, GDK_PAINTABLE (texture));
      gtk_widget_set_size_request (GTK_WIDGET (picture->widget), width, height);
      gtk_widget_set_visible (GTK_WIDGET (picture->widget), TRUE);
    }
}

static void
width_changed (GtkAdjustment *adjustment, GParamSpec *property, GtkWidget *widget)
{
  (void) adjustment;
  (void) property;
  update_pictures (widget);
}

#ifdef MESH_MODPLATFORM_HTTP
typedef struct
{
  GWeakRef widget;
  gchar *uri;
  gchar *path;
  GCancellable *generation;
} DescriptionRequest;

static void
image_size (GdkPixbufLoader *loader, gint width, gint height, gboolean *oversized)
{
  if (width <= 0 || height <= 0 || width > 4000 || height > 4000)
    {
      *oversized = TRUE;
      gdk_pixbuf_loader_set_size (loader, 1, 1);
    }
}

static GdkPixbuf *
decode_picture (GBytes *bytes)
{
  g_autoptr (GdkPixbufLoader) loader = gdk_pixbuf_loader_new ();
  gboolean oversized = FALSE;
  g_signal_connect (loader, "size-prepared", G_CALLBACK (image_size), &oversized);
  gsize length = 0;
  const guint8 *data = g_bytes_get_data (bytes, &length);
  gboolean wrote = gdk_pixbuf_loader_write (loader, data, length, NULL);
  gboolean closed = gdk_pixbuf_loader_close (loader, NULL);
  GdkPixbuf *pixbuf = wrote && closed && !oversized ? gdk_pixbuf_loader_get_pixbuf (loader) : NULL;
  return pixbuf ? g_object_ref (pixbuf) : NULL;
}

static void
picture_downloaded (GObject *source, GAsyncResult *result, gpointer data)
{
  DescriptionRequest *request = data;
  g_autoptr (GtkWidget) widget = g_weak_ref_get (&request->widget);
  g_autoptr (MeshNetResponse) response = mesh_net_action_run_finish (MESH_NET_ACTION (source), result, NULL);
  DescriptionWidgets *view = widget ? description_widgets (widget) : NULL;
  if (view && response && view->requests == request->generation)
    {
      g_autoptr (GBytes) bytes = response->body ? g_bytes_ref (response->body) : NULL;
      if (!bytes && request->path)
        {
          g_autoptr (GFile) file = g_file_new_for_path (request->path);
          bytes = g_file_load_bytes (file, NULL, NULL, NULL);
        }
      GdkPixbuf *picture = bytes && g_bytes_get_size (bytes) <= 16 * 1024 * 1024 ? decode_picture (bytes) : NULL;
      if (picture)
        {
          g_hash_table_insert (view->images, g_strdup (request->uri), picture);
          update_pictures (widget);
        }
    }
  g_weak_ref_clear (&request->widget);
  g_object_unref (request->generation);
  g_free (request->uri);
  g_free (request->path);
  g_free (request);
}
#endif

static void
request_picture (GtkWidget *widget, const gchar *uri)
{
#ifdef MESH_MODPLATFORM_HTTP
  DescriptionWidgets *view = description_widgets (widget);
  if (!view->session || g_hash_table_contains (view->images, uri))
    return;
  for (guint i = 0; i + 1 < view->pictures->len; ++i)
    if (g_str_equal (((DescriptionPicture *) view->pictures->pdata[i])->uri, uri))
      return;

  g_autoptr (MeshCacheEntry) entry = NULL;
  if (view->cache && mesh_http_cache_base_path (view->cache, view->bucket))
    {
      g_autofree gchar *hash = g_compute_checksum_for_string (G_CHECKSUM_SHA1, uri, -1);
      g_autofree gchar *key = g_strconcat ("images/", hash, NULL);
      entry = mesh_http_cache_resolve (view->cache, view->bucket, key, NULL);
    }
  const MeshDownloadOptions options = {
    .uri = uri,
    .cache = view->cache,
    .entry = entry,
    .flags = MESH_DOWNLOAD_NO_MIRRORS,
    .validation = { .has_maximum_size = TRUE, .maximum_size = 16 * 1024 * 1024 },
  };
  g_autoptr (MeshNetAction) action = mesh_download_new (view->session, &options);
  DescriptionRequest *request = g_new0 (DescriptionRequest, 1);
  g_weak_ref_init (&request->widget, widget);
  request->generation = g_object_ref (view->requests);
  request->uri = g_strdup (uri);
  request->path = entry ? g_strdup (mesh_cache_entry_path (entry)) : NULL;
  mesh_net_action_run_async (action, view->requests, NULL, NULL, picture_downloaded, request);
#else
  (void) widget;
  (void) uri;
#endif
}

static void
insert_picture (GtkWidget *widget, GtkTextIter *at, xmlNode *node)
{
  DescriptionWidgets *view = description_widgets (widget);
  xmlChar *source = xmlGetProp (node, BAD_CAST "src");
  g_autofree gchar *uri = resolve_uri (view, (const gchar *) source);
  xmlFree (source);
  if (!is_web_uri (uri) || view->pictures->len >= 48)
    return;
  xmlChar *alt = xmlGetProp (node, BAD_CAST "alt");
  GtkPicture *picture = GTK_PICTURE (gtk_picture_new ());
  gtk_picture_set_alternative_text (picture, (const gchar *) alt);
  xmlFree (alt);
  gtk_widget_set_visible (GTK_WIDGET (picture), FALSE);
  GtkTextChildAnchor *anchor = gtk_text_buffer_create_child_anchor (view->buffer, at);
  gtk_text_view_add_child_at_anchor (view->text, GTK_WIDGET (picture), anchor);
  DescriptionPicture *record = g_new0 (DescriptionPicture, 1);
  record->widget = g_object_ref (picture);
  record->uri = g_steal_pointer (&uri);
  g_ptr_array_add (view->pictures, record);
  request_picture (widget, record->uri);
}

static void
line_break (GtkTextBuffer *buffer, GtkTextIter *iter)
{
  GtkTextIter previous = *iter;
  if (gtk_text_iter_backward_char (&previous) && gtk_text_iter_get_char (&previous) != '\n')
    gtk_text_buffer_insert (buffer, iter, "\n", -1);
}

static gboolean
tag_is (xmlNode *node, const gchar *name)
{
  return xmlStrcasecmp (node->name, BAD_CAST name) == 0;
}

static void
render_nodes (GtkWidget *widget, GtkTextIter *at, xmlNode *node, guint depth, gboolean preformatted)
{
  DescriptionWidgets *view = description_widgets (widget);
  GtkTextBuffer *buffer = view->buffer;
  if (depth > 80)
    return;
  for (; node; node = node->next)
    {
      if (node->type == XML_TEXT_NODE)
        {
          const gchar *text = (const gchar *) node->content;
          if (!text)
            continue;
          if (preformatted)
            gtk_text_buffer_insert (buffer, at, text, -1);
          else
            {
              GString *collapsed = g_string_new (NULL);
              GtkTextIter previous = *at;
              gboolean space = !gtk_text_iter_backward_char (&previous) ||
                               g_unichar_isspace (gtk_text_iter_get_char (&previous));
              for (const gchar *ch = text; *ch; ++ch)
                {
                  gboolean whitespace = g_ascii_isspace (*ch);
                  if (!whitespace || !space)
                    g_string_append_c (collapsed, whitespace ? ' ' : *ch);
                  space = whitespace;
                }
              gtk_text_buffer_insert (buffer, at, collapsed->str, -1);
              g_string_free (collapsed, TRUE);
            }
          continue;
        }
      if (node->type != XML_ELEMENT_NODE || tag_is (node, "head") || tag_is (node, "script") ||
          tag_is (node, "style") || tag_is (node, "iframe"))
        continue;
      if (tag_is (node, "img"))
        {
          insert_picture (widget, at, node);
          continue;
        }
      if (tag_is (node, "br"))
        {
          gtk_text_buffer_insert (buffer, at, "\n", -1);
          continue;
        }
      const gchar *name = (const gchar *) node->name;
      gboolean heading = name[0] == 'h' && name[1] >= '1' && name[1] <= '6' && name[2] == '\0';
      gboolean code_block = tag_is (node, "pre");
      gboolean item = tag_is (node, "li");
      gboolean block = heading || code_block || item || tag_is (node, "p") || tag_is (node, "div") ||
                       tag_is (node, "tr") || tag_is (node, "blockquote") || tag_is (node, "hr");
      if (block)
        line_break (buffer, at);
      if (item)
        gtk_text_buffer_insert (buffer, at, "• ", -1);
      gint start_offset = gtk_text_iter_get_offset (at);
      render_nodes (widget, at, node->children, depth + 1, preformatted || code_block);
      GtkTextIter start;
      gtk_text_buffer_get_iter_at_offset (buffer, &start, start_offset);
      const gchar *tag = heading ? "heading" : tag_is (node, "b") || tag_is (node, "strong") ? "bold"
                                           : tag_is (node, "i") || tag_is (node, "em")       ? "italic"
                                           : code_block || tag_is (node, "code")             ? "code"
                                           : tag_is (node, "s") || tag_is (node, "del")      ? "strike"
                                                                                             : NULL;
      if (tag)
        gtk_text_buffer_apply_tag_by_name (buffer, tag, &start, at);
      if (tag_is (node, "a"))
        {
          xmlChar *href = xmlGetProp (node, BAD_CAST "href");
          g_autofree gchar *uri = resolve_uri (view, (const gchar *) href);
          xmlFree (href);
          if (is_web_uri (uri))
            {
              GtkTextTag *link = gtk_text_buffer_create_tag (buffer, NULL, "underline", PANGO_UNDERLINE_SINGLE, NULL);
              g_object_set_data_full (G_OBJECT (link), "mesh-description-uri", g_steal_pointer (&uri), g_free);
              gtk_text_buffer_apply_tag (buffer, link, &start, at);
            }
        }
      if (tag_is (node, "td") || tag_is (node, "th"))
        gtk_text_buffer_insert (buffer, at, "\t", -1);
      if (block)
        line_break (buffer, at);
    }
}

static void
link_released (GtkGestureClick *gesture, gint presses, gdouble x, gdouble y, GtkWidget *widget)
{
  (void) gesture;
  if (presses != 1)
    return;
  DescriptionWidgets *view = description_widgets (widget);
  gint bx, by, trailing = 0;
  GtkTextIter at;
  gtk_text_view_window_to_buffer_coords (view->text, GTK_TEXT_WINDOW_WIDGET, (gint) x, (gint) y, &bx, &by);
  if (!view->link || gtk_text_buffer_get_has_selection (view->buffer) ||
      !gtk_text_view_get_iter_at_position (view->text, &at, &trailing, bx, by))
    return;
  GSList *tags = gtk_text_iter_get_tags (&at);
  for (GSList *item = tags; item; item = item->next)
    {
      const gchar *uri = g_object_get_data (G_OBJECT (item->data), "mesh-description-uri");
      if (uri)
        {
          g_autofree gchar *copy = g_strdup (uri);
          view->link (widget, copy, view->link_data);
          break;
        }
    }
  g_slist_free (tags);
}

static GtkTextBuffer *
description_buffer_new (void)
{
  GtkTextBuffer *buffer = gtk_text_buffer_new (NULL);
  gtk_text_buffer_set_enable_undo (buffer, FALSE);
  gtk_text_buffer_create_tag (buffer, "heading", "weight", PANGO_WEIGHT_BOLD, "scale", 1.2, NULL);
  gtk_text_buffer_create_tag (buffer, "bold", "weight", PANGO_WEIGHT_BOLD, NULL);
  gtk_text_buffer_create_tag (buffer, "italic", "style", PANGO_STYLE_ITALIC, NULL);
  gtk_text_buffer_create_tag (buffer, "code", "family", "monospace", NULL);
  gtk_text_buffer_create_tag (buffer, "strike", "strikethrough", TRUE, NULL);
  return buffer;
}

GtkWidget *
mesh_project_description_page_new (SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *widget = gtk_scrolled_window_new ();
  DescriptionWidgets *view = g_new0 (DescriptionWidgets, 1);
  view->session = session ? g_object_ref (session) : NULL;
  view->cache = cache ? g_object_ref (cache) : NULL;
  view->bucket = g_strdup ("ContentImages");
  view->requests = g_cancellable_new ();
  view->images = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_object_unref);
  view->pictures = g_ptr_array_new_with_free_func (picture_free);
  view->buffer = description_buffer_new ();
  view->text = GTK_TEXT_VIEW (gtk_text_view_new_with_buffer (view->buffer));
  gtk_text_view_set_editable (view->text, FALSE);
  gtk_text_view_set_cursor_visible (view->text, FALSE);
  gtk_text_view_set_wrap_mode (view->text, GTK_WRAP_WORD_CHAR);
  gtk_text_view_set_left_margin (view->text, 6);
  gtk_text_view_set_right_margin (view->text, 6);
  gtk_scrolled_window_set_policy (GTK_SCROLLED_WINDOW (widget), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (widget), GTK_WIDGET (view->text));
  g_object_set_data_full (G_OBJECT (widget), "mesh-project-description", view, description_free);
  GtkGesture *click = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (click), GDK_BUTTON_PRIMARY);
  g_signal_connect_object (click, "released", G_CALLBACK (link_released), widget, 0);
  gtk_widget_add_controller (GTK_WIDGET (view->text), GTK_EVENT_CONTROLLER (click));
  GtkAdjustment *horizontal = gtk_scrolled_window_get_hadjustment (GTK_SCROLLED_WINDOW (widget));
  g_signal_connect_object (horizontal, "notify::page-size", G_CALLBACK (width_changed), widget, 0);
  return widget;
}

void
mesh_project_description_page_set_link_handler (GtkWidget *widget, MeshDescriptionLinkActivated callback, gpointer data)
{
  DescriptionWidgets *view = description_widgets (widget);
  view->link = callback;
  view->link_data = data;
}

void
mesh_project_description_page_set_cache_bucket (GtkWidget *widget, const gchar *bucket)
{
  g_set_str (&description_widgets (widget)->bucket, bucket ? bucket : "ContentImages");
}

void
mesh_project_description_page_set_html (GtkWidget *widget, const gchar *html, const gchar *base_uri)
{
  DescriptionWidgets *view = description_widgets (widget);
  g_cancellable_cancel (view->requests);
  g_clear_object (&view->requests);
  view->requests = g_cancellable_new ();
  g_ptr_array_set_size (view->pictures, 0);
  g_hash_table_remove_all (view->images);
  g_clear_object (&view->buffer);
  view->buffer = description_buffer_new ();
  gtk_text_view_set_buffer (view->text, view->buffer);
  g_set_str (&view->base_uri, base_uri);
  if (!html || !*html)
    return;
  gsize length = strlen (html);
  if (length > G_MAXINT)
    return;
  htmlDocPtr doc = htmlReadMemory (html, (gint) length, base_uri, "UTF-8",
                                   HTML_PARSE_RECOVER | HTML_PARSE_NONET | HTML_PARSE_NOERROR | HTML_PARSE_NOWARNING);
  if (!doc)
    return;
  GtkTextIter at;
  gtk_text_buffer_get_start_iter (view->buffer, &at);
  render_nodes (widget, &at, xmlDocGetRootElement (doc), 0, FALSE);
  xmlFreeDoc (doc);
  update_pictures (widget);
}
