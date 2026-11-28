#pragma once

#include "Json.h"

typedef struct
{
    gchar *uid;
    gchar *equals;
    gchar *suggests;
} MeshMetaRequirement;

typedef struct
{
    gchar *uid;
    gchar *name;
    gchar *sha256;
} MeshMetaPackageInfo;

typedef struct
{
    gchar *version;
    gchar *type;
    gchar *sha256;
    gint64 released;
    gboolean recommended;
    gboolean volatile_version;
    GPtrArray *requires;
    GPtrArray *conflicts;
} MeshMetaVersionInfo;

gboolean mesh_meta_json_format_valid(JsonObject *object, gboolean required, GError **error);
gboolean mesh_meta_valid_segment(const gchar *name);
GPtrArray *mesh_meta_json_requirements(JsonObject *object, const gchar *key, GError **error);
void mesh_meta_json_write_requirements(JsonObject *object, const gchar *key, GPtrArray *requirements);
GPtrArray *mesh_meta_json_packages(JsonObject *root, GError **error);
GPtrArray *mesh_meta_json_versions(JsonObject *root, GError **error);
MeshMetaVersionInfo *mesh_meta_json_version(JsonObject *object, gboolean listed, GError **error);
void mesh_meta_version_info_free(MeshMetaVersionInfo *info);
G_DEFINE_AUTOPTR_CLEANUP_FUNC(MeshMetaVersionInfo, mesh_meta_version_info_free)
