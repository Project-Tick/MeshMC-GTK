#pragma once

#include "mesh-minecraft-account.h"
#include "mesh-task.h"

#ifdef MESH_MINECRAFT_HTTP
#include <libsoup/soup.h>

G_BEGIN_DECLS

#define MESH_TYPE_ACCOUNT_TASK (mesh_account_task_get_type ())
G_DECLARE_FINAL_TYPE (MeshAccountTask, mesh_account_task, MESH, ACCOUNT_TASK, MeshTask)

typedef enum
{
  MESH_ACCOUNT_LOGIN,
  MESH_ACCOUNT_REFRESH,
  MESH_ACCOUNT_CREATE_PROFILE,
  MESH_ACCOUNT_CHANGE_APPEARANCE
} MeshAccountOperation;

typedef struct
{
  MeshAccountOperation operation;
  const gchar *client_id;
  const gchar *profile_name;
  /* NULL leaves the skin unchanged. Empty bytes explicitly reset it. */
  GBytes *skin;
  gboolean slim_skin;
  const gchar *cape_id;
} MeshAccountOptions;

/* Signals: verification-code (URI, code, expires-in), verification-cleared (). */
MeshTask *mesh_account_task_new (MeshMinecraftAccount *account, SoupSession *session, const MeshAccountOptions *options);

G_END_DECLS
#endif
