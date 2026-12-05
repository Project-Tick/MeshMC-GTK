#pragma once
#include <json-glib/json-glib.h>

#include "mesh-cape-cache.h"

#define MESH_TYPE_CAPE_ENTRY (mesh_cape_entry_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapeEntry, mesh_cape_entry, MESH, CAPE_ENTRY, GObject)
#define MESH_TYPE_CAPES_MODEL (mesh_capes_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshCapesModel, mesh_capes_model, MESH, CAPES_MODEL, GObject)

MeshCapesModel *mesh_capes_model_new (MeshCapeCache *cache);
GListModel *mesh_capes_model_items (MeshCapesModel *model);
const gchar *mesh_cape_entry_id (MeshCapeEntry *entry);
const gchar *mesh_cape_entry_name (MeshCapeEntry *entry);
GdkTexture *mesh_cape_entry_preview (MeshCapeEntry *entry);
/* Reads the profile's existing capes array (id, alias, URL and optional base64 PNG). */
void mesh_capes_model_set_profile (MeshCapesModel *model, JsonArray *capes);
