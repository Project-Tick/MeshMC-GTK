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

#include "mesh-news-entry.h"

#include <stdio.h>
#include <string.h>

#include "mesh-i18n.h"

struct _MeshNewsEntry
{
  GObject parent;
  gchar *title;
  gchar *content;
  gchar *link;
  gchar *author;
  GDateTime *date;
};

G_DEFINE_TYPE (MeshNewsEntry, mesh_news_entry, G_TYPE_OBJECT)
static void
finalize (GObject *object)
{
  MeshNewsEntry *entry = MESH_NEWS_ENTRY (object);
  g_free (entry->title);
  g_free (entry->content);
  g_free (entry->link);
  g_free (entry->author);
  g_clear_pointer (&entry->date, g_date_time_unref);
  G_OBJECT_CLASS (mesh_news_entry_parent_class)->finalize (object);
}
static void
mesh_news_entry_class_init (MeshNewsEntryClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}
static void
mesh_news_entry_init (MeshNewsEntry *entry)
{
  (void) entry;
}

const gchar *
mesh_news_entry_title (MeshNewsEntry *entry)
{
  return entry->title ? entry->title : C_ ("NewsEntry|", "Untitled");
}
const gchar *
mesh_news_entry_content (MeshNewsEntry *entry)
{
  return entry->content ? entry->content : C_ ("NewsEntry|", "No content.");
}
const gchar *
mesh_news_entry_link (MeshNewsEntry *entry)
{
  return entry->link ? entry->link : "";
}
const gchar *
mesh_news_entry_author (MeshNewsEntry *entry)
{
  return entry->author ? entry->author : C_ ("NewsEntry|", "Unknown Author");
}
GDateTime *
mesh_news_entry_date (MeshNewsEntry *entry)
{
  return entry->date;
}

static GDateTime *
parse_date (const gchar *text)
{
  g_autoptr (GDateTime) iso = g_date_time_new_from_iso8601 (text, NULL);
  if (iso)
    return g_steal_pointer (&iso);
  const gchar *comma = strchr (text, ',');
  if (comma)
    text = comma + 1;
  gint day, year, hour, minute, second;
  gchar month[4], zone[8] = "";
  if (sscanf (text, "%2d %3s %4d %2d:%2d:%2d %7s", &day, month, &year, &hour, &minute, &second, zone) < 6 ||
      year < 1 || day < 1 || day > 31 || hour < 0 || hour > 23 || minute < 0 || minute > 59 || second < 0 || second > 59)
    return NULL;
  static const gchar *const months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  guint index = 0;
  while (index < G_N_ELEMENTS (months) && g_ascii_strcasecmp (month, months[index]))
    ++index;
  if (index == G_N_ELEMENTS (months))
    return NULL;
  gint offset = 0;
  if ((zone[0] == '+' || zone[0] == '-') && strlen (zone) == 5)
    {
      gint64 value;
      if (g_ascii_string_to_signed (zone + 1, 10, 0, 2359, &value, NULL) && value % 100 < 60)
        offset = (value / 100 * 60 + value % 100) * 60 * (zone[0] == '-' ? -1 : 1);
    }
  g_autoptr (GTimeZone) tz = g_time_zone_new_offset (offset);
  return g_date_time_new (tz, year, index + 1, day, hour, minute, second);
}

typedef enum
{
  NONE,
  TITLE,
  DESCRIPTION,
  CONTENT,
  LINK,
  AUTHOR,
  DATE
} Field;
typedef struct
{
  GPtrArray *entries;
  MeshNewsEntry *entry;
  GString *text;
  guint depth;
  guint entry_depth;
  guint field_depth;
  Field field;
  gboolean root_seen;
} Parse;

static const gchar *
attribute (const gchar **keys, const gchar **values, const gchar *name)
{
  for (guint i = 0; keys[i]; ++i)
    if (g_str_equal (keys[i], name))
      return values[i];
  return NULL;
}

static gchar *
safe_link (const gchar *link)
{
  g_autoptr (GUri) uri = g_uri_parse (link, G_URI_FLAGS_NONE, NULL);
  if (uri && g_uri_get_host (uri) && !g_uri_get_userinfo (uri) &&
      (g_strcmp0 (g_uri_get_scheme (uri), "https") == 0 || g_strcmp0 (g_uri_get_scheme (uri), "http") == 0))
    return g_strdup (link);
  return NULL;
}

static void
start_element (GMarkupParseContext *context, const gchar *name, const gchar **keys, const gchar **values, gpointer data, GError **error)
{
  (void) context;
  Parse *parse = data;
  if (++parse->depth > 64)
    {
      g_set_error_literal (error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT, "News XML is nested too deeply");
      return;
    }
  const gchar *colon = strrchr (name, ':');
  const gchar *local = colon ? colon + 1 : name;
  if (parse->depth == 1)
    {
      if (parse->root_seen || !(g_str_equal (local, "rss") || g_str_equal (local, "RDF") || g_str_equal (local, "feed")))
        g_set_error_literal (error, G_MARKUP_ERROR, G_MARKUP_ERROR_INVALID_CONTENT, "Expected RSS or Atom news feed");
      parse->root_seen = TRUE;
      return;
    }
  if (!parse->entry && (g_str_equal (local, "item") || g_str_equal (local, "entry")))
    {
      parse->entry = g_object_new (MESH_TYPE_NEWS_ENTRY, NULL);
      parse->entry_depth = parse->depth;
    }
  else if (parse->entry && parse->depth == parse->entry_depth + 1)
    {
      Field field = NONE;
      if (g_str_equal (local, "title"))
        field = TITLE;
      else if (g_str_equal (local, "description") || g_str_equal (local, "summary"))
        field = DESCRIPTION;
      else if (g_str_equal (local, "encoded") || g_str_equal (local, "content"))
        field = CONTENT;
      else if (g_str_equal (local, "link"))
        {
          const gchar *href = attribute (keys, values, "href");
          const gchar *rel = attribute (keys, values, "rel");
          if (href)
            {
              if ((!rel || g_str_equal (rel, "alternate")) && !parse->entry->link)
                parse->entry->link = safe_link (href);
            }
          else
            field = LINK;
        }
      else if (g_str_equal (local, "creator") || g_str_equal (local, "author"))
        field = AUTHOR;
      else if (g_str_equal (local, "pubDate") || g_str_equal (local, "published") || g_str_equal (local, "updated"))
        field = DATE;
      if (field != NONE)
        {
          parse->field = field;
          parse->field_depth = parse->depth;
          g_string_truncate (parse->text, 0);
        }
    }
}

static void
end_element (GMarkupParseContext *context, const gchar *name, gpointer data, GError **error)
{
  (void) context;
  (void) name;
  (void) error;
  Parse *parse = data;
  if (parse->field != NONE && parse->depth == parse->field_depth)
    {
      gchar *value = g_strstrip (parse->text->str);
      MeshNewsEntry *entry = parse->entry;
      if (parse->field == TITLE && !entry->title)
        entry->title = g_strdup (value);
      if (parse->field == AUTHOR && !entry->author)
        entry->author = g_strdup (value);
      if (parse->field == LINK && !entry->link)
        entry->link = safe_link (value);
      if (parse->field == DATE && !entry->date)
        entry->date = parse_date (value);
      if (parse->field == CONTENT || (parse->field == DESCRIPTION && !entry->content))
        {
          g_set_str (&entry->content, value);
        }
      parse->field = NONE;
    }
  if (parse->entry && parse->depth == parse->entry_depth)
    g_ptr_array_add (parse->entries, g_steal_pointer (&parse->entry));
  --parse->depth;
}

static void
text (GMarkupParseContext *context, const gchar *text, gsize length, gpointer data, GError **error)
{
  (void) context;
  (void) error;
  Parse *parse = data;
  if (parse->field != NONE)
    g_string_append_len (parse->text, text, length);
}

GPtrArray *
mesh_news_parse_feed (GBytes *bytes, GError **error)
{
  gsize size = 0;
  const gchar *body = g_bytes_get_data (bytes, &size);
  if (!size || size > 4 * 1024 * 1024)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid news feed size");
      return NULL;
    }
  g_autoptr (GPtrArray) entries = g_ptr_array_new_with_free_func (g_object_unref);
  g_autoptr (GString) buffer = g_string_new (NULL);
  Parse data = { .entries = entries, .text = buffer };
  const GMarkupParser parser = { .start_element = start_element, .end_element = end_element, .text = text };
  g_autoptr (GMarkupParseContext) context = g_markup_parse_context_new (&parser, G_MARKUP_TREAT_CDATA_AS_TEXT, &data, NULL);
  gboolean valid = g_markup_parse_context_parse (context, body, size, error) &&
                   g_markup_parse_context_end_parse (context, error);
  g_clear_object (&data.entry);
  return valid ? g_steal_pointer (&entries) : NULL;
}
