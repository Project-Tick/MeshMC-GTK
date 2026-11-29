#pragma once

#include "settings/SettingsObject.h"

const gchar *mesh_java_binary_name (void);
gchar *mesh_java_managed_root (MeshSettings *settings);
gchar *mesh_java_find_launch_jar (const gchar *launcher_binary_directory, const gchar *name);
gchar *mesh_java_find_checker_jar (const gchar *launcher_binary_directory);
gchar **mesh_java_find_paths (const gchar *managed_root);
/* Returns a native path to a regular Java launcher. The tree is not traversed through symlinks. */
gchar *mesh_java_find_binary (const gchar *directory);
/* The caller owns the environment, suitable for g_subprocess_launcher_set_environ(). */
gchar **mesh_java_clean_environment (const gchar *launcher_binary_directory);
