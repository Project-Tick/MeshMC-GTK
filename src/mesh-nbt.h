#pragma once

#include <gio/gio.h>

typedef enum
{
  NBT_END,
  NBT_BYTE,
  NBT_SHORT,
  NBT_INT,
  NBT_LONG,
  NBT_FLOAT,
  NBT_DOUBLE,
  NBT_BYTE_ARRAY,
  NBT_STRING,
  NBT_LIST,
  NBT_COMPOUND,
  NBT_INT_ARRAY,
  NBT_LONG_ARRAY
} NbtType;

typedef struct
{
  const guint8 *data;
  gsize size;
  gsize offset;
} NbtCursor;

typedef struct
{
  guint8 type;
  gsize start;
  gsize payload;
  gsize end;
} NbtTag;

NbtCursor mesh_nbt_cursor_for (GBytes *bytes);
gboolean mesh_nbt_root_compound (NbtCursor document, NbtTag *tag);
gboolean mesh_nbt_find_tag (NbtCursor document, const NbtTag *compound, const gchar *name, NbtTag *tag);
gboolean mesh_nbt_read_uint (NbtCursor *cursor, guint size, guint64 *number);
const guint8 *mesh_nbt_read_string (NbtCursor *cursor, guint64 *length);
gboolean mesh_nbt_read_integer (NbtCursor document, const NbtTag *compound, const gchar *name, gint64 *number);
gboolean mesh_nbt_skip_payload (NbtCursor *cursor, guint64 type, guint depth);
gchar *mesh_nbt_decode_name (const guint8 *text, gsize length);
gboolean mesh_nbt_write_string_tag (GByteArray *output, const gchar *key, const gchar *value, GError **error);
