#include "mesh-world-list.h"

#include "mesh-file-system.h"
#include "mesh-gzip.h"
#include "mesh-zip.h"

typedef struct
{
  gint64 seed;
  gint64 ticks;
  gboolean has_seed;
  gboolean has_ticks;
  gboolean modern;
  gboolean legacy_time;
} WorldData;

static void
write_integer (GByteArray *bytes, guint64 value, guint width)
{
  for (guint i = width; i > 0; --i)
    {
      guint8 byte = (value >> ((i - 1) * 8)) & 0xff;
      g_byte_array_append (bytes, &byte, 1);
    }
}

static void
write_string (GByteArray *bytes, const gchar *value)
{
  gsize length = strlen (value);
  write_integer (bytes, length, 2);
  g_byte_array_append (bytes, (const guint8 *) value, length);
}

static void
tag (GByteArray *bytes, guint8 type, const gchar *key)
{
  write_integer (bytes, type, 1);
  write_string (bytes, key);
}

static void
number (GByteArray *bytes, const gchar *key, gint64 value, gboolean long_tag)
{
  tag (bytes, long_tag ? 4 : 3, key);
  write_integer (bytes, value, long_tag ? 8 : 4);
}

static GBytes *
compressed (GByteArray *data)
{
  g_autoptr (GBytes) raw = g_byte_array_free_to_bytes (data);
  g_autoptr (GError) error = NULL;
  GBytes *bytes = mesh_gzip_compress (raw, &error);
  g_assert_no_error (error);
  return bytes;
}

static GBytes *
level_dat (const gchar *name, const WorldData *data)
{
  GByteArray *bytes = g_byte_array_new ();
  tag (bytes, 10, "");
  tag (bytes, 10, "Data");
  if (name)
    {
      tag (bytes, 8, "LevelName");
      write_string (bytes, name);
    }
  number (bytes, "GameType", 1, FALSE);
  number (bytes, "LastPlayed", 10000, TRUE);
  if (data->modern)
    number (bytes, "DataVersion", 1, FALSE);
  if (data->has_seed && data->modern)
    {
      tag (bytes, 10, "WorldGenSettings");
      number (bytes, "seed", data->seed, TRUE);
      write_integer (bytes, 0, 1);
      number (bytes, "RandomSeed", data->seed + 1, TRUE);
    }
  else if (data->has_seed)
    number (bytes, "RandomSeed", data->seed, TRUE);
  if (data->has_ticks)
    number (bytes, data->legacy_time ? "Time" : "DayTime", data->ticks, !data->legacy_time);
  if (!data->legacy_time)
    number (bytes, "Time", 480000, TRUE);

  /* A list of compounds and an int array must survive the name update untouched. */
  tag (bytes, 9, "Other");
  write_integer (bytes, 10, 1);
  write_integer (bytes, 1, 4);
  tag (bytes, 11, "Array");
  write_integer (bytes, 2, 4);
  write_integer (bytes, 22, 4);
  write_integer (bytes, 33, 4);
  write_integer (bytes, 0, 1);
  write_integer (bytes, 0, 1);
  write_integer (bytes, 0, 1);
  return compressed (bytes);
}

static GBytes *
supplement (const gchar *region, const gchar *key, gint64 value)
{
  GByteArray *bytes = g_byte_array_new ();
  tag (bytes, 10, "");
  tag (bytes, 10, "data");
  if (region)
    tag (bytes, 10, region);
  number (bytes, key, value, TRUE);
  if (region)
    write_integer (bytes, 0, 1);
  write_integer (bytes, 0, 1);
  write_integer (bytes, 0, 1);
  return compressed (bytes);
}

static void
put (const gchar *directory, const gchar *filename, GBytes *bytes)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *path = g_build_filename (directory, filename, NULL);
  g_assert_true (mesh_fs_write (path, bytes, &error));
  g_assert_no_error (error);
}

static void
seed_and_days (void)
{
  const struct
  {
    WorldData data;
    gboolean expected_days;
    gint64 days;
  } cases[] = {
    { { 0, 48008, TRUE, TRUE, TRUE, FALSE }, TRUE, 2 },
    { { -19, 72000, TRUE, TRUE, FALSE, TRUE }, TRUE, 3 },
    { { 42, -48000, TRUE, TRUE, FALSE, TRUE }, TRUE, 0 },
    { { 0, 23999, FALSE, TRUE, TRUE, FALSE }, TRUE, 0 },
    { { 0, 0, FALSE, FALSE, TRUE, FALSE }, FALSE, 0 },
    { { 5, 0, TRUE, FALSE, FALSE, FALSE }, TRUE, 20 },
  };
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-world-XXXXXX", &error);
  g_assert_no_error (error);
  for (guint i = 0; i < G_N_ELEMENTS (cases); ++i)
    {
      g_autoptr (GBytes) level = level_dat ("Save", &cases[i].data);
      put (root, "level.dat", level);
      g_autoptr (MeshWorld) world = mesh_world_open (root, &error);
      g_assert_no_error (error);
      g_assert_cmpint (mesh_world_seed (world), ==, cases[i].data.seed);
      g_assert_cmpstr (mesh_world_name (world), ==, "Save");
      g_assert_cmpint (mesh_world_game_mode (world), ==, MESH_GAME_MODE_CREATIVE);
      g_assert_cmpint (g_date_time_to_unix (mesh_world_last_played (world)), ==, 10);
      gint64 days;
      g_assert_cmpint (mesh_world_day_count (world, &days), ==, cases[i].expected_days);
      if (cases[i].expected_days)
        g_assert_cmpint (days, ==, cases[i].days);
    }
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
zip_and_operations (gconstpointer data)
{
  const gchar *prefix = data;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-world-zip-XXXXXX", &error);
  g_assert_no_error (error);
  g_autofree gchar *archive = g_build_filename (root, "save.zip", NULL);
  g_autofree gchar *saves = g_build_filename (root, "saves", NULL);
  g_autofree gchar *level_path = g_strconcat (prefix, "level.dat", NULL);
  g_autofree gchar *generation_path = g_strconcat (prefix, "data/minecraft/world_gen_settings.dat", NULL);
  g_autofree gchar *clock_path = g_strconcat (prefix, "data/minecraft/world_clocks.dat", NULL);
  WorldData world_data = { .modern = TRUE };
  g_autoptr (GBytes) level = level_dat ("Archive", &world_data);
  g_autoptr (GBytes) seed = supplement (NULL, "seed", -8888);
  g_autoptr (GBytes) clocks = supplement ("minecraft:overworld", "total_ticks", 120005);
  const MeshZipEntry entries[] = {
    { .name = level_path, .contents = level },
    { .name = generation_path, .contents = seed },
    { .name = clock_path, .contents = clocks },
  };
  g_assert_true (mesh_zip_write (archive, entries, G_N_ELEMENTS (entries), NULL, NULL, NULL, &error));
  g_assert_no_error (error);
  g_autoptr (MeshWorldList) list = mesh_world_list_new (saves, &error);
  g_assert_no_error (error);
  g_autoptr (MeshWorld) world = mesh_world_list_install (list, archive, "Imported", &error);
  g_assert_no_error (error);
  g_assert_true (mesh_world_is_directory (world));
  g_assert_cmpint (mesh_world_seed (world), ==, -8888);
  gint64 days = -1;
  g_assert_true (mesh_world_day_count (world, &days));
  g_assert_cmpint (days, ==, 5);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_world_list_model (list)), ==, 1);
  guint selected = 0;
  g_auto (GStrv) uris = mesh_world_list_export_uris (list, &selected, 1);
  g_autofree gchar *expected = g_filename_to_uri (mesh_world_path (world), NULL, &error);
  g_assert_no_error (error);
  g_assert_cmpstr (uris[0], ==, expected);

  g_assert_true (mesh_world_rename (world, "New 🌍", &error));
  g_assert_no_error (error);
  g_autoptr (MeshWorld) reread = mesh_world_open (mesh_world_path (world), &error);
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_world_name (reread), ==, "New 🌍");
  g_assert_cmpint (mesh_world_seed (reread), ==, -8888);
  g_autoptr (MeshWorld) replacement = mesh_world_open (archive, &error);
  g_assert_no_error (error);
  g_assert_true (mesh_world_replace (reread, replacement, &error));
  g_assert_no_error (error);
  g_assert_cmpstr (mesh_world_name (reread), ==, "Archive");
  g_assert_true (mesh_world_list_reload (list, &error));
  g_assert_no_error (error);
  g_assert_true (mesh_world_list_delete (list, 0, 1, &error));
  g_assert_no_error (error);
  g_assert_cmpuint (g_list_model_get_n_items (mesh_world_list_model (list)), ==, 0);

  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

static void
malformed_world (void)
{
  g_autoptr (GError) error = NULL;
  g_autofree gchar *root = g_dir_make_tmp ("meshmc-world-malformed-XXXXXX", &error);
  g_assert_no_error (error);
  const guint8 wrong[] = { 10, 0, 0, 9, 0, 1, 'x', 4, 0xff, 0xff, 0xff, 0xff, 0 };
  g_autoptr (GBytes) data = g_bytes_new_static (wrong, sizeof wrong);
  g_autoptr (GBytes) level = mesh_gzip_compress (data, &error);
  g_assert_no_error (error);
  put (root, "level.dat", level);
  g_autoptr (MeshWorld) world = mesh_world_open (root, &error);
  g_assert_null (world);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA);
  g_clear_error (&error);
  g_assert_true (mesh_fs_remove (root, &error));
  g_assert_no_error (error);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);
  g_test_add_func ("/world/seed-and-days", seed_and_days);
  g_test_add_data_func ("/world/archive-root", "", zip_and_operations);
  g_test_add_data_func ("/world/archive-nested", "example/saved-world/", zip_and_operations);
  g_test_add_func ("/world/malformed", malformed_world);
  return g_test_run ();
}
