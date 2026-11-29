#pragma once

#include <json-glib/json-glib.h>

#include "GradleSpecifier.h"
#include "OpSys.h"

G_BEGIN_DECLS

GArray *mesh_library_rules_read (JsonObject *library, GError **error);
gboolean mesh_library_rules_allow (const GArray *rules, const MeshGradleSpecifier *coordinate, MeshOpSys system);

G_END_DECLS
