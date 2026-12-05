#pragma once
#include "mesh-account-data.h"

G_BEGIN_DECLS

gboolean mesh_auth_parse_xbox (JsonObject *account, const gchar *destination, JsonObject *response, GError **error);
gboolean mesh_auth_parse_access (JsonObject *account, const gchar *destination, JsonObject *response, GError **error);
gboolean mesh_auth_parse_profile (JsonObject *account, JsonObject *response, GError **error);
gboolean mesh_auth_parse_entitlements (JsonObject *account, JsonObject *response, GError **error);
gboolean mesh_auth_parse_rollout (JsonObject *response, const gchar *feature, gboolean *enabled, GError **error);

G_END_DECLS
