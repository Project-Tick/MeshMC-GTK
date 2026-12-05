#pragma once
#include "mesh-json.h"
G_BEGIN_DECLS
/* The owned object preserves optional fields and provider extensions. */
JsonObject *mesh_atl_manifest_parse (GBytes *bytes, GError **error);
const gchar *mesh_atl_mod_directory (const gchar *type, const gchar *minecraft, gchar **owned);
G_END_DECLS
