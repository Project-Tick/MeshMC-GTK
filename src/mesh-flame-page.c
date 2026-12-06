#include "mesh-pack-browser-page.h"

MeshPageSpec
mesh_flame_page_new (GtkWindow *dialog, SoupSession *session, MeshHttpCache *cache)
{
  const gchar *const sorts[] = { "Sort by featured", "Sort by popularity", "Sort by last updated", "Sort by name",
                                 "Sort by author", "Sort by total downloads", NULL };
  return mesh_pack_browser_page_new (dialog, session, cache, MESH_CONTENT_CURSEFORGE, "flame", "CurseForge",
                                     "Flame-platform", "FlamePage|", sorts);
}
