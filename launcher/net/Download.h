#pragma once

#include <libsoup/soup.h>
#include "net/HttpMetaCache.h"
#include "net/Mirrors.h"
#include "net/NetAction.h"
#include "net/Validator.h"

G_BEGIN_DECLS

typedef enum
{
    MESH_DOWNLOAD_DEFAULT = 0,
    MESH_DOWNLOAD_ACCEPT_LOCAL = 1 << 0,
    MESH_DOWNLOAD_NO_MIRRORS = 1 << 1,
    MESH_DOWNLOAD_FORCE_HTTP1 = 1 << 2
} MeshDownloadFlags;

typedef struct
{
    const gchar *uri;
    const gchar *destination; /* NULL writes to memory. A cache entry supplies its destination. */
    const gchar *user_agent;
    const gchar *curseforge_key;
    const gchar *const *explicit_mirrors;
    MeshMirrors *mirrors;
    MeshHttpCache *cache;
    MeshCacheEntry *entry;
    MeshNetValidation validation;
    MeshDownloadFlags flags;
    guint stall_timeout_ms;
} MeshDownloadOptions;

/* The action copies its options and owns a reference to the session. */
MeshNetAction *mesh_download_new(SoupSession *session, const MeshDownloadOptions *options);

G_END_DECLS
