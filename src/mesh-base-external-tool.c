#include "mesh-base-external-tool.h"

#include "mesh-jprofiler.h"
#include "mesh-jvisualvm.h"
#include "mesh-mcedit-tool.h"
#include "mesh-po-translator.h"

void
mesh_external_tools_register_settings (MeshSettings *settings)
{
  mesh_jprofiler_register_settings (settings);
  mesh_jvisualvm_register_settings (settings);
  mesh_mcedit_register_settings (settings);
}

gchar *
mesh_external_tool_path (MeshSettings *settings, const gchar *key)
{
  g_autoptr (GVariant) value = mesh_settings_get (settings, key);
  return value && g_variant_is_of_type (value, G_VARIANT_TYPE_STRING) ? g_variant_dup_string (value, NULL) : g_strdup ("");
}

gboolean
mesh_external_tool_check_directory (const gchar *path, GError **error)
{
  if (!path || !*path)
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT, mesh_tr_context ("ExternalTool", "Path is empty"));
      return FALSE;
    }
  if (g_file_test (path, G_FILE_TEST_IS_DIR))
    return TRUE;
  g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_NOT_DIRECTORY, mesh_tr_context ("ExternalTool", "Path does not exist"));
  return FALSE;
}
