#pragma once

#include "mesh-base-profiler.h"
#include "mesh-windows.h"

gint mesh_application_run (gint argc, gchar **argv);
GtkWindow *mesh_application_main (MeshApplication *app, gboolean present);
GtkWindow *mesh_application_open_accounts (MeshApplication *app, GtkWindow *parent, const gchar *id);

MeshTask *mesh_launch_controller_new (MeshApplication *app, const MeshServices *services, MeshInstance *instance,
                                     GtkWindow *parent, gboolean online, gboolean demo, MeshMinecraftAccount *account,
                                     const gchar *offline_name, MeshQuickPlayTarget *target, MeshProfiler *profiler);
void mesh_launch_controller_kill (MeshTask *task);
