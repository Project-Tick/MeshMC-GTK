#pragma once

#include "ModDownloadTypes.h"
#include "minecraft/mod/ModFolderModel.h"
#include "tasks/Task.h"

G_BEGIN_DECLS

typedef struct _SoupSession SoupSession;

/* Copies MeshDownloadItem entries. Each verified file is committed individually
 * and the folder is refreshed when the task finishes, including after cancellation. */
MeshTask *mesh_content_download_task_new (SoupSession *session, MeshModFolder *folder, GPtrArray *items);

/* Local copies come from the browser and use the same verification and commit path. */
MeshTask *mesh_content_download_task_new_manual (SoupSession *session, MeshModFolder *folder, GPtrArray *items, GHashTable *local_files);

G_END_DECLS
