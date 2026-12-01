#include "ui/setupwizard/Wizard.h"

static gboolean
apply (GtkWidget *widget, MeshSettings *settings, GError **error)
{
  (void) settings;
  MeshThemeManager *themes = g_object_get_data (G_OBJECT (widget), "mesh-wizard-themes");
  return mesh_theme_manager_choose (themes, mesh_theme_manager_choice (themes, MESH_THEME_COLORS),
    mesh_theme_manager_accent_source (themes), mesh_theme_manager_custom_accent (themes), error);
}

MeshWizardPage
mesh_theme_wizard_page_new (MeshSettings *settings, MeshThemeManager *themes)
{
  GtkWidget *widget = mesh_appearance_selection_new (settings, themes, TRUE);
  g_object_set_data_full (G_OBJECT (widget), "mesh-wizard-themes", g_object_ref (themes), g_object_unref);
  return (MeshWizardPage){
    .widget = widget,
    .context = "ThemeWizardPage|",
    .title = "Appearance",
    .subtitle = "Choose how %1 looks. You can change it later in the settings.",
    .apply = apply,
  };
}
