#pragma once

#include "mesh-auth-request.h"
#include "mesh-parsers.h"

G_BEGIN_DECLS

typedef struct _MeshAuthFlow MeshAuthFlow;

typedef enum
{
  MESH_AUTH_STEP_DONE,
  MESH_AUTH_STEP_WAIT,
  MESH_AUTH_STEP_RETRY,
  MESH_AUTH_STEP_ERROR
} MeshAuthStepResult;

typedef struct
{
  const gchar *description;
  SoupMessage *(*request) (MeshAuthFlow *flow, GError **error);
  MeshAuthStepResult (*accept) (MeshAuthFlow *flow, const MeshAuthReply *reply, GError **error);
} MeshAuthStep;

#define MESH_MOJANG_SERVICES "https://api.minecraftservices.com"

SoupMessage *mesh_auth_step_json (const gchar *method, const gchar *uri, JsonObject *body, const gchar *authorization);
SoupMessage *mesh_auth_step_bearer (MeshAuthFlow *flow, const gchar *method, const gchar *uri, JsonObject *body);
gboolean mesh_auth_step_success (const MeshAuthReply *reply, GError **error);
JsonObject *mesh_auth_step_response (const MeshAuthReply *reply, GError **error);

G_END_DECLS
