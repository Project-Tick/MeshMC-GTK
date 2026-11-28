#pragma once
#include <gio/gio.h>

#define MESH_TYPE_SCREENSHOT (mesh_screenshot_get_type ())
G_DECLARE_FINAL_TYPE (MeshScreenshot, mesh_screenshot, MESH, SCREENSHOT, GObject)

MeshScreenshot *mesh_screenshot_new (GFile *file);
GFile *mesh_screenshot_file (MeshScreenshot *shot);
const gchar *mesh_screenshot_imgur_id (MeshScreenshot *shot);
const gchar *mesh_screenshot_delete_hash (MeshScreenshot *shot);
const gchar *mesh_screenshot_url (MeshScreenshot *shot);
void mesh_screenshot_set_upload (MeshScreenshot *shot, const gchar *id, const gchar *delete_hash, const gchar *url);
