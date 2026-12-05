#pragma once
#include "mesh-skin-types.h"
#include "mesh-settings-object.h"

#define MESH_TYPE_SKINS_MODEL (mesh_skins_model_get_type ())
G_DECLARE_FINAL_TYPE (MeshSkinsModel, mesh_skins_model, MESH, SKINS_MODEL, GObject)

MeshSkinsModel *mesh_skins_model_new (const gchar *directory, MeshSettings *settings, GError **error);
GListModel *mesh_skins_model_items (MeshSkinsModel *model);
const gchar *mesh_skins_model_directory (MeshSkinsModel *model);
gboolean mesh_skins_model_set_directory (MeshSkinsModel *model, const gchar *directory, GError **error);
gboolean mesh_skins_model_reload (MeshSkinsModel *model, GError **error);
gboolean mesh_skins_model_watch (MeshSkinsModel *model, GError **error);
void mesh_skins_model_stop_watching (MeshSkinsModel *model);
MeshSkinEntry *mesh_skins_model_find (MeshSkinsModel *model, const gchar *name);
MeshSkinEntry *mesh_skins_model_find_texture (MeshSkinsModel *model, const gchar *id);
MeshSkinEntry *mesh_skins_model_install_file (MeshSkinsModel *model, const gchar *file, GError **error);
MeshSkinEntry *mesh_skins_model_install (MeshSkinsModel *model, GBytes *bytes, const gchar *name, GError **error);
gboolean mesh_skins_model_delete (MeshSkinsModel *model, const gchar *name, GError **error);
