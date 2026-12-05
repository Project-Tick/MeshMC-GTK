#pragma once

#include "mesh-mod-download-types.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_INSTALL_FRESH,
  MESH_INSTALL_ALREADY_INSTALLED,
  MESH_INSTALL_UPDATE,
  MESH_INSTALL_NAME_CONFLICT,
  MESH_INSTALL_FILENAME_CLASH
} MeshInstallStatus;

typedef struct
{
  MeshDownloadItem *item;
  MeshInstallStatus status;
  gchar *reason;
} MeshInstallDecision;

/* Returns owned decisions in the order of the input items. */
GPtrArray *mesh_mod_install_analyze (GPtrArray *items, MeshModMetadataIndex *index);
/* Callers review name and file clashes before passing accepted decisions. */
GPtrArray *mesh_mod_install_plan (GPtrArray *decisions);
const gchar *mesh_mod_install_status_label (MeshInstallStatus status);

G_END_DECLS
