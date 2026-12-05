#include "mesh-windows.h"

void
mesh_mac_menu_bar_update (GtkApplication *app, MeshSettings *settings, GMenuModel *model)
{
#ifdef __APPLE__
  g_autoptr (GVariant) value = mesh_settings_get (settings, "MacNativeMenuBar");
  gtk_application_set_menubar (app, !value || g_variant_get_boolean (value) ? model : NULL);
#else
  (void) app;
  (void) settings;
  (void) model;
#endif
}
