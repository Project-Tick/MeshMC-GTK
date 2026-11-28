#pragma once

#include <gio/gio.h>

#define MESH_TYPE_QUICK_PLAY_TARGET (mesh_quick_play_target_get_type ())
G_DECLARE_FINAL_TYPE (MeshQuickPlayTarget, mesh_quick_play_target, MESH, QUICK_PLAY_TARGET, GObject)
#define MESH_MINECRAFT_DEFAULT_PORT 25565

MeshQuickPlayTarget *mesh_quick_play_multiplayer (const gchar *address);
MeshQuickPlayTarget *mesh_quick_play_singleplayer (const gchar *world);
const gchar *mesh_quick_play_address (MeshQuickPlayTarget *target);
guint16 mesh_quick_play_port (MeshQuickPlayTarget *target);
const gchar *mesh_quick_play_world (MeshQuickPlayTarget *target);
void mesh_quick_play_set_address (MeshQuickPlayTarget *target, const gchar *address, guint16 port);
