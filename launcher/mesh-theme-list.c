#include "mesh-file-system.h"
#include "mesh-theme.h"

static MeshThemeEntry *
builtin (const gchar *id, const gchar *title)
{
  MeshThemeEntry *entry = g_new0 (MeshThemeEntry, 1);
  entry->id = g_strdup (id);
  entry->title = g_strdup (mesh_tr_context ("QObject|", title));
  entry->details = g_strdup (mesh_tr_context ("ThemeList|", "Built in"));
  entry->built_in = TRUE;
  entry->data = mesh_theme_data_new (entry->title);
  if (!g_str_equal (id, "system"))
    {
      mesh_theme_default_colors (g_str_equal (id, "dark"), entry->data->colors);
      entry->data->set_colors = (1u << MESH_THEME_COLOR_COUNT) - 1;
    }
  return entry;
}

static gint
compare (gconstpointer a, gconstpointer b)
{
  const MeshThemeEntry *left = *(MeshThemeEntry *const *) a, *right = *(MeshThemeEntry *const *) b;
  g_autofree gchar *l = g_utf8_casefold (left->title, -1);
  g_autofree gchar *r = g_utf8_casefold (right->title, -1);
  return g_utf8_collate (l, r);
}

GPtrArray *
mesh_theme_list_scan (const gchar *folder)
{
  GPtrArray *rows = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_theme_entry_free);
  const gchar *ids[] = { "system", "bright", "dark" };
  const gchar *names[] = { "System", "Bright", "Dark" };
  for (guint i = 0; i < G_N_ELEMENTS (ids); ++i)
    g_ptr_array_add (rows, builtin (ids[i], names[i]));
  g_autoptr (GPtrArray) custom = g_ptr_array_new ();
  g_autoptr (GDir) dir = g_dir_open (folder, 0, NULL);
  const gchar *id;
  while (dir && (id = g_dir_read_name (dir)))
    {
      if (*id == '.' || g_str_equal (id, "system") || g_str_equal (id, "bright") || g_str_equal (id, "dark"))
        continue;
      g_autofree gchar *path = g_build_filename (folder, id, NULL);
      if (!g_file_test (path, G_FILE_TEST_IS_DIR) || g_file_test (path, G_FILE_TEST_IS_SYMLINK))
        continue;
      MeshThemeEntry *entry = mesh_custom_theme_load (path);
      if (entry)
        g_ptr_array_add (custom, entry);
    }
  g_ptr_array_sort (custom, compare);
  g_ptr_array_extend (rows, custom, NULL, NULL);
  return rows;
}
