#pragma once

#include "modplatform/ContentApi.h"

G_BEGIN_DECLS

#define MESH_MODRINTH_PAGE_SIZE 20
#define MESH_MODRINTH_CDN_HOST "cdn.modrinth.com"

const MeshContentSort *mesh_modrinth_sorts (gsize *length);
gchar *mesh_modrinth_search_uri (const MeshContentSearch *query);
gchar *mesh_modrinth_modpack_search_uri (const gchar *term, guint sort, guint offset);
gchar *mesh_modrinth_name_search_uri (const gchar *name, guint limit);
gchar *mesh_modrinth_project_uri (const gchar *project);
gchar *mesh_modrinth_project_page_uri (const gchar *project);
gchar *mesh_modrinth_versions_uri (const MeshContentVersions *query);
gchar *mesh_modrinth_version_uri (const gchar *version);
gchar *mesh_modrinth_version_by_hash_uri (const gchar *sha1);
const gchar *mesh_modrinth_categories_uri (void);
const gchar *mesh_modrinth_version_files_uri (void);
gboolean mesh_modrinth_is_version_id (const gchar *candidate);
gboolean mesh_modrinth_is_mrpack_host (const gchar *host);

G_END_DECLS
