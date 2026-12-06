/*
 * MeshMC - Minecraft Launcher
 * Copyright (C) 2026 Mehmet Samet Duman
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#pragma once

#include <libsoup/soup.h>

#include "mesh-http-meta-cache.h"
#include "mesh-mirrors.h"
#include "mesh-net-action.h"
#include "mesh-validator.h"

G_BEGIN_DECLS

typedef enum
{
  MESH_DOWNLOAD_DEFAULT = 0,
  MESH_DOWNLOAD_ACCEPT_LOCAL = 1 << 0,
  MESH_DOWNLOAD_NO_MIRRORS = 1 << 1,
  MESH_DOWNLOAD_FORCE_HTTP1 = 1 << 2,
  MESH_DOWNLOAD_IGNORE_CACHE = 1 << 3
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
  /* Optional schema check before committing a new response. Supply a size limit.
   * The caller retains the validation data until the action completes. */
  gboolean (*validate_body) (GBytes *bytes, gpointer data, GError **error);
  gpointer validation_data;
} MeshDownloadOptions;

/* The action copies its options and owns a reference to the session. */
MeshNetAction *mesh_download_new (SoupSession *session, const MeshDownloadOptions *options);

G_END_DECLS
