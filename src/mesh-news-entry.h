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
