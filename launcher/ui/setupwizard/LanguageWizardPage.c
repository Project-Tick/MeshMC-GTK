#include "ui/pages/SettingsPage.h"
#include "ui/setupwizard/Wizard.h"

static gboolean
apply (GtkWidget *widget, MeshSettings *settings, GError **error)
{
  const gchar *language = mesh_language_selection_widget_selected (widget);
  return !language || write_setting (settings, "Language", g_variant_new_string (language), error);
}

MeshWizardPage
mesh_language_wizard_page_new (MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache)
{
  return (MeshWizardPage){
    .widget = mesh_language_selection_widget_new (translations, session, cache),
    .context = "LanguageWizardPage|",
    .title = "Language",
    .subtitle = "Select the language to use in %1",
    .refresh = mesh_language_selection_widget_refresh,
    .apply = apply,
  };
}
