#pragma once

#include "mesh-theme.h"

typedef struct
{
  GtkWidget *widget;
  const gchar *context, *title, *subtitle;
  void (*refresh) (GtkWidget *);
  gboolean (*apply) (GtkWidget *, MeshSettings *, GError **);
  gboolean validate_java;
} MeshWizardPage;

GtkWidget *mesh_appearance_selection_new (MeshSettings *settings, MeshThemeManager *manager, gboolean setup);
MeshWizardPage mesh_language_wizard_page_new (MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache);
MeshWizardPage mesh_theme_wizard_page_new (MeshSettings *settings, MeshThemeManager *themes);
MeshWizardPage mesh_java_wizard_page_new (MeshSettings *settings, MeshJavaInstallList *runtimes,
                                        const gchar *jar, const gchar *directory, gint ram);

GtkWindow *mesh_setup_wizard_new (GtkApplication *app, MeshSettings *settings, MeshThemeManager *themes,
                                 MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache,
                                 MeshJavaInstallList *runtimes, const gchar *jar, const gchar *directory, gint ram,
                                 void (*finished) (gpointer), gpointer data);
