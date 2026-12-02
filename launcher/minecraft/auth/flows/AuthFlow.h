#pragma once

#include "minecraft/auth/AuthStep.h"

struct _MeshAuthFlow
{
  JsonObject *record;
  const gchar *client_id;
  const gchar *profile_name;
  GBytes *skin;
  const gchar *cape_id;
  gboolean slim_skin;
  gboolean interactive;
  gboolean use_xbox_token_exchange;
  gboolean use_store_entitlements;
  gchar *device_code;
  gchar *user_code;
  gchar *verification_uri;
  guint expires_in;
  guint poll_interval;
  gint64 deadline;
};

void mesh_auth_flow_clear (MeshAuthFlow *flow);
