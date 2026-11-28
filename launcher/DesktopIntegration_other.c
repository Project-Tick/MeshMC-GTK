#include "DesktopIntegration.h"

const gchar *mesh_desktop_application_id(void)
{
    return "org.projecttick.MeshMC";
}

MeshMenuStatus mesh_desktop_menu_status(const gchar *root, const MeshMenuLocations *locations)
{
    (void)root;
    (void)locations;
    return (MeshMenuStatus){.state = MESH_MENU_UNSUPPORTED};
}

void mesh_desktop_menu_status_clear(MeshMenuStatus *status)
{
    g_clear_pointer(&status->why, g_free);
    g_clear_pointer(&status->other, g_free);
}

gboolean mesh_desktop_menu_update(const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
    (void)root;
    (void)shown;
    (void)locations;
    (void)error;
    return TRUE;
}

gboolean mesh_desktop_menu_take_over(const gchar *root, gboolean shown, const MeshMenuLocations *locations, GError **error)
{
    (void)root;
    (void)shown;
    (void)locations;
    g_set_error_literal(error, G_IO_ERROR, G_IO_ERROR_NOT_SUPPORTED, "Applications menu installation is unsupported");
    return FALSE;
}
