#pragma once

#include "mesh-file-system.h"

G_BEGIN_DECLS

#define MESH_TYPE_FILE_WATCHER (mesh_file_watcher_get_type ())
G_DECLARE_FINAL_TYPE (MeshFileWatcher, mesh_file_watcher, MESH, FILE_WATCHER, GObject)

MeshFileWatcher *mesh_file_watcher_new (void);
void mesh_file_watcher_set_root (MeshFileWatcher *watcher, GFile *root);
GFile *mesh_file_watcher_get_root (MeshFileWatcher *watcher);
void mesh_file_watcher_set_watch_files (MeshFileWatcher *watcher, gboolean watch_files);
void mesh_file_watcher_set_filter (MeshFileWatcher *watcher, MeshPathFilter match, gpointer data, GDestroyNotify destroy);
GPtrArray *mesh_file_watcher_get_files (MeshFileWatcher *watcher);
void mesh_file_watcher_set_enabled (MeshFileWatcher *watcher, gboolean enabled);

G_END_DECLS
