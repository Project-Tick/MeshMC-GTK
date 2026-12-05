#include "mesh-file-system.h"
#include "mesh-theme.h"

static const gchar *const ids[] = { "multimc", "pe_colored", "pe_blue", "pe_dark", "pe_light", "flat", "OSX", "iOS" };
static const gchar *const titles[] = { "Default", "Colored", "Blue", "Dark icons", "Light icons", "Flat", "OSX", "iOS" };

static MeshThemeEntry *
entry_new (const gchar *id, gboolean built_in)
{
  MeshThemeEntry *entry = g_new0 (MeshThemeEntry, 1);
  entry->id = g_strdup (id);
  entry->built_in = built_in;
  return entry;
}

static MeshThemeEntry *
load (const gchar *folder, const gchar *id)
{
  MeshThemeEntry *entry = entry_new (id, FALSE);
  entry->folder = g_strdup (folder);
  g_autofree gchar *path = g_build_filename (folder, "index.theme", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GError) error = NULL;
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 1024 * 1024, NULL, &error);
  g_autoptr (GKeyFile) settings = g_key_file_new ();
  gsize length = 0;
  const gchar *data = bytes ? g_bytes_get_data (bytes, &length) : NULL;
  if (data && g_key_file_load_from_data (settings, data, length, G_KEY_FILE_NONE, &error))
    entry->title = g_key_file_get_locale_string (settings, "Icon Theme", "Name", NULL, &error);
  if (!entry->title || !*entry->title)
    {
      g_set_str (&entry->title, id);
      entry->error = g_strdup (error ? error->message : mesh_tr_context ("IconThemeList|", "The icon theme needs an index.theme file."));
      entry->details = g_strdup (entry->error);
    }
  else
    {
      g_autofree gchar *comment = g_key_file_get_locale_string (settings, "Icon Theme", "Comment", NULL, NULL);
      g_autofree gchar *license = mesh_theme_reuse_summary (path);
      entry->details = comment && *comment && *license ? g_strconcat (comment, " · ", license, NULL) :
        g_strdup (comment && *comment ? comment : license);
    }
  return entry;
}

static gint
compare (gconstpointer a, gconstpointer b)
{
  const MeshThemeEntry *left = *(MeshThemeEntry *const *) a, *right = *(MeshThemeEntry *const *) b;
  return g_utf8_collate (left->title, right->title);
}

GPtrArray *
mesh_icon_theme_list_scan (const gchar *folder)
{
  GPtrArray *rows = g_ptr_array_new_with_free_func ((GDestroyNotify) mesh_theme_entry_free);
  for (guint i = 0; i < G_N_ELEMENTS (ids); ++i)
    {
      MeshThemeEntry *entry = entry_new (ids[i], TRUE);
      entry->title = g_strdup (mesh_tr_context ("IconThemeList|", titles[i]));
      entry->details = g_strdup (mesh_tr_context ("IconThemeList|", "Built in"));
      g_ptr_array_add (rows, entry);
    }
  g_autoptr (GPtrArray) custom = g_ptr_array_new ();
  g_autoptr (GDir) dir = g_dir_open (folder, 0, NULL);
  const gchar *id;
  while (dir && (id = g_dir_read_name (dir)))
    {
      gboolean builtin = FALSE;
      for (guint i = 0; i < G_N_ELEMENTS (ids); ++i)
        builtin |= g_str_equal (ids[i], id);
      if (*id == '.' || builtin)
        continue;
      g_autofree gchar *path = g_build_filename (folder, id, NULL);
      if (g_file_test (path, G_FILE_TEST_IS_DIR) && !g_file_test (path, G_FILE_TEST_IS_SYMLINK))
        g_ptr_array_add (custom, load (path, id));
    }
  g_ptr_array_sort (custom, compare);
  g_ptr_array_extend (rows, custom, NULL, NULL);
  return rows;
}

GtkIconTheme *
mesh_icon_theme_new (const gchar *built_in_path, const gchar *folder, const gchar *id)
{
  GtkIconTheme *theme = gtk_icon_theme_new ();
  if (folder)
    gtk_icon_theme_add_search_path (theme, folder);
  if (built_in_path)
    gtk_icon_theme_add_search_path (theme, built_in_path);
  gtk_icon_theme_set_theme_name (theme, id ? id : "multimc");
  return theme;
}
