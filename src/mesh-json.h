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

#include <json-glib/json-glib.h>

#include "mesh-file-system.h"

G_BEGIN_DECLS

#define MESH_JSON_MAX_EXACT_INTEGER G_GINT64_CONSTANT (9007199254740991)

JsonNode *mesh_json_parse (GBytes *bytes, gboolean text_only, GError **error);
JsonNode *mesh_json_read (const gchar *path, gboolean text_only, GError **error);
GBytes *mesh_json_to_text (JsonNode *node, gboolean pretty);
GBytes *mesh_json_to_binary (JsonNode *node, GError **error);
gboolean mesh_json_write (JsonNode *node, const gchar *path, GError **error);

JsonObject *mesh_json_require_object (JsonNode *node, const gchar *name, GError **error);
JsonArray *mesh_json_require_array (JsonNode *node, const gchar *name, GError **error);
JsonNode *mesh_json_require_member (JsonObject *object, const gchar *key, GError **error);
const gchar *mesh_json_require_string (JsonNode *node, const gchar *name, GError **error);
gboolean mesh_json_require_boolean (JsonNode *node, const gchar *name, gboolean *value, GError **error);
gboolean mesh_json_require_double (JsonNode *node, const gchar *name, gdouble *value, GError **error);
gboolean mesh_json_require_integer (JsonNode *node, const gchar *name, gint64 min, gint64 max, gint64 *value, GError **error);
gboolean mesh_json_require_keys (JsonObject *object, const gchar *const *keys, gboolean exact, GError **error);
GBytes *mesh_json_require_hex (JsonNode *node, const gchar *name, gsize length, GError **error);
GBytes *mesh_json_require_bytes (JsonNode *node, const gchar *name, GError **error);
GDateTime *mesh_json_require_time (JsonNode *node, const gchar *name, gboolean utc, GError **error);
const gchar *mesh_json_require_url (JsonNode *node, const gchar *name, GError **error);
const gchar *mesh_json_require_uuid (JsonNode *node, const gchar *name, GError **error);
const gchar *mesh_json_require_matching (JsonNode *node, const gchar *name, const gchar *pattern, GError **error);

void mesh_json_write_string (JsonObject *object, const gchar *key, const gchar *value);
void mesh_json_write_string_list (JsonObject *object, const gchar *key, const gchar *const *values);

G_END_DECLS
