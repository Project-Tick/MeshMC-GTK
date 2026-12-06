#include "mesh-pack-browser-page.h"

MeshPageSpec
mesh_modrinth_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache)
{
  const gchar *const sorts[] = { "Sort by relevance", "Sort by total downloads", "Sort by follow count",
                                 "Sort by creation date", "Sort by last updated", NULL };
  return mesh_pack_browser_page_new (dialog, session, cache, MESH_CONTENT_MODRINTH, "modrinth", "Modrinth",
                                     NULL, "ModrinthPage|", sorts);
}
