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
