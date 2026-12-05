#pragma once

#include "mesh-json.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_ACCOUNT_UNCHECKED,
  MESH_ACCOUNT_OFFLINE,
  MESH_ACCOUNT_WORKING,
  MESH_ACCOUNT_ONLINE,
  MESH_ACCOUNT_ERRORED,
  MESH_ACCOUNT_EXPIRED,
  MESH_ACCOUNT_GONE
} MeshAccountState;

JsonObject *mesh_account_data_copy (JsonObject *data);
const gchar *mesh_account_json_string (JsonObject *object, const gchar *field);
JsonObject *mesh_account_json_object (JsonObject *object, const gchar *field);
JsonObject *mesh_account_data_read (JsonObject *record, GError **error);
const gchar *mesh_account_data_token (JsonObject *record, const gchar *kind);
JsonObject *mesh_account_data_token_extra (JsonObject *record, const gchar *kind);
void mesh_account_data_put_token (JsonObject *record, const gchar *kind, const gchar *token, const gchar *refresh, gint64 issued, gint64 expires, JsonObject *extra);
gboolean mesh_account_data_can_play (JsonObject *record);

G_END_DECLS
