#include "BuildConfig.h"
#include "mesh-about-assets.h"
#include "ui/Dialogs.h"

static void
ensure_resources (GtkWidget *parent)
{
  static gsize initialized;
  if (g_once_init_enter (&initialized))
    {
      mesh_about_assets_register_resource ();
      g_once_init_leave (&initialized, 1);
    }
  GdkDisplay *display = parent ? gtk_widget_get_display (parent) : gdk_display_get_default ();
  if (display)
    {
      GtkIconTheme *icons = gtk_icon_theme_get_for_display (display);
      if (!g_object_get_data (G_OBJECT (icons), "mesh-about-icon-installed"))
        {
          gtk_icon_theme_add_resource_path (icons, "/org/projecttick/MeshMC/icons");
          g_object_set_data (G_OBJECT (icons), "mesh-about-icon-installed", GINT_TO_POINTER (1));
        }
    }
}

void
mesh_about_dialog_show (GtkWidget *parent)
{
  ensure_resources (parent);
  AdwAboutDialog *dialog = ADW_ABOUT_DIALOG (adw_about_dialog_new ());
  adw_about_dialog_set_application_name (dialog, mesh_build_config.launcher_name);
  adw_about_dialog_set_application_icon (dialog, "org.projecttick.MeshMC");
  adw_about_dialog_set_version (dialog, mesh_build_config.full_version);
  adw_about_dialog_set_website (dialog, mesh_build_config.launcher_git);
  g_autofree gchar *copyright = g_strdup_printf ("© 2012-2026 %s", mesh_build_config.launcher_copyright);
  adw_about_dialog_set_copyright (dialog, copyright);
  GString *build = g_string_new (NULL);
  const gchar *context = "AboutDialog|";
  g_string_append_printf (build, "%s: %s", mesh_tr_context (context, "Platform"), mesh_build_config.build_platform);
  if (mesh_build_config.version_build >= 0)
    g_string_append_printf (build, "\n%s: %d", mesh_tr_context (context, "Build Number"), mesh_build_config.version_build);
  if (mesh_build_config.version_channel && *mesh_build_config.version_channel)
    g_string_append_printf (build, "\n%s: %s", mesh_tr_context (context, "Channel"), mesh_build_config.version_channel);
  adw_about_dialog_set_comments (dialog, build->str);
  g_string_free (build, TRUE);
  const gchar *maintainer[] = { "Mehmet Samet Duman yongdohyun@projecttick.org", NULL };
  const gchar *author[] = { "Andrew Okin forkk@forkk.net", NULL };
  const gchar *upstream[] = { "Petr Mrázek peterix@gmail.com", NULL };
  adw_about_dialog_add_credit_section (dialog, mesh_tr ("MeshMC Maintainer"), maintainer);
  adw_about_dialog_add_credit_section (dialog, mesh_tr ("MultiMC Author"), author);
  adw_about_dialog_add_credit_section (dialog, mesh_tr ("MultiMC Maintainer"), upstream);
  g_autoptr (GBytes) bytes = g_resources_lookup_data ("/org/projecttick/MeshMC/COPYING.md", G_RESOURCE_LOOKUP_FLAGS_NONE, NULL);
  if (bytes)
    {
      gsize length;
      const gchar *copying = g_bytes_get_data (bytes, &length);
      g_autofree gchar *license = g_markup_escape_text (copying, length);
      adw_about_dialog_set_license (dialog, license);
    }
  adw_dialog_present (ADW_DIALOG (dialog), parent);
}
