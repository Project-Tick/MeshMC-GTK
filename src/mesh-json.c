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

#include "mesh-json.h"

#include <math.h>
#include <string.h>

/* The legacy qbjs format uses little-endian words and offsets relative to each container. */
enum
{
  BINARY_HEADER_SIZE = 8,
  CONTAINER_HEADER_SIZE = 12,
  VALUE_FLAG_COMPRESSED = 8,
  VALUE_FLAG_LATIN_KEY = 16,
  VALUE_OFFSET_SHIFT = 5,
  BINARY_MAX_OFFSET = (1 << 27) - 1,
  BINARY_MAX_DEPTH = 512
};

typedef enum
{
  BINARY_NULL,
  BINARY_BOOLEAN,
  BINARY_NUMBER,
  BINARY_STRING,
  BINARY_ARRAY,
  BINARY_OBJECT
} BinaryValueType;

static guint16
load_u16 (const guint8 *data)
{
  guint16 value;
  memcpy (&value, data, sizeof (value));
  return GUINT16_FROM_LE (value);
}

static guint32
load_u32 (const guint8 *data)
{
  guint32 value;
  memcpy (&value, data, sizeof (value));
  return GUINT32_FROM_LE (value);
}

static void
store_u32 (guint8 *at, guint32 value)
{
  value = GUINT32_TO_LE (value);
  memcpy (at, &value, sizeof (value));
}

static void
append_u32 (GByteArray *bytes, guint32 value)
{
  value = GUINT32_TO_LE (value);
  g_byte_array_append (bytes, (const guint8 *) &value, sizeof (value));
}

static gboolean
invalid (GError **error, const gchar *name, const gchar *reason)
{
  g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s %s", name ? name : "JSON value", reason);
  return FALSE;
}

static gchar *
read_binary_string (const guint8 *at, gsize size, gboolean latin, gsize *budget)
{
  const gsize header_size = latin ? 2 : 4;
  if (size < header_size)
    return NULL;
  const guint32 length = latin ? load_u16 (at) : load_u32 (at);
  const guint width = latin ? 1 : 2;
  if (length > (size - header_size) / width || length > *budget / width)
    return NULL;
  *budget -= (gsize) length * width;
  if (latin)
    {
      const guint8 *text = at + header_size;
      if (memchr (text, 0, length))
        return NULL;
      return g_convert ((const gchar *) text, length, "UTF-8", "ISO-8859-1", NULL, NULL, NULL);
    }

  g_autofree gunichar2 *characters = g_new (gunichar2, length + 1);
  for (guint32 i = 0; i < length; ++i)
    {
      characters[i] = load_u16 (at + header_size + 2 * i);
      if (!characters[i])
        return NULL;
    }
  characters[length] = 0;
  return g_utf16_to_utf8 (characters, length, NULL, NULL, NULL);
}

static JsonNode *decode_container (const guint8 *source, gsize available, gint expected_object, guint depth, gsize *budget);

static JsonNode *
decode_value (const guint8 *source, gsize table, guint32 word, guint depth, gsize *budget)
{
  const guint32 offset = word >> VALUE_OFFSET_SHIFT;
  const gboolean compressed = (word & VALUE_FLAG_COMPRESSED) != 0;
  switch (word & 7)
    {
    case BINARY_NULL:
      return json_node_new (JSON_NODE_NULL);
    case BINARY_BOOLEAN:
      return json_node_init_boolean (json_node_alloc (), offset != 0);
    case BINARY_NUMBER:
      if (compressed)
        {
          const gint32 number = (offset & (1u << 26)) ? (gint32) offset - (1 << 27) : (gint32) offset;
          return json_node_init_int (json_node_alloc (), number);
        }
      if (offset >= CONTAINER_HEADER_SIZE && offset <= table && table - offset >= 8)
        {
          guint64 bits;
          memcpy (&bits, source + offset, sizeof (bits));
          bits = GUINT64_FROM_LE (bits);
          gdouble number;
          memcpy (&number, &bits, sizeof (number));
          if (isfinite (number))
            return json_node_init_double (json_node_alloc (), number);
        }
      return NULL;
    case BINARY_STRING:
      if (offset >= CONTAINER_HEADER_SIZE && offset < table)
        {
          g_autofree gchar *text = read_binary_string (source + offset, table - offset, compressed, budget);
          if (text)
            return json_node_init_string (json_node_alloc (), text);
        }
      return NULL;
    case BINARY_ARRAY:
    case BINARY_OBJECT:
      if (offset >= CONTAINER_HEADER_SIZE && offset < table)
        return decode_container (source + offset, table - offset, (word & 7) == BINARY_OBJECT, depth + 1, budget);
      return NULL;
    default:
      return NULL;
    }
}

static JsonNode *
decode_container (const guint8 *source, gsize available, gint expected_object, guint depth, gsize *budget)
{
  if (available < CONTAINER_HEADER_SIZE || depth > BINARY_MAX_DEPTH)
    return NULL;
  const guint32 size = load_u32 (source);
  const guint32 flags = load_u32 (source + 4);
  const guint32 table = load_u32 (source + 8);
  const guint32 length = flags >> 1;
  const gboolean object = expected_object >= 0 ? !!expected_object : (flags & 1) != 0;
  if (size < CONTAINER_HEADER_SIZE || size > available || table > size || length > (size - table) / 4 ||
      length > *budget / 4 || (length && (table < CONTAINER_HEADER_SIZE || object != ((flags & 1) != 0))))
    return NULL;
  *budget -= 4 * (gsize) length;

  g_autoptr (JsonNode) node = json_node_new (object ? JSON_NODE_OBJECT : JSON_NODE_ARRAY);
  if (object)
    json_node_take_object (node, json_object_new ());
  else
    json_node_take_array (node, json_array_new ());
  for (guint32 i = 0; i < length; ++i)
    {
      guint32 word = load_u32 (source + table + 4 * i);
      g_autofree gchar *key = NULL;
      if (object)
        {
          const guint32 position = word;
          if (position < CONTAINER_HEADER_SIZE || position > table || table - position < 4)
            return NULL;
          word = load_u32 (source + position);
          key = read_binary_string (source + position + 4, table - position - 4, word & VALUE_FLAG_LATIN_KEY, budget);
          if (!key)
            return NULL;
        }
      JsonNode *value = decode_value (source, table, word, depth, budget);
      if (!value)
        return NULL;
      if (object)
        json_object_set_member (json_node_get_object (node), key, value);
      else
        json_array_add_element (json_node_get_array (node), value);
    }
  return g_steal_pointer (&node);
}

static JsonNode *
decode_binary (const guint8 *bytes, gsize size, GError **error)
{
  if (size >= BINARY_HEADER_SIZE && load_u32 (bytes + 4) == 1)
    {
      gsize budget = size;
      JsonNode *node = decode_container (bytes + BINARY_HEADER_SIZE, size - BINARY_HEADER_SIZE, -1, 0, &budget);
      if (node)
        return node;
    }
  invalid (error, "Document", "contains invalid binary JSON");
  return NULL;
}

static gboolean
contains_nul_escape (const guint8 *source, gsize size)
{
  for (gsize i = 0; i + 1 < size; ++i)
    {
      if (source[i] != '\\')
        continue;
      if (size - i >= 6 && memcmp (source + i + 1, "u0000", 5) == 0)
        return TRUE;
      ++i;
    }
  return FALSE;
}

static gboolean
document_node (JsonNode *node)
{
  return node && (JSON_NODE_HOLDS_OBJECT (node) || JSON_NODE_HOLDS_ARRAY (node));
}

JsonNode *
mesh_json_parse (GBytes *bytes, gboolean text_only, GError **error)
{
  gsize size;
  const guint8 *source = g_bytes_get_data (bytes, &size);
  if (size >= 4 && memcmp (source, "qbjs", 4) == 0)
    {
      if (!text_only)
        return decode_binary (source, size, error);
      invalid (error, "Document", "contains binary JSON");
      return NULL;
    }
  if (size >= 3 && memcmp (source, "\xef\xbb\xbf", 3) == 0)
    {
      if (text_only)
        {
          invalid (error, "Document", "starts with a UTF-8 byte order mark");
          return NULL;
        }
      source += 3;
      size -= 3;
    }
  if (!size || size > G_MAXSSIZE || !g_utf8_validate ((const gchar *) source, size, NULL))
    {
      invalid (error, "Document", "does not contain valid UTF-8 JSON");
      return NULL;
    }
  if (contains_nul_escape (source, size))
    {
      invalid (error, "Document", "contains a NUL in a string");
      return NULL;
    }
  g_autoptr (JsonParser) parser = json_parser_new ();
  json_parser_set_strict (parser, TRUE);
  if (!json_parser_load_from_data (parser, (const gchar *) source, size, error))
    return NULL;
  JsonNode *node = json_parser_get_root (parser);
  if (!document_node (node))
    {
      invalid (error, "Document", "is not an array or object");
      return NULL;
    }
  return json_node_ref (node);
}

JsonNode *
mesh_json_read (const gchar *path, gboolean text_only, GError **error)
{
  g_autoptr (GBytes) bytes = mesh_fs_read (path, error);
  return bytes ? mesh_json_parse (bytes, text_only, error) : NULL;
}

GBytes *
mesh_json_to_text (JsonNode *node, gboolean pretty)
{
  g_autoptr (JsonGenerator) generator = json_generator_new ();
  json_generator_set_root (generator, node);
  json_generator_set_pretty (generator, pretty);
  gsize size;
  gchar *text = json_generator_to_data (generator, &size);
  return g_bytes_new_take (text, size);
}

gboolean
mesh_json_write (JsonNode *node, const gchar *path, GError **error)
{
  g_autoptr (GBytes) bytes = mesh_json_to_text (node, TRUE);
  return mesh_fs_write (path, bytes, error);
}

static gboolean encode_container (GByteArray *bytes, JsonNode *node, guint depth, GError **error);

static gboolean
encode_string (GByteArray *bytes, const gchar *text, GError **error)
{
  glong length;
  g_autofree gunichar2 *characters = g_utf8_to_utf16 (text, -1, NULL, &length, error);
  if (!characters)
    return FALSE;
  if ((guint64) bytes->len + 4 + 2 * (guint64) length + 3 > BINARY_MAX_OFFSET)
    return invalid (error, "Document", "is too large for binary JSON");
  append_u32 (bytes, length);
  for (glong i = 0; i < length; ++i)
    characters[i] = GUINT16_TO_LE (characters[i]);
  g_byte_array_append (bytes, (const guint8 *) characters, 2 * length);
  const guint8 padding[] = { 0, 0, 0 };
  g_byte_array_append (bytes, padding, (4 - bytes->len % 4) % 4);
  return TRUE;
}

static gboolean
encode_value (GByteArray *bytes, JsonNode *node, guint base, guint depth, guint32 *word, GError **error)
{
  const guint offset = bytes->len - base;
  if (offset > BINARY_MAX_OFFSET)
    return invalid (error, "Document", "is too large for binary JSON");
  const guint32 payload = (guint32) offset << VALUE_OFFSET_SHIFT;
  if (JSON_NODE_HOLDS_NULL (node))
    *word = BINARY_NULL;
  else if (document_node (node))
    {
      *word = payload | (JSON_NODE_HOLDS_OBJECT (node) ? BINARY_OBJECT : BINARY_ARRAY);
      return encode_container (bytes, node, depth + 1, error);
    }
  else
    {
      const GType type = json_node_get_value_type (node);
      if (type == G_TYPE_STRING)
        {
          *word = payload | BINARY_STRING;
          return encode_string (bytes, json_node_get_string (node), error);
        }
      if (type == G_TYPE_BOOLEAN)
        *word = BINARY_BOOLEAN | ((guint32) json_node_get_boolean (node) << VALUE_OFFSET_SHIFT);
      else if (type == G_TYPE_DOUBLE || type == G_TYPE_INT64)
        {
          const gdouble number = json_node_get_double (node);
          if (!isfinite (number))
            return invalid (error, "Document", "contains a non-finite number");
          guint64 bits;
          memcpy (&bits, &number, sizeof (bits));
          bits = GUINT64_TO_LE (bits);
          g_byte_array_append (bytes, (const guint8 *) &bits, sizeof (bits));
          *word = payload | BINARY_NUMBER;
        }
      else
        return invalid (error, "Document", "contains an unsupported value");
    }
  return TRUE;
}

static gint
compare_keys (gconstpointer a, gconstpointer b)
{
  g_autofree gunichar2 *left = g_utf8_to_utf16 (a, -1, NULL, NULL, NULL);
  g_autofree gunichar2 *right = g_utf8_to_utf16 (b, -1, NULL, NULL, NULL);
  if (!left || !right)
    return g_strcmp0 (a, b);
  gsize i = 0;
  while (left[i] && left[i] == right[i])
    ++i;
  return (gint) left[i] - (gint) right[i];
}

static gboolean
encode_container (GByteArray *bytes, JsonNode *node, guint depth, GError **error)
{
  if (depth > BINARY_MAX_DEPTH || bytes->len > BINARY_MAX_OFFSET - CONTAINER_HEADER_SIZE)
    return invalid (error, "Document", "is too large for binary JSON");

  const guint32 base = bytes->len;
  for (guint i = 0; i < 3; ++i)
    append_u32 (bytes, 0);
  const gboolean object = JSON_NODE_HOLDS_OBJECT (node);
  g_autoptr (GArray) table = g_array_new (FALSE, FALSE, sizeof (guint32));
  if (object)
    {
      JsonObject *members = json_node_get_object (node);
      g_autoptr (GList) keys = g_list_sort (json_object_get_members (members), compare_keys);
      for (const GList *key = keys; key; key = key->next)
        {
          const guint32 start = bytes->len - base;
          append_u32 (bytes, 0);
          guint32 word;
          if (!encode_string (bytes, key->data, error) ||
              !encode_value (bytes, json_object_get_member (members, key->data), base, depth, &word, error))
            return FALSE;
          store_u32 (bytes->data + base + start, word);
          g_array_append_val (table, start);
        }
    }
  else
    {
      JsonArray *items = json_node_get_array (node);
      for (guint i = 0; i < json_array_get_length (items); ++i)
        {
          guint32 word;
          if (!encode_value (bytes, json_array_get_element (items, i), base, depth, &word, error))
            return FALSE;
          g_array_append_val (table, word);
        }
    }

  const guint32 table_offset = bytes->len - base;
  if ((guint64) bytes->len + 4 * (guint64) table->len > BINARY_MAX_OFFSET)
    return invalid (error, "Document", "is too large for binary JSON");
  for (guint i = 0; i < table->len; ++i)
    append_u32 (bytes, g_array_index (table, guint32, i));
  store_u32 (bytes->data + base, bytes->len - base);
  store_u32 (bytes->data + base + 4, (table->len << 1) | object);
  store_u32 (bytes->data + base + 8, table_offset);
  return TRUE;
}

GBytes *
mesh_json_to_binary (JsonNode *node, GError **error)
{
  if (!document_node (node))
    {
      invalid (error, "Document", "is not an array or object");
      return NULL;
    }
  g_autoptr (GByteArray) bytes = g_byte_array_new ();
  g_byte_array_append (bytes, (const guint8 *) "qbjs", 4);
  append_u32 (bytes, 1);
  return encode_container (bytes, node, 0, error) ? g_byte_array_free_to_bytes (g_steal_pointer (&bytes)) : NULL;
}

JsonObject *
mesh_json_require_object (JsonNode *node, const gchar *name, GError **error)
{
  if (node && JSON_NODE_HOLDS_OBJECT (node))
    return json_node_get_object (node);
  invalid (error, name, "is not an object");
  return NULL;
}

JsonArray *
mesh_json_require_array (JsonNode *node, const gchar *name, GError **error)
{
  if (node && JSON_NODE_HOLDS_ARRAY (node))
    return json_node_get_array (node);
  invalid (error, name, "is not an array");
  return NULL;
}

JsonNode *
mesh_json_require_member (JsonObject *object, const gchar *key, GError **error)
{
  JsonNode *node = json_object_get_member (object, key);
  if (!node)
    invalid (error, key, "is missing");
  return node;
}

const gchar *
mesh_json_require_string (JsonNode *node, const gchar *name, GError **error)
{
  if (node && json_node_get_value_type (node) == G_TYPE_STRING)
    return json_node_get_string (node);
  invalid (error, name, "is not a string");
  return NULL;
}

gboolean
mesh_json_require_boolean (JsonNode *node, const gchar *name, gboolean *value, GError **error)
{
  if (!node || json_node_get_value_type (node) != G_TYPE_BOOLEAN)
    return invalid (error, name, "is not a boolean");
  *value = json_node_get_boolean (node);
  return TRUE;
}

gboolean
mesh_json_require_double (JsonNode *node, const gchar *name, gdouble *value, GError **error)
{
  const GType type = node ? json_node_get_value_type (node) : G_TYPE_INVALID;
  if (type != G_TYPE_DOUBLE && type != G_TYPE_INT64)
    return invalid (error, name, "is not a number");
  *value = json_node_get_double (node);
  return TRUE;
}

gboolean
mesh_json_require_integer (JsonNode *node, const gchar *name, gint64 min, gint64 max, gint64 *value, GError **error)
{
  gdouble number;
  if (!mesh_json_require_double (node, name, &number, error))
    return FALSE;
  if (!isfinite (number) || trunc (number) != number)
    return invalid (error, name, "is not an integer");
  const gint64 low = MAX (min, -MESH_JSON_MAX_EXACT_INTEGER);
  const gint64 high = MIN (max, MESH_JSON_MAX_EXACT_INTEGER);
  if (number < low || number > high)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "%s is outside [%" G_GINT64_FORMAT ", %" G_GINT64_FORMAT "]",
                   name ? name : "JSON value", low, high);
      return FALSE;
    }
  *value = number;
  return TRUE;
}

gboolean
mesh_json_require_keys (JsonObject *object, const gchar *const *keys, gboolean exact, GError **error)
{
  guint count = 0;
  if (keys)
    {
      for (const gchar *const *key = keys; *key; ++key)
        {
          if (!mesh_json_require_member (object, *key, error))
            return FALSE;
          ++count;
        }
    }
  return !exact || count == json_object_get_size (object) || invalid (error, "Object", "contains unknown keys");
}

GBytes *
mesh_json_require_hex (JsonNode *node, const gchar *name, gsize length, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  if (length > G_MAXSIZE / 2 || strlen (text) != length * 2)
    {
      invalid (error, name, "has the wrong hexadecimal length");
      return NULL;
    }
  g_autofree guint8 *bytes = g_malloc (length);
  for (gsize i = 0; i < length * 2; i += 2)
    {
      const gint high = g_ascii_xdigit_value (text[i]);
      const gint low = g_ascii_xdigit_value (text[i + 1]);
      if (high < 0 || low < 0 || g_ascii_isupper (text[i]) || g_ascii_isupper (text[i + 1]))
        {
          invalid (error, name, "contains characters outside lowercase hex");
          return NULL;
        }
      bytes[i / 2] = (high << 4) | low;
    }
  return g_bytes_new_take (g_steal_pointer (&bytes), length);
}

GBytes *
mesh_json_require_bytes (JsonNode *node, const gchar *name, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  gsize digits = 0;
  for (const gchar *p = text; *p; p = g_utf8_next_char (p))
    {
      if (g_utf8_get_char (p) > 255)
        {
          invalid (error, name, "cannot be encoded in Latin-1");
          return NULL;
        }
      if (g_ascii_isxdigit (*p))
        ++digits;
    }
  const gsize length = (digits + 1) / 2;
  guint8 *bytes = g_malloc0 (length);
  gsize nibble = digits % 2;
  for (const gchar *p = text; *p; ++p)
    {
      const gint value = g_ascii_xdigit_value (*p);
      if (value >= 0)
        {
          bytes[nibble / 2] |= value << (nibble % 2 ? 0 : 4);
          ++nibble;
        }
    }
  return g_bytes_new_take (bytes, length);
}

GDateTime *
mesh_json_require_time (JsonNode *node, const gchar *name, gboolean utc, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  g_autoptr (GTimeZone) zone = utc ? g_time_zone_new_utc () : g_time_zone_new_local ();
  g_autoptr (GDateTime) time = g_date_time_new_from_iso8601 (text, zone);
  if (time && !utc)
    return g_steal_pointer (&time);
  if (time)
    {
      g_autofree gchar *canonical = g_date_time_format (time, "%Y-%m-%dT%H:%M:%SZ");
      if (g_strcmp0 (text, canonical) == 0)
        return g_steal_pointer (&time);
    }
  invalid (error, name, utc ? "is not a UTC time written as YYYY-MM-DDTHH:MM:SSZ" : "is not an ISO date/time");
  return NULL;
}

const gchar *
mesh_json_require_url (JsonNode *node, const gchar *name, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  for (const gchar *p = text; *p; ++p)
    {
      if (g_ascii_isspace (*p) || g_ascii_iscntrl (*p) ||
          (*p == '%' && (!g_ascii_isxdigit (p[1]) || !g_ascii_isxdigit (p[2]))))
        {
          invalid (error, name, "is not a correctly formatted URL");
          return NULL;
        }
    }
  if (!*text || !g_uri_split (text, G_URI_FLAGS_ENCODED, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL))
    {
      invalid (error, name, "is not a correctly formatted URL");
      return NULL;
    }
  return text;
}

const gchar *
mesh_json_require_uuid (JsonNode *node, const gchar *name, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  if (strlen (text) == 38 && *text == '{' && text[37] == '}')
    {
      g_autofree gchar *uuid = g_strndup (text + 1, 36);
      g_autofree gchar *lowercase = g_ascii_strdown (uuid, -1);
      if (g_uuid_string_is_valid (uuid) && g_str_equal (uuid, lowercase))
        return text;
    }
  invalid (error, name, "is not a valid UUID");
  return NULL;
}

const gchar *
mesh_json_require_matching (JsonNode *node, const gchar *name, const gchar *pattern, GError **error)
{
  const gchar *text = mesh_json_require_string (node, name, error);
  if (!text)
    return NULL;
  g_autofree gchar *anchored = g_strconcat ("\\A(?:", pattern, ")\\z", NULL);
  g_autoptr (GRegex) expression = g_regex_new (anchored, 0, 0, error);
  if (!expression)
    return NULL;
  if (!g_regex_match (expression, text, 0, NULL))
    {
      invalid (error, name, "does not match the expected form");
      return NULL;
    }
  return text;
}

void
mesh_json_write_string (JsonObject *object, const gchar *key, const gchar *value)
{
  if (value && *value)
    json_object_set_string_member (object, key, value);
}

void
mesh_json_write_string_list (JsonObject *object, const gchar *key, const gchar *const *values)
{
  if (!values || !*values)
    return;
  JsonArray *array = json_array_new ();
  for (; *values; ++values)
    json_array_add_string_element (array, *values);
  json_object_set_array_member (object, key, array);
}
