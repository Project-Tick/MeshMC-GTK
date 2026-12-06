#include "mesh-settings-page.h"
#include "mesh-wizard.h"

MeshWizardPage
mesh_java_wizard_page_new (MeshSettings *settings, MeshJavaInstallList *runtimes, const gchar *jar, const gchar *directory, gint ram)
{
  return (MeshWizardPage){
    .widget = mesh_java_settings_widget_new (runtimes, jar, directory, ram,
                                             setting_integer (settings, "MinMemAlloc"), setting_integer (settings, "MaxMemAlloc"), setting_integer (settings, "PermGen")),
    .context = "JavaWizardPage|",
    .title = "Java",
    .subtitle = "You do not have a working Java set up yet or it went missing.\nPlease select one of the following or browse for a java executable.",
    .refresh = mesh_java_settings_widget_refresh,
    .validate_java = TRUE,
  };
}
