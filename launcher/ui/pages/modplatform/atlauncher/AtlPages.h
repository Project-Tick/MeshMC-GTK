#pragma once

#include "modplatform/atlauncher/ATLPackIndex.h"
#include "ui/pages/modplatform/PackBrowserPage.h"

typedef struct
{
  gchar *term;
  guint sort;
} AtlCatalogueFilter;

GPtrArray *mesh_atl_list_model_parse (GBytes *bytes, GError **error);
gboolean mesh_atl_filter_matches (gpointer item, gpointer data);
gint mesh_atl_filter_compare (gconstpointer left, gconstpointer right, gpointer data);
