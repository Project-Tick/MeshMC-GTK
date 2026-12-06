#include "mesh-jvisualvm.h"

#include "mesh-base-external-tool.h"
#include "mesh-file-system.h"
#include "mesh-po-translator.h"

void
mesh_jvisualvm_register_settings (MeshSettings *settings)
{
  if (mesh_settings_contains (settings, "JVisualVMPath"))
    return;
  g_autofree gchar *path = mesh_fs_resolve_executable ("jvisualvm");
  if (!path)
    path = mesh_fs_resolve_executable ("visualvm");
  mesh_settings_register_key (settings, "JVisualVMPath", g_variant_new_string (path ? path : ""));
}

gboolean
mesh_jvisualvm_check (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, mesh_tr_context ("JavaProfiler", "Empty path"));
      return FALSE;
    }
  g_autofree gchar *name = g_path_get_basename (path);
  if (strstr (name, "visualvm") && g_file_test (path, G_FILE_TEST_IS_REGULAR) && g_file_test (path, G_FILE_TEST_IS_EXECUTABLE))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA, mesh_tr_context ("JavaProfiler", "Invalid path to JVisualVM"));
  return FALSE;
}

static GStrv
prepare (MeshSettings *settings, gint64 pid, gchar **ready, GError **error)
{
  g_autofree gchar *path = mesh_external_tool_path (settings, "JVisualVMPath");
  if (!mesh_jvisualvm_check (path, error))
    return NULL;
  GStrv argv = g_new0 (gchar *, 4);
  argv[0] = mesh_fs_absolute (path);
  argv[1] = g_strdup ("--openpid");
  argv[2] = g_strdup_printf ("%" G_GINT64_FORMAT, pid);
  *ready = g_strdup (mesh_tr_context ("JVisualVM|", "JVisualVM started"));
  return argv;
}

MeshProfiler *
mesh_jvisualvm_new (MeshSettings *settings)
{
  mesh_jvisualvm_register_settings (settings);
  return mesh_profiler_new (settings, prepare);
}
