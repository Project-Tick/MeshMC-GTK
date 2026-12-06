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
#include <glib.h>

#define MESH_META_ROOT_LIFETIME (55 * 60 * 1000)
#define MESH_META_ROOT_MINIMUM_AGE (60 * 1000)
#define MESH_META_ROOT_RETRY_DELAY (5 * 60 * 1000)

typedef enum
{
  MESH_META_DONE,
  MESH_META_WAIT_FOR_PARENT,
  MESH_META_FETCH,
  MESH_META_REFRESH_ROOT,
  MESH_META_USE_LOCAL,
  MESH_META_FAIL
} MeshMetaUpdateStep;

typedef enum
{
  MESH_META_FETCH_NOT_YET,
  MESH_META_FETCH_REFUSED,
  MESH_META_FETCH_FAILED
} MeshMetaFetch;

typedef struct
{
  gboolean is_root;
  gint64 root_fetched_ago; /* Milliseconds, -1 when never fetched. */
  gint64 root_failed_ago;
  gboolean root_busy;
  gboolean forced;
  gboolean parent_busy;
  gboolean current;
  gboolean has_local;
  MeshMetaFetch fetch;
  gboolean root_refreshed;
} MeshMetaUpdateState;

MeshMetaUpdateStep mesh_meta_next_update (const MeshMetaUpdateState *state);
