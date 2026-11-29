#include "World.h"

#include <errno.h>
#include <glib/gstdio.h>

#include "GZip.h"
#include "MMCZip.h"

#define WORLD_METADATA_LIMIT (64 * 1024 * 1024)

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

struct _MeshWorld
{
  GObject parent_instance;
  gchar *path;
  gchar *folder;
  gchar *archive_prefix;
  gchar *name;
  gchar *icon;
  GDateTime *last_played;
  gint64 seed;
  gint64 days;
  gint64 game_mode;
  gboolean has_days;
  gboolean has_game_mode;
};

G_DEFINE_FINAL_TYPE (MeshWorld, mesh_world, G_TYPE_OBJECT)

static const guint8 *
take (NbtCursor *cursor, gsize count)
{
  if (count > cursor->size - cursor->offset)
    return NULL;
  const guint8 *start = cursor->data + cursor->offset;
  cursor->offset += count;
  return start;
}

static gboolean
read_uint (NbtCursor *cursor, guint size, guint64 *number)
{
  const guint8 *data = take (cursor, size);
  if (!data)
    return FALSE;
  *number = 0;
  for (guint i = 0; i < size; ++i)
    *number = (*number << 8) | data[i];
  return TRUE;
}

static const guint8 *
read_string (NbtCursor *cursor, guint64 *length)
{
  return read_uint (cursor, 2, length) ? take (cursor, *length) : NULL;
}

static gboolean skip_payload (NbtCursor *cursor, guint64 type, guint depth);

static gboolean
skip_compound (NbtCursor *cursor, guint depth)
{
  guint64 type, length;
  while (read_uint (cursor, 1, &type))
    {
      if (type == NBT_END)
        return TRUE;
      if (!read_string (cursor, &length) || !skip_payload (cursor, type, depth + 1))
        return FALSE;
    }
  return FALSE;
}

static gboolean
skip_payload (NbtCursor *cursor, guint64 type, guint depth)
{
  static const guint sizes[] = { 0, 1, 2, 4, 8, 4, 8 };
  if (depth > 64)
    return FALSE;
  if (type > NBT_END && type < G_N_ELEMENTS (sizes))
    return take (cursor, sizes[type]) != NULL;
  guint64 count, item;
  switch (type)
    {
    case NBT_BYTE_ARRAY:
    case NBT_INT_ARRAY:
    case NBT_LONG_ARRAY:
      item = type == NBT_BYTE_ARRAY ? 1 : type == NBT_INT_ARRAY ? 4
                                                                : 8;
      return read_uint (cursor, 4, &count) &&
             count <= (cursor->size - cursor->offset) / item &&
             take (cursor, count * item) != NULL;
    case NBT_STRING:
      return read_string (cursor, &count) != NULL;
    case NBT_LIST:
      if (!read_uint (cursor, 1, &item) || !read_uint (cursor, 4, &count) ||
          item > NBT_LONG_ARRAY || (item == NBT_END && count > 0) ||
          count > cursor->size - cursor->offset)
        return FALSE;
      while (count--)
        if (!skip_payload (cursor, item, depth + 1))
          return FALSE;
      return TRUE;
    case NBT_COMPOUND:
      return skip_compound (cursor, depth);
    default:
      return FALSE;
    }
}

static gboolean
find_tag (NbtCursor document, const NbtTag *compound, const gchar *name, NbtTag *tag)
{
  if (compound->type != NBT_COMPOUND)
    return FALSE;
  document.offset = compound->payload;
  document.size = compound->end;
  guint64 type, length;
  const gsize name_length = strlen (name);
  while (document.offset < document.size)
    {
      const gsize start = document.offset;
      if (!read_uint (&document, 1, &type) || type == NBT_END)
        return FALSE;
      const guint8 *text = read_string (&document, &length);
      const gsize payload = document.offset;
      if (!text || !skip_payload (&document, type, 0))
        return FALSE;
      if (length == name_length && memcmp (text, name, length) == 0)
        {
          *tag = (NbtTag){ type, start, payload, document.offset };
          return TRUE;
        }
    }
  return FALSE;
}

static NbtCursor
cursor_for (GBytes *bytes)
{
  NbtCursor cursor = { 0 };
  cursor.data = g_bytes_get_data (bytes, &cursor.size);
  return cursor;
}

static gboolean
root_compound (NbtCursor document, NbtTag *tag)
{
  guint64 type, length;
  if (!read_uint (&document, 1, &type) || type != NBT_COMPOUND ||
      !read_string (&document, &length) || length != 0)
    return FALSE;
  const gsize payload = document.offset;
  if (!skip_compound (&document, 0))
    return FALSE;
  *tag = (NbtTag){ NBT_COMPOUND, 0, payload, document.offset };
  return TRUE;
}

static gboolean
read_integer (NbtCursor document, const NbtTag *compound, const gchar *name, gint64 *number)
{
  NbtTag tag;
  if (!find_tag (document, compound, name, &tag) || (tag.type != NBT_LONG && tag.type != NBT_INT))
    return FALSE;
  guint64 bits;
  document.offset = tag.payload;
  if (!read_uint (&document, tag.type == NBT_LONG ? 8 : 4, &bits))
    return FALSE;
  *number = tag.type == NBT_LONG ? (gint64) bits : (gint32) bits;
  return TRUE;
}

static gchar *
decode_name (const guint8 *text, gsize length)
{
  if (g_utf8_validate ((const gchar *) text, length, NULL))
    return g_strndup ((const gchar *) text, length);
  /* Java's modified UTF-8 stores supplementary characters as UTF-16 surrogate pairs. */
  g_autofree gunichar2 *units = g_new (gunichar2, length);
  gsize total = 0;
  for (gsize i = 0; i < length;)
    {
      guint8 start = text[i++];
      guint remaining = start < 0x80 ? 0 : (start & 0xe0) == 0xc0 ? 1
                                       : (start & 0xf0) == 0xe0   ? 2
                                                                  : 3;
      if (remaining == 3 || remaining > length - i)
        break;
      guint value = start & (remaining == 0 ? 0x7f : remaining == 1 ? 0x1f
                                                                    : 0x0f);
      while (remaining && (text[i] & 0xc0) == 0x80)
        {
          value = (value << 6) | (text[i++] & 0x3f);
          --remaining;
        }
      if (remaining != 0)
        break;
      units[total++] = value ? value : 0xfffd;
      if (i == length)
        {
          gchar *decoded = g_utf16_to_utf8 (units, total, NULL, NULL, NULL);
          if (decoded)
            return decoded;
        }
    }
  return g_utf8_make_valid ((const gchar *) text, length);
}

static gchar *
read_name (NbtCursor document, const NbtTag *compound)
{
  NbtTag tag;
  if (!find_tag (document, compound, "LevelName", &tag) || tag.type != NBT_STRING)
    return NULL;
  document.offset = tag.payload;
  guint64 length;
  const guint8 *string = read_string (&document, &length);
  return string ? decode_name (string, length) : NULL;
}

static GBytes *
read_world_data (MeshWorld *world, const gchar *relative, gint64 *modified, GError **error)
{
  g_autoptr (GBytes) input = NULL;
  if (world->archive_prefix)
    {
      g_autofree gchar *entry = g_strconcat (world->archive_prefix, relative, NULL);
      input = mesh_zip_read_file (world->path, entry, WORLD_METADATA_LIMIT, modified, error);
    }
  else
    {
      g_autofree gchar *path = g_build_filename (world->path, relative, NULL);
      g_autoptr (GFile) file = g_file_new_for_path (path);
      input = mesh_fs_read_limited (file, WORLD_METADATA_LIMIT, NULL, error);
      if (input && modified)
        {
          g_autoptr (GFileInfo) info = g_file_query_info (file, G_FILE_ATTRIBUTE_TIME_MODIFIED, G_FILE_QUERY_INFO_NONE, NULL, NULL);
          if (info)
            *modified = g_file_info_get_attribute_uint64 (info, G_FILE_ATTRIBUTE_TIME_MODIFIED);
        }
    }
  return input ? mesh_gzip_decompress_limited (input, WORLD_METADATA_LIMIT, error) : NULL;
}

static gboolean
supplemental_value (MeshWorld *world, const gchar *file, const gchar *region, const gchar *key, gint64 *value)
{
  g_autoptr (GBytes) bytes = read_world_data (world, file, NULL, NULL);
  if (!bytes)
    return FALSE;
  NbtCursor document = cursor_for (bytes);
  NbtTag root, data;
  if (!root_compound (document, &root) || !find_tag (document, &root, "data", &data))
    return FALSE;
  if (region)
    {
      NbtTag child;
      if (!find_tag (document, &data, region, &child))
        return FALSE;
      data = child;
    }
  return read_integer (document, &data, key, value);
}

static void
finalize (GObject *object)
{
  MeshWorld *world = MESH_WORLD (object);
  g_free (world->path);
  g_free (world->folder);
  g_free (world->archive_prefix);
  g_free (world->name);
  g_free (world->icon);
  g_clear_pointer (&world->last_played, g_date_time_unref);
  G_OBJECT_CLASS (mesh_world_parent_class)->finalize (object);
}

static void
mesh_world_class_init (MeshWorldClass *klass)
{
  G_OBJECT_CLASS (klass)->finalize = finalize;
}

static void
mesh_world_init (MeshWorld *world)
{
  (void) world;
}

MeshWorld *
mesh_world_open (const gchar *path, GError **error)
{
  g_autoptr (MeshWorld) world = g_object_new (MESH_TYPE_WORLD, NULL);
  world->path = mesh_fs_absolute (path);
  world->folder = g_path_get_basename (world->path);
  if (!g_file_test (path, G_FILE_TEST_IS_DIR))
    {
      if (g_str_has_suffix (path, ".zip"))
        world->archive_prefix = mesh_zip_find_folder (path, "level.dat", NULL, error);
      if (!world->archive_prefix)
        {
          if (!error || !*error)
            g_set_error (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "No Minecraft world found at %s", path);
          return NULL;
        }
    }
  gint64 modified = 0;
  g_autoptr (GBytes) bytes = read_world_data (world, "level.dat", &modified, error);
  if (!bytes)
    return NULL;
  NbtCursor document = cursor_for (bytes);
  NbtTag root, data, generation;
  if (!root_compound (document, &root) || !find_tag (document, &root, "Data", &data) || data.type != NBT_COMPOUND)
    {
      g_set_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Minecraft level.dat in %s", path);
      return NULL;
    }
  world->name = read_name (document, &data);
  if (!world->name)
    world->name = g_strdup (world->folder);
  if (!world->archive_prefix)
    {
      g_autofree gchar *icon = g_build_filename (world->path, "icon.png", NULL);
      if (g_file_test (icon, G_FILE_TEST_IS_REGULAR))
        world->icon = g_steal_pointer (&icon);
    }
  gint64 milliseconds;
  if (read_integer (document, &data, "LastPlayed", &milliseconds))
    world->last_played = g_date_time_new_from_unix_local (milliseconds / 1000);
  else if (modified)
    world->last_played = g_date_time_new_from_unix_local (modified);
  world->has_game_mode = read_integer (document, &data, "GameType", &world->game_mode);

  gboolean has_seed = find_tag (document, &data, "WorldGenSettings", &generation) &&
                      read_integer (document, &generation, "seed", &world->seed);
  if (!has_seed && !read_integer (document, &data, "RandomSeed", &world->seed))
    supplemental_value (world, "data/minecraft/world_gen_settings.dat", NULL, "seed", &world->seed);

  gint64 ticks = 0, data_version;
  world->has_days = read_integer (document, &data, "DayTime", &ticks) ||
                    (!read_integer (document, &data, "DataVersion", &data_version) &&
                     read_integer (document, &data, "Time", &ticks)) ||
                    supplemental_value (world, "data/minecraft/world_clocks.dat", "minecraft:overworld", "total_ticks", &ticks);
  world->days = MAX (ticks, 0) / 24000;
  return g_steal_pointer (&world);
}

const gchar *
mesh_world_path (MeshWorld *world)
{
  return world->path;
}

const gchar *
mesh_world_folder (MeshWorld *world)
{
  return world->folder;
}

const gchar *
mesh_world_name (MeshWorld *world)
{
  return world->name;
}

const gchar *
mesh_world_icon (MeshWorld *world)
{
  return world->icon;
}

GDateTime *
mesh_world_last_played (MeshWorld *world)
{
  return world->last_played;
}

gint64
mesh_world_seed (MeshWorld *world)
{
  return world->seed;
}

gboolean
mesh_world_day_count (MeshWorld *world, gint64 *days)
{
  if (world->has_days && days)
    *days = world->days;
  return world->has_days;
}

MeshGameMode
mesh_world_game_mode (MeshWorld *world)
{
  return world->has_game_mode && world->game_mode >= 0 && world->game_mode <= MESH_GAME_MODE_SPECTATOR ? (MeshGameMode) world->game_mode : MESH_GAME_MODE_UNKNOWN;
}

gchar *
mesh_world_game_mode_label (MeshWorld *world)
{
  static const gchar *const labels[] = { "Survival", "Creative", "Adventure", "Spectator" };
  const MeshGameMode mode = mesh_world_game_mode (world);
  if (mode != MESH_GAME_MODE_UNKNOWN)
    return g_strdup (g_dpgettext2 (NULL, "GameType", labels[mode]));
  if (world->has_game_mode)
    return g_strdup_printf (g_dpgettext2 (NULL, "GameType", "Unknown (%" G_GINT64_FORMAT ")"), world->game_mode);
  return g_strdup (g_dpgettext2 (NULL, "GameType", "Undefined"));
}

gboolean
mesh_world_is_directory (MeshWorld *world)
{
  return world->archive_prefix == NULL;
}

gboolean
mesh_world_delete (MeshWorld *world, GError **error)
{
  return mesh_fs_remove (world->path, error);
}

gboolean
mesh_world_reset_icon (MeshWorld *world, GError **error)
{
  if (!world->icon)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND, "The world has no icon");
      return FALSE;
    }
  g_autoptr (GFile) icon = g_file_new_for_path (world->icon);
  if (!g_file_delete (icon, NULL, error))
    return FALSE;
  g_clear_pointer (&world->icon, g_free);
  return TRUE;
}

static gboolean
write_level_name (MeshWorld *world, const gchar *name, GError **error)
{
  g_autoptr (GBytes) bytes = read_world_data (world, "level.dat", NULL, error);
  if (!bytes)
    return FALSE;
  NbtCursor document = cursor_for (bytes);
  NbtTag root, data, current;
  if (!root_compound (document, &root) || !find_tag (document, &root, "Data", &data) || data.type != NBT_COMPOUND)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, "Invalid Minecraft level.dat");
      return FALSE;
    }
  g_autofree gunichar2 *units = g_utf8_to_utf16 (name, -1, NULL, NULL, error);
  if (!units)
    return FALSE;

  g_autoptr (GByteArray) payload = g_byte_array_new ();
  for (guint i = 0; units[i]; ++i)
    {
      guint value = units[i];
      if (value < 0x80)
        {
          const guint8 c = value;
          g_byte_array_append (payload, &c, 1);
        }
      else if (value < 0x800)
        {
          const guint8 encoded[] = { 0xc0 | (value >> 6), 0x80 | (value & 0x3f) };
          g_byte_array_append (payload, encoded, sizeof encoded);
        }
      else
        {
          const guint8 encoded[] = { 0xe0 | (value >> 12), 0x80 | ((value >> 6) & 0x3f), 0x80 | (value & 0x3f) };
          g_byte_array_append (payload, encoded, sizeof encoded);
        }
      if (payload->len > G_MAXUINT16)
        {
          g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, "The world name is too long");
          return FALSE;
        }
    }
  const guint8 header[] = { NBT_STRING, 0, 9, 'L', 'e', 'v', 'e', 'l', 'N', 'a', 'm', 'e',
                            payload->len >> 8, payload->len & 0xff };
  const gboolean replace = find_tag (document, &data, "LevelName", &current);
  gsize start = replace ? current.start : data.end - 1;
  gsize end = replace ? current.end : start;
  g_autoptr (GByteArray) output = g_byte_array_new ();
  g_byte_array_append (output, document.data, start);
  g_byte_array_append (output, header, sizeof header);
  g_byte_array_append (output, payload->data, payload->len);
  g_byte_array_append (output, document.data + end, document.size - end);

  g_autoptr (GBytes) raw = g_byte_array_free_to_bytes (g_steal_pointer (&output));
  g_autoptr (GBytes) compressed = mesh_gzip_compress (raw, error);
  g_autofree gchar *path = g_build_filename (world->path, "level.dat", NULL);
  return compressed && mesh_fs_write (path, compressed, error);
}

static gboolean
move_path (const gchar *from, const gchar *to, GError **error)
{
  g_autoptr (GFile) source = g_file_new_for_path (from);
  g_autoptr (GFile) destination = g_file_new_for_path (to);
  return g_file_move (source, destination, G_FILE_COPY_NO_FALLBACK_FOR_MOVE, NULL, NULL, NULL, error);
}

static void
update_path (MeshWorld *world, const gchar *path)
{
  g_set_str (&world->path, path);
  g_free (world->folder);
  world->folder = g_path_get_basename (path);
  if (world->icon)
    {
      g_free (world->icon);
      world->icon = g_build_filename (path, "icon.png", NULL);
    }
}

static gchar *
unique_world_path (const gchar *directory, const gchar *name, GError **error)
{
  g_autofree gchar *safe = mesh_fs_clean_filename (name, '_');
  g_strstrip (safe);
  while (*safe && (safe[strlen (safe) - 1] == '.' || safe[strlen (safe) - 1] == ' '))
    safe[strlen (safe) - 1] = '\0';
  const gchar *base = *safe && safe[0] != '.' ? safe : "World";
  g_autofree gchar *folder = mesh_fs_unique_directory_name (base, directory);
  if (!folder)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_EXISTS, "No free name for the world directory");
      return NULL;
    }
  return g_build_filename (directory, folder, NULL);
}

gboolean
mesh_world_rename (MeshWorld *world, const gchar *name, GError **error)
{
  if (!mesh_world_is_directory (world))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Install the world before renaming it");
      return FALSE;
    }
  if (g_str_equal (world->name, name))
    return TRUE;
  if (!write_level_name (world, name, error))
    return FALSE;
  g_set_str (&world->name, name);
  /* Keep the updated display name even when the folder cannot be moved. */
  g_autofree gchar *parent = g_path_get_dirname (world->path);
  g_autofree gchar *safe = mesh_fs_clean_filename (name, '_');
  if (!g_str_equal (safe, world->folder))
    {
      g_autofree gchar *path = unique_world_path (parent, name, NULL);
      if (path && move_path (world->path, path, NULL))
        update_path (world, path);
    }
  return TRUE;
}

static gchar *
make_staging (const gchar *directory, GError **error)
{
  g_autofree gchar *staging = g_build_filename (directory, ".meshmc-world-XXXXXX", NULL);
  if (g_mkdtemp (staging))
    return g_steal_pointer (&staging);
  gint code = errno;
  g_set_error (error, G_IO_ERROR, g_io_error_from_errno (code), "Cannot stage a Minecraft world: %s", g_strerror (code));
  return NULL;
}

static gboolean
copy_world (MeshWorld *world, const gchar *path, GError **error)
{
  if (!world->archive_prefix)
    return mesh_fs_copy (world->path, path, FALSE, NULL, NULL, error);
  g_autoptr (GPtrArray) files = mesh_zip_extract (world->path, world->archive_prefix, path, -1, NULL, NULL, NULL, error);
  return files != NULL;
}

MeshWorld *
mesh_world_install (MeshWorld *world, const gchar *directory, const gchar *name, GError **error)
{
  if (!mesh_fs_ensure_directory (directory, error))
    return NULL;
  g_autofree gchar *staging = make_staging (directory, error);
  if (!staging)
    return NULL;
  const gchar *display = name && *name ? name : world->name;
  g_autofree gchar *target = unique_world_path (directory, display, error);
  g_autofree gchar *path = g_build_filename (staging, "world", NULL);
  g_autoptr (MeshWorld) installed = target && copy_world (world, path, error) ? mesh_world_open (path, error) : NULL;
  gboolean ok = installed != NULL;
  if (ok && !g_str_equal (installed->name, display))
    {
      ok = write_level_name (installed, display, error);
      if (ok)
        g_set_str (&installed->name, display);
    }
  if (ok)
    ok = move_path (path, target, error);
  mesh_fs_remove (staging, NULL);
  if (!ok)
    return NULL;
  update_path (installed, target);
  return g_steal_pointer (&installed);
}

gboolean
mesh_world_replace (MeshWorld *world, MeshWorld *replacement, GError **error)
{
  if (!mesh_world_is_directory (world))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Only installed worlds can be replaced");
      return FALSE;
    }
  g_autofree gchar *parent = g_path_get_dirname (world->path);
  g_autofree gchar *staging = make_staging (parent, error);
  if (!staging)
    return FALSE;
  g_autofree gchar *backup = g_build_filename (staging, "original", NULL);
  g_autofree gchar *candidate = g_build_filename (staging, "replacement", NULL);
  g_autoptr (MeshWorld) loaded = copy_world (replacement, candidate, error) ? mesh_world_open (candidate, error) : NULL;
  gboolean ok = loaded && move_path (world->path, backup, error);
  if (ok && !move_path (candidate, world->path, error))
    {
      if (!move_path (backup, world->path, NULL))
        {
          g_prefix_error (error, "The original world remains at %s. ", backup);
          return FALSE;
        }
      ok = FALSE;
    }
  mesh_fs_remove (staging, NULL);
  if (!ok)
    return FALSE;

  g_set_str (&world->name, loaded->name);
  g_clear_pointer (&world->icon, g_free);
  world->icon = loaded->icon ? g_build_filename (world->path, "icon.png", NULL) : NULL;
  g_clear_pointer (&world->last_played, g_date_time_unref);
  world->last_played = g_steal_pointer (&loaded->last_played);
  world->seed = loaded->seed;
  world->days = loaded->days;
  world->has_days = loaded->has_days;
  world->game_mode = loaded->game_mode;
  world->has_game_mode = loaded->has_game_mode;
  return TRUE;
}
