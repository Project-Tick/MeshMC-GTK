#include "UpdateStep.h"

#define MINUTE (60 * 1000)

static void next_steps(void)
{
    const struct
    {
        const gchar *description;
        MeshMetaUpdateState state;
        MeshMetaUpdateStep expected;
    } cases[] = {
        {"root never fetched", {.root_fetched_ago = -1, .root_failed_ago = -1, .is_root = TRUE}, MESH_META_FETCH},
        {"root fetched 10 minutes ago", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .is_root = TRUE}, MESH_META_DONE},
        {"root fetched an hour ago", {.root_fetched_ago = 60 * MINUTE, .root_failed_ago = -1, .is_root = TRUE}, MESH_META_FETCH},
        {"root fresh, but forced", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .is_root = TRUE, .forced = TRUE}, MESH_META_FETCH},
        {"root failed a minute ago", {.root_fetched_ago = 60 * MINUTE, .root_failed_ago = MINUTE, .is_root = TRUE}, MESH_META_DONE},
        {"root failed a minute ago, forced", {.root_fetched_ago = 60 * MINUTE, .root_failed_ago = MINUTE, .is_root = TRUE, .forced = TRUE}, MESH_META_DONE},
        {"root failed 6 minutes ago", {.root_fetched_ago = -1, .root_failed_ago = 6 * MINUTE, .is_root = TRUE}, MESH_META_FETCH},
        {"root unreachable, local copy", {.root_fetched_ago = -1, .root_failed_ago = -1, .is_root = TRUE, .fetch = MESH_META_FETCH_FAILED, .has_local = TRUE}, MESH_META_USE_LOCAL},
        {"root unreachable, nothing local", {.root_fetched_ago = -1, .root_failed_ago = -1, .is_root = TRUE, .fetch = MESH_META_FETCH_FAILED}, MESH_META_FAIL},
        {"root refused, local copy", {.root_fetched_ago = -1, .root_failed_ago = -1, .is_root = TRUE, .fetch = MESH_META_FETCH_REFUSED, .has_local = TRUE}, MESH_META_USE_LOCAL},
        {"parent busy", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .parent_busy = TRUE}, MESH_META_WAIT_FOR_PARENT},
        {"current", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = TRUE, .has_local = TRUE}, MESH_META_DONE},
        {"stale", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE}, MESH_META_FETCH},
        {"not there", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = FALSE}, MESH_META_FETCH},
        {"unreachable, local copy", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_FAILED}, MESH_META_USE_LOCAL},
        {"unreachable, nothing local", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = FALSE, .fetch = MESH_META_FETCH_FAILED}, MESH_META_FAIL},
        {"hash mismatch", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_REFUSED}, MESH_META_REFRESH_ROOT},
        {"hash mismatch, root never fetched", {.root_fetched_ago = -1, .root_failed_ago = -1, .current = FALSE, .has_local = FALSE, .fetch = MESH_META_FETCH_REFUSED}, MESH_META_REFRESH_ROOT},
        {"hash mismatch, root being fetched", {.root_fetched_ago = 30 * 1000, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_REFUSED, .root_busy = TRUE}, MESH_META_REFRESH_ROOT},
        {"hash mismatch, root fresh", {.root_fetched_ago = 30 * 1000, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_REFUSED}, MESH_META_USE_LOCAL},
        {"hash mismatch, root fresh, nothing local", {.root_fetched_ago = 30 * 1000, .root_failed_ago = -1, .current = FALSE, .has_local = FALSE, .fetch = MESH_META_FETCH_REFUSED}, MESH_META_FAIL},
        {"hash mismatch, root failing", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = MINUTE, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_REFUSED}, MESH_META_USE_LOCAL},
        {"hash mismatch, root already fetched again", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = TRUE, .fetch = MESH_META_FETCH_REFUSED, .root_refreshed = TRUE}, MESH_META_USE_LOCAL},
        {"hash mismatch, root already fetched again, nothing local", {.root_fetched_ago = 10 * MINUTE, .root_failed_ago = -1, .current = FALSE, .has_local = FALSE, .fetch = MESH_META_FETCH_REFUSED, .root_refreshed = TRUE}, MESH_META_FAIL},
    };
    for (guint i = 0; i < G_N_ELEMENTS(cases); ++i)
    {
        g_test_message("%s", cases[i].description);
        g_assert_cmpint(mesh_meta_next_update(&cases[i].state), ==, cases[i].expected);
    }
}

int main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/metadata/update-step", next_steps);
    return g_test_run();
}
