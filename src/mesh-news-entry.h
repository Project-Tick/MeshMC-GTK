#pragma once
#include <gio/gio.h>

#define MESH_TYPE_NEWS_ENTRY (mesh_news_entry_get_type ())
G_DECLARE_FINAL_TYPE (MeshNewsEntry, mesh_news_entry, MESH, NEWS_ENTRY, GObject)

const gchar *mesh_news_entry_title (MeshNewsEntry *entry);
const gchar *mesh_news_entry_content (MeshNewsEntry *entry);
const gchar *mesh_news_entry_link (MeshNewsEntry *entry);
const gchar *mesh_news_entry_author (MeshNewsEntry *entry);
GDateTime *mesh_news_entry_date (MeshNewsEntry *entry);
GPtrArray *mesh_news_parse_feed (GBytes *bytes, GError **error);
