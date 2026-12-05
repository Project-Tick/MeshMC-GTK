#pragma once

#include "mesh-pages.h"

MeshPageSpec mesh_pack_browser_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache,
                                         MeshContentProvider provider, const gchar *id, const gchar *title,
                                         const gchar *help, const gchar *context, const gchar *const *sorts);

typedef struct
{
  GtkWidget *widget;
  GtkWidget *header;
  GtkWidget *details;
  GtkWidget *scroll;
  GtkWidget *search_button;
  GtkSearchEntry *search;
  GtkSpinner *busy;
  GtkSingleSelection *selection;
  GtkDropDown *versions;
} MeshPackCatalogControls;

MeshPackCatalogControls mesh_pack_catalog_controls_new (GListModel *items, SoupSession *session, MeshHttpCache *cache,
                                                        const gchar *context, const gchar *bucket, gboolean search, gboolean versions);
void mesh_pack_catalog_message (const MeshPackCatalogControls *controls, const gchar *plain);
