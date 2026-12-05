#pragma once
#include "mesh-instance-task.h"

G_BEGIN_DECLS

typedef struct
{
  const gchar *source;
  const gchar *provider;
  const gchar *pack_id;
  const gchar *pack_slug;
  const gchar *pack_name;
  const gchar *version_id;
  const gchar *version_label;
  const gchar *icon_url;
  const gchar *manual_downloads;
  gboolean trusted_source;
  gboolean allow_external_files;
  gboolean include_optional;
} MeshInstanceImportOptions;

MeshInstanceTask *mesh_instance_import_task_new (const MeshInstanceImportOptions *options);

G_END_DECLS
