#include "mesh-auth-flow.h"

void
mesh_auth_flow_clear (MeshAuthFlow *flow)
{
  g_clear_pointer (&flow->record, json_object_unref);
  g_clear_pointer (&flow->device_code, g_free);
  g_clear_pointer (&flow->user_code, g_free);
  g_clear_pointer (&flow->verification_uri, g_free);
  flow->expires_in = 0;
  flow->deadline = 0;
  flow->poll_interval = 0;
  flow->use_xbox_token_exchange = FALSE;
  flow->use_store_entitlements = FALSE;
}
