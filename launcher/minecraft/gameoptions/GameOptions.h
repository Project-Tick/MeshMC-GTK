#pragma once

#include <gio/gio.h>

G_BEGIN_DECLS

#define MESH_TYPE_GAME_OPTION (mesh_game_option_get_type ())
G_DECLARE_FINAL_TYPE (MeshGameOption, mesh_game_option, MESH, GAME_OPTION, GObject)

#define MESH_TYPE_GAME_OPTIONS (mesh_game_options_get_type ())
G_DECLARE_FINAL_TYPE (MeshGameOptions, mesh_game_options, MESH, GAME_OPTIONS, GObject)

const gchar *mesh_game_option_key (MeshGameOption *option);
const gchar *mesh_game_option_value (MeshGameOption *option);

MeshGameOptions *mesh_game_options_new (const gchar *path);
GListModel *mesh_game_options_model (MeshGameOptions *options);
gboolean mesh_game_options_is_loaded (MeshGameOptions *options);
gint mesh_game_options_version (MeshGameOptions *options);
gboolean mesh_game_options_reload (MeshGameOptions *options, GError **error);
gboolean mesh_game_options_save (MeshGameOptions *options, GError **error);

G_END_DECLS
