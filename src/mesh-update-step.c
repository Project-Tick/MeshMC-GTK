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

#include "mesh-update-step.h"

static gboolean
deadline_passed (gint64 age, gint64 delay)
{
  return age < 0 || age >= delay;
}

MeshMetaUpdateStep
mesh_meta_next_update (const MeshMetaUpdateState *state)
{
  const gboolean retry_allowed =
      deadline_passed (state->root_failed_ago,
                       MESH_META_ROOT_RETRY_DELAY);

  if (state->fetch != MESH_META_FETCH_NOT_YET)
    {
      const gboolean stale_chain =
          !state->is_root &&
          !state->root_refreshed &&
          state->fetch == MESH_META_FETCH_REFUSED;

      if (stale_chain && (state->root_busy ||
                          (retry_allowed &&
                           deadline_passed (state->root_fetched_ago,
                                            MESH_META_ROOT_MINIMUM_AGE))))
        return MESH_META_REFRESH_ROOT;

      return state->has_local
                 ? MESH_META_USE_LOCAL
                 : MESH_META_FAIL;
    }

  if (!state->is_root)
    return state->parent_busy ? MESH_META_WAIT_FOR_PARENT : state->current ? MESH_META_DONE
                                                                           : MESH_META_FETCH;

  const gboolean download =
      retry_allowed &&
      (state->forced ||
       deadline_passed (state->root_fetched_ago,
                        MESH_META_ROOT_LIFETIME));

  return download ? MESH_META_FETCH : MESH_META_DONE;
}
