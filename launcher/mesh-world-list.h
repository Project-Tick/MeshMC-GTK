#pragma once

#include "mesh-world.h"

G_BEGIN_DECLS

#define MESH_TYPE_WORLD_LIST (mesh_world_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshWorldList, mesh_world_list, MESH, WORLD_LIST, GObject)

MeshWorldList *mesh_world_list_new (const gchar *directory, GError **error);
const gchar *mesh_world_list_directory (MeshWorldList *list);
GListModel *mesh_world_list_model (MeshWorldList *list);
gboolean mesh_world_list_reload (MeshWorldList *list, GError **error);
gboolean mesh_world_list_set_watching (MeshWorldList *list, gboolean enabled, GError **error);
MeshWorld *mesh_world_list_install (MeshWorldList *list, const gchar *path, const gchar *name, GError **error);
gboolean mesh_world_list_delete (MeshWorldList *list, guint first, guint count, GError **error);
gboolean mesh_world_list_reset_icon (MeshWorldList *list, guint index, GError **error);
gboolean mesh_world_list_import_files (MeshWorldList *list, GSList *files, GError **error);
GStrv mesh_world_list_export_uris (MeshWorldList *list, const guint *indices, guint count);

G_END_DECLS
