#include "ui/pages/SettingsPage.h"

static gboolean
apply (GtkWidget *widget, GError **error)
{
  MeshSettings *settings = page_settings (widget);
  return write_setting (settings, "PreLaunchCommand", g_variant_new_string (mesh_custom_commands_prelaunch (widget)), error) && write_setting (settings, "WrapperCommand", g_variant_new_string (mesh_custom_commands_wrapper (widget)), error) && write_setting (settings, "PostExitCommand", g_variant_new_string (mesh_custom_commands_postexit (widget)), error);
}

MeshPageSpec
mesh_custom_commands_page_new (MeshSettings *settings)
{
  g_autofree gchar *pre = setting_string (settings, "PreLaunchCommand");
  g_autofree gchar *wrapper = setting_string (settings, "WrapperCommand");
  g_autofree gchar *post = setting_string (settings, "PostExitCommand");
  GtkWidget *widget = mesh_custom_commands_new (FALSE, TRUE, pre, wrapper, post);
  page_set_settings (widget, settings);
  return (MeshPageSpec){
    .id = "custom-commands",
    .title = mesh_tr_context ("CustomCommandsPage|", "Custom Commands"),
    .help = "Custom-commands",
    .content = widget,
    .apply = apply,
  };
}
