#include "ui/pages/SettingsPage.h"

static gboolean
apply (GtkWidget *widget, GError **error)
{
  const gchar *language = mesh_language_selection_widget_selected (widget);
  return !language || write_setting (page_settings (widget), "Language", g_variant_new_string (language), error);
}

MeshPageSpec
mesh_language_page_new (MeshSettings *settings, MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache)
{
  GtkWidget *widget = mesh_language_selection_widget_new (translations, session, cache);
  page_set_settings (widget, settings);
  return (MeshPageSpec){
    .id = "language-settings",
    .title = mesh_tr_context ("LanguagePage|", "Language"),
    .help = "Language-settings",
    .content = widget,
    .apply = apply,
  };
}
