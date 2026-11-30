#pragma once

#include "modplatform/ContentProviderModel.h"
#include "tasks/Task.h"

G_BEGIN_DECLS

#define MESH_TYPE_DEPENDENCY_RESOLVER (mesh_dependency_resolver_get_type ())
G_DECLARE_FINAL_TYPE (MeshDependencyResolver, mesh_dependency_resolver, MESH, DEPENDENCY_RESOLVER, MeshTask)

typedef struct
{
  MeshDownloadItem *download;
  gchar *project_id;
  gchar *name;
  MeshContentProvider provider;
  GPtrArray *required_by;
  gboolean required;
  gboolean maybe_installed;
} MeshResolvedDependency;

MeshDependencyResolver *mesh_dependency_resolver_new (GPtrArray *selected, MeshModMetadataIndex *installed, const gchar *game_version, const gchar *loader);
/* Borrowed MeshResolvedDependency rows. A missing download is unresolved. */
const GPtrArray *mesh_dependency_resolver_results (MeshDependencyResolver *resolver);

G_END_DECLS
