#include "mesh-widgets.h"

GtkWidget *
mesh_mc_mod_info_frame_new (void)
{
  return mesh_error_frame_new ();
}

void
mesh_mc_mod_info_frame_update (GtkWidget *widget, MeshMod *mod)
{
  if (!mod || mesh_mod_kind (mod) == MESH_MOD_DIRECTORY)
    {
      mesh_error_frame_set (widget, NULL, NULL);
      return;
    }
  const MeshModDetails *details = mesh_mod_details (mod);
  const gchar *name = mesh_mod_name (mod);
  if (!name || !*name)
    name = mesh_mod_id (mod);

  g_autofree gchar *escaped_name = g_markup_escape_text (name, -1);
  g_autofree gchar *url = details && details->homepage && *details->homepage
                              ? g_markup_escape_text (details->homepage, -1)
                              : NULL;
  g_autofree gchar *link = url ? g_strdup_printf ("<a href=\"%s\">%s</a>", url, escaped_name) : NULL;
  const gchar *title = link ? link : escaped_name;
  g_autofree gchar *title_with_authors = NULL;
  if (details && details->authors && details->authors[0])
    {
      g_autofree gchar *author_names = g_strjoinv (", ", details->authors);
      g_autofree gchar *authors = g_markup_escape_text (author_names, -1);
      title_with_authors = g_strconcat (title, " by ", authors, NULL);
      title = title_with_authors;
    }
  mesh_error_frame_set_title_markup (widget, title, details ? details->description : NULL);
}
