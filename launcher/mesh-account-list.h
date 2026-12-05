#pragma once

#include "mesh-minecraft-account.h"
#ifdef MESH_MINECRAFT_HTTP
#include "mesh-account-task.h"
#endif

G_BEGIN_DECLS

#define MESH_TYPE_ACCOUNT_LIST (mesh_account_list_get_type ())
G_DECLARE_FINAL_TYPE (MeshAccountList, mesh_account_list, MESH, ACCOUNT_LIST, GObject)

MeshAccountList *mesh_account_list_new (const gchar *path, gboolean autosave);
GListModel *mesh_account_list_model (MeshAccountList *list);
gboolean mesh_account_list_load (MeshAccountList *list, GError **error);
gboolean mesh_account_list_save (MeshAccountList *list, GError **error);
MeshMinecraftAccount *mesh_account_list_default (MeshAccountList *list);
gboolean mesh_account_list_set_default (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
MeshMinecraftAccount *mesh_account_list_add (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
gboolean mesh_account_list_remove (MeshAccountList *list, MeshMinecraftAccount *account, GError **error);
MeshMinecraftAccount *mesh_account_list_find_profile (MeshAccountList *list, const gchar *name);
MeshMinecraftAccount *mesh_account_list_find_id (MeshAccountList *list, const gchar *id);
MeshMinecraftAccount *mesh_account_list_find_xid (MeshAccountList *list, const gchar *xid);

#ifdef MESH_MINECRAFT_HTTP
void mesh_account_list_enable_refresh (MeshAccountList *list, SoupSession *session, const gchar *client_id);
void mesh_account_list_request_refresh (MeshAccountList *list, MeshMinecraftAccount *account);
#endif

G_END_DECLS
