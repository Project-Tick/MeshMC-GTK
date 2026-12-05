#pragma once

#include "mesh-java-install-list.h"
#include "mesh-translations-model.h"
#include "mesh-http-meta-cache.h"

#include <gtk/gtk.h>
#include <libsoup/soup.h>

typedef struct
{
  GtkWidget *widget;
  const gchar *context, *title, *subtitle;
  void (*refresh) (GtkWidget *);
  gboolean (*apply) (GtkWidget *, MeshSettings *, GError **);
  gboolean validate_java;
} MeshWizardPage;

MeshWizardPage mesh_language_wizard_page_new (MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache);
MeshWizardPage mesh_java_wizard_page_new (MeshSettings *settings, MeshJavaInstallList *runtimes,
                                        const gchar *jar, const gchar *directory, gint ram);

GtkWindow *mesh_setup_wizard_new (GtkApplication *app, MeshSettings *settings,
                                 MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache,
                                 MeshJavaInstallList *runtimes, const gchar *jar, const gchar *directory, gint ram,
                                 void (*finished) (gpointer), gpointer data);
