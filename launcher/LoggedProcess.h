#pragma once

#include <gio/gio.h>
#include "MessageLevel.h"

G_BEGIN_DECLS

#define MESH_TYPE_LOGGED_PROCESS (mesh_logged_process_get_type())
G_DECLARE_FINAL_TYPE(MeshLoggedProcess, mesh_logged_process, MESH, LOGGED_PROCESS, GObject)

typedef enum
{
    MESH_PROCESS_IDLE,
    MESH_PROCESS_STARTING,
    MESH_PROCESS_FAILED_TO_START,
    MESH_PROCESS_RUNNING,
    MESH_PROCESS_FINISHED,
    MESH_PROCESS_CRASHED,
    MESH_PROCESS_ABORTED
} MeshProcessState;

/* Signals: log (string, integer message level) and state-changed (integer state). */
MeshLoggedProcess *mesh_logged_process_new(void);
gboolean mesh_logged_process_start(MeshLoggedProcess *process, const gchar *const *argv,
                                    const gchar *directory, const gchar *const *environment, GError **error);
void mesh_logged_process_kill(MeshLoggedProcess *process);
void mesh_logged_process_set_detachable(MeshLoggedProcess *process, gboolean detachable);
MeshProcessState mesh_logged_process_state(MeshLoggedProcess *process);
gint mesh_logged_process_exit_code(MeshLoggedProcess *process);
gint64 mesh_logged_process_id(MeshLoggedProcess *process);
GOutputStream *mesh_logged_process_stdin(MeshLoggedProcess *process);

G_END_DECLS
