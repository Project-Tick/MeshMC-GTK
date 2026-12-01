#pragma once

#include "ui/pages/modplatform/PackBrowserPage.h"

typedef struct
{
  gchar *url, *minecraft, *current, *endpoint;
  gchar *website, *description, *author;
  GStrv versions;
} MeshTechnicPack;

gchar *mesh_technic_search_uri (const gchar *term, gboolean *single);
gchar *mesh_technic_pack_uri (const gchar *slug);
GPtrArray *mesh_technic_model_parse_results (GBytes *bytes, gboolean single, GError **error);
gboolean mesh_technic_model_parse_detail (GBytes *bytes, const gchar *slug, MeshTechnicPack *pack, GError **error);
void mesh_technic_pack_clear (MeshTechnicPack *pack);
