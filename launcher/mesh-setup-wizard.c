#include "BuildConfig.h"
#include "mesh-dialogs.h"
#include "mesh-settings-page.h"
#include "mesh-wizard.h"

typedef struct
{
  GtkWindow *window;
  GtkWidget *back, *next, *refresh;
  GtkLabel *title, *subtitle;
  GtkStack *stack;
  MeshSettings *settings;
  MeshThemeManager *themes;
  MeshWizardPage pages[3];
  guint count, current;
  gboolean checking, closed;
  void (*finished) (gpointer);
  gpointer data;
} Wizard;

static void
set_page (Wizard *wizard)
{
  MeshWizardPage *page = &wizard->pages[wizard->current];
  const gchar *args[] = { mesh_build_config.launcher_name, NULL };
  g_autofree gchar *subtitle = mesh_tr_format (page->context, page->subtitle, args);
  g_autofree gchar *title = mesh_tr_format ("SetupWizard|", "%1 Quick Setup", args);
  gtk_window_set_title (wizard->window, title);
  gtk_label_set_text (wizard->title, mesh_tr_context (page->context, page->title));
  gtk_label_set_text (wizard->subtitle, subtitle);
  gtk_stack_set_visible_child (wizard->stack, page->widget);
  gtk_widget_set_sensitive (wizard->back, wizard->current > 0 && !wizard->checking);
  gtk_widget_set_sensitive (wizard->next, !wizard->checking);
  gtk_widget_set_sensitive (wizard->refresh, !wizard->checking);
  gtk_widget_set_visible (wizard->refresh, page->refresh != NULL);
  gtk_button_set_label (GTK_BUTTON (wizard->back), mesh_tr_context ("SetupWizard|", "Back"));
  gtk_button_set_label (GTK_BUTTON (wizard->next), (wizard->current + 1 < wizard->count ? mesh_tr_context ("SetupWizard|", "Next") : mesh_tr_context ("SetupWizard|", "Finish")));
  gtk_button_set_label (GTK_BUTTON (wizard->refresh), mesh_tr_context ("SetupWizard|", "Refresh"));
}

static void
language_changed (MeshTranslationsModel *translations, const gchar *key, GtkWindow *window)
{
  (void) translations;
  (void) key;
  set_page (g_object_get_data (G_OBJECT (window), "mesh-wizard"));
}

static gboolean
close_requested (GtkWindow *window, Wizard *wizard)
{
  (void) window;
  if (!wizard->closed)
    {
      wizard->closed = TRUE;
      mesh_theme_manager_restore (wizard->themes);
      if (wizard->finished)
        wizard->finished (wizard->data);
    }
  return FALSE;
}

static void
next_page (Wizard *wizard)
{
  if (wizard->current + 1 == wizard->count)
    gtk_window_close (wizard->window);
  else
    {
      ++wizard->current;
      set_page (wizard);
    }
}

static void
java_validated (GObject *source, GAsyncResult *result, gpointer data)
{
  g_autoptr (GtkWindow) window = data;
  Wizard *wizard = g_object_get_data (G_OBJECT (window), "mesh-wizard");
  if (wizard->closed)
    return;
  wizard->checking = FALSE;
  set_page (wizard);
  GtkWidget *widget = GTK_WIDGET (source);
  g_autoptr (GError) error = NULL;
  MeshJavaValidation validation = mesh_java_settings_widget_validate_finish (widget, result, &error);
  if (validation != MESH_JAVA_VALIDATE_BLOCKED)
    {
      gint min, max, permgen;
      mesh_java_settings_widget_memory (widget, &min, &max, &permgen);
      MeshSettings *settings = wizard->settings;
      if ((validation != MESH_JAVA_VALIDATE_READY || write_setting (settings, "JavaPath",
            g_variant_new_string (mesh_java_settings_widget_path (widget)), &error)) &&
          write_setting (settings, "MinMemAlloc", g_variant_new_int32 (min), &error) &&
          write_setting (settings, "MaxMemAlloc", g_variant_new_int32 (max), &error) &&
          (permgen > 0 ? write_setting (settings, "PermGen", g_variant_new_int32 (permgen), &error) :
            mesh_settings_reset (settings, "PermGen", &error)))
        next_page (wizard);
    }
  if (error)
    mesh_custom_message_box_show (GTK_WIDGET (window), mesh_tr ("Error"), error->message);
}

static void
next_clicked (GtkButton *button, Wizard *wizard)
{
  (void) button;
  const MeshWizardPage *page = &wizard->pages[wizard->current];
  if (page->validate_java)
    {
      wizard->checking = TRUE;
      set_page (wizard);
      mesh_java_settings_widget_validate_async (page->widget, NULL, java_validated, g_object_ref (wizard->window));
      return;
    }
  g_autoptr (GError) error = NULL;
  if (!page->apply || page->apply (page->widget, wizard->settings, &error))
    next_page (wizard);
  else if (error)
    mesh_custom_message_box_show (GTK_WIDGET (wizard->window), mesh_tr ("Error"), error->message);
}

static void
back_clicked (GtkButton *button, Wizard *wizard)
{
  (void) button;
  if (wizard->current)
    {
      --wizard->current;
      set_page (wizard);
    }
}

static void
refresh_clicked (GtkButton *button, Wizard *wizard)
{
  (void) button;
  MeshWizardPage *page = &wizard->pages[wizard->current];
  if (page->refresh)
    page->refresh (page->widget);
}

static void
wizard_free (gpointer data)
{
  Wizard *wizard = data;
  g_object_unref (wizard->settings);
  g_object_unref (wizard->themes);
  g_free (wizard);
}

GtkWindow *
mesh_setup_wizard_new (GtkApplication *app, MeshSettings *settings, MeshThemeManager *themes,
                       MeshTranslationsModel *translations, SoupSession *session, MeshHttpCache *cache,
                       MeshJavaInstallList *runtimes, const gchar *jar, const gchar *directory, gint ram,
                       void (*finished) (gpointer), gpointer data)
{
  g_autofree gchar *saved_language = setting_string (settings, "Language");
  g_autofree gchar *saved_theme = setting_string (settings, "Theme");
  g_autofree gchar *host = setting_string (settings, "LastHostname");
  g_autofree gchar *java_path = setting_string (settings, "JavaPath");
  g_autofree gchar *executable = mesh_fs_resolve_executable (java_path);
  gboolean java_required = !executable || g_strcmp0 (host, g_get_host_name ()) != 0;
  if (!java_required && *saved_language && *saved_theme)
    return NULL;
  if (g_strcmp0 (host, g_get_host_name ()) != 0)
    write_setting (settings, "LastHostname", g_variant_new_string (g_get_host_name ()), NULL);

  GtkWindow *window = GTK_WINDOW (adw_application_window_new (app));
  gtk_window_set_default_size (window, 615, 659);
  Wizard *wizard = g_new0 (Wizard, 1);
  wizard->window = window;
  wizard->settings = g_object_ref (settings);
  wizard->themes = g_object_ref (themes);
  wizard->finished = finished;
  wizard->data = data;
  g_object_set_data_full (G_OBJECT (window), "mesh-wizard", wizard, wizard_free);

  if (!*saved_language)
    wizard->pages[wizard->count++] = mesh_language_wizard_page_new (translations, session, cache);
  if (!*saved_theme)
    wizard->pages[wizard->count++] = mesh_theme_wizard_page_new (settings, themes);
  if (java_required)
    wizard->pages[wizard->count++] = mesh_java_wizard_page_new (settings, runtimes, jar, directory, ram);

  GtkWidget *toolbar = adw_toolbar_view_new ();
  adw_toolbar_view_add_top_bar (ADW_TOOLBAR_VIEW (toolbar), adw_header_bar_new ());
  GtkWidget *body = gtk_box_new (GTK_ORIENTATION_VERTICAL, 12);
  gtk_widget_set_margin_top (body, 18);
  gtk_widget_set_margin_bottom (body, 18);
  gtk_widget_set_margin_start (body, 18);
  gtk_widget_set_margin_end (body, 18);
  wizard->title = GTK_LABEL (gtk_label_new (NULL));
  gtk_widget_add_css_class (GTK_WIDGET (wizard->title), "title-1");
  gtk_label_set_xalign (wizard->title, 0);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (wizard->title));
  wizard->subtitle = GTK_LABEL (gtk_label_new (NULL));
  gtk_label_set_wrap (wizard->subtitle, TRUE);
  gtk_label_set_xalign (wizard->subtitle, 0);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (wizard->subtitle));
  wizard->stack = GTK_STACK (gtk_stack_new ());
  gtk_widget_set_vexpand (GTK_WIDGET (wizard->stack), TRUE);
  for (guint i = 0; i < wizard->count; ++i)
    gtk_stack_add_child (wizard->stack, wizard->pages[i].widget);
  gtk_box_append (GTK_BOX (body), GTK_WIDGET (wizard->stack));

  GtkWidget *buttons = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  wizard->refresh = gtk_button_new ();
  wizard->back = gtk_button_new ();
  wizard->next = gtk_button_new ();
  gtk_widget_add_css_class (wizard->next, "suggested-action");
  GtkWidget *spacer = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_widget_set_hexpand (spacer, TRUE);
  gtk_box_append (GTK_BOX (buttons), wizard->refresh);
  gtk_box_append (GTK_BOX (buttons), spacer);
  gtk_box_append (GTK_BOX (buttons), wizard->back);
  gtk_box_append (GTK_BOX (buttons), wizard->next);
  gtk_box_append (GTK_BOX (body), buttons);

  adw_toolbar_view_set_content (ADW_TOOLBAR_VIEW (toolbar), body);
  adw_application_window_set_content (ADW_APPLICATION_WINDOW (window), toolbar);
  gtk_window_set_default_widget (window, wizard->next);
  g_signal_connect (wizard->back, "clicked", G_CALLBACK (back_clicked), wizard);
  g_signal_connect (wizard->next, "clicked", G_CALLBACK (next_clicked), wizard);
  g_signal_connect (wizard->refresh, "clicked", G_CALLBACK (refresh_clicked), wizard);
  g_signal_connect (window, "close-request", G_CALLBACK (close_requested), wizard);
  g_signal_connect_object (translations, "language-changed", G_CALLBACK (language_changed), window, 0);
  set_page (wizard);
  return window;
}
