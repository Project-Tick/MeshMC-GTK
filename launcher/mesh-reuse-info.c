#include "mesh-file-system.h"
#include "mesh-theme.h"

gchar *
mesh_theme_reuse_summary (const gchar *source)
{
  g_autofree gchar *path = g_strconcat (source, ".license", NULL);
  g_autoptr (GFile) file = g_file_new_for_path (path);
  g_autoptr (GBytes) bytes = mesh_fs_read_limited (file, 64 * 1024, NULL, NULL);
  if (!bytes)
    return g_strdup ("");
  gsize length;
  const gchar *raw = g_bytes_get_data (bytes, &length);
  g_autofree gchar *text = raw ? g_utf8_make_valid (raw, length) : g_strdup ("");
  g_auto (GStrv) lines = g_strsplit (text, "\n", -1);
  gchar *copyright = NULL, *license = NULL;
  const gchar *author_prefix = "SPDX-FileCopyrightText:", *license_prefix = "SPDX-License-Identifier:";
  for (guint i = 0; lines[i] && (!copyright || !license); ++i)
    {
      gchar *line = g_strstrip (lines[i]);
      if (!copyright && g_str_has_prefix (line, author_prefix))
        {
          copyright = g_strstrip (line + strlen (author_prefix));
          gchar *mail = strchr (copyright, '<');
          if (mail)
            {
              *mail = '\0';
              g_strstrip (copyright);
            }
        }
      else if (!license && g_str_has_prefix (line, license_prefix))
        license = g_strstrip (line + strlen (license_prefix));
    }
  if (copyright && *copyright && license && *license)
    return g_strconcat (copyright, " · ", license, NULL);
  return g_strdup (copyright && *copyright ? copyright : license ? license : "");
}
