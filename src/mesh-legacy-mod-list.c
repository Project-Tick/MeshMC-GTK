#include "mesh-legacy-mod-list.h"

#include "mesh-file-system.h"
#include "mesh-mod-folder-load-task.h"
#include "mesh-mod-metadata-index.h"

GPtrArray *
mesh_legacy_mod_list_read (const gchar *directory, const gchar *order_file, GError **error)
{
  g_autoptr (GError) scan_error = NULL;
  g_autoptr (GPtrArray) available = mesh_mod_folder_load (directory, FALSE, NULL, &scan_error);
  g_autoptr (GPtrArray) ordered = g_ptr_array_new_with_free_func (g_object_unref);
  if (!available)
    {
      if (g_error_matches (scan_error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND))
        return g_steal_pointer (&ordered);
      g_propagate_error (error, g_steal_pointer (&scan_error));
      return NULL;
    }
  g_autofree gchar *raw = NULL;
  gsize size;
  g_autofree gchar *text = NULL;
  if (order_file && g_file_get_contents (order_file, &raw, &size, NULL))
    {
      if (size >= 2 && (memcmp (raw, "\xff\xfe", 2) == 0 || memcmp (raw, "\xfe\xff", 2) == 0))
        text = g_convert (raw + 2, size - 2, "UTF-8", (guint8) raw[0] == 0xff ? "UTF-16LE" : "UTF-16BE", NULL, NULL, NULL);
      else
        text = g_strdup (size >= 3 && memcmp (raw, "\xef\xbb\xbf", 3) == 0 ? raw + 3 : raw);
    }
  g_auto (GStrv) lines = text ? g_strsplit (text, "\n", -1) : NULL;
  for (guint i = 0; lines && lines[i] && *g_strchomp (lines[i]); ++i)
    {
      gint match = -1;
      g_autofree gchar *canonical = mesh_mod_canonical_filename (lines[i]);
      for (guint j = 0; j < available->len; ++j)
        {
          const gchar *id = mesh_mod_id (available->pdata[j]);
          if (g_str_equal (lines[i], id))
            {
              match = j;
              break;
            }
          g_autofree gchar *file = mesh_mod_canonical_filename (id);
          if (g_str_equal (file, canonical))
            match = j;
        }
      if (match >= 0)
        g_ptr_array_add (ordered, g_ptr_array_steal_index (available, match));
    }
  g_ptr_array_extend_and_steal (ordered, g_steal_pointer (&available));
  return g_steal_pointer (&ordered);
}
