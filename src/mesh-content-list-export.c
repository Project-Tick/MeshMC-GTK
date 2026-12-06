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

#include "mesh-content-list-export.h"
#include "mesh-json.h"

static gchar *
escaped (const gchar *text, MeshListFormat format)
{
  text = text ? text : "";
  if (format == MESH_LIST_HTML)
    return g_markup_escape_text (text, -1);
  g_autoptr (GString) out = g_string_new (NULL);
  gboolean csv_quote = format == MESH_LIST_CSV && strpbrk (text, ",\"\r\n");
  if (csv_quote)
    g_string_append_c (out, '"');
  for (const gchar *p = text; *p; ++p)
    {
      if (format == MESH_LIST_MARKDOWN && strchr ("\\`*_{}[]<>()#+-.!|", *p))
        g_string_append_c (out, '\\');
      if (csv_quote && *p == '"')
        g_string_append_c (out, '"');
      g_string_append_c (out, *p);
    }
  if (csv_quote)
    g_string_append_c (out, '"');
  return g_string_free_and_steal (g_steal_pointer (&out));
}

static gchar *
render_json (GPtrArray *items, MeshListFields fields)
{
  g_autoptr (JsonNode) root = json_node_new (JSON_NODE_ARRAY);
  JsonArray *list = json_array_new ();
  json_node_take_array (root, list);
  for (guint i = 0; i < items->len; ++i)
    {
      const MeshContentListItem *item = items->pdata[i];
      JsonObject *entry = json_object_new ();
      json_object_set_string_member (entry, "name", item->name);
      if (fields & MESH_LIST_URL)
        mesh_json_write_string (entry, "url", item->url);
      if (fields & MESH_LIST_VERSION)
        mesh_json_write_string (entry, "version", item->version);
      if ((fields & MESH_LIST_AUTHORS) && item->authors && *item->authors)
        mesh_json_write_string_list (entry, "authors", item->authors);
      if (fields & MESH_LIST_FILENAME)
        json_object_set_string_member (entry, "filename", item->filename ? item->filename : "");
      json_array_add_object_element (list, entry);
    }
  return json_to_string (root, TRUE);
}

gchar *
mesh_content_list_render (GPtrArray *items, MeshListFormat format, MeshListFields fields)
{
  if (format == MESH_LIST_JSON)
    return render_json (items, fields);
  if (format == MESH_LIST_CUSTOM)
    return g_strdup ("");
  GString *out = g_string_new (format == MESH_LIST_HTML ? "<html><body><ul>\n" : "");
  for (guint i = 0; i < items->len; ++i)
    {
      const MeshContentListItem *item = items->pdata[i];
      if (i)
        g_string_append_c (out, '\n');
      g_autofree gchar *name = escaped (item->name, format);
      g_autofree gchar *url = escaped (item->url, format == MESH_LIST_MARKDOWN ? MESH_LIST_TEXT : format);
      g_autofree gchar *version = escaped (item->version, format);
      g_autofree gchar *filename = escaped (item->filename, format);
      g_autofree gchar *author_list = item->authors ? g_strjoinv (format == MESH_LIST_CSV ? "," : ", ", (gchar **) item->authors) : NULL;
      g_autofree gchar *authors = escaped (author_list, format);
      if (format == MESH_LIST_CSV)
        {
          g_string_append (out, name);
          if (fields & MESH_LIST_URL)
            g_string_append_printf (out, ",%s", url);
          if (fields & MESH_LIST_VERSION)
            g_string_append_printf (out, ",%s", version);
          if (fields & MESH_LIST_AUTHORS)
            g_string_append_printf (out, ",%s", authors);
          if (fields & MESH_LIST_FILENAME)
            g_string_append_printf (out, ",%s", filename);
          continue;
        }
      if (format == MESH_LIST_HTML)
        g_string_append (out, "\t<li>");
      else if (format == MESH_LIST_MARKDOWN)
        g_string_append (out, "- ");
      if ((fields & MESH_LIST_URL) && *url && format == MESH_LIST_HTML)
        g_string_append_printf (out, "<a href=\"%s\">%s</a>", url, name);
      else if ((fields & MESH_LIST_URL) && *url && format == MESH_LIST_MARKDOWN)
        g_string_append_printf (out, "[%s](%s)", name, url);
      else
        {
          g_string_append (out, name);
          if ((fields & MESH_LIST_URL) && *url)
            g_string_append_printf (out, " (%s)", url);
        }
      if ((fields & MESH_LIST_VERSION) && *version)
        g_string_append_printf (out, " [%s]", version);
      if ((fields & MESH_LIST_AUTHORS) && *authors)
        g_string_append_printf (out, " by %s", authors);
      if (fields & MESH_LIST_FILENAME)
        g_string_append_printf (out, " (%s)", filename);
      if (format == MESH_LIST_HTML)
        g_string_append (out, "</li>");
    }
  if (format == MESH_LIST_HTML)
    g_string_append (out, "\n</ul></body></html>");
  return g_string_free_and_steal (out);
}

gchar *
mesh_content_list_render_template (GPtrArray *items, const gchar *pattern)
{
  static const gchar *const keys[] = { "{name}", "{mod_id}", "{url}", "{version}", "{authors}", "{filename}" };
  GString *out = g_string_new (NULL);
  for (guint i = 0; i < items->len; ++i)
    {
      const MeshContentListItem *item = items->pdata[i];
      g_autofree gchar *authors = item->authors ? g_strjoinv (", ", (gchar **) item->authors) : NULL;
      const gchar *const values[] = { item->name, item->mod_id, item->url, item->version, authors, item->filename };
      if (i)
        g_string_append_c (out, '\n');
      for (const gchar *p = pattern; *p;)
        {
          guint key = 0;
          while (key < G_N_ELEMENTS (keys) && !g_str_has_prefix (p, keys[key]))
            ++key;
          if (key == G_N_ELEMENTS (keys))
            g_string_append_c (out, *p++);
          else
            {
              if (values[key])
                g_string_append (out, values[key]);
              p += strlen (keys[key]);
            }
        }
    }
  return g_string_free_and_steal (out);
}

const gchar *
mesh_content_list_example (MeshListFormat format)
{
  static const gchar *const lines[] = {
    "<li><a href=\"{url}\">{name}</a> [{version}] by {authors}</li>",
    "[{name}]({url}) [{version}] by {authors}",
    "{name} ({url}) [{version}] by {authors}",
    "{\"name\":\"{name}\",\"url\":\"{url}\",\"version\":\"{version}\",\"authors\":\"{authors}\"},",
    "{name},{url},{version},\"{authors}\"",
    "",
  };
  return (guint) format < G_N_ELEMENTS (lines) ? lines[format] : "";
}

const gchar *
mesh_content_list_extension (MeshListFormat format)
{
  static const gchar *const extensions[] = { ".html", ".md", ".txt", ".json", ".csv", ".txt" };
  return (guint) format < G_N_ELEMENTS (extensions) ? extensions[format] : ".txt";
}
