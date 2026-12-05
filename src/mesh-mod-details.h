#pragma once

#include <glib.h>

G_BEGIN_DECLS

typedef struct
{
  gchar *id;
  gchar *name;
  gchar *version;
  gchar *minecraft_version;
  gchar *homepage;
  gchar *update_url;
  gchar *description;
  GStrv authors;
  gchar *credits;
} MeshModDetails;

void mesh_mod_details_free (MeshModDetails *details);

G_DEFINE_AUTOPTR_CLEANUP_FUNC (MeshModDetails, mesh_mod_details_free)

G_END_DECLS
